// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "cadmeshgeometry.h"

#include <QMutex>
#include <QThreadPool>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace {

struct V3
{
    float x, y, z;
};

V3 sub(const V3 &a, const V3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 cross(const V3 &a, const V3 &b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float dot(const V3 &a, const V3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(const V3 &a) { return std::sqrt(dot(a, a)); }

// A file's colours are sRGB, the way a screen shows them, and Qt Quick 3D
// takes vertex colours as linear and converts them to sRGB on the way out:
// unconverted, a grey of 128 came out as 188, lighter than the same layer's
// lines (#191 is the same mistake in StaticVoxelMap). Alpha is not a colour.
const float *srgbToLinear()
{
    static const auto table = [] {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; ++i) {
            const double c = i / 255.0;
            t[size_t(i)] = float(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
        }
        return t;
    }();
    return table.data();
}

// Up to this many triangles a mesh is built at once, in a few milliseconds
constexpr qsizetype kAtOnce = 20000;

} // namespace

struct CadMeshGeometry::Job
{
    QMutex mutex;
    CadMeshGeometry *receiver = nullptr;
};

CadMeshData buildCadMesh(const QByteArray &positions, const QByteArray &indices,
                         const QByteArray &colors, double creaseAngle)
{
    CadMeshData out;
    const auto *pos = reinterpret_cast<const V3 *>(positions.constData());
    const qsizetype pointCount = positions.size() / qsizetype(sizeof(V3));
    const auto *idx = reinterpret_cast<const quint32 *>(indices.constData());
    const qsizetype triangleCount = indices.size() / qsizetype(3 * sizeof(quint32));
    const auto *rgba = reinterpret_cast<const quint8 *>(colors.constData());
    const qsizetype colorCount = colors.size() / 4;

    // The triangles that can be drawn, and the normal of each: the cross
    // product, whose length is twice the area - so a sum of them weighs each
    // face by its size - and its unit vector for the crease test.
    std::vector<qsizetype> tris;
    tris.reserve(size_t(triangleCount));
    std::vector<V3> faceNormal, faceUnit;
    faceNormal.reserve(size_t(triangleCount));
    faceUnit.reserve(size_t(triangleCount));
    for (qsizetype t = 0; t < triangleCount; ++t) {
        const quint32 a = idx[3 * t], b = idx[3 * t + 1], c = idx[3 * t + 2];
        if (qsizetype(a) >= pointCount || qsizetype(b) >= pointCount || qsizetype(c) >= pointCount)
            continue;
        const V3 n = cross(sub(pos[b], pos[a]), sub(pos[c], pos[a]));
        const float len = length(n);
        tris.push_back(t);
        faceNormal.push_back(n);
        // A degenerate triangle has no direction of its own; it is drawn (it
        // covers no pixel anyway) with a normal that never joins a smooth group.
        faceUnit.push_back(len > 0 ? V3{n.x / len, n.y / len, n.z / len} : V3{0, 0, 0});
    }

    // Positions at the same place are one corner: a converter often writes
    // every face with corners of its own, and smoothing that goes by the
    // file's indices alone would then find no neighbour at all. Exactly the
    // same numbers only - two corners a rounding apart stay two. Found by
    // sorting rather than hashing: a file can be written so that its
    // positions share one hash, and comparing them one by one then grows with
    // the square of their number. The place of a corner is its first index.
    const bool smooth = creaseAngle > 0;
    std::vector<quint32> place;
    if (smooth) {
        const auto bits = [](float f) {
            quint32 b;
            f = f == 0.0f ? 0.0f : f; // -0 is +0
            std::memcpy(&b, &f, sizeof b);
            return b;
        };
        std::vector<std::array<quint32, 4>> keys;
        keys.resize(size_t(pointCount));
        for (qsizetype i = 0; i < pointCount; ++i)
            keys[size_t(i)] = {bits(pos[i].x), bits(pos[i].y), bits(pos[i].z), quint32(i)};
        std::sort(keys.begin(), keys.end());
        place.resize(size_t(pointCount));
        quint32 at = 0;
        for (size_t i = 0; i < keys.size(); ++i) {
            const auto &k = keys[i];
            if (i == 0 || k[0] != keys[i - 1][0] || k[1] != keys[i - 1][1] || k[2] != keys[i - 1][2])
                at = k[3];
            place[k[3]] = at;
        }
    }

    // Which faces meet at each corner: offsets into one flat list, so a
    // file of a million corners costs two arrays rather than a million.
    // slot says where each corner of a face stands in that list.
    std::vector<int> first, faces, slot;
    if (smooth) {
        first.assign(size_t(pointCount) + 1, 0);
        for (qsizetype t : tris)
            for (int k = 0; k < 3; ++k)
                ++first[size_t(place[idx[3 * t + k]]) + 1];
        for (size_t i = 1; i < first.size(); ++i)
            first[i] += first[i - 1];
        faces.resize(size_t(first.back()));
        slot.resize(tris.size() * 3);
        std::vector<int> fill(first.begin(), first.end() - 1);
        for (size_t f = 0; f < tris.size(); ++f)
            for (int k = 0; k < 3; ++k) {
                const int at = fill[place[idx[3 * tris[f] + k]]]++;
                faces[size_t(at)] = int(f);
                slot[3 * f + size_t(k)] = at;
            }
    }
    const float cosCrease = float(std::cos(qDegreesToRadians(qMin(creaseAngle, 180.0))));

    // Each face at a corner is compared with every other face there, which
    // grows with the square of their number: a file of a few megabytes with
    // 100,000 triangles around one corner took 6.4 s on the GUI thread, on
    // an Apple M5 Max (TestCadMesh::manyFacesAtOneCorner). Past kPairwise
    // faces, a corner takes the faces that point the same way - within
    // kSameWay in each component of their unit normal, about 0.06 degrees -
    // as one direction, weighted by their area. Up to kPairwise directions
    // are compared pairwise, which is the pairwise result for a fan in one
    // plane or in two. Past that, each direction is compared with the mean
    // of them all, once: the faces within the crease angle of the mean share
    // one normal, the others keep their own. That joins two planes folded by
    // up to twice the crease angle, where the pairwise rule keeps the edge
    // sharp from the crease angle on (wideCornerByMean pins it).
    constexpr int kPairwise = 64;
    constexpr float kSameWay = 1e-3f;
    // The normal of each corner slot at a corner past kPairwise faces; a
    // zero vector keeps the face's own.
    std::vector<V3> wideNormal;
    if (smooth) {
        struct Way
        {
            std::array<qint32, 3> key;
            int at; // the slot in faces
        };
        std::vector<Way> ways;
        std::vector<V3> sums, dirs, normals;
        std::vector<int> wayOf;
        for (qsizetype c = 0; c < pointCount; ++c) {
            const int from = first[size_t(c)], to = first[size_t(c) + 1];
            if (to - from <= kPairwise)
                continue;
            if (wideNormal.empty())
                wideNormal.assign(faces.size(), V3{0, 0, 0});
            ways.clear();
            for (int j = from; j < to; ++j) {
                const V3 &u = faceUnit[size_t(faces[size_t(j)])];
                if (length(u) > 0)
                    ways.push_back({{qint32(std::lround(u.x / kSameWay)),
                                     qint32(std::lround(u.y / kSameWay)),
                                     qint32(std::lround(u.z / kSameWay))}, j});
            }
            std::sort(ways.begin(), ways.end(),
                      [](const Way &a, const Way &b) { return a.key < b.key; });
            sums.clear();
            wayOf.assign(ways.size(), 0);
            for (size_t i = 0; i < ways.size(); ++i) {
                if (i == 0 || ways[i].key != ways[i - 1].key)
                    sums.push_back({0, 0, 0});
                const V3 &g = faceNormal[size_t(faces[size_t(ways[i].at)])];
                V3 &sum = sums.back();
                sum = {sum.x + g.x, sum.y + g.y, sum.z + g.z};
                wayOf[i] = int(sums.size()) - 1;
            }
            dirs.resize(sums.size());
            for (size_t d = 0; d < sums.size(); ++d) {
                const float len = length(sums[d]);
                dirs[d] = len > 0 ? V3{sums[d].x / len, sums[d].y / len, sums[d].z / len}
                                  : V3{0, 0, 0};
            }
            normals.assign(sums.size(), V3{0, 0, 0});
            const auto add = [](V3 &to, const V3 &g) { to = {to.x + g.x, to.y + g.y, to.z + g.z}; };
            if (sums.size() <= size_t(kPairwise)) {
                for (size_t d = 0; d < sums.size(); ++d)
                    for (size_t e = 0; e < sums.size(); ++e)
                        if (dot(dirs[d], dirs[e]) >= cosCrease)
                            add(normals[d], sums[e]);
            } else {
                V3 all{0, 0, 0}, group{0, 0, 0};
                for (const V3 &sum : sums)
                    add(all, sum);
                const float len = length(all);
                if (len > 0) {
                    const V3 axis{all.x / len, all.y / len, all.z / len};
                    for (size_t d = 0; d < sums.size(); ++d)
                        if (dot(dirs[d], axis) >= cosCrease)
                            add(group, sums[d]);
                    for (size_t d = 0; d < sums.size(); ++d)
                        if (dot(dirs[d], axis) >= cosCrease)
                            normals[d] = group;
                }
            }
            for (size_t i = 0; i < ways.size(); ++i) {
                const V3 &n = normals[size_t(wayOf[i])];
                const float len = length(n);
                if (len > 0)
                    wideNormal[size_t(ways[i].at)] = {n.x / len, n.y / len, n.z / len};
            }
        }
    }

    out.vertexCount = int(tris.size() * 3);
    out.vertices.resize(qsizetype(out.vertexCount) * CadMeshData::kStride);
    auto *v = reinterpret_cast<float *>(out.vertices.data());
    float lo[3] = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                   std::numeric_limits<float>::max()};
    float hi[3] = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                   std::numeric_limits<float>::lowest()};

    const float *toLinear = srgbToLinear();
    for (size_t f = 0; f < tris.size(); ++f) {
        const V3 &own = faceUnit[f];
        for (int k = 0; k < 3; ++k) {
            const quint32 p = idx[3 * tris[f] + k];
            // A zero normal would normalize to NaN in the shader.
            V3 n = length(own) > 0 ? own : V3{0, 0, 1};
            if (smooth && length(own) > 0 && first[place[p] + 1] - first[place[p]] > kPairwise) {
                const V3 &w = wideNormal[size_t(slot[3 * f + size_t(k)])];
                if (length(w) > 0)
                    n = w;
            } else if (smooth && length(own) > 0) {
                V3 sum{0, 0, 0};
                const quint32 c = place[p];
                for (int j = first[c]; j < first[c + 1]; ++j) {
                    const int g = faces[size_t(j)];
                    if (dot(own, faceUnit[size_t(g)]) >= cosCrease) {
                        sum.x += faceNormal[size_t(g)].x;
                        sum.y += faceNormal[size_t(g)].y;
                        sum.z += faceNormal[size_t(g)].z;
                    }
                }
                const float len = length(sum);
                if (len > 0)
                    n = {sum.x / len, sum.y / len, sum.z / len};
            }
            const V3 &q = pos[p];
            *v++ = q.x;
            *v++ = q.y;
            *v++ = q.z;
            *v++ = n.x;
            *v++ = n.y;
            *v++ = n.z;
            if (qsizetype(p) < colorCount) {
                const quint8 *c = rgba + 4 * p;
                *v++ = toLinear[c[0]];
                *v++ = toLinear[c[1]];
                *v++ = toLinear[c[2]];
                *v++ = c[3] / 255.0f;
            } else {
                *v++ = 1.0f;
                *v++ = 1.0f;
                *v++ = 1.0f;
                *v++ = 1.0f;
            }
            lo[0] = qMin(lo[0], q.x);
            lo[1] = qMin(lo[1], q.y);
            lo[2] = qMin(lo[2], q.z);
            hi[0] = qMax(hi[0], q.x);
            hi[1] = qMax(hi[1], q.y);
            hi[2] = qMax(hi[2], q.z);
        }
    }
    if (out.vertexCount > 0) {
        out.boundsMin = QVector3D(lo[0], lo[1], lo[2]);
        out.boundsMax = QVector3D(hi[0], hi[1], hi[2]);
    }
    return out;
}

