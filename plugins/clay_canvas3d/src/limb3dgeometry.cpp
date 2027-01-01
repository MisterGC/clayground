// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "limb3dgeometry.h"

#include <QQmlInfo>
#include <QtMath>

#include <algorithm>
#include <cmath>

/*!
    \qmltype Limb3DGeometry
    \nativetype Limb3dGeometry
    \inqmlmodule Clayground.Canvas3D
    \brief The mesh of a Limb3D: one closed skin along a line that can bend.

    It is typically used through the Limb3D component rather than directly,
    and its properties are described there. On its own it gives the same shape
    to a Model with other materials.

    \sa Limb3D
*/

/*!
    \qmlproperty list<vector3d> Limb3DGeometry::points
    \brief The line at rest.
*/

/*!
    \qmlproperty list<real> Limb3DGeometry::radii
    \brief How thick it is at each point.
*/

/*!
    \qmlproperty list<vector3d> Limb3DGeometry::bend
    \brief How far it is bent at each point, as Euler angles in degrees.
*/

/*!
    \qmlproperty int Limb3DGeometry::corners
    \brief How many corners it has around, 16 by default and at least 3.
*/

/*!
    \qmlproperty int Limb3DGeometry::rings
    \brief How many rings there are from one point to the next, 6 by default.
*/

/*!
    \qmlproperty bool Limb3DGeometry::flatStart
    \brief Whether it is cut off flat at its first point.
*/

/*!
    \qmlproperty bool Limb3DGeometry::flatEnd
    \brief Whether it is cut off flat at its last point.
*/

/*!
    \qmlproperty list<vector3d> Limb3DGeometry::joints
    \readonly
    \brief Where the points are now that it is bent.
*/

/*!
    \qmlproperty list<quaternion> Limb3DGeometry::turns
    \readonly
    \brief How far it is turned after each point.
*/

/*!
    \qmlproperty int Limb3DGeometry::triangles
    \readonly
    \brief How many triangles it has.
*/

namespace {

constexpr int kMaxCorners = 128;
constexpr int kMaxRings = 64;
// The rounded rim of a flat end, as a share of its radius
constexpr float kRim = 0.2f;
constexpr int kRimRings = 3;
// How far a ring looks before and behind it for its direction, in radii. With 1
// a knee was folded from 100 degrees on, with this at 120 only.
constexpr float kEase = 1.8f;
// How near an arm may get to where two rings meet, 1 being all the way
constexpr float kPress = 0.75f;

int capRings(const Limb3DShape &shape, bool flat)
{
    return flat ? kRimRings : qMax(2, shape.corners / 4);
}

bool isFinite(const QVector3D &v)
{
    return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z());
}

// One ring of the skin. Its corners lie around `at`, across `along`.
struct Station
{
    QVector3D at;
    QVector3D along;
    QVector3D side;      // where the first corner is
    float radius = 0;
};

QVector3D anyAcross(const QVector3D &direction)
{
    const QVector3D a(qAbs(direction.x()), qAbs(direction.y()), qAbs(direction.z()));
    const QVector3D axis = a.x() <= a.y() && a.x() <= a.z() ? QVector3D(1, 0, 0)
                         : a.z() <= a.y()                   ? QVector3D(0, 0, 1)
                                                            : QVector3D(0, 1, 0);
    return QVector3D::crossProduct(axis, direction).normalized();
}

