// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

/*!
    \internal
    The ray XrScene draws from a hand, and the dot where it meets something:
    thin and white for a panel, or the laser pointer's, which is to be seen
    across a hall (#734). How far it goes is for whoever owns it to say, once a
    frame.

    It knows nothing about VR, so a test runs it in a window.
*/
Node {
    id: ray

    // Where it starts and points: the controller, which Qt hides while it is
    // not tracked
    required property Node from
    property bool on: false
    property real reach: 300
    property bool meets: false

    // The laser pointer, its colour, and the eye it is for
    property bool laser: false
    property color color: "#ff3020"
    property Node eye: null

    // While the still screen of XrScene shows, the room is drawn dark and the
    // screen in front of it. "room" is brighter than the room and behind the
    // screen, "screen" in front of both. Empty otherwise: it is where it is.
    property string over: ""
    // A teleport fades the screen, and what is drawn over it
    property color coverColor: "black"
    property real fade: 0

    visible: on && from.visible
    position: from.scenePosition
    rotation: from.sceneRotation

    // As thick in the hand as the plain one, and a sixth of a degree far off,
    // some 4 pixels of a Quest 3: at 30 m the plain one is less than one
    readonly property real _spread: laser ? Math.max(1, reach * 0.003 / 0.3) : 1
    // Not quite a degree from a metre on, some 20 pixels of a Quest 3
    readonly property real _dot: laser ? Math.max(1.4, reach * 0.015) : 1.4

    component Part: Model {
        id: part
        property real spread: 1
        property real rim: 0
        castsShadows: false
        receivesShadows: false
        // The cover that darkens the room lies around the eye itself, so by
        // distance it comes last; the screen's frame comes after it.
        depthBias: ray.over === "screen" ? -2e6 : ray.over === "room" ? -5e5 : 0
        materials: [ray.laser ? shine : plain]
        readonly property PrincipledMaterial plain: PrincipledMaterial {
            baseColor: "#e8f0ff"
            lighting: PrincipledMaterial.NoLighting
        }
        readonly property CustomMaterial shine: CustomMaterial {
            shadingMode: CustomMaterial.Unshaded
            // Solid, but drawn with what is see-through: the cover is, and
            // this has to come after it. It writes its depth all the same, or
            // a panel behind it would be drawn over it.
            sourceBlend: CustomMaterial.One
            destinationBlend: CustomMaterial.Zero
            depthDrawMode: Material.AlwaysDepthDraw
            property color tint: ray.color
            property real rim: part.rim
            property real spread: part.spread
            property vector3d eye: ray.eye ? ray.eye.scenePosition : Qt.vector3d(0, 0, 0)
            // The cover is at 1e-6, the screen at 5e-7, its frame at 2.5e-7
            property real depth: ray.over === "screen" ? 2.5e-7 : ray.over === "room" ? 7.5e-7 : 0
            property color coverColor: ray.coverColor
            property real fade: ray.over !== "" ? Math.max(0, Math.min(1, ray.fade)) : 0
            vertexShader: "hand_ray.vert"
            fragmentShader: "hand_ray.frag"
        }
    }
    Part {
        source: "#Cylinder"
        eulerRotation.x: -90
        z: -ray.reach / 2
        scale: Qt.vector3d(0.003, ray.reach / 100, 0.003)
        spread: ray._spread
    }
    Part {
        source: "#Sphere"
        visible: ray.meets
        z: -ray.reach
        scale: Qt.vector3d(ray._dot / 100, ray._dot / 100, ray._dot / 100)
        rim: 1
    }
}
