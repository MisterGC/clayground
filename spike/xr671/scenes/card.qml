// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671), questions 1 and 2: a test card of clayground's 3D types,
// 1.5 to 3 m in front of the viewer. Each clayground shape has a plain Qt
// marker (a small white sphere, Qt's own material, known to be right for two
// eyes) at a point it must touch: a line's ends, a label's anchor, a box's
// and a polygon's corner, a voxel block's corner. If a shader is right for
// only one eye, the other eye sees the shape beside its markers, and with
// both eyes the shape looks doubled or at another depth than the markers.
//
// Row 1 (y 150): LineBatch3D, Pixel width, Billboard; LineBatch3D, World
//                width, Billboard; LineBatch3D, World width, Flat.
// Row 2 (y 100): LabelBatch3D Screen size; LabelBatch3D World size.
// Row 3 (y 50):  Box3D with edges; Poly3D; StaticVoxelMap.
// Far (z -600):  one line, one label, one box at 6 m for depth, above the backdrop.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    id: card
    property var rig
    property string status: "card"

    // the per-eye picture size, for the Pixel and Screen modes; an XrView
    // has no width of its own to bind (OXRSys renders 1512x1680 per eye)
    readonly property vector2d eye: rig && !rig.xr ? Qt.vector2d(rig.view.width, rig.view.height)
                                                   : Qt.vector2d(1512, 1680)

    component Marker: Model {
        source: "#Sphere"
        scale: Qt.vector3d(0.03, 0.03, 0.03)   // 3 cm
        materials: PrincipledMaterial { baseColor: "white"; lighting: PrincipledMaterial.NoLighting }
    }
    // a backdrop so the eyes have something to fuse
    Model {
        source: "#Rectangle"
        position: Qt.vector3d(0, 100, -320)
        scale: Qt.vector3d(3.2, 1.6, 1)
        materials: PrincipledMaterial { baseColor: "#2a3348"; roughness: 1 }
    }
    Model {   // floor
        source: "#Rectangle"
        eulerRotation.x: -90
        scale: Qt.vector3d(10, 10, 1)
        materials: PrincipledMaterial { baseColor: "#35415a"; roughness: 1 }
    }

    // ---- row 1: lines, each a zig-zag between markers
    function zig(x0) {
        return [Qt.vector3d(x0, 130, -150), Qt.vector3d(x0 + 20, 170, -170),
                Qt.vector3d(x0 + 40, 130, -190), Qt.vector3d(x0 + 60, 170, -210)];
    }
    readonly property var zigA: zig(-130)
    readonly property var zigB: zig(-30)
    readonly property var zigC: zig(70)
    LineBatch3D {
        viewportSize: card.eye
        widthUnits: LineBatch3D.Pixel
        lines: [{ points: card.zigA, color: "#00d9ff", width: 4, styleId: 0 }]
    }
    LineBatch3D {
        viewportSize: card.eye
        widthUnits: LineBatch3D.World
        lines: [{ points: card.zigB, color: "#ffcc33", width: 1.0, styleId: 0 }]
    }
    LineBatch3D {
        viewportSize: card.eye
        widthUnits: LineBatch3D.World
        orientation: LineBatch3D.Flat
        lines: [{ points: card.zigC, color: "#ff3366", width: 1.0, styleId: 0 }]
    }
    Repeater3D { model: card.zigA; Marker { required property var modelData; position: modelData } }
    Repeater3D { model: card.zigB; Marker { required property var modelData; position: modelData } }
    Repeater3D { model: card.zigC; Marker { required property var modelData; position: modelData } }

    // ---- row 2: labels, anchored at markers
    readonly property var anchorsScreen: [Qt.vector3d(-120, 100, -160), Qt.vector3d(-60, 100, -200)]
    readonly property var anchorsWorld: [Qt.vector3d(30, 100, -160), Qt.vector3d(90, 100, -200)]
    LabelBatch3D {
        viewportSize: card.eye
        sizeMode: LabelBatch3D.Screen
        // setLabels, not a labels list: a declarative list draws nothing
        // (seen 21 Dec, also with clayground's own build)
        Component.onCompleted: setLabels([
            { position: card.anchorsScreen[0], text: "SCREEN 1.6m", color: "#00d9ff", size: 22 },
            { position: card.anchorsScreen[1], text: "SCREEN 2.0m", color: "#00d9ff", size: 22 }
        ])
    }
    LabelBatch3D {
        viewportSize: card.eye
        sizeMode: LabelBatch3D.World
        Component.onCompleted: setLabels([
            { position: card.anchorsWorld[0], text: "WORLD 1.6m", color: "#ffcc33", size: 6 },
            { position: card.anchorsWorld[1], text: "WORLD 2.0m", color: "#ffcc33", size: 6 }
        ])
    }
    Repeater3D { model: card.anchorsScreen.concat(card.anchorsWorld)
                 Marker { required property var modelData; position: modelData } }

    // ---- row 3: Box3D, Poly3D, voxels; markers at corners
    Box3D {
        position: Qt.vector3d(-110, 40, -170)   // bottom centre
        width: 30; height: 30; depth: 30
        color: "#5fb38a"
        showEdges: true
        useToonShading: true
    }
    Marker { position: Qt.vector3d(-125, 70, -155) }   // top front left corner
    Marker { position: Qt.vector3d(-95, 40, -185) }    // bottom back right corner

    Poly3D {
        position: Qt.vector3d(-20, 40, -170)
        plane: Poly3D.XY
        vertices: [Qt.vector2d(-20, 0), Qt.vector2d(20, 0), Qt.vector2d(20, 30),
                   Qt.vector2d(0, 15), Qt.vector2d(-20, 30)]
        color: "#d8705a"
    }
    Marker { position: Qt.vector3d(-40, 40, -170) }
    Marker { position: Qt.vector3d(0, 70, -170) }
    Marker { position: Qt.vector3d(-20, 55, -170) }

    StaticVoxelMap {
        position: Qt.vector3d(65, 40, -170)   // centred in x and z, bottom at y
        voxelCountX: 10; voxelCountY: 10; voxelCountZ: 10
        voxelSize: 3
        showEdges: true
        useToonShading: true
        Component.onCompleted: fill([
            { sphere: { pos: Qt.vector3d(5, 5, 5), radius: 5, colors: ["#8c7fd0", "#b0a4f0"] } },
            ["box", [0, 0, 0, 10, 1, 10, "#6a5fb0"]]
        ])
    }
    Marker { position: Qt.vector3d(50, 40, -185) }
    Marker { position: Qt.vector3d(80, 40, -155) }

    // ---- far: 6 m
    LineBatch3D {
        viewportSize: card.eye
        widthUnits: LineBatch3D.Pixel
        lines: [{ points: [Qt.vector3d(-100, 260, -600), Qt.vector3d(100, 320, -600)],
                  color: "#00d9ff", width: 4, styleId: 0 }]
    }
    Marker { position: Qt.vector3d(-100, 260, -600); scale: Qt.vector3d(0.08, 0.08, 0.08) }
    Marker { position: Qt.vector3d(100, 320, -600); scale: Qt.vector3d(0.08, 0.08, 0.08) }
    LabelBatch3D {
        viewportSize: card.eye
        sizeMode: LabelBatch3D.Screen
        Component.onCompleted: setLabels([{ position: Qt.vector3d(0, 340, -600), text: "6 m", color: "#ffffff", size: 22 }])
    }
    Marker { position: Qt.vector3d(0, 340, -600); scale: Qt.vector3d(0.08, 0.08, 0.08) }
    Box3D {
        position: Qt.vector3d(160, 200, -600)
        width: 60; height: 60; depth: 60
        color: "#c9b79c"; showEdges: true
    }
    Marker { position: Qt.vector3d(130, 260, -570); scale: Qt.vector3d(0.08, 0.08, 0.08) }
}
