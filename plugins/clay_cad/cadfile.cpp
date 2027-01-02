// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "cadfile.h"

#include "dxfreader.h"
#include "readyfile.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMutex>
#include <QThreadPool>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlFile>

#include <algorithm>
#include <cmath>
#include <cstring>

Q_LOGGING_CATEGORY(lcCad, "clay.cad")

using namespace Clayground::Cad;

namespace {

QVector3D vec(const Vec3 &v) { return QVector3D(float(v.x), float(v.y), float(v.z)); }

void putColor(QByteArray &out, qsizetype at, Rgb c)
{
    out[at] = char((c >> 16) & 0xff);
    out[at + 1] = char((c >> 8) & 0xff);
    out[at + 2] = char(c & 0xff);
    out[at + 3] = char((c >> 24) & 0xff);
}

QString colorName(Rgb c)
{
    return QStringLiteral("#%1").arg(c & 0xffffff, 6, 16, QLatin1Char('0'));
}

// The points of a shape where it stands
void placePoints(float *out, const std::vector<float> &points, const Drawing &d, const Placed &p)
{
    const Affine *moved = d.moved(p);
    if (!moved) {
        std::memcpy(out, points.data(), points.size() * sizeof(float));
        return;
    }
    const Affine &at = *moved;
    for (size_t i = 0; i + 2 < points.size(); i += 3) {
        const Vec3 q = at.map({points[i], points[i + 1], points[i + 2]});
        out[i] = float(q.x);
        out[i + 1] = float(q.y);
        out[i + 2] = float(q.z);
    }
}

// A file up to this size is read at once, and no longer than this: a small
// one can hold blocks within blocks that multiply to a large model. Past
// either it is read in the background.
constexpr qint64 kAtOnceBytes = 1 << 20;
constexpr double kAtOnceSeconds = 1.0;

// What this program keeps them in: tools/common/claycadstore.h of the dojo and
// of who joins it, found as the converter of a .dwg is
QObject *cadStore()
{
    const QCoreApplication *app = QCoreApplication::instance();
    return app ? app->property("clayCadStore").value<QObject *>() : nullptr;
}

// The line work among `placed`, as lines() hands it over
QVariantMap packedLines(const Drawing &d, const std::vector<quint32> &placed)
{
    QByteArray positions, starts, colors;
    quint32 count = 0, points = 0;
    qsizetype floats = 0;
    for (const quint32 i : placed)
        if (const Placed &p = d.placed[i]; p.polyline >= 0) {
            floats += qsizetype(d.polylines[size_t(p.polyline)].points.size());
            ++count;
        }
    positions.resize(floats * qsizetype(sizeof(float)));
    starts.resize(qsizetype(count + 1) * qsizetype(sizeof(quint32)));
    colors.resize(qsizetype(count) * 4);
    auto *pos = reinterpret_cast<float *>(positions.data());
    auto *st = reinterpret_cast<quint32 *>(starts.data());
    quint32 line = 0;
    for (const quint32 i : placed) {
        const Placed &p = d.placed[i];
        if (p.polyline < 0)
            continue;
        const Polyline &shape = d.polylines[size_t(p.polyline)];
        st[line] = points;
        placePoints(pos + qsizetype(points) * 3, shape.points, d, p);
        points += quint32(shape.pointCount());
        putColor(colors, qsizetype(line) * 4, p.color);
        ++line;
    }
    st[count] = points;
    return {{QStringLiteral("positions"), positions},
            {QStringLiteral("starts"), starts},
            {QStringLiteral("colors"), colors},
            {QStringLiteral("count"), count}};
}

// The meshes among `placed`, as triangles() hands them over
QVariantMap packedTriangles(const Drawing &d, const std::vector<quint32> &placed)
{
    QByteArray positions, indices, colors;
    qsizetype vertices = 0, idx = 0;
    for (const quint32 i : placed)
        if (const Placed &p = d.placed[i]; p.mesh >= 0) {
            vertices += d.meshes[size_t(p.mesh)].vertexCount();
            idx += qsizetype(d.meshes[size_t(p.mesh)].indices.size());
        }
    positions.resize(vertices * 3 * qsizetype(sizeof(float)));
    indices.resize(idx * qsizetype(sizeof(quint32)));
    colors.resize(vertices * 4);
    auto *pos = reinterpret_cast<float *>(positions.data());
    auto *ind = reinterpret_cast<quint32 *>(indices.data());
    quint32 base = 0;
    qsizetype at = 0;
    for (const quint32 k : placed) {
        const Placed &p = d.placed[k];
        if (p.mesh < 0)
            continue;
        const Mesh &m = d.meshes[size_t(p.mesh)];
        placePoints(pos + qsizetype(base) * 3, m.positions, d, p);
        for (quint32 i : m.indices)
            ind[at++] = base + i;
        for (int v = 0; v < m.vertexCount(); ++v)
            putColor(colors, (qsizetype(base) + v) * 4, p.color);
        base += quint32(m.vertexCount());
    }
    return {{QStringLiteral("positions"), positions},
            {QStringLiteral("indices"), indices},
            {QStringLiteral("colors"), colors},
            {QStringLiteral("count"), quint32(idx / 3)}};
}

} // namespace