// The line goes through its points, and how fast it turns depends on how far
// they are from each other (a centripetal Catmull-Rom curve). With equal steps
// instead it makes a loop where a short section follows a long one.
QVector3D onCurve(const QVector3D &p0, const QVector3D &p1, const QVector3D &p2,
                  const QVector3D &p3, float u)
{
    const float d01 = qMax(1e-6f, std::sqrt((p1 - p0).length()));
    const float d12 = qMax(1e-6f, std::sqrt((p2 - p1).length()));
    const float d23 = qMax(1e-6f, std::sqrt((p3 - p2).length()));
    const float t1 = d01, t2 = t1 + d12, t3 = t2 + d23;
    const float t = t1 + u * d12;
    const QVector3D a1 = p0 * ((t1 - t) / t1) + p1 * (t / t1);
    const QVector3D a2 = p1 * ((t2 - t) / d12) + p2 * ((t - t1) / d12);
    const QVector3D a3 = p2 * ((t3 - t) / d23) + p3 * ((t - t2) / d23);
    const QVector3D b1 = a1 * ((t2 - t) / t2) + a2 * (t / t2);
    const QVector3D b2 = a2 * ((t3 - t) / (t3 - t1)) + a3 * ((t - t1) / (t3 - t1));
    return b1 * ((t2 - t) / d12) + b2 * ((t - t1) / d12);
}

// The slopes of a curve through the radii that never swings beyond them
// (Fritsch and Carlson): a thin place between two thick ones is no thinner than
// it was said to be, and nothing gets a radius below 0.
QList<float> radiusSlopes(const QList<float> &x, const QList<float> &r)
{
    const int n = int(x.size());
    QList<float> slope(n, 0.0f);
    const auto rise = [&](int i) { return (r[i + 1] - r[i]) / (x[i + 1] - x[i]); };
    if (n == 2)
        return {rise(0), rise(0)};
    for (int i = 1; i + 1 < n; ++i) {
        const float a = rise(i - 1), b = rise(i);
        if (a * b <= 0)
            continue;
        const float ha = x[i] - x[i - 1], hb = x[i + 1] - x[i];
        const float wa = 2 * hb + ha, wb = hb + 2 * ha;
        slope[i] = (wa + wb) / (wa / a + wb / b);
    }
    // So that it is not bent at the ends, neither in nor out. It has the sign of the
    // rise, as a slope between two of them is at most three times the flatter one.
    slope[0] = (3 * rise(0) - slope[1]) / 2;
    slope[n - 1] = (3 * rise(n - 2) - slope[n - 2]) / 2;
    return slope;
}

float radiusAt(const QList<float> &x, const QList<float> &r, const QList<float> &slope, int i, float u)
{
    const float h = x[i + 1] - x[i];
    const float u2 = u * u, u3 = u2 * u;
    const float value = (2 * u3 - 3 * u2 + 1) * r[i] + (u3 - 2 * u2 + u) * h * slope[i]
                        + (3 * u2 - 2 * u3) * r[i + 1] + (u3 - u2) * h * slope[i + 1];
    return qBound(qMin(r[i], r[i + 1]), value, qMax(r[i], r[i + 1]));
}

} // namespace

Limb3DPose poseLimb3D(const QList<QVector3D> &points, const QList<QVector3D> &bend)
{
    Limb3DPose pose;
    pose.joints.reserve(points.size());
    pose.turns.reserve(points.size());
    QQuaternion turn;
    for (qsizetype i = 0; i < points.size(); ++i) {
        pose.joints.append(i == 0 ? points[0]
                                  : pose.joints[i - 1] + turn.rotatedVector(points[i] - points[i - 1]));
        if (i < bend.size())
            turn = (turn * QQuaternion::fromEulerAngles(bend[i])).normalized();
        pose.turns.append(turn);
    }
    return pose;
}

