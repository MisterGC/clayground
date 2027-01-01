// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

// A type of its own, without a name: its parts go by what they are
Node {
    property color crown: "#2e7d32"
    Box3D { width: 0.3; height: 2; color: "#795548" }
    Model {
        source: "#Sphere"
        y: 2.5
        scale: Qt.vector3d(0.02, 0.02, 0.02)
        materials: PrincipledMaterial { baseColor: crown }
    }
}