// What a reader on another thread shares with the CadFile that waits for it.
// Either may be gone before the other: receiver is null once the CadFile has
// left, and the reader keeps the rest alive.
struct CadFile::Job
{
    QMutex mutex;
    CadFile *receiver = nullptr;
    std::atomic<bool> cancelled = false;

    // Runs on the thread of the CadFile, if it still waits for this job
    template<typename Call>
    void tell(const std::shared_ptr<Job> &self, Call call)
    {
        QMutexLocker lock(&mutex);
        if (!receiver)
            return;
        CadFile *file = receiver;
        QMetaObject::invokeMethod(file, [file, self, call = std::move(call)]() mutable {
            if (file->job_ == self)
                call(file);
        }, Qt::QueuedConnection);
    }
};

/*!
    \qmltype CadFile
    \nativetype CadFile
    \inqmlmodule Clayground.Cad
    \brief Reads a CAD file and hands its shapes to a scene.

    CadFile reads a DXF file - the text format every CAD program writes and
    every DWG converter produces - and reports what it holds: its unit, its
    extents, its layers, and how many triangles and line pieces were read.
    lines() and triangles() hand the shapes over as packed buffers a view
    draws at once, one call per layer.

    \qml
    import Clayground.Cad

    CadFile {
        id: plan
        source: "site.dxf"
        onStatusChanged: if (status === CadFile.Ready)
            console.log(triangleCount, "triangles in", unit)
    }
    \endqml

    Read: meshes (\c MESH, \c 3DFACE, polyface and polygon meshes) and the
    flat, round, conical, ring-shaped and spherical faces of solid bodies
    (\c 3DSOLID and its relatives, in a DXF of version 2013 or later) as
    triangles, and line work (\c LINE, \c LWPOLYLINE and \c POLYLINE with
    their arc segments, \c ARC, \c CIRCLE) broken into straight pieces. Round
    shapes are as fine as \l tolerance says. Blocks (\c INSERT) show wherever
    they are placed, inside each other, turned, scaled, mirrored and in rows.
    Every shape carries its layer and its colour, also when it takes them from
    its layer or its block's place. What is not read is counted in
    \l unknownEntities and \l warnings, never dropped silently: texts,
    dimensions, hatches, splines, ellipses and freeform faces are among it.

    \section2 Parts

    A placed block, a solid body and a mesh that stand by themselves are
    parts. \l part() and \l parts() tell a part's name, layer, attributes and
    place, and whether all of it was read:

    \qml
    CadFile {
        source: "pump-station.dxf"
        onStatusChanged: if (status === CadFile.Ready)
            for (const p of parts("Valve"))
                console.log(p.attributes.TAG, "on", p.layer, "at", p.position)
    }
    \endqml

    \section2 Large files

    A small file is read at once. A larger one is read in the background:
    \l status is \c CadFile.Loading meanwhile, \l progress says how far it
    is, and the scene goes on. A file that asks for more than a computer can
    hold - over a gigabyte, 20 million triangles, 20 million corners and points
    of lines or a million parts - ends with an \l errorString that says so.

    Positions are in file units, in the file's own axes, relative to
    \l origin, the centre of the extents: a file in survey coordinates keeps
    its small details once they are 32-bit numbers.

    The type needs no Qt Quick and no Qt Quick 3D: an app that only reads a
    file stays clear of Qt's GPL module.
*/

