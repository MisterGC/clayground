// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "cadpieces.h"

#include <QMutex>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>

using namespace Clayground::Cad;

namespace {

// Up to this many triangles they are built at once, in a few milliseconds
constexpr int kAtOnce = 20000;

QVector3D vec(const Vec3 &v) { return QVector3D(float(v.x), float(v.y), float(v.z)); }
Vec3 vec(const QVector3D &v) { return {double(v.x()), double(v.y()), double(v.z())}; }

bool isHidden(const std::vector<bool> &layers, int layer)
{
    return size_t(layer) < layers.size() && layers[size_t(layer)];
}

} // namespace

class CadPiece::Geometry : public QQuick3DGeometry
{
public:
    explicit Geometry(const CadPieceData &data)
    {
        setPrimitiveType(PrimitiveType::Triangles);
        setStride(CadPieceData::kStride);
        addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
        addAttribute(Attribute::NormalSemantic, 3 * int(sizeof(float)), Attribute::F32Type);
        addAttribute(Attribute::ColorSemantic, 6 * int(sizeof(float)), Attribute::F32Type);
        addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);
        setVertexData(data.vertices);
        setBounds(data.meshMin, data.meshMax);
    }
};

class CadPiece::Copies : public QQuick3DInstancing
{
public:
    explicit Copies(const CadPieceData &data) : data_(data) {}

    int count() const { return count_; }
    void hide(const std::vector<bool> &layers)
    {
        table_.clear();
        count_ = 0;
        for (const CadPieceData::Copy &copy : data_.copies) {
            if (isHidden(layers, copy.layer))
                continue;
            const auto row = [&](int r) {
                const auto &m = copy.place.m[r];
                return QVector4D(float(m[0]), float(m[1]), float(m[2]), float(m[3]));
            };
            InstanceTableEntry entry{row(0), row(1), row(2), QVector4D(1, 1, 1, 1), QVector4D()};
            table_.append(reinterpret_cast<const char *>(&entry), sizeof entry);
            ++count_;
        }
        markDirty();
    }

protected:
    QByteArray getInstanceBuffer(int *count) override
    {
        if (count)
            *count = count_;
        return table_;
    }

private:
    const CadPieceData &data_;
    QByteArray table_;
    int count_ = 0;
};

CadPiece::CadPiece(CadPieceData &&data, QObject *parent)
    : QObject(parent), data_(std::move(data)), geometry_(new Geometry(data_))
{
    // Not by parent: what a scene draws with must not be a child of something
    // that is not part of it
    if (!data_.copies.empty())
        copies_ = new Copies(data_);
}

CadPiece::~CadPiece()
{
    delete copies_;
    delete geometry_;
}

QQuick3DGeometry *CadPiece::geometry() const { return geometry_; }
QQuick3DInstancing *CadPiece::instancing() const { return copies_; }

void CadPiece::hide(const std::vector<bool> &layers)
{
    const int before = shown_;
    if (copies_) {
        copies_->hide(layers);
        shown_ = copies_->count() * data_.triangleCount();
        if (geometry_->indexData().isEmpty())
            geometry_->setIndexData(data_.indices);
    } else {
        shown_ = 0;
        for (const CadPieceData::Range &range : data_.ranges)
            if (!isHidden(layers, range.layer))
                shown_ += range.count / 3;
        if (shown_ == data_.triangleCount()) {
            geometry_->setIndexData(data_.indices);
        } else if (shown_ > 0) {
            QByteArray some;
            some.reserve(qsizetype(shown_) * 3 * qsizetype(sizeof(quint32)));
            for (const CadPieceData::Range &range : data_.ranges)
                if (!isHidden(layers, range.layer))
                    some.append(data_.indices.constData() + qsizetype(range.from) * qsizetype(sizeof(quint32)),
                                qsizetype(range.count) * qsizetype(sizeof(quint32)));
            geometry_->setIndexData(some);
        }
    }
    if (shown_ != before || copies_)
        geometry_->update();
    update();
}

void CadPiece::setInView(bool inView)
{
    inView_ = inView;
    update();
}

void CadPiece::update()
{
    const bool visible = inView_ && shown_ > 0;
    if (visible == visible_)
        return;
    visible_ = visible;
    emit visibleChanged();
}

struct CadPieces::Built
{
    CadBuild build;
    std::unique_ptr<RayIndex> rays;
};

struct CadPieces::Job
{
    QMutex mutex;
    CadPieces *receiver = nullptr;
    std::atomic<bool> cancelled = false;
};

CadPieces::CadPieces(QObject *parent) : QObject(parent) {}

CadPieces::~CadPieces()
{
    leaveJob();
}

