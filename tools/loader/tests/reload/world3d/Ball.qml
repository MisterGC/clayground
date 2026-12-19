// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A dynamic ball of the 3D world reload sandboxes (#661). The worlds have no
// gravity, so it flies straight at the speed it was given. Nothing in it is
// about reloads - the world keeps its state because it has a name.

import QtQuick
import QtQuick3D
import QtQuick3D.Physics

DynamicRigidBody {
    id: ball
    property real width: 1
    property real depth: 1
    property color color: "#c58b3c"
    gravityEnabled: false
    collisionShapes: SphereShape { diameter: 1 }
    Model {
        source: "#Sphere"
        scale: Qt.vector3d(0.01, 0.01, 0.01)
        materials: PrincipledMaterial { baseColor: ball.color }
    }
}