CadFile::CadFile(QObject *parent)
    : QObject(parent), drawing_(std::make_shared<Drawing>())
{
}

CadFile::~CadFile()
{
    leaveJob();
}

/*!
    \qmlproperty url CadFile::source
    \brief The DXF file to read, a local file or a resource - or, in the
    dojo, a DWG file.

    A relative path is resolved against the QML file that sets it. The file
    is read when the component is complete and again whenever the source
    changes.

    A \c .dwg is read only in the dojo: it converts the file to DXF with the
    converter program the user names in the environment variable
    \c CLAY_DWG_CONVERTER, LibreDWG's \c dwg2dxf for example, writes the
    result into the sandbox's \c .clay/cad folder and reloads the sandbox
    when the \c .dwg is saved again. A sandbox cannot name the program. Without
    the setting, and outside the dojo, \l status is \c CadFile.Error and
    \l errorString says what is missing.
*/
void CadFile::setSource(const QUrl &source)
{
    if (source_ == source)
        return;
    source_ = source;
    emit sourceChanged();
    if (complete_)
        load();
}

/*!
    \qmlproperty real CadFile::tolerance
    \brief The largest distance between a curve and its straight pieces, in
    file units.

    It holds for the round faces of solid bodies as well. 0, the default,
    takes 1 % of each radius: a circle becomes 23 pieces whatever its size,
    which makes a pipe about 1 % thinner than it is. Changing it reads the
    file again.
*/
void CadFile::setTolerance(double tolerance)
{
    if (qFuzzyCompare(tolerance_ + 1.0, tolerance + 1.0))
        return;
    tolerance_ = tolerance;
    emit toleranceChanged();
    if (complete_)
        load();
}

/*!
    \qmlproperty enumeration CadFile::status
    \brief Whether the file was read.

    \value CadFile.Null No source is set.
    \value CadFile.Ready The file was read; the other properties describe it.
    \value CadFile.Error The file could not be read; \l errorString says why.
    \value CadFile.Loading The file is being read in the background; the other
           properties describe an empty file until it is done.

    A file of up to a megabyte is read at once: status is Ready or Error as
    soon as the source is set on a complete component. A larger one, and a
    small one that turns out to hold a large model, is Loading first.
*/

/*!
    \qmlproperty real CadFile::progress
    \brief How much of the file has been read, from 0 to 1.

    It rises while \l status is \c CadFile.Loading. A DWG file stays at 0
    while the converter runs.
*/

/*!
    \qmlproperty string CadFile::errorString
    \brief Why the file could not be read, empty otherwise.
*/

/*!
    \qmlproperty string CadFile::unit
    \brief The unit the file names in its header, such as \c "millimetres".

    \c "unitless" when the file names none.
*/

/*!
    \qmlproperty real CadFile::metersPerUnit
    \brief The length of one file unit in metres; 0 when the file names no
    unit.
*/

/*!
    \qmlproperty vector3d CadFile::extentsMin
    \brief The low corner of the box around every shape read, in file units
    and file coordinates.

    It is measured from what was read, not taken from the file's header,
    which a writer may leave stale.
*/
QVector3D CadFile::extentsMin() const { return vec(drawing_->extentsMin); }

/*!
    \qmlproperty vector3d CadFile::extentsMax
    \brief The high corner of the box around every shape read.
    \sa extentsMin
*/
QVector3D CadFile::extentsMax() const { return vec(drawing_->extentsMax); }

/*!
    \qmlproperty vector3d CadFile::origin
    \brief The point every position of lines() and triangles() is relative
    to: the centre of the extents, in file coordinates.
*/
QVector3D CadFile::origin() const { return vec(drawing_->origin); }

/*!
    \qmlproperty vector3d CadFile::size
    \brief The size of the extents, in file units.
*/
QVector3D CadFile::size() const
{
    const Vec3 &a = drawing_->extentsMin, &b = drawing_->extentsMax;
    return QVector3D(float(b.x - a.x), float(b.y - a.y), float(b.z - a.z));
}

