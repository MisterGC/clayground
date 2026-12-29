// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentglide.h"

#include <QtMath>
#include <cmath>

namespace {
// How soon it wants to be there, and how soon it has the speed for that, in
// seconds: so it does not go past the place and back
constexpr float kArrives = 0.55f;
constexpr float kStarts = 0.13f;

// Before their eyes already, in radians. AgentPlace::besideThem() takes either side
// for the next place then.
constexpr float kAhead = 0.06f;

struct Around { float far = 0, angle = 0; };    // the angle from the way they look, right is positive

QVector3D aheadOf(float yaw) { return {-std::sin(yaw), 0, -std::cos(yaw)}; }
QVector3D rightOf(float yaw) { return {std::cos(yaw), 0, -std::sin(yaw)}; }

Around around(const QVector3D& eyes, float yaw, const QVector3D& place)
{
    const QVector3D way(place.x() - eyes.x(), 0, place.z() - eyes.z());
    return {way.length(), std::atan2(QVector3D::dotProduct(way, rightOf(yaw)), QVector3D::dotProduct(way, aheadOf(yaw)))};
}
} // namespace

void AgentGlide::go(const AgentPlace& to, const AgentLook& who)
{
    if (!m_to)
        m_speed = {};
    m_to = to;
    m_who = who;
    m_behind.reset();
}

AgentPlace AgentGlide::step(const AgentPlace& now, const QVector3D& eyes, float seconds)
{
    if (!m_to)
        return now;
    const AgentPlace& to = *m_to;
    const float yaw = m_who.yaw();
    const Around here = around(eyes, yaw, now.at), there = around(eyes, yaw, to.at);

    // From the one side of them to the other it goes behind them. When they look
    // straight at it, it is no way around them to step aside.
    if (!m_behind)
        m_behind = here.angle * there.angle < 0 && std::abs(here.angle) > kAhead;
    // Else the short way, also when it has just swung past behind them
    float turn = *m_behind ? there.angle - here.angle : std::remainder(there.angle - here.angle, float(2 * M_PI));
    if (*m_behind && here.angle > 0 && there.angle < 0)
        turn += float(2 * M_PI);
    else if (*m_behind && here.angle < 0 && there.angle > 0)
        turn -= float(2 * M_PI);
    const float angle = yaw - here.angle;   // the way from them to it, as a yaw
    QVector3D want = aheadOf(angle) * (there.far - here.far) + rightOf(angle) * (turn * here.far);
    want.setY(to.at.y() - now.at.y());
    want /= kArrives;
    // As somebody walks who does not want to be left behind, and faster when it
    // is far behind
    const float most = qMax(now.size * 1.6f, (to.at - now.at).length() * 1.2f);
    if (want.length() > most)
        want *= most / want.length();
    m_speed += (want - m_speed) * (1 - std::exp(-seconds / kStarts));

    AgentPlace out = now;
    out.at += m_speed * seconds;
    out.size += (to.size - now.size) * (1 - std::exp(-seconds * 3));
    // Nearer than this it does not come, also when they walk towards it
    const Around next = around(eyes, yaw, out.at);
    const float nearest = qMin(there.far * 0.7f, here.far);
    if (next.far < nearest)
        out.at += aheadOf(yaw - next.angle) * (nearest - next.far);
    if ((to.at - out.at).length() < to.size * 0.01f && m_speed.length() < to.size * 0.05f) {
        out.at = to.at;
        out.size = to.size;
        m_to.reset();
    }
    out.yaw = float(qRadiansToDegrees(std::atan2(eyes.x() - out.at.x(), eyes.z() - out.at.z())));
    return out;
}