Limb3DMesh buildLimb3DMesh(const Limb3DShape &shape)
{
    Limb3DMesh mesh;
    if (shape.points.isEmpty() || shape.radii.isEmpty())
        return mesh;
    if (!std::all_of(shape.points.begin(), shape.points.end(), isFinite)
        || !std::all_of(shape.bend.begin(), shape.bend.end(), isFinite)
        || !std::all_of(shape.radii.begin(), shape.radii.end(), [](float r) { return std::isfinite(r); }))
        return mesh;

    const float thickest = *std::max_element(shape.radii.begin(), shape.radii.end());
    if (thickest <= 0)
        return mesh;
    const float tiny = thickest * 1e-3f;

    // Points on top of each other are one place, bent by both
    const Limb3DPose pose = poseLimb3D(shape.points, shape.bend);
    QList<QVector3D> places;
    QList<float> radii, x;
    for (qsizetype i = 0; i < pose.joints.size(); ++i) {
        // Not 0: a tip is a small round end, and not a hole
        const float r = qMax(tiny, shape.radii[qMin(i, shape.radii.size() - 1)]);
        const float step = places.isEmpty() ? 0 : (pose.joints[i] - places.last()).length();
        if (!places.isEmpty() && step <= tiny) {
            radii.last() = r;
            continue;
        }
        x.append(places.isEmpty() ? 0 : x.last() + step);
        places.append(pose.joints[i]);
        radii.append(r);
    }
    const int n = int(places.size());
    if (n < 2)
        return mesh;

    const int corners = qBound(3, shape.corners, kMaxCorners);
    const int rings = qBound(1, shape.rings, kMaxRings);
    const QList<float> slope = radiusSlopes(x, radii);

    // The line, with one ring at each place and the others between them
    QList<Station> body;
    body.reserve((n - 1) * rings + 1);
    const QVector3D before = places[0] * 2 - places[1], after = places[n - 1] * 2 - places[n - 2];
    for (int i = 0; i + 1 < n; ++i) {
        for (int k = 0; k < rings; ++k) {
            const float u = float(k) / rings;
            Station s;
            s.at = onCurve(i > 0 ? places[i - 1] : before, places[i], places[i + 1],
                           i + 2 < n ? places[i + 2] : after, u);
            s.radius = radiusAt(x, radii, slope, i, u);
            body.append(s);
        }
    }
    Station last;
    last.at = places[n - 1];
    last.radius = radii[n - 1];
    body.append(last);
    const int count = int(body.size());

    // The direction at each ring: that of the circle through it and the rings
    // beside it. At the ends it is that of the first and the last section, so
    // that a foot stands as flat as its last section is upright.
    for (int j = 1; j + 1 < count; ++j) {
        const QVector3D back = body[j].at - body[j - 1].at, ahead = body[j + 1].at - body[j].at;
        const float lb = qMax(back.length(), 1e-9f), la = qMax(ahead.length(), 1e-9f);
        const QVector3D along = back * (la / lb) + ahead * (lb / la);
        body[j].along = (along.length() < 1e-4f * (la + lb) ? back : along).normalized();
    }
    body[0].along = (places[1] - places[0]).normalized();
    body[count - 1].along = (places[n - 1] - places[n - 2]).normalized();

    // The line may turn within a few millimetres, as at an ankle; the skin
    // around it does so over about its own thickness. So a ring looks where the
    // line goes on average for a while before and behind it, and no further than
    // to the nearer end: the ends keep their direction.
    QList<float> way(count, 0.0f);
    for (int j = 1; j < count; ++j)
        way[j] = way[j - 1] + (body[j].at - body[j - 1].at).length();
    QList<QVector3D> eased(count);
    for (int j = 0; j < count; ++j) {
        const float reach = qMin(body[j].radius * kEase, qMin(way[j], way[count - 1] - way[j]));
        QVector3D sum = body[j].along * qMax(1e-3f * thickest, (way[qMin(count - 1, j + 1)] - way[qMax(0, j - 1)]) / 2);
        for (int step : {-1, 1}) {
            for (int k = j + step; k >= 0 && k < count; k += step) {
                const float off = qAbs(way[k] - way[j]);
                if (off >= reach)
                    break;
                const float share = (way[qMin(count - 1, k + 1)] - way[qMax(0, k - 1)]) / 2;
                sum += body[k].along * (share * (1 - off / reach));
            }
        }
        eased[j] = sum.length() > 1e-4f * thickest ? sum.normalized() : body[j].along;
    }
    for (int j = 0; j < count; ++j)
        body[j].along = eased[j];

    // Each ring turns with the line and not around it, or the skin is wrung.
    // The first corner is found on the line at rest, so that it stays where it
    // is while the line bends.
    const QVector3D restAlong = [&] {
        for (qsizetype i = 1; i < shape.points.size(); ++i) {
            const QVector3D d = shape.points[i] - shape.points[0];
            if (d.length() > tiny)
                return d.normalized();
        }
        return body[0].along;
    }();
    QVector3D side = QQuaternion::rotationTo(restAlong, body[0].along).rotatedVector(anyAcross(restAlong));
    for (int j = 0; j < count; ++j) {
        if (j > 0)
            side = QQuaternion::rotationTo(body[j - 1].along, body[j].along).rotatedVector(side);
        side = (side - body[j].along * QVector3D::dotProduct(side, body[j].along)).normalized();
        body[j].side = side;
    }

    // The ends: cut off at the point with a rim that is a little round, as the edge
    // of a foot is, or the piece of a ball that goes on as the body ends. That is
    // half a ball where the body is as thick inside of the point, and less where
    // it is thicker there: half a ball leaves a fold around a rump.
    const auto begins = [&](bool atStart) {
        const float thicker = atStart ? slope[0] : -slope[n - 1];
        return qBound(-float(M_PI) / 6, std::atan(thicker), float(M_PI) / 3);
    };
    const auto tip = [&](bool atStart, bool flat) {
        const Station &end = body[atStart ? 0 : count - 1];
        const float a = begins(atStart);
        const float beyond = flat ? 0 : end.radius / std::cos(a) * (1 - std::sin(a));
        return end.at + end.along * (atStart ? -beyond : beyond);
    };
    QList<Station> all;
    all.reserve(count + 2 * corners);
    const auto addEnd = [&](const Station &end, bool atStart, bool flat) {
        const QVector3D out = atStart ? -end.along : end.along;
        const int steps = capRings(shape, flat);
        const float first = flat ? 0 : begins(atStart);
        const float rim = flat ? end.radius * kRim : end.radius / std::cos(first);
        QList<Station> cap;
        for (int k = flat ? 0 : 1; k < (flat ? steps + 1 : steps); ++k) {
            const float a = first + (float(M_PI_2) - first) * k / steps;
            Station s = end;
            s.at = end.at + out * (rim * (std::sin(a) - (flat ? 1 : std::sin(first))));
            s.radius = flat ? end.radius - rim * (1 - std::cos(a)) : rim * std::cos(a);
            cap.append(s);
        }
        if (atStart)
            std::reverse(cap.begin(), cap.end());
        all.append(cap);
    };
    // A flat end has its rim inside the last section: the rings of the body that
    // are in the way go. Which ones is taken from the points and not from the
    // curve, so that their number stays while the limb bends.
    const auto along = [&](int j) {
        const int i = qMin(j / rings, n - 2);
        return x[i] + (x[i + 1] - x[i]) * float(j - i * rings) / rings;
    };
    int from = 0, to = count - 1;
    if (shape.flatStart)
        while (from < to && along(from) <= body[0].radius * (kRim + 0.25f))
            ++from;
    if (shape.flatEnd)
        while (to > from && x[n - 1] - along(to) <= body[count - 1].radius * (kRim + 0.25f))
            --to;
    addEnd(body[0], true, shape.flatStart);
    const int firstOfBody = int(all.size());
    for (int j = from; j <= to; ++j)
        all.append(body[j]);
    const int lastOfBody = int(all.size()) - 1;
    addEnd(body[count - 1], false, shape.flatEnd);

    // The arms from the line to the corners. On the inside of a tight bend two
    // rings would cross each other and the skin would be folded, so an arm goes
    // no further than nearly to where its ring meets the next one: the skin is
    // pressed flat there, as the hollow of a knee is. `tight` is one over that
    // distance, and fades out along the line so that nothing ends in an edge.
    const int ringCount = int(all.size());
    QList<QVector3D> arms(ringCount * corners);
    QList<float> tight(ringCount * corners, 0.0f);
    for (int j = 0; j < ringCount; ++j) {
        const QVector3D up = QVector3D::crossProduct(all[j].along, all[j].side);
        for (int c = 0; c < corners; ++c) {
            const float a = 2 * float(M_PI) * c / corners;
            arms[j * corners + c] = all[j].side * std::cos(a) + up * std::sin(a);
        }
    }
    QList<float> apart(ringCount, 0.0f);   // from the ring before
    for (int j = 1; j < ringCount; ++j) {
        apart[j] = (all[j].at - all[j - 1].at).length();
        const QVector3D middle = (all[j].along + all[j - 1].along).normalized();
        const float gap = QVector3D::dotProduct(all[j].at - all[j - 1].at, middle);
        if (gap <= 1e-6f * thickest)
            continue;
        for (int c = 0; c < corners; ++c) {
            const int here = j * corners + c, before = here - corners;
            // By how much the two arms come together for each unit of their length
            const float nearer = QVector3D::dotProduct(arms[before] - arms[here], middle) / gap;
            tight[here] = qMax(tight[here], nearer);
            tight[before] = qMax(tight[before], nearer);
        }
    }
    const auto fade = [&](int from, int to, float way, float radius) {
        const float left = std::exp(-way / qMax(radius, 1e-6f));
        for (int c = 0; c < corners; ++c)
            tight[to * corners + c] = qMax(tight[to * corners + c], tight[from * corners + c] * left);
    };
    for (int j = 1; j < ringCount; ++j)
        fade(j - 1, j, apart[j], all[j].radius);
    for (int j = ringCount - 1; j > 0; --j)
        fade(j, j - 1, apart[j], all[j - 1].radius);

    mesh.positions.reserve(ringCount * corners + 2);
    for (int j = 0; j < ringCount; ++j) {
        // An end is pressed as a whole, by as much as the ring it begins at
        const int like = qBound(firstOfBody - (shape.flatStart ? 1 : 0), j, lastOfBody + (shape.flatEnd ? 1 : 0));
        for (int c = 0; c < corners; ++c) {
            const float share = all[like].radius * tight[like * corners + c] / kPress;
            const float left = 1 / std::pow(1 + share * share * share * share, 0.25f);
            mesh.positions.append(all[j].at + arms[j * corners + c] * (all[j].radius * left));
        }
    }
    const quint32 startTip = quint32(mesh.positions.size()), endTip = startTip + 1;
    mesh.positions.append(tip(true, shape.flatStart));
    mesh.positions.append(tip(false, shape.flatEnd));

    mesh.indices.reserve(ringCount * corners * 6);
    for (int j = 0; j < ringCount; ++j) {
        const quint32 a = quint32(j * corners), b = a + quint32(corners);
        for (int c = 0; c < corners; ++c) {
            const quint32 c0 = quint32(c), c1 = quint32((c + 1) % corners);
            if (j == 0)
                mesh.indices << startTip << a + c1 << a + c0;
            if (j + 1 < ringCount)
                mesh.indices << a + c0 << a + c1 << b + c1 << a + c0 << b + c1 << b + c0;
            else
                mesh.indices << a + c0 << a + c1 << endTip;
        }
    }

    // From the triangles rather than from the rings: it holds where the skin is
    // pressed and where it gets thinner, too. A larger triangle counts more.
    mesh.normals.fill(QVector3D(), mesh.positions.size());
    for (qsizetype t = 0; t + 2 < mesh.indices.size(); t += 3) {
        const quint32 a = mesh.indices[t], b = mesh.indices[t + 1], c = mesh.indices[t + 2];
        const QVector3D across = QVector3D::crossProduct(mesh.positions[b] - mesh.positions[a],
                                                         mesh.positions[c] - mesh.positions[a]);
        mesh.normals[a] += across;
        mesh.normals[b] += across;
        mesh.normals[c] += across;
    }
    mesh.minBounds = mesh.maxBounds = mesh.positions[0];
    for (qsizetype i = 0; i < mesh.positions.size(); ++i) {
        mesh.normals[i].normalize();
        const QVector3D &p = mesh.positions[i];
        mesh.minBounds = QVector3D(qMin(mesh.minBounds.x(), p.x()), qMin(mesh.minBounds.y(), p.y()),
                                   qMin(mesh.minBounds.z(), p.z()));
        mesh.maxBounds = QVector3D(qMax(mesh.maxBounds.x(), p.x()), qMax(mesh.maxBounds.y(), p.y()),
                                   qMax(mesh.maxBounds.z(), p.z()));
    }
    return mesh;
}