/*!
    \qmlproperty list CadFile::layers
    \brief The file's layers, in the order of its layer table.

    Each is an object with \c name, \c color (a colour string),
    \c on (false when the file switches the layer off or freezes it),
    \c triangles and \c polylines (how many of each are drawn on it). A
    layer the table does not list but a shape names is added, in white. A
    shape on layer 0 of a block is on the layer the block is placed on.
*/
QVariantList CadFile::layers() const
{
    std::vector<int> tris(drawing_->layers.size(), 0), polys(drawing_->layers.size(), 0);
    for (const Placed &p : drawing_->placed) {
        if (p.mesh >= 0)
            tris[size_t(p.layer)] += drawing_->meshes[size_t(p.mesh)].triangleCount();
        else
            polys[size_t(p.layer)] += 1;
    }
    QVariantList out;
    for (size_t i = 0; i < drawing_->layers.size(); ++i) {
        const Layer &l = drawing_->layers[i];
        out << QVariantMap{{QStringLiteral("name"), l.name},
                           {QStringLiteral("color"), colorName(l.color)},
                           {QStringLiteral("on"), l.on && !l.frozen},
                           {QStringLiteral("triangles"), tris[i]},
                           {QStringLiteral("polylines"), polys[i]}};
    }
    return out;
}

/*!
    \qmlproperty int CadFile::meshCount
    \brief How many meshes there are to draw: mesh entities and solid
    bodies. One in a block counts wherever the block is placed.
*/

/*!
    \qmlproperty int CadFile::triangleCount
    \brief How many triangles there are to draw.
*/

/*!
    \qmlproperty int CadFile::polylineCount
    \brief How many pieces of line work were read: lines, polylines, arcs and
    circles.
*/

/*!
    \qmlproperty int CadFile::segmentCount
    \brief How many straight pieces the line work was broken into.
*/

/*!
    \qmlproperty int CadFile::partCount
    \brief How many parts the file has: blocks where they are placed, and
    solid bodies and meshes that stand by themselves.
    \sa part()
*/

/*!
    \qmlproperty int CadFile::incompletePartCount
    \brief How many parts are not shown in full, because something of them is
    not read.
    \sa part()
*/
int CadFile::incompletePartCount() const
{
    return int(std::count_if(drawing_->parts.begin(), drawing_->parts.end(),
                             [](const Part &p) { return !p.complete(); }));
}

/*!
    \qmlmethod object CadFile::part(int index)
    \brief The part with the number \a index, from 0 to \l partCount - 1.

    Returns an object with
    \list
    \li \c index - its number
    \li \c name - the name of the block, or the entity type of a solid body
        or a mesh that stands by itself, such as \c "3DSOLID"
    \li \c type - the entity type, \c "INSERT" for a block
    \li \c handle - the entity's number in the file, hexadecimal; the copies
        in a row share one
    \li \c layer and \c color - what it is placed on and with
    \li \c parent - the number of the part it lies in, or -1
    \li \c attributes - what the block was filled in with, by tag, such as
        \c {{"TAG": "P-101"}}; empty, as \c handle is, for a friend in a
        session of the dojo, to whom they are not sent
    \li \c position - where the block's own zero point stands, and for
        anything else its middle
    \li \c center and \c size - the box around it, its own parts included
    \li \c complete - whether all of it was read
    \li \c missing - what was not, by kind, such as
        \c {{"freeform faces": 2}}
    \endlist

    Positions are relative to \l origin, like those of lines() and
    triangles(). The object is empty when there is no such part.
*/
QVariantMap CadFile::part(int index) const
{
    Shared shared;
    return describe(index, &shared);
}

