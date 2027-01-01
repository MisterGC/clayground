// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QVector3D>
#include <functional>
#include <optional>

// When the character comes along (#771): when who asks has gone to another place.
// Who turns, leans over something or takes a step or two to look at it has not,
// and neither has who asks a question meanwhile.
//
// It knows where they came to rest. Once they have been away from there for a
// moment it goes by where they are now: when the character is far behind it comes,
// also while they walk on; and when they have come to rest and do not have it
// before them. If they have, they are at home there.
class AgentStay
{
public:
    // For a moment, so that who comes back at once has not gone
    static constexpr qint64 kGoneMs = 700;
    // And who has come to rest has not stood still for a moment only
    static constexpr qint64 kRestsMs = 700;

    // Somebody else, or the character is somewhere else at once
    void forget() { m_home.reset(); m_gone = -1; }
    // It has come to them
    void settle(const QVector3D& eyes);
    bool isSettled() const { return m_home.has_value(); }

    // `ms` goes on with every look. Farther from home than `far` is gone. `left`
    // is that the character is far behind, `before` that they have it before them.
    bool comes(const QVector3D& eyes, qint64 ms, float far, bool left, const std::function<bool()>& before);

private:
    std::optional<QVector3D> m_home;
    qint64 m_gone = -1;         // since then
    std::optional<QVector3D> m_rest;
    qint64 m_rests = 0;
};
