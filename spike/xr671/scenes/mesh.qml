// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671), question 6: one mesh of about 200,000 triangles (a
// sphere, TriMesh in trimesh.cpp), 80 cm across, 2 m in front at eye height,
// lit and shadowed, on a floor. Parameters: tris (default 200000), copies
// (meshes side by side, default 1).

import QtQuick
import QtQuick3D
import XrProbe

Node {
    id: scene
    property var rig
    readonly property int copies: Number(Probe.param("copies", "1"))
    property string status: "mesh tris=" + geo.actualTriangles + " copies=" + copies
                            + " total=" + (geo.actualTriangles * copies)

    TriMesh { id: geo; triangles: Number(Probe.param("tris", "200000")) }

    Model {
        source: "#Rectangle"
        eulerRotation.x: -90
        scale: Qt.vector3d(10, 10, 1)
        materials: PrincipledMaterial { baseColor: "#35415a"; roughness: 1 }
    }
    Repeater3D {
        model: scene.copies
        Model {
            required property int index
            geometry: geo
            position: Qt.vector3d((index - (scene.copies - 1) / 2) * 90, 140, -200)
            scale: Qt.vector3d(40, 40, 40)
            castsShadows: true
            materials: PrincipledMaterial { baseColor: "#c9b79c"; roughness: 0.6; metalness: 0.1 }
            NumberAnimation on eulerRotation.y { from: 0; to: 360; duration: 20000; loops: Animation.Infinite }
        }
    }
}