QVariantMap CadFile::describe(int index, Shared *shared) const
{
    if (index < 0 || index >= partCount())
        return {};
    const Part &p = drawing_->parts[size_t(index)];
    auto relative = [this](const Vec3 &v) {
        const Vec3 &o = drawing_->origin;
        return vec({v.x - o.x, v.y - o.y, v.z - o.z});
    };
    QVariantMap attributes, missing;
    if (!p.attributes.isEmpty()) {
        QVariantMap &list = (*shared)[p.attributes.constData()];
        if (list.isEmpty())
            for (const auto &[tag, value] : p.attributes)
                list.insert(tag, value);
        attributes = list;
    }
    if (!p.missing.isEmpty()) {
        QVariantMap &list = (*shared)[&p.missing.cbegin().key()];
        if (list.isEmpty())
            for (auto it = p.missing.cbegin(); it != p.missing.cend(); ++it)
                list.insert(it.key(), it.value());
        missing = list;
    }
    const Vec3 &a = p.extentsMin, &b = p.extentsMax;
    const Vec3 middle = p.hasExtents ? Vec3{a.x / 2 + b.x / 2, a.y / 2 + b.y / 2,
                                            a.z / 2 + b.z / 2} : p.position;
    return {{QStringLiteral("index"), index},
            {QStringLiteral("name"), p.name},
            {QStringLiteral("type"), p.entityType},
            {QStringLiteral("handle"), p.handle},
            {QStringLiteral("layer"), drawing_->layers[size_t(p.layer)].name},
            {QStringLiteral("color"), colorName(p.color)},
            {QStringLiteral("parent"), p.parent},
            {QStringLiteral("attributes"), attributes},
            {QStringLiteral("position"), relative(p.position)},
            {QStringLiteral("center"), relative(middle)},
            {QStringLiteral("size"), vec({b.x - a.x, b.y - a.y, b.z - a.z})},
            {QStringLiteral("complete"), p.complete()},
            {QStringLiteral("missing"), missing}};
}

/*!
    \qmlmethod list CadFile::parts(string name)
    \brief The parts called \a name, or every part when \a name is empty, as
    \l part() returns them.

    Small and capital letters are the same, as they are in a CAD program. A
    large file has tens of thousands of parts: ask for a name, or go through
    them with part().
*/
QVariantList CadFile::parts(const QString &name) const
{
    QVariantList out;
    Shared shared;
    for (int i = 0; i < partCount(); ++i)
        if (name.isEmpty()
            || drawing_->parts[size_t(i)].name.compare(name, Qt::CaseInsensitive) == 0)
            out << describe(i, &shared);
    return out;
}

/*!
    \qmlproperty var CadFile::unknownEntities
    \brief The entity types the reader does not read, each with how many the
    file holds, such as \c {{"TEXT": 12, "HATCH": 3}}.

    What a block holds counts once, and only when the block is placed. An
    \c INSERT counts when the file does not hold its block, and a solid body
    when nothing of it could be read.
*/
QVariantMap CadFile::unknownEntities() const
{
    QVariantMap out;
    for (auto it = drawing_->unknownEntities.cbegin(); it != drawing_->unknownEntities.cend(); ++it)
        out.insert(it.key(), it.value());
    return out;
}

/*!
    \qmlproperty list<string> CadFile::warnings
    \brief What was read differently from the file, one line each with a
    count, such as \c {"MESH entities with a subdivision level above 0, read
    at level 0: 2"}.
*/

/*!
    \qmlmethod void CadFile::reload()
    \brief Reads the file again, for instance after it was written anew.
*/
void CadFile::reload()
{
    load();
}

void CadFile::componentComplete()
{
    complete_ = true;
    load();
}

void CadFile::leaveJob()
{
    if (!job_)
        return;
    job_->cancelled = true;
    QMutexLocker lock(&job_->mutex);
    job_->receiver = nullptr;
    lock.unlock();
    job_.reset();
}

void CadFile::setStatus(Status status)
{
    const Status before = status_;
    status_ = status;
    if (status_ != before || status_ == Error)
        emit statusChanged();
}

void CadFile::setProgress(double progress)
{
    if (progress == progress_)
        return;
    progress_ = progress;
    emit progressChanged();
}

