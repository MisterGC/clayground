// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): a sphere of a given number of triangles, the stand-in for
// "a mesh of 200,000 triangles" (question 6). Positions and normals, one
// draw call, radius 1 (scale it).
#pragma once

#include <QtQuick3D/QQuick3DGeometry>
#include <QtQml/qqmlregistration.h>

class TriMesh : public QQuick3DGeometry
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int triangles READ triangles WRITE setTriangles NOTIFY trianglesChanged)
    Q_PROPERTY(int actualTriangles READ actualTriangles NOTIFY trianglesChanged)
public:
    int triangles() const { return m_triangles; }
    int actualTriangles() const { return m_actual; }
    void setTriangles(int n);
signals:
    void trianglesChanged();
private:
    void rebuild();
    int m_triangles = 0;
    int m_actual = 0;
};
