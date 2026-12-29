// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentstay.h"

#include <cmath>

namespace {
// Of how far gone is: nobody stands like a post
constexpr float kSways = 0.16f;

// Over the ground: who bends down or gets up is where they were
float apart(const QVector3D& a, const QVector3D& b)
{
    return float(std::hypot(a.x() - b.x(), a.z() - b.z()));
}
} // namespace

void AgentStay::settle(const QVector3D& eyes)
{
    m_home = eyes;
    m_gone = -1;
}

bool AgentStay::comes(const QVector3D& eyes, qint64 ms, float far, bool left, const std::function<bool()>& before)
{
    if (!m_rest || apart(eyes, *m_rest) > far * kSways) {
        m_rest = eyes;
        m_rests = ms;
    }
    // Somebody it has just got to do with is at home where they are, unless it
    // has to come to them first
    if (!m_home && !left)
        settle(eyes);
    if (m_home && apart(eyes, *m_home) <= far) {
        m_gone = -1;
        return false;
    }
    if (m_gone < 0)
        m_gone = ms;
    if (ms - m_gone < kGoneMs)
        return false;
    if (left)
        return true;
    if (ms - m_rests < kRestsMs)
        return false;
    if (!before())
        return true;
    settle(eyes);
    return false;
}
