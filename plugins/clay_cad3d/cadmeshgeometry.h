// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QQuick3DGeometry>
#include <QVector3D>
#include <qqmlregistration.h>

#include <memory>

// What CadMeshGeometry uploads, built by a free function so a test can check
// the normals and colours without a scene (#664).
//
// Every triangle gets three corners of its own - position, normal, colour,
// 40 bytes each - and nothing is indexed: a corner's normal depends on the
// triangle it belongs to as soon as an edge is sharp, so a position shared by
// two triangles is not one vertex any more.
struct CadMeshData
{
    static constexpr int kStride = 10 * int(sizeof(float)); // xyz, normal xyz, rgba

    QByteArray vertices;
    int vertexCount = 0;
    QVector3D boundsMin;
    QVector3D boundsMax;
};

// positions: float32 x, y, z triples; indices: uint32, three per triangle;
// colors: rgba8, one per position - the buffers CadFile::triangles() returns.
// The colours are sRGB and are uploaded as linear, which Qt Quick 3D expects.
// Two triangles that share a corner - the same index, or a position with
// exactly the same numbers - are shaded smooth across their edge when their
// faces meet at less than creaseAngle degrees; at 0 every triangle is flat. An index outside the
// positions drops its triangle, so a bad buffer cannot read out of bounds.
// From a byte of sRGB to the linear light Qt Quick 3D takes a vertex colour as
const float *cadLinear();

CadMeshData buildCadMesh(const QByteArray &positions, const QByteArray &indices,
                         const QByteArray &colors, double creaseAngle);

class CadMeshGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(double creaseAngle READ creaseAngle WRITE setCreaseAngle NOTIFY creaseAngleChanged)
    Q_PROPERTY(int triangleCount READ triangleCount NOTIFY triangleCountChanged)
    Q_PROPERTY(bool building READ building NOTIFY buildingChanged)

public:
    explicit CadMeshGeometry(QQuick3DObject *parent = nullptr);
    ~CadMeshGeometry() override;

    double creaseAngle() const { return creaseAngle_; }
    void setCreaseAngle(double angle);
    int triangleCount() const { return triangleCount_; }
    bool building() const { return job_ != nullptr; }

    Q_INVOKABLE void setTriangles(const QByteArray &positions, const QByteArray &indices,
                                  const QByteArray &colors);
    Q_INVOKABLE void clear();

signals:
    void creaseAngleChanged();
    void triangleCountChanged();
    void buildingChanged();

private:
    // Shared with the thread that builds a large mesh; either may be gone
    // before the other
    struct Job;

    void rebuild();
    void leaveJob();
    void show(const CadMeshData &mesh);

    QByteArray positions_;
    QByteArray indices_;
    QByteArray colors_;
    double creaseAngle_ = 30.0;
    int triangleCount_ = 0;
    std::shared_ptr<Job> job_;
};