void CadFile::load()
{
    leaveJob();
    waitsFor_.clear();
    cadPath_.clear();
    reading_ = {};
    given_ = false;
    drawing_ = std::make_shared<Drawing>();
    placedOn_.clear();
    error_.clear();
    setProgress(0);

    if (source_.isEmpty()) {
        setStatus(Null);
        emit drawingChanged();
        return;
    }
    QUrl url = source_;
    if (const QQmlContext *ctx = qmlContext(this))
        url = ctx->resolvedUrl(source_);
    fileName_ = QFileInfo(url.path()).fileName();
    cadPath_ = QQmlFile::urlToLocalFileOrQrc(url);
    if (cadPath_.isEmpty()) {
        fail(QStringLiteral("only local files and resources are read: %1").arg(url.toString()));
        return;
    }
    if (cadPath_.endsWith(QLatin1String(kReadySuffix), Qt::CaseInsensitive)) {
        given_ = true;
        Reading reading;
        reading.path = cadPath_;
        reading.ready = true;
        // In a session it has come as what is made of a CAD file has, or has not
        if (!QFileInfo::exists(cadPath_)) {
            const QVariantMap kept = askStore(cadPath_);
            if (const QString why = kept.value(QStringLiteral("error")).toString(); !why.isEmpty()) {
                fail(why);
                return;
            }
            if (kept.value(QStringLiteral("given")).toBool())
                reading.path = kept.value(QStringLiteral("file")).toString();
        }
        read(reading);
        return;
    }
    const QVariantMap kept = askStore(cadPath_);
    if (const QString why = kept.value(QStringLiteral("error")).toString(); !why.isEmpty()) {
        fail(why);
        return;
    }
    const QString file = kept.value(QStringLiteral("file")).toString();
    given_ = kept.value(QStringLiteral("given")).toBool();
    if (file.isEmpty()) {
        loadCad();
        return;
    }
    Reading reading;
    reading.path = file;
    reading.ready = true;
    if (!given_) {
        reading_.keepAt = file;
        reading_.madeFrom = Clayground::Cad::madeFrom(cadPath_, tolerance_);
        if (!QFileInfo::exists(cadPath_) || readyMadeFrom(file) != reading_.madeFrom) {
            loadCad();
            return;
        }
        reading.keepAt = reading_.keepAt;
        reading.madeFrom = reading_.madeFrom;
    }
    read(reading);
}

// From the CAD file itself
void CadFile::loadCad()
{
    if (cadPath_.endsWith(QLatin1String(".dwg"), Qt::CaseInsensitive)) {
        loadDwg(cadPath_);
        return;
    }
    Reading reading = reading_;
    reading.path = cadPath_;
    reading.ready = reading.converted = false;
    read(reading);
}

QVariantMap CadFile::askStore(const QString &path) const
{
    QVariantMap answer;
    QObject *store = cadStore();
    if (store && !path.startsWith(QLatin1Char(':')))
        QMetaObject::invokeMethod(store, "ready", Qt::DirectConnection,
                                  Q_RETURN_ARG(QVariantMap, answer), Q_ARG(QString, path),
                                  Q_ARG(double, tolerance_));
    return answer;
}

CadFile::Read CadFile::readNow(const Reading &reading, const ReadOptions &options)
{
    Read read;
    ReadResult &r = read.result;
    r = reading.ready ? readReadyFile(reading.path, options) : readDxfFile(reading.path, options);
    if (!r.ok)
        return read;
    if (reading.converted && r.drawing.bodiesWithoutShape > 0)
        // Not the file's fault and not to be seen from it
        r.drawing.warnings.prepend(QStringLiteral(
            "the converter wrote %1 solid bodies without their shape, so they are missing; "
            "save the drawing as DXF 2013 or later in a CAD program instead")
                                       .arg(r.drawing.bodiesWithoutShape));
    if (!reading.ready && !reading.keepAt.isEmpty())
        writeReadyFile(reading.keepAt, r.drawing, reading.madeFrom, &read.notKept);
    return read;
}

void CadFile::read(const Reading &reading)
{
    reading_ = reading;
    ReadOptions options;
    options.tolerance = tolerance_;
#if QT_CONFIG(thread)
    if (QFileInfo(reading.path).size() > kAtOnceBytes) {
        readInBackground(reading);
        return;
    }
    options.maxSeconds = kAtOnceSeconds;
#endif
    Read read = readNow(reading, options);
    if (read.result.interrupted)
        readInBackground(reading);
    else
        finish(std::move(read));
}

