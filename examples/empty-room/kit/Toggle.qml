// (c) Clayground Contributors - MIT License, see "LICENSE" file

// A switch with a lever: every pull turns `on` around. It stands on its place,
// its front is +z.

import QtQuick
import QtQuick3D

Handle {
    id: toggle

    property bool on: false
    property string text: ""
    property real size: 12              // across, in centimetres
    property color color: "#2f9e62"     // while it is on

    onTaken: on = !on

    Model {
        source: "#Cube"
        y: toggle.size * 0.2
        scale: Qt.vector3d(1.6, 0.4, 1).times(toggle.size / 100)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#4a5563"; roughness: 0.7 }
    }
    Node {
        y: toggle.size * 0.35
        eulerRotation.z: toggle.on ? -35 : 35
        Behavior on eulerRotation.z { NumberAnimation { duration: 90 } }
        Model {
            source: "#Cylinder"
            y: toggle.size * 0.45
            scale: Qt.vector3d(0.25, 0.9, 0.25).times(toggle.size / 100)
            pickable: true
            materials: PrincipledMaterial { baseColor: "#c4ccd6"; roughness: 0.4 }
        }
        Model {
            source: "#Sphere"
            y: toggle.size * 0.95
            scale: Qt.vector3d(0.45, 0.45, 0.45).times(toggle.size / 100)
            pickable: true
            materials: PrincipledMaterial { baseColor: toggle.on ? toggle.color : "#8a94a1"; roughness: 0.4 }
        }
    }
    Sign { y: toggle.size * 1.9; size: toggle.size * 0.5; text: toggle.text }
}