Limb3dGeometry::Limb3dGeometry(QQuick3DObject *parent)
    : QQuick3DGeometry(parent)
{
}

void Limb3dGeometry::changed()
{
    m_dirty = true;
    update();
}

void Limb3dGeometry::setPoints(const QList<QVector3D> &points)
{
    if (m_shape.points == points)
        return;
    m_shape.points = points;
    changed();
    checkLater();
    emit pointsChanged();
    emit poseChanged();
    emit trianglesChanged();
}

void Limb3dGeometry::setRadii(const QList<float> &radii)
{
    if (m_shape.radii == radii)
        return;
    m_shape.radii = radii;
    changed();
    checkLater();
    emit radiiChanged();
    emit trianglesChanged();
}

void Limb3dGeometry::setBend(const QList<QVector3D> &bend)
{
    if (m_shape.bend == bend)
        return;
    m_shape.bend = bend;
    changed();
    checkLater();
    emit bendChanged();
    emit poseChanged();
}

void Limb3dGeometry::setCorners(int corners)
{
    corners = qBound(3, corners, kMaxCorners);
    if (m_shape.corners == corners)
        return;
    m_shape.corners = corners;
    changed();
    emit cornersChanged();
    emit trianglesChanged();
}

void Limb3dGeometry::setRings(int rings)
{
    rings = qBound(1, rings, kMaxRings);
    if (m_shape.rings == rings)
        return;
    m_shape.rings = rings;
    changed();
    emit ringsChanged();
    emit trianglesChanged();
}