void CadFile::readInBackground(const Reading &reading)
{
    auto job = std::make_shared<Job>();
    job->receiver = this;
    job_ = job;
    ReadOptions options;
    options.tolerance = tolerance_;
    options.cancelled = &job->cancelled;
    options.progress = [job, last = 0.0](double progress) mutable {
        if (progress < last + 0.01)
            return;
        last = progress;
        job->tell(job, [progress](CadFile *file) { file->setProgress(progress); });
    };
    QThreadPool::globalInstance()->start([job, reading, options = std::move(options)]() mutable {
        auto done = std::make_shared<Read>(readNow(reading, options));
        job->tell(job, [done](CadFile *file) {
            file->leaveJob();
            file->finish(std::move(*done));
        });
        // The options refer to the job and the job's end to nothing of them
        options = {};
    });
    // The drawing that was there is gone, which a view has to hear of
    setStatus(Loading);
    emit drawingChanged();
}

void CadFile::fail(const QString &why)
{
    Read failed;
    failed.result.error = why;
    finish(std::move(failed));
}

void CadFile::finish(Read &&read)
{
    ReadResult &result = read.result;
    if (!result.ok && reading_.ready && !given_) {
        // Kept by this program, so the CAD file is here as well
        qCInfo(lcCad).noquote() << "CadFile:" << fileName_ << "is read anew -" << result.error;
        loadCad();
        return;
    }
    if (result.ok)
        drawing_ = std::make_shared<Drawing>(std::move(result.drawing));
    else
        error_ = result.error;
    if (!error_.isEmpty()) {
        qCWarning(lcCad).noquote() << "CadFile:" << fileName_ << "-" << error_;
    } else {
        setProgress(1);
        if (drawing_->bodiesWithoutShape > 0
            && cadPath_.endsWith(QLatin1String(".dwg"), Qt::CaseInsensitive)
            && !drawing_->warnings.isEmpty())
            // What to do about it has to be where the errors are shown
            qCWarning(lcCad).noquote() << "CadFile:" << fileName_ << "-" << drawing_->warnings.first();
        if (!drawing_->unknownEntities.isEmpty() || !drawing_->warnings.isEmpty()) {
            QStringList notRead;
            for (auto it = drawing_->unknownEntities.cbegin();
                 it != drawing_->unknownEntities.cend(); ++it)
                notRead << QStringLiteral("%1 %2").arg(it.key()).arg(it.value());
            QStringList parts;
            if (!notRead.isEmpty())
                parts << QStringLiteral("not read: ") + notRead.join(QStringLiteral(", "));
            parts << drawing_->warnings;
            qCInfo(lcCad).noquote() << "CadFile:" << fileName_ << "-"
                                    << parts.join(QStringLiteral("; "));
        }
        if (!read.notKept.isEmpty())
            qCInfo(lcCad).noquote() << "CadFile:" << fileName_
                                    << "is read anew at the next start, it could not be kept ready to draw -"
                                    << read.notKept;
    }
    if (!reading_.keepAt.isEmpty())
        if (QObject *store = cadStore())
            QMetaObject::invokeMethod(store, "settled", Qt::DirectConnection,
                                      Q_ARG(QString, cadPath_), Q_ARG(double, tolerance_),
                                      Q_ARG(QString, error_.isEmpty() ? read.notKept : error_));
    setStatus(error_.isEmpty() ? Ready : Error);
    emit drawingChanged();
}

