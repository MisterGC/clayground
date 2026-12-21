// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "trimesh.h"

#include <QtCore/QByteArray>
#include <QtGui/QVector3D>
#include <algorithm>
#include <cmath>

void TriMesh::setTriangles(int n)
{
    if (n == m_triangles)
        return;
    m_triangles = n;
    rebuild();
    emit trianglesChanged();
}

void TriMesh::rebuild()
{
    // rings x segments quads, two triangles each; segments = 2 * rings
    const int rings = std::max(2, int(std::lround(std::sqrt(m_triangles / 4.0))));
    const int segs = rings * 2;
    m_actual = rings * segs * 2;

    QByteArray vbuf;
    vbuf.resize((rings + 1) * (segs + 1) * 6 * sizeof(float));
    float *v = reinterpret_cast<float *>(vbuf.data());
    for (int r = 0; r <= rings; ++r) {
        const float theta = float(M_PI) * r / rings;
        for (int s = 0; s <= segs; ++s) {
            const float phi = 2.0f * float(M_PI) * s / segs;
            const QVector3D n(std::sin(theta) * std::cos(phi), std::cos(theta),
                              std::sin(theta) * std::sin(phi));
            *v++ = n.x(); *v++ = n.y(); *v++ = n.z();
            *v++ = n.x(); *v++ = n.y(); *v++ = n.z();
        }
    }
    QByteArray ibuf;
    ibuf.resize(m_actual * 3 * sizeof(quint32));
    quint32 *idx = reinterpret_cast<quint32 *>(ibuf.data());
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < segs; ++s) {
            const quint32 a = r * (segs + 1) + s, b = a + segs + 1;
            *idx++ = a; *idx++ = a + 1; *idx++ = b;
            *idx++ = b; *idx++ = a + 1; *idx++ = b + 1;
        }
    }

    clear();
    setStride(6 * sizeof(float));
    setVertexData(vbuf);
    setIndexData(ibuf);
    setPrimitiveType(QQuick3DGeometry::PrimitiveType::Triangles);
    addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, 0,
                 QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::NormalSemantic, 3 * sizeof(float),
                 QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::IndexSemantic, 0,
                 QQuick3DGeometry::Attribute::U32Type);
    setBounds(QVector3D(-1, -1, -1), QVector3D(1, 1, 1));
    update();
}
