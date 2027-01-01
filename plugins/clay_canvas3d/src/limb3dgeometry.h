// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// One closed skin along a line whose thickness changes on the way (#803): a
// trunk, a leg, a tail, a branch. The line bends at its points like a chain of
// joints, and the skin is made anew for it.
//
// Made on the CPU rather than bent by a Skin on the GPU, on purpose: what is
// picked, culled and lit is then the shape that is seen. A laser pointer on a
// lifted trunk meets the trunk and not the place it hung at.

#ifndef LIMB3DGEOMETRY_H
#define LIMB3DGEOMETRY_H

#include <QList>
#include <QQuaternion>
#include <QQuick3DGeometry>
#include <QSet>
#include <QVariantList>
#include <QVector3D>

struct Limb3DShape
{
    QList<QVector3D> points;   // the line at rest
    QList<float> radii;        // one for each point; the last holds for the rest
    QList<QVector3D> bend;     // Euler angles in degrees, one for each point
    int corners = 16;          // around
    int rings = 6;             // between two points
    bool flatStart = false;
    bool flatEnd = false;
};

// Where the points are once the line is bent, and how far each is turned: what
// nested nodes at the points, with bend as their eulerRotation, would give.
struct Limb3DPose
{
    QList<QVector3D> joints;
    QList<QQuaternion> turns;
};

struct Limb3DMesh
{
    QList<QVector3D> positions;
    QList<QVector3D> normals;   // one per position, smooth
    QList<quint32> indices;
    QVector3D minBounds;
    QVector3D maxBounds;

    bool isEmpty() const { return indices.isEmpty(); }
};

Limb3DPose poseLimb3D(const QList<QVector3D> &points, const QList<QVector3D> &bend);

// Empty for fewer than two places, a number that is none, or no thickness.
Limb3DMesh buildLimb3DMesh(const Limb3DShape &shape);

class Limb3dGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Limb3DGeometry)

    Q_PROPERTY(QList<QVector3D> points READ points WRITE setPoints NOTIFY pointsChanged)
    Q_PROPERTY(QList<float> radii READ radii WRITE setRadii NOTIFY radiiChanged)
    Q_PROPERTY(QList<QVector3D> bend READ bend WRITE setBend NOTIFY bendChanged)
    Q_PROPERTY(int corners READ corners WRITE setCorners NOTIFY cornersChanged)
    Q_PROPERTY(int rings READ rings WRITE setRings NOTIFY ringsChanged)
    Q_PROPERTY(bool flatStart READ flatStart WRITE setFlatStart NOTIFY flatStartChanged)
    Q_PROPERTY(bool flatEnd READ flatEnd WRITE setFlatEnd NOTIFY flatEndChanged)
    Q_PROPERTY(QVariantList joints READ joints NOTIFY poseChanged)
    Q_PROPERTY(QVariantList turns READ turns NOTIFY poseChanged)
    Q_PROPERTY(int triangles READ triangles NOTIFY trianglesChanged)

public:
    explicit Limb3dGeometry(QQuick3DObject *parent = nullptr);

    QList<QVector3D> points() const { return m_shape.points; }
    void setPoints(const QList<QVector3D> &points);
    QList<float> radii() const { return m_shape.radii; }
    void setRadii(const QList<float> &radii);
    QList<QVector3D> bend() const { return m_shape.bend; }
    void setBend(const QList<QVector3D> &bend);
    int corners() const { return m_shape.corners; }
    void setCorners(int corners);
    int rings() const { return m_shape.rings; }
    void setRings(int rings);
    bool flatStart() const { return m_shape.flatStart; }
    void setFlatStart(bool flat);
    bool flatEnd() const { return m_shape.flatEnd; }
    void setFlatEnd(bool flat);

    QVariantList joints() const;
    QVariantList turns() const;
    int triangles() const;

    // The mesh for who reads it without a picture being drawn, such as the
    // writer of CAD files (#857)
    Q_INVOKABLE void buildNow();

signals:
    void pointsChanged();
    void radiiChanged();
    void bendChanged();
    void cornersChanged();
    void ringsChanged();
    void flatStartChanged();
    void flatEndChanged();
    void poseChanged();
    void trianglesChanged();

protected:
    // The mesh is made here and not in the setters: a limb whose points, radii
    // and bend all change for one picture is made once, and what hangs on its
    // joints is never a picture ahead of it.
    QSSGRenderGraphObject *updateSpatialNode(QSSGRenderGraphObject *node) override;

private:
    void changed();
    void rebuild();
    // After the event at hand, as QML sets one property after the other
    bool isSuspicious() const;
    void checkLater();
    void check();

    Limb3DShape m_shape;
    bool m_dirty = true;
    bool m_checkPending = false;
    QSet<QString> m_told;
};

#endif // LIMB3DGEOMETRY_H