void CadFile::loadDwg(const QString &path)
{
    // The dojo's converter (tools/common/claydwgconverter.h), found by name
    // so this plugin links nothing of the tools: the loader puts it on the
    // application object, and only there is a .dwg converted. The program it
    // runs is the user's, read from the environment when the loader starts.
    QObject *converter = nullptr;
    if (QCoreApplication *app = QCoreApplication::instance())
        converter = app->property("clayDwgConverter").value<QObject *>();
    if (!converter) {
        fail(QStringLiteral("a DWG file is converted to DXF only in the dojo, "
                            "by the converter program named in CLAY_DWG_CONVERTER; "
                            "here, give a DXF file"));
        return;
    }
    if (path.startsWith(QLatin1Char(':'))) {
        fail(QStringLiteral("a DWG file is converted only from a local file, not from a resource"));
        return;
    }
    waitsFor_ = path;
    // A large one is waited for while the scene goes on
    if (QFileInfo(path).size() > kAtOnceBytes) {
        connect(converter, SIGNAL(finished(QString, QVariantMap)), this,
                SLOT(dwgConverted(QString, QVariantMap)), Qt::UniqueConnection);
        setStatus(Loading);
        emit drawingChanged();
        if (QMetaObject::invokeMethod(converter, "convertLater", Qt::DirectConnection,
                                      Q_ARG(QString, path)))
            return;
    }
    QVariantMap result;
    if (!QMetaObject::invokeMethod(converter, "convert", Qt::DirectConnection,
                                   Q_RETURN_ARG(QVariantMap, result), Q_ARG(QString, path)))
        result.insert(QStringLiteral("error"),
                      QStringLiteral("the dojo's DWG converter could not be called"));
    dwgConverted(path, result);
}

void CadFile::dwgConverted(const QString &dwgPath, const QVariantMap &result)
{
    // Of another CadFile, or of a source this one no longer has
    if (dwgPath.isEmpty() || dwgPath != waitsFor_ || job_)
        return;
    waitsFor_.clear();
    const QString error = result.value(QStringLiteral("error")).toString();
    if (!error.isEmpty()) {
        fail(error);
        return;
    }
    Reading reading = reading_;
    reading.path = result.value(QStringLiteral("file")).toString();
    reading.ready = false;
    reading.converted = true;
    read(reading);
}

const std::vector<quint32> *CadFile::on(const QString &layer) const
{
    const size_t layers = drawing_->layers.size();
    if (placedOn_.empty()) {
        placedOn_.resize(layers + 1);
        for (size_t i = 0; i < drawing_->placed.size(); ++i) {
            placedOn_[size_t(drawing_->placed[i].layer)].push_back(quint32(i));
            placedOn_[layers].push_back(quint32(i));
        }
    }
    if (layer.isEmpty())
        return &placedOn_[layers];
    const int i = drawing_->layerIndex(layer);
    return i < 0 ? nullptr : &placedOn_[size_t(i)];
}

/*!
    \qmlmethod object CadFile::lines(string layer)
    \brief The line work of \a layer, or of the whole file when \a layer is
    empty, as packed buffers.

    Returns an object with
    \list
    \li \c positions - an ArrayBuffer of float32 x, y, z triples, relative
        to \l origin
    \li \c starts - an ArrayBuffer of uint32 point offsets, one per line and
        a last one past the end: line i is the points from \c{starts[i]} up
        to \c{starts[i + 1]}
    \li \c colors - an ArrayBuffer of rgba8, one colour per line
    \li \c count - the number of lines
    \endlist

    These are the first three buffers LineBatch3D::setBulk() takes, so a
    layer is drawn with one call:

    \code
    const l = plan.lines("Walls")
    batch.setBulk(l.positions, l.starts, l.colors, new ArrayBuffer(0))
    \endcode

    A closed shape repeats its first point at its end.
*/
QVariantMap CadFile::lines(const QString &layer) const
{
    const auto *placed = on(layer);
    return placed ? packedLines(*drawing_, *placed) : packedLines({}, {});
}

/*!
    \qmlmethod object CadFile::triangles(string layer)
    \brief The meshes of \a layer, or of the whole file when \a layer is
    empty, as packed buffers.

    Returns an object with
    \list
    \li \c positions - an ArrayBuffer of float32 x, y, z triples, relative
        to \l origin
    \li \c indices - an ArrayBuffer of uint32, three per triangle, in the
        file's winding
    \li \c colors - an ArrayBuffer of rgba8, one colour per position: the
        colour of the entity the position belongs to
    \li \c count - the number of triangles
    \endlist

    Normals are left to the view: whether a mesh is shaded flat or smooth is
    its decision.
*/
QVariantMap CadFile::triangles(const QString &layer) const
{
    const auto *placed = on(layer);
    return placed ? packedTriangles(*drawing_, *placed) : packedTriangles({}, {});
}

/*!
    \qmlsignal CadFile::drawingChanged()
    \brief Emitted after every read, also when the file did not change.
*/