void Limb3dGeometry::setFlatStart(bool flat)
{
    if (m_shape.flatStart == flat)
        return;
    m_shape.flatStart = flat;
    changed();
    emit flatStartChanged();
    emit trianglesChanged();
}

void Limb3dGeometry::setFlatEnd(bool flat)
{
    if (m_shape.flatEnd == flat)
        return;
    m_shape.flatEnd = flat;
    changed();
    emit flatEndChanged();
    emit trianglesChanged();
}

QVariantList Limb3dGeometry::joints() const
{
    QVariantList list;
    for (const QVector3D &joint : poseLimb3D(m_shape.points, m_shape.bend).joints)
        list.append(joint);
    return list;
}

QVariantList Limb3dGeometry::turns() const
{
    QVariantList list;
    for (const QQuaternion &turn : poseLimb3D(m_shape.points, m_shape.bend).turns)
        list.append(turn);
    return list;
}

int Limb3dGeometry::triangles() const
{
    return int(buildLimb3DMesh(m_shape).indices.size() / 3);
}

// Whether the lists are worth a closer look. It is asked for every picture of a limb
// that moves, so it looks at the numbers and makes no mesh.
bool Limb3dGeometry::isSuspicious() const
{
    const qsizetype points = m_shape.points.size(), radii = m_shape.radii.size();
    if (points == 0)
        return false;
    if (points < 2 || (radii != points && radii != 1) || m_shape.bend.size() > points)
        return true;
    if (!std::all_of(m_shape.points.begin(), m_shape.points.end(), isFinite)
        || !std::all_of(m_shape.bend.begin(), m_shape.bend.end(), isFinite)
        || !std::all_of(m_shape.radii.begin(), m_shape.radii.end(), [](float r) { return std::isfinite(r); }))
        return true;
    const float thickest = *std::max_element(m_shape.radii.begin(), m_shape.radii.end());
    return thickest <= 0
           || std::all_of(m_shape.points.begin(), m_shape.points.end(), [&](const QVector3D &p) {
                  return (p - m_shape.points[0]).length() < 0.01f * thickest;
              });
}

