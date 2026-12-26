// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

/*!
    \internal
    The ray XrScene draws from a hand, and the dot where it meets something.
    How far it goes is for whoever owns it to say, once a frame.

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

    visible: on && from.visible
    position: from.scenePosition
    rotation: from.sceneRotation

    component Part: Model {
        castsShadows: false
        receivesShadows: false
        materials: PrincipledMaterial {
            baseColor: "#e8f0ff"
            lighting: PrincipledMaterial.NoLighting
        }
    }
    Part {
        source: "#Cylinder"
        eulerRotation.x: -90
        z: -ray.reach / 2
        scale: Qt.vector3d(0.003, ray.reach / 100, 0.003)
    }
    Part {
        source: "#Sphere"
        visible: ray.meets
        z: -ray.reach
        scale: Qt.vector3d(0.014, 0.014, 0.014)
    }
}
