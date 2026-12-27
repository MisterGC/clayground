// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A character controller of the 3D world reload sandboxes (#661). It does
// not walk on its own: the game teleports and turns it.

import QtQuick
import QtQuick3D
import QtQuick3D.Physics

CharacterController {
    property real width: 1
    property real depth: 1
    gravity: Qt.vector3d(0, 0, 0)
    collisionShapes: CapsuleShape { diameter: 1; height: 1 }
    Model {
        source: "#Cylinder"
        scale: Qt.vector3d(0.01, 0.02, 0.01)
        materials: PrincipledMaterial { baseColor: "#3c7dc5" }
    }
    Model {
        // the nose shows where it faces
        source: "#Cube"
        position: Qt.vector3d(0, 0.5, -0.6)
        scale: Qt.vector3d(0.003, 0.003, 0.003)
        materials: PrincipledMaterial { baseColor: "white" }
    }
}
