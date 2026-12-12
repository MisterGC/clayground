// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "cadmeshgeometry.h"

#include <QtMath>

#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>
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

} // namespace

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
    // same numbers only - two corners a rounding apart stay two.
    const bool smooth = creaseAngle > 0;
    std::vector<quint32> place;
    if (smooth) {
        place.resize(size_t(pointCount));
        std::unordered_map<quint64, std::vector<quint32>> byHash;
        byHash.reserve(size_t(pointCount));
        const auto bits = [](float f) {
            quint32 b;
            f = f == 0.0f ? 0.0f : f; // -0 is +0
            std::memcpy(&b, &f, sizeof b);
            return b;
        };
        for (qsizetype i = 0; i < pointCount; ++i) {
            const quint64 h = (quint64(bits(pos[i].x)) * 73856093u)
                              ^ (quint64(bits(pos[i].y)) * 19349663u)
                              ^ (quint64(bits(pos[i].z)) << 21);
            std::vector<quint32> &same = byHash[h];
            quint32 found = quint32(i);
            for (quint32 j : same) {
                if (bits(pos[j].x) == bits(pos[i].x) && bits(pos[j].y) == bits(pos[i].y)
                    && bits(pos[j].z) == bits(pos[i].z)) {
                    found = j;
                    break;
                }
            }
            if (found == quint32(i))
                same.push_back(quint32(i));
            place[size_t(i)] = found;
        }
    }

    // Which faces meet at each corner: offsets into one flat list, so a
    // file of a million corners costs two arrays rather than a million.
    std::vector<int> first, faces;
    if (smooth) {
        first.assign(size_t(pointCount) + 1, 0);
        for (qsizetype t : tris)
            for (int k = 0; k < 3; ++k)
                ++first[size_t(place[idx[3 * t + k]]) + 1];
        for (size_t i = 1; i < first.size(); ++i)
            first[i] += first[i - 1];
        faces.resize(size_t(first.back()));
        std::vector<int> fill(first.begin(), first.end() - 1);
        for (size_t f = 0; f < tris.size(); ++f)
            for (int k = 0; k < 3; ++k)
                faces[size_t(fill[place[idx[3 * tris[f] + k]]]++)] = int(f);
    }
    const float cosCrease = float(std::cos(qDegreesToRadians(qMin(creaseAngle, 180.0))));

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
            if (smooth && length(own) > 0) {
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

void CadMeshGeometry::rebuild()
{
    const CadMeshData mesh = buildCadMesh(positions_, indices_, colors_, creaseAngle_);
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