/*!
    \qmltype CadMeshGeometry
    \nativetype CadMeshGeometry
    \inqmlmodule Clayground.Cad3d
    \brief Turns the triangles of a CAD file into a lit mesh.

    CadMeshGeometry takes the packed buffers CadFile::triangles() returns and
    builds a geometry with a normal and a colour at every corner, for one
    Model and one draw call. CadView3D makes one per layer; use it directly
    only for a view of your own.

    \qml
    Model {
        geometry: CadMeshGeometry {
            Component.onCompleted: {
                const t = file.triangles("Housing")
                setTriangles(t.positions, t.indices, t.colors)
            }
        }
        materials: PrincipledMaterial { cullMode: Material.NoCulling }
    }
    \endqml

    The colours are vertex colours, turned from the file's sRGB into the
    linear values Qt Quick 3D expects, so a mesh shows the same colour as the
    layer's lines. A material shows them when its \c vertexColorsEnabled is
    true, which is PrincipledMaterial's default.
*/
CadMeshGeometry::CadMeshGeometry(QQuick3DObject *parent)
    : QQuick3DGeometry(parent)
{
}

/*!
    \qmlproperty real CadMeshGeometry::creaseAngle
    \brief Where an edge is shaded sharp, in degrees.

    Two triangles that share a corner in the file are shaded smoothly across
    their edge when their faces meet at less than this angle, and with a
    sharp edge otherwise: the side of a cylinder is round and the corner of a
    box stays a corner. 30, the default. At 0 every triangle is shaded flat.
    Corners at exactly the same place count as shared, also when the file
    writes them again for every face, as converters and 3DFACEs do.

    Where more than 64 faces meet at one corner, the faces that point the
    same way (within about 0.06 degrees) count as one direction, and so a
    corner with very many faces costs no more than they are. Up to 64
    directions, the rule above holds unchanged: a fan in one plane or in two
    is shaded as it would be with fewer faces. Past 64 directions, each is
    compared with their mean rather than with every other: the faces within
    this angle of the mean share one normal there, the others keep their
    own. At such a corner an edge between faces up to twice this angle apart
    can come out smooth.
*/
void CadMeshGeometry::setCreaseAngle(double angle)
{
    if (qFuzzyCompare(creaseAngle_ + 1.0, angle + 1.0))
        return;
    creaseAngle_ = angle;
    emit creaseAngleChanged();
    rebuild();
}

