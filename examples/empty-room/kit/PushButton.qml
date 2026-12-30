// (c) Clayground Contributors - MIT License, see "LICENSE" file

// A button on a small foot. It stands on its place, its front is +z.

import QtQuick
import QtQuick3D

Handle {
    id: button

    signal clicked()
    property color color: "#e0483d"
    property string text: ""
    property real size: 12              // across, in centimetres

    onTaken: clicked()

    Model {
        source: "#Cylinder"
        y: button.size * 0.15
        scale: Qt.vector3d(1.3, 0.3, 1.3).times(button.size / 100)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#4a5563"; roughness: 0.7 }
    }
    Model {
        source: "#Cylinder"
        y: button.size * (button.held ? 0.32 : 0.48)
        scale: Qt.vector3d(1, 0.4, 1).times(button.size / 100)
        pickable: true
        materials: PrincipledMaterial { baseColor: button.color; roughness: 0.4 }
        Behavior on y { NumberAnimation { duration: 60 } }
    }
    Sign { y: button.size * 1.5; size: button.size * 0.5; text: button.text }
}