void CadPieces::leaveJob()
{
    if (!job_)
        return;
    job_->cancelled = true;
    QMutexLocker lock(&job_->mutex);
    job_->receiver = nullptr;
    lock.unlock();
    job_.reset();
}

int CadPieces::shownTriangles() const
{
    int n = 0;
    for (const CadPiece *piece : pieces_)
        n += piece->shownTriangles();
    return n;
}

void CadPieces::build(QObject *file, double creaseAngle)
{
    const bool before = building();
    leaveJob();
    const auto *source = qobject_cast<DrawingSource *>(file);
    drawing_ = source ? source->sharedDrawing() : nullptr;
    hidden_.clear();
    take({});
    if (drawing_) {
        CadBuildOptions options;
        options.creaseAngle = creaseAngle;
        options.cellTriangles = cellTriangles_;
        options.mostCells = mostCells_;
        options.copiesFrom = copiesFrom_;
#if QT_CONFIG(thread)
        if (drawing_->triangleCount() > kAtOnce) {
            auto job = std::make_shared<Job>();
            job->receiver = this;
            job_ = job;
            options.cancelled = &job->cancelled;
            QThreadPool::globalInstance()->start([job, drawing = drawing_, options, builder = builder_] {
                auto built = std::make_shared<Built>(put(builder, drawing, options));
                QMutexLocker lock(&job->mutex);
                CadPieces *pieces = job->receiver;
                if (!pieces)
                    return;
                QMetaObject::invokeMethod(pieces, [pieces, job, built] {
                    if (pieces->job_ != job)
                        return;
                    pieces->leaveJob();
                    pieces->take(std::move(*built));
                    emit pieces->buildingChanged();
                }, Qt::QueuedConnection);
            });
            if (!before)
                emit buildingChanged();
            return;
        }
#endif
        take(put(builder_, drawing_, options));
    }
    if (before)
        emit buildingChanged();
}

// A model can need more memory than there is. Then it has no surfaces, and the
// view goes on with the lines.
CadPieces::Built CadPieces::put(const Builder &builder, const std::shared_ptr<const Drawing> &drawing,
                                const CadBuildOptions &options)
{
    Built built;
    try {
        built.build = builder(*drawing, options);
        if (!options.cancelled || !*options.cancelled)
            built.rays = std::make_unique<RayIndex>(drawing);
    } catch (const std::exception &e) {
        qWarning("CadView3D: the surfaces could not be put together, only the lines show - %s", e.what());
        return {};
    }
    return built;
}

void CadPieces::take(Built &&built)
{
    if (pieces_.isEmpty() && built.build.pieces.empty() && !built.rays) {
        rays_.reset();
        return;
    }
    const QList<CadPiece *> old = std::exchange(pieces_, {});
    rays_ = std::move(built.rays);
    pieceOf_ = std::move(built.build.pieceOf);
    for (CadPieceData &data : built.build.pieces) {
        auto *piece = new CadPiece(std::move(data), this);
        piece->hide(hidden_);
        pieces_ << piece;
    }
    emit piecesChanged();
    emit shownChanged();
    // Once the models that draw them are gone
    for (CadPiece *piece : old)
        piece->deleteLater();
}

void CadPieces::hide(const QVariantList &layers)
{
    std::vector<bool> hidden;
    for (const QVariant &layer : layers) {
        const int i = layer.toInt();
        if (!drawing_ || i < 0 || size_t(i) >= drawing_->layers.size())
            continue;
        hidden.resize(drawing_->layers.size(), false);
        hidden[size_t(i)] = true;
    }
    if (hidden == hidden_)
        return;
    std::vector<bool> changed(std::max(hidden.size(), hidden_.size()), false);
    for (size_t i = 0; i < changed.size(); ++i)
        changed[i] = isHidden(hidden, int(i)) != isHidden(hidden_, int(i));
    hidden_ = std::move(hidden);
    for (CadPiece *piece : std::as_const(pieces_)) {
        const CadPieceData &data = piece->data();
        const auto changes = [&](const auto &entry) { return isHidden(changed, entry.layer); };
        if (std::any_of(data.ranges.begin(), data.ranges.end(), changes)
            || std::any_of(data.copies.begin(), data.copies.end(), changes))
            piece->hide(hidden_);
    }
    emit shownChanged();
}