// What does not fit together is drawn as well as it can be, and what cannot be drawn
// is not. Either is said once: a list with one number too few is hard to see, and
// a leg that is not there is easily missed.
void Limb3dGeometry::checkLater()
{
    if (m_checkPending || !isSuspicious())
        return;
    m_checkPending = true;
    QMetaObject::invokeMethod(this, [this] { m_checkPending = false; check(); }, Qt::QueuedConnection);
}

void Limb3dGeometry::check()
{
    const qsizetype points = m_shape.points.size(), radii = m_shape.radii.size();
    if (points == 0)
        return;
    const auto noNumber = [](const QList<QVector3D> &list) {
        return std::find_if_not(list.begin(), list.end(), isFinite) - list.begin();
    };
    const qsizetype badPoint = noNumber(m_shape.points), badBend = noNumber(m_shape.bend);
    const qsizetype badRadius = std::find_if_not(m_shape.radii.begin(), m_shape.radii.end(),
                                                 [](float r) { return std::isfinite(r); }) - m_shape.radii.begin();
    const auto nothing = [](const char *list, qsizetype index) {
        return QStringLiteral("Limb3D: %1[%2] is not a number - nothing drawn").arg(QLatin1String(list)).arg(index);
    };
    QString wrong;
    if (points == 1)
        wrong = QStringLiteral("Limb3D: one point is no line, it needs two or more in 'points' - nothing drawn");
    else if (radii == 0)
        wrong = QStringLiteral("Limb3D: 'radii' is missing, it needs one number for each point - nothing drawn");
    else if (badPoint < points)
        wrong = nothing("points", badPoint);
    else if (badRadius < radii)
        wrong = nothing("radii", badRadius);
    else if (badBend < m_shape.bend.size())
        wrong = nothing("bend", badBend);
    else if (*std::max_element(m_shape.radii.begin(), m_shape.radii.end()) <= 0)
        wrong = QStringLiteral("Limb3D: no radius is above 0 - nothing drawn");
    else if (buildLimb3DMesh(m_shape).isEmpty())
        wrong = QStringLiteral("Limb3D: all points are in one place - nothing drawn");
    else if (radii != 1 && radii != points)
        wrong = QStringLiteral("Limb3D: %1 radii for %2 points, it needs one for each").arg(radii).arg(points);
    else if (m_shape.bend.size() > points)
        wrong = QStringLiteral("Limb3D: %1 entries in 'bend' for %2 points").arg(m_shape.bend.size()).arg(points);
    // Not again when it comes back: a walk has the same mistake in every step
    if (wrong.isEmpty() || m_told.contains(wrong))
        return;
    m_told.insert(wrong);
    qmlWarning(parent() ? parent() : this) << wrong;
}

