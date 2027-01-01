// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <agentpose.h>

#include <QPointF>
#include <QSizeF>
#include <QVector3D>
#include <functional>
#include <optional>

// From somebody's hand, or from the camera through the mouse. The way can have any length.
struct AgentRay { QVector3D from, way; };

// Where the character of the agent stands (#763).
//
// For somebody in a headset it is a person, though a small one: 125 cm high, beside
// the way they look at the start. A sandbox for a window can have any size, a circuit of ten units
// or a landscape of ten thousand, so there it is as large as it takes to be seen
// at the edge of the picture, on the ground.
struct AgentPlace
{
    QVector3D at;
    float yaw = 0;
    float size = 125;
    bool operator==(const AgentPlace& other) const
    {
        return at == other.at && yaw == other.yaw && size == other.size;
    }

    // From the settings file. Size 0 is a person's, or what the window needs.
    struct Wishes { double size = 0, ahead = 220, side = 80; };
    static constexpr float kPerson = 125;

    // Where people start: the ground there, and the way they look, 0 for -z as a
    // camera
    struct Start { QVector3D ground; float yaw = 0; };

    // What can be asked about a scene
    struct Scene
    {
        // The first thing on this way, no farther than `length`. Only what is
        // marked as pickable, which scenery often is not: see `seen`.
        std::function<std::optional<QVector3D>(const QVector3D& from, const QVector3D& way, float length)> meets;
        // Pixels and how far; nothing is seen with a distance of 0 or less
        std::function<QVector3D(const QVector3D& place)> toPicture;
        std::function<QVector3D(const QPointF& pixel, float distance)> fromPicture;
        // What of the scene is seen there: the nearest that is drawn, marked as
        // pickable or not
        std::function<std::optional<QVector3D>(const QPointF& pixel)> seen;
        // Whether a panel or a text lies over it there
        std::function<bool(const QPointF& pixel)> covered;
        QSizeF picture;
    };

    static AgentPlace besideTheStart(const Start& start, const Scene& scene, const Wishes& wishes);
    // Where it belongs when it stands here and they have walked on, look the other
    // way or have something in between: as far from them and as far aside as at the
    // start, on the side it is on already, and on the ground they stand on, never on
    // a table. Nothing where it would not be seen. Somebody at a window stands
    // nowhere: there it is the ground it is on already.
    std::optional<AgentPlace> besideThem(const AgentLook& who, const Scene& scene, const Wishes& wishes,
                                         bool inHeadset = true) const;
    // Farther than this somebody has gone to another place, and has not taken a step
    // or two
    static float anotherPlace(const Wishes& wishes);
    // Whether they have left it behind
    bool isLeftBy(const AgentLook& who, const Wishes& wishes) const;
    // Whether they have it before them
    bool isBefore(const AgentLook& who, const Scene& scene, const Wishes& wishes) const;
    // Whether all of it is in the picture and large enough to be read, and
    // nothing is in front of its upper half
    bool isSeen(const Scene& scene) const;
    // Whether whoever looks has it before them: its head is in the picture and
    // nothing is in front of it. Close by, its feet are not.
    bool isInView(const Scene& scene) const;
    // Whether it fits where it stands: nothing that is marked reaches into it, from
    // its ankles to the top of its head. What is smaller than a hand can be missed.
    bool hasRoom(const Scene& scene) const;
    // Where it stands when somebody who has hold of it points there (#810): on the
    // ground or on what is on it, before a wall, and as high as it is now where
    // nothing says how high the ground is. Nothing where it has no room, where there
    // is no ground, and farther along than `far`. `drawn` is that they point through
    // the picture of this scene: what is seen in it counts then, marked or not.
    std::optional<AgentPlace> pointedAt(const AgentRay& ray, float far, const Scene& scene, bool drawn) const;
    // At the edge of what is seen now, and clear of what lies over it. Nothing
    // without a picture.
    static std::optional<AgentPlace> inThePicture(const QVector3D& eye, const Scene& scene);
};