QVariantMap CadPieces::lines() const
{
    QByteArray positions, starts, colors;
    quint32 points = 0, count = 0;
    const auto start = [&] { starts.append(reinterpret_cast<const char *>(&points), sizeof points); };
    if (drawing_)
        for (const Placed &p : drawing_->placed) {
            if (p.polyline < 0 || isHidden(hidden_, p.layer))
                continue;
            const Polyline &shape = drawing_->polylines[size_t(p.polyline)];
            const Affine *at = drawing_->moved(p);
            start();
            for (size_t i = 0; i + 2 < shape.points.size(); i += 3) {
                QVector3D q(shape.points[i], shape.points[i + 1], shape.points[i + 2]);
                if (at)
                    q = vec(at->map(vec(q)));
                const float xyz[3] = {q.x(), q.y(), q.z()};
                positions.append(reinterpret_cast<const char *>(xyz), sizeof xyz);
            }
            points += quint32(shape.pointCount());
            const char rgba[4] = {char(p.color >> 16), char(p.color >> 8), char(p.color),
                                  char(p.color >> 24)};
            colors.append(rgba, sizeof rgba);
            ++count;
        }
    start();
    return {{QStringLiteral("positions"), positions},
            {QStringLiteral("starts"), starts},
            {QStringLiteral("colors"), colors},
            {QStringLiteral("count"), count}};
}

QVariantMap CadPieces::cast(const QVector3D &from, const QVector3D &direction, double length) const
{
    if (!rays_)
        return {};
    const auto hit = rays_->cast(vec(from), vec(direction), length, hidden_);
    if (!hit)
        return {};
    const Placed &p = drawing_->placed[size_t(hit->placed)];
    return {{QStringLiteral("distance"), hit->distance},
            {QStringLiteral("position"), vec(hit->at)},
            {QStringLiteral("normal"), vec(hit->normal)},
            {QStringLiteral("part"), p.part},
            {QStringLiteral("piece"), pieceOf_[size_t(hit->placed)]},
            {QStringLiteral("layer"), drawing_->layers[size_t(p.layer)].name}};
}

QVariantMap CadPieces::named(const QString &name, const QVector3D &to) const
{
    if (!drawing_ || name.isEmpty())
        return {};
    int best = -1;
    double far = std::numeric_limits<double>::infinity();
    Vec3 nearest;
    const Vec3 &o = drawing_->origin;
    const double eye[3] = {to.x() + o.x, to.y() + o.y, to.z() + o.z};
    for (size_t i = 0; i < drawing_->parts.size(); ++i) {
        const Part &p = drawing_->parts[i];
        if (!p.hasExtents || isHidden(hidden_, p.layer) || p.name != name)
            continue;
        const double at[3] = {qBound(p.extentsMin.x, eye[0], p.extentsMax.x),
                              qBound(p.extentsMin.y, eye[1], p.extentsMax.y),
                              qBound(p.extentsMin.z, eye[2], p.extentsMax.z)};
        const double d = std::hypot(at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]);
        if (d >= far)
            continue;
        far = d;
        best = int(i);
        nearest = {at[0] - o.x, at[1] - o.y, at[2] - o.z};
    }
    if (best < 0)
        return {};
    const Part &p = drawing_->parts[size_t(best)];
    return {{QStringLiteral("part"), best},
            {QStringLiteral("nearest"), vec(nearest)},
            {QStringLiteral("middle"), vec(Vec3{p.extentsMin.x / 2 + p.extentsMax.x / 2 - o.x,
                                                p.extentsMin.y / 2 + p.extentsMax.y / 2 - o.y,
                                                p.extentsMin.z / 2 + p.extentsMax.z / 2 - o.z})}};
}

void CadPieces::lookFrom(const QVector3D &eye, const QVector3D &ahead, const QVector3D &above,
                         double across, double up)
{
    const QVector3D side = QVector3D::crossProduct(ahead, above);
    // The sides of what is seen, all through the eye; what lies behind one of
    // them with all of its box is not in the picture
    const QVector3D sides[5] = {ahead, ahead * float(across) + side, ahead * float(across) - side,
                                ahead * float(up) + above, ahead * float(up) - above};
    for (CadPiece *piece : std::as_const(pieces_)) {
        const QVector3D low = piece->data().boundsMin - eye, high = piece->data().boundsMax - eye;
        const bool seen = std::all_of(std::begin(sides), std::end(sides), [&](const QVector3D &n) {
            // Of the eight corners the one that is furthest on this side
            return n.x() * (n.x() > 0 ? high.x() : low.x()) + n.y() * (n.y() > 0 ? high.y() : low.y())
                       + n.z() * (n.z() > 0 ? high.z() : low.z()) >= 0;
        });
        piece->setInView(seen);
    }
}

void CadPieces::lookFromHead(const QVector3D &head, const QVector3D &ahead, const QVector3D &above,
                             double cm)
{
    // 67 and 62 degrees: a head that turns with 400 degrees a second is 11 further
    // after two pictures. From 20 cm behind it both eyes are well inside.
    lookFrom(head - ahead * float(20 * cm), ahead, above, 2.4, 1.9);
}

void CadPieces::lookFromAnywhere()
{
    for (CadPiece *piece : std::as_const(pieces_))
        piece->setInView(true);
}