/*!
    \qmlproperty int CadMeshGeometry::triangleCount
    \brief How many triangles the geometry draws.
*/

/*!
    \qmlproperty bool CadMeshGeometry::building
    \brief Whether a mesh is being built in the background.

    A mesh of more than 20,000 triangles is, and the scene goes on meanwhile
    with the one that was there before.
*/

/*!
    \qmlmethod void CadMeshGeometry::setTriangles(ArrayBuffer positions, ArrayBuffer indices, ArrayBuffer colors)
    \brief Builds the geometry from the buffers of CadFile::triangles().

    \a positions holds float32 x, y, z triples, \a indices uint32, three per
    triangle, and \a colors rgba8, one per position. A triangle with an index
    outside the positions is left out.
*/
void CadMeshGeometry::setTriangles(const QByteArray &positions, const QByteArray &indices,
                                   const QByteArray &colors)
{
    positions_ = positions;
    indices_ = indices;
    colors_ = colors;
    rebuild();
}

/*!
    \qmlmethod void CadMeshGeometry::clear()
    \brief Removes every triangle.
*/
void CadMeshGeometry::clear()
{
    setTriangles({}, {}, {});
}

CadMeshGeometry::~CadMeshGeometry()
{
    leaveJob();
}

void CadMeshGeometry::leaveJob()
{
    if (!job_)
        return;
    QMutexLocker lock(&job_->mutex);
    job_->receiver = nullptr;
    lock.unlock();
    job_.reset();
}

