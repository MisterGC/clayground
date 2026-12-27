// (c) Clayground Contributors - MIT License, see "LICENSE" file

// Where the two meet: a floor of 8 m x 8 m with low walls, a table in the
// middle with a few things to point at, and a pillar of another colour in
// each corner, so that "the green one" is the same one for both. One unit is
// a centimetre, and the file names no view and no camera.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    DirectionalLight {
        eulerRotation: Qt.vector3d(-60, -30, 0)
        brightness: 1.2
        castsShadow: true
        shadowFactor: 60
        shadowMapQuality: Light.ShadowMapQualityHigh
        shadowMapFar: 1200
        lockShadowmapTexels: true
    }
    DirectionalLight {
        eulerRotation: Qt.vector3d(-20, 150, 0)
        brightness: 0.4
        ambientColor: "#303848"
    }

    component Solid: Box3D {
        pickable: true
        useToonShading: true
        showEdges: true
        edgeColorFactor: 0.6
    }

    Solid { y: -20; width: 800; height: 20; depth: 800; color: "#3a4a63"; showEdges: false }
    Repeater3D {
        model: 32
        Model {
            required property int index
            readonly property int row: Math.floor(index / 4)
            source: "#Rectangle"
            eulerRotation.x: -90
            position: Qt.vector3d(-350 + (index % 4) * 200 + (row % 2) * 100, 0.2, -350 + row * 100)
            castsShadows: false
            materials: PrincipledMaterial { baseColor: "#43557a"; roughness: 0.9 }
        }
    }

    Solid { z: -400; width: 820; height: 110; depth: 20; color: "#c9b79c" }
    Solid { z: 400; width: 820; height: 110; depth: 20; color: "#c9b79c" }
    Solid { x: -400; width: 20; height: 110; depth: 780; color: "#b8a68b" }
    Solid { x: 400; width: 20; height: 110; depth: 780; color: "#b8a68b" }

    Solid { x: -300; z: -300; width: 50; height: 250; depth: 50; color: "#d8705a" }
    Solid { x: 300; z: -300; width: 50; height: 250; depth: 50; color: "#5fb38a" }
    Solid { x: 300; z: 300; width: 50; height: 250; depth: 50; color: "#e8c04a" }
    Solid { x: -300; z: 300; width: 50; height: 250; depth: 50; color: "#8c7fd0" }

    // The table, and what lies on it
    Solid { width: 70; height: 80; depth: 70; color: "#8a6f58" }
    Solid { x: -18; y: 80; z: 10; width: 14; height: 14; depth: 14; color: "#e0483d" }
    Solid { x: 15; y: 80; z: 14; width: 10; height: 22; depth: 10; color: "#4a90d9" }
    Model {
        source: "#Sphere"
        position: Qt.vector3d(4, 88, -16)
        scale: Qt.vector3d(0.16, 0.16, 0.16)
        materials: PrincipledMaterial { baseColor: "#ffcc33"; roughness: 0.5 }
    }
}
