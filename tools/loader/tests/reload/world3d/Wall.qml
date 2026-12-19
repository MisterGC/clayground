// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A static box of the 3D world reload sandboxes (#661): named, but its place
// is the code's, so a reload puts it back where the code says.

import QtQuick
import QtQuick3D
import QtQuick3D.Physics

StaticRigidBody {
    id: wall
    property real width: 2
    property real height: 2
    property real depth: 2
    collisionShapes: BoxShape { extents: Qt.vector3d(wall.width, wall.height, wall.depth) }
    Model {
        source: "#Cube"
        scale: Qt.vector3d(wall.width / 100, wall.height / 100, wall.depth / 100)
        materials: PrincipledMaterial { baseColor: "#445" }
    }
}