void Limb3dGeometry::buildNow()
{
    if (m_dirty) {
        m_dirty = false;
        rebuild();
    }
}

QSSGRenderGraphObject *Limb3dGeometry::updateSpatialNode(QSSGRenderGraphObject *node)
{
    buildNow();
    return QQuick3DGeometry::updateSpatialNode(node);
}

void Limb3dGeometry::rebuild()
{
    const Limb3DMesh mesh = buildLimb3DMesh(m_shape);
    clear();
    if (mesh.isEmpty())
        return;
    constexpr int kFloats = 6;
    setStride(kFloats * int(sizeof(float)));
    setPrimitiveType(PrimitiveType::Triangles);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 3 * int(sizeof(float)), Attribute::F32Type);
    addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);

    QByteArray vertices(mesh.positions.size() * kFloats * qsizetype(sizeof(float)), Qt::Uninitialized);
    float *to = reinterpret_cast<float *>(vertices.data());
    for (qsizetype i = 0; i < mesh.positions.size(); ++i) {
        for (const QVector3D &v : {mesh.positions[i], mesh.normals[i]}) {
            *to++ = v.x();
            *to++ = v.y();
            *to++ = v.z();
        }
    }
    setVertexData(vertices);
    setIndexData(QByteArray(reinterpret_cast<const char *>(mesh.indices.constData()),
                            mesh.indices.size() * qsizetype(sizeof(quint32))));
    setBounds(mesh.minBounds, mesh.maxBounds);
}
