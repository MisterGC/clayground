// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentplace.h"

#include <agentpose.h>

#include <optional>

// The way the character takes when it comes along (#771): around who asks, never
// through them, and never through what they look at, unless it stands there
// already. It gets going and slows down.
class AgentGlide
{
public:
    // To there, for somebody who looks like this
    void go(const AgentPlace& to, const AgentLook& who);
    void stop() { m_to.reset(); }
    bool isOn() const { return m_to.has_value(); }
    // Where it goes, while it is on
    const AgentPlace& to() const { return *m_to; }
    // Whom it goes to, as they were when it was decided
    const AgentLook& who() const { return m_who; }

    // Where it is after so many seconds, with their eyes there now
    AgentPlace step(const AgentPlace& now, const QVector3D& eyes, float seconds);

private:
    std::optional<AgentPlace> m_to;
    AgentLook m_who;
    QVector3D m_speed;
    // How far around them it still has to go, in radians, right is positive. Which
    // way round is decided when it sets off and not at each step: they sway, and it
    // would turn back and forth and never arrive.
    std::optional<float> m_around;
};