void CadMeshGeometry::rebuild()
{
    const bool before = building();
    leaveJob();
#if QT_CONFIG(thread)
    if (indices_.size() / qsizetype(3 * sizeof(quint32)) > kAtOnce) {
        auto job = std::make_shared<Job>();
        job->receiver = this;
        job_ = job;
        QThreadPool::globalInstance()->start(
            [job, positions = positions_, indices = indices_, colors = colors_,
             angle = creaseAngle_] {
                auto mesh = std::make_shared<CadMeshData>(
                    buildCadMesh(positions, indices, colors, angle));
                QMutexLocker lock(&job->mutex);
                CadMeshGeometry *geometry = job->receiver;
                if (!geometry)
                    return;
                QMetaObject::invokeMethod(geometry, [geometry, job, mesh] {
                    if (geometry->job_ != job)
                        return;
                    geometry->leaveJob();
                    geometry->show(*mesh);
                    emit geometry->buildingChanged();
                }, Qt::QueuedConnection);
            });
        if (!before)
            emit buildingChanged();
        return;
    }
#endif
    show(buildCadMesh(positions_, indices_, colors_, creaseAngle_));
    if (before)
        emit buildingChanged();
}

void CadMeshGeometry::show(const CadMeshData &mesh)
{
    QQuick3DGeometry::clear();
    setPrimitiveType(PrimitiveType::Triangles);
    setStride(CadMeshData::kStride);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 3 * int(sizeof(float)), Attribute::F32Type);
    addAttribute(Attribute::ColorSemantic, 6 * int(sizeof(float)), Attribute::F32Type);
    setVertexData(mesh.vertices);
    setBounds(mesh.boundsMin, mesh.boundsMax);
    update();

    const int triangles = mesh.vertexCount / 3;
    if (triangles != triangleCount_) {
        triangleCount_ = triangles;
        emit triangleCountChanged();
    }
}
