// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentplace.h"

#include <QVector3D>

// Somebody has taken hold of the character and points at where it is to stand (#810).
//
// They take it by its head or its chest, and what is behind that is far off. So at
// first the way goes to its feet, and little by little to where they point: it does
// not jump when it is taken, and ends up where the hand is aimed.
class AgentCarry
{
public:
    // It stands there, and this was the way when they took it
    void begin(const AgentPlace& stands, const AgentRay& ray);
    // The way to where its feet are to be
    AgentRay aim(const AgentRay& ray) const;
    // No farther than this along the way: almost level it ends anywhere
    float reach() const { return m_reach; }

private:
    QVector3D m_way;
    QVector3D m_off;        // from there to its feet
    float m_until = 1;      // radians
    float m_reach = 0;
};
