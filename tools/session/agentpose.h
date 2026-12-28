// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QVariantMap>
#include <QVector3D>
#include <optional>

// Where the character of the agent stands and what it does (#763). The host says
// it, and it is the same for everybody.
struct AgentPose
{
    enum Doing {
        Resting,
        Listening,      // to who holds the button
        Thinking,       // from when they let go until the answer is heard
        Speaking,
        Changing,       // a file of the scene
        Searching       // the web (#771)
    };

    bool shown = false;     // while the agent's service is connected
    QVector3D at;           // the ground between its feet
    // While it rests; it looks along +z at 0, as every Character. Else it turns by
    // itself, to who asks and to what it shows.
    float yaw = 0;
    float size = 165;       // from the ground to the top of its head
    Doing doing = Resting;
    std::optional<QVector3D> sees;  // the eyes of who asks

    bool operator==(const AgentPose& other) const;
    QVariantMap toMap() const;
    // Checked: it comes from somebody else's device. Not shown when it is no pose.
    static AgentPose fromMap(const QVariantMap& map);
};

namespace AgentPoses {
QVariantList list(const QVector3D& place);
// Nothing for what is no place in a scene
std::optional<QVector3D> place(const QVariant& from);
} // namespace AgentPoses
