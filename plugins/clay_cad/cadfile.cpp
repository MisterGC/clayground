// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "cadfile.h"

#include "dxfreader.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlFile>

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

} // namespace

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

    Read: meshes (\c MESH, \c 3DFACE, polyface and polygon meshes) as
    triangles, and line work (\c LINE, \c LWPOLYLINE and \c POLYLINE with
    their arc segments, \c ARC, \c CIRCLE) broken into straight pieces to
    \l tolerance. Every shape carries its layer and its colour, also when the
    colour comes from the layer. Entity types not read are counted in
    \l unknownEntities, never dropped silently; texts, blocks, dimensions,
    hatches, splines and ellipses are among them.

    Positions are in file units, in the file's own axes, relative to
    \l origin, the centre of the extents: a file in survey coordinates keeps
    its small details once they are 32-bit numbers.

    The type needs no Qt Quick and no Qt Quick 3D: an app that only reads a
    file stays clear of Qt's GPL module.
*/

CadFile::CadFile(QObject *parent)
    : QObject(parent)
{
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

    0, the default, takes 1 % of each curve's radius: a circle becomes 23
    pieces whatever its size. Changing it reads the file again.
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

    Reading takes place on the calling thread: status is Ready or Error as
    soon as the source is set on a complete component.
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
QVector3D CadFile::extentsMin() const { return vec(drawing_.extentsMin); }

/*!
    \qmlproperty vector3d CadFile::extentsMax
    \brief The high corner of the box around every shape read.
    \sa extentsMin
*/
QVector3D CadFile::extentsMax() const { return vec(drawing_.extentsMax); }

/*!
    \qmlproperty vector3d CadFile::origin
    \brief The point every position of lines() and triangles() is relative
    to: the centre of the extents, in file coordinates.
*/
QVector3D CadFile::origin() const { return vec(drawing_.origin); }

/*!
    \qmlproperty vector3d CadFile::size
    \brief The size of the extents, in file units.
*/
QVector3D CadFile::size() const
{
    const Vec3 &a = drawing_.extentsMin, &b = drawing_.extentsMax;
    return QVector3D(float(b.x - a.x), float(b.y - a.y), float(b.z - a.z));
}

/*!
    \qmlproperty list CadFile::layers
    \brief The file's layers, in the order of its layer table.

    Each is an object with \c name, \c color (a colour string),
    \c on (false when the file switches the layer off or freezes it),
    \c triangles and \c polylines (how many of each were read on it). A
    layer the table does not list but a shape names is added, in white.
*/
QVariantList CadFile::layers() const
{
    std::vector<int> tris(drawing_.layers.size(), 0), polys(drawing_.layers.size(), 0);
    for (const Mesh &m : drawing_.meshes)
        tris[size_t(m.layer)] += m.triangleCount();
    for (const Polyline &p : drawing_.polylines)
        polys[size_t(p.layer)] += 1;
    QVariantList out;
    for (size_t i = 0; i < drawing_.layers.size(); ++i) {
        const Layer &l = drawing_.layers[i];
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
    \brief How many mesh entities were read.
*/

/*!
    \qmlproperty int CadFile::triangleCount
    \brief How many triangles the meshes were read into.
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
    \qmlproperty var CadFile::unknownEntities
    \brief The entity types the reader does not read, each with how many the
    file holds, such as \c {{"TEXT": 12, "INSERT": 3}}.
*/
QVariantMap CadFile::unknownEntities() const
{
    QVariantMap out;
    for (auto it = drawing_.unknownEntities.cbegin(); it != drawing_.unknownEntities.cend(); ++it)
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

void CadFile::load()
{
    const Status before = status_;
    drawing_ = Drawing();
    error_.clear();

    if (source_.isEmpty()) {
        status_ = Null;
    } else {
        QUrl url = source_;
        if (const QQmlContext *ctx = qmlContext(this))
            url = ctx->resolvedUrl(source_);
        const QString path = QQmlFile::urlToLocalFileOrQrc(url);
        if (path.isEmpty()) {
            error_ = QStringLiteral("only local files and resources are read: %1")
                         .arg(url.toString());
        } else {
            const QString dxf = path.endsWith(QLatin1String(".dwg"), Qt::CaseInsensitive)
                                    ? convertedDwg(path, &error_)
                                    : path;
            if (!dxf.isEmpty()) {
                ReadOptions options;
                options.tolerance = tolerance_;
                ReadResult r = readDxfFile(dxf, options);
                if (r.ok)
                    drawing_ = std::move(r.drawing);
                else
                    error_ = r.error;
            }
        }
        status_ = error_.isEmpty() ? Ready : Error;
        const QString name = QFileInfo(url.path()).fileName();
        if (status_ == Error) {
            qCWarning(lcCad).noquote() << "CadFile:" << name << "-" << error_;
        } else if (!drawing_.unknownEntities.isEmpty() || !drawing_.warnings.isEmpty()) {
            QStringList notRead;
            for (auto it = drawing_.unknownEntities.cbegin();
                 it != drawing_.unknownEntities.cend(); ++it)
                notRead << QStringLiteral("%1 %2").arg(it.key()).arg(it.value());
            QStringList parts;
            if (!notRead.isEmpty())
                parts << QStringLiteral("not read: ") + notRead.join(QStringLiteral(", "));
            parts << drawing_.warnings;
            qCInfo(lcCad).noquote() << "CadFile:" << name << "-" << parts.join(QStringLiteral("; "));
        }
    }

    if (status_ != before || status_ == Error)
        emit statusChanged();
    emit drawingChanged();
}

QString CadFile::convertedDwg(const QString &path, QString *error) const
{
    // The dojo's converter (tools/common/claydwgconverter.h), found by name
    // so this plugin links nothing of the tools: the loader puts it on the
    // application object, and only there is a .dwg converted. The program it
    // runs is the user's, read from the environment when the loader starts.
    QObject *converter = nullptr;
    if (QCoreApplication *app = QCoreApplication::instance())
        converter = app->property("clayDwgConverter").value<QObject *>();
    if (!converter) {
        *error = QStringLiteral("a DWG file is converted to DXF only in the dojo, "
                                "by the converter program named in CLAY_DWG_CONVERTER; "
                                "here, give a DXF file");
        return {};
    }
    if (path.startsWith(QLatin1Char(':'))) {
        *error = QStringLiteral("a DWG file is converted only from a local file, "
                                "not from a resource");
        return {};
    }
    QVariantMap result;
    if (!QMetaObject::invokeMethod(converter, "convert", Qt::DirectConnection,
                                   Q_RETURN_ARG(QVariantMap, result),
                                   Q_ARG(QString, path))) {
        *error = QStringLiteral("the dojo's DWG converter could not be called");
        return {};
    }
    *error = result.value(QStringLiteral("error")).toString();
    return error->isEmpty() ? result.value(QStringLiteral("file")).toString() : QString();
}

int CadFile::layerFilter(const QString &layer, bool *none) const
{
    *none = false;
    if (layer.isEmpty())
        return -1;
    const int i = drawing_.layerIndex(layer);
    *none = i < 0;
    return i;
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
    bool none = false;
    const int only = layerFilter(layer, &none);
    QByteArray positions, starts, colors;
    quint32 count = 0, points = 0;
    if (!none) {
        qsizetype floats = 0;
        for (const Polyline &p : drawing_.polylines)
            if (only < 0 || p.layer == only) {
                floats += qsizetype(p.points.size());
                ++count;
            }
        positions.resize(floats * qsizetype(sizeof(float)));
        starts.resize(qsizetype(count + 1) * qsizetype(sizeof(quint32)));
        colors.resize(qsizetype(count) * 4);
        auto *pos = reinterpret_cast<float *>(positions.data());
        auto *st = reinterpret_cast<quint32 *>(starts.data());
        quint32 line = 0;
        for (const Polyline &p : drawing_.polylines) {
            if (only >= 0 && p.layer != only)
                continue;
            st[line] = points;
            std::memcpy(pos + qsizetype(points) * 3, p.points.data(), p.points.size() * sizeof(float));
            points += quint32(p.pointCount());
            putColor(colors, qsizetype(line) * 4, p.color);
            ++line;
        }
        st[count] = points;
    } else {
        starts.resize(sizeof(quint32));
        std::memset(starts.data(), 0, sizeof(quint32));
    }
    return {{QStringLiteral("positions"), positions},
            {QStringLiteral("starts"), starts},
            {QStringLiteral("colors"), colors},
            {QStringLiteral("count"), count}};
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
    bool none = false;
    const int only = layerFilter(layer, &none);
    QByteArray positions, indices, colors;
    quint32 count = 0;
    if (!none) {
        qsizetype vertices = 0, idx = 0;
        for (const Mesh &m : drawing_.meshes)
            if (only < 0 || m.layer == only) {
                vertices += m.vertexCount();
                idx += qsizetype(m.indices.size());
            }
        positions.resize(vertices * 3 * qsizetype(sizeof(float)));
        indices.resize(idx * qsizetype(sizeof(quint32)));
        colors.resize(vertices * 4);
        auto *pos = reinterpret_cast<float *>(positions.data());
        auto *ind = reinterpret_cast<quint32 *>(indices.data());
        quint32 base = 0;
        qsizetype at = 0;
        for (const Mesh &m : drawing_.meshes) {
            if (only >= 0 && m.layer != only)
                continue;
            std::memcpy(pos + qsizetype(base) * 3, m.positions.data(), m.positions.size() * sizeof(float));
            for (quint32 i : m.indices)
                ind[at++] = base + i;
            for (int v = 0; v < m.vertexCount(); ++v)
                putColor(colors, (qsizetype(base) + v) * 4, m.color);
            base += quint32(m.vertexCount());
        }
        count = quint32(idx / 3);
    }
    return {{QStringLiteral("positions"), positions},
            {QStringLiteral("indices"), indices},
            {QStringLiteral("colors"), colors},
            {QStringLiteral("count"), count}};
}

/*!
    \qmlsignal CadFile::drawingChanged()
    \brief Emitted after every read, also when the file did not change.
*/
