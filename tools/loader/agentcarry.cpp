// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentcarry.h"

#include <QtMath>
#include <cmath>

namespace {
// So far, in radians, the hand turns until it stands where it is pointed at; at
// least, for who takes it by its head from close by
constexpr float kUntil = 0.45f;
// In parts of its height: 20 m for a person. Or a little farther than it was, for
// who looks on from far above.
constexpr float kReach = 16;
constexpr float kFarther = 1.5f;

float between(const QVector3D& a, const QVector3D& b)
{
    return std::atan2(QVector3D::crossProduct(a, b).length(), QVector3D::dotProduct(a, b));
}
} // namespace

void AgentCarry::begin(const AgentPlace& stands, const AgentRay& ray)
{
    m_way = ray.way.normalized();
    const QVector3D feet = stands.at - ray.from;
    m_off = feet.normalized() - m_way;
    // Never so soon that it goes back while the hand goes on
    m_until = qMax(kUntil, 2 * between(m_way, feet));
    m_reach = qMax(stands.size * kReach, feet.length() * kFarther);
}

AgentRay AgentCarry::aim(const AgentRay& ray) const
{
    const QVector3D way = ray.way.normalized();
    return {ray.from, (way + m_off * qMax(0.f, 1 - between(m_way, way) / m_until)).normalized()};
}
