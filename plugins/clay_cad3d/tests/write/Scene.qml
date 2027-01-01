// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import Clayground.Cad
import Clayground.Cad3d
import Clayground.Canvas3D

// One of everything a scene is built of (#857)
Item {
    id: root
    width: 400
    height: 300
    property alias view: _view
    property alias house: _house
    property alias plant: _plant
    property url plantFile
    property url meshFile

    function save(file, options) { return CadWriter.save(_view, file, options || {}) }
    function savePart(part, file, options) { return CadWriter.save(part, file, options || {}) }

    View3D {
        id: _view
        anchors.fill: parent

        PerspectiveCamera {
            z: 20
            Box3D { objectName: "Goes with the eye" }
        }
        DirectionalLight {}

        Node {
            id: _house
            objectName: "House"
            x: 10
            eulerRotation.y: 90
            CadPart.layer: "Walls"

            Box3D { objectName: "Wall"; width: 4; height: 3; depth: 0.2; color: "#ff0000" }
            Box3D { objectName: "Wall"; width: 6; height: 3; depth: 0.2; z: 2; color: "#00ff00" }
            Box3D {
                objectName: "Roof"
                y: 3; width: 6; height: 1; depth: 5
                color: "#123456"
                CadPart.layer: "Roof"
            }
        }

        // The same thing many times, in two colours
        Repeater3D {
            model: 10
            Box3D {
                objectName: "Fence post"
                required property int index
                x: index; z: -5
                width: 0.1; height: 1
                color: index % 2 ? "#808080" : "#ffffff"
            }
        }
        Tree { z: -8 }
        Tree { z: -8; x: 4; scale: Qt.vector3d(2, 2, 2) }

        Poly3D {
            objectName: "Pond"
            vertices: [Qt.vector2d(0, 0), Qt.vector2d(4, 0), Qt.vector2d(4, 3), Qt.vector2d(0, 3)]
            holes: [[Qt.vector2d(1, 1), Qt.vector2d(2, 1), Qt.vector2d(2, 2), Qt.vector2d(1, 2)]]
            color: "#0000ff"
            z: 5
        }
        Poly3D {
            objectName: "Plinth"
            vertices: [Qt.vector2d(0, 0), Qt.vector2d(2, 0), Qt.vector2d(0, 2)]
            extrude: 0.5
            color: "#ffff00"
            x: -5
        }
        Limb3D {
            objectName: "Arm"
            points: [Qt.vector3d(0, 0, 0), Qt.vector3d(0, 1, 0), Qt.vector3d(0, 2, 0)]
            radii: [0.1, 0.1, 0.1]
            color: "#ff00ff"
            x: -8
        }
        Line3D {
            objectName: "Cable"
            coords: [Qt.vector3d(0, 0, 0), Qt.vector3d(1, 2, 0), Qt.vector3d(2, 0, 3)]
            color: "#00ffff"
            width: 0.02
        }
        LineBatch3D {
            lines: [
                { points: [Qt.vector3d(0, 0, 0), Qt.vector3d(5, 0, 0)], color: "#ff0000", width: 2 },
                { points: [Qt.vector3d(0, 0, 1), Qt.vector3d(5, 0, 1), Qt.vector3d(5, 0, 2),
                           Qt.vector3d(0, 0, 1)], color: "#00ff00", width: 2 }
            ]
        }
        BoxLine3D {
            objectName: "Thick line"
            positions: [Qt.vector3d(0, 1, 0), Qt.vector3d(0, 1, 4)]
            width: 0.1
            color: "#ff8000"
        }
        LabelBatch3D {
            objectName: "Signs"
            y: 1
            sizeMode: LabelBatch3D.World
            labels: [
                { position: Qt.vector3d(1, 2, 3), text: "Pumpe {1}", color: "#ff0000", size: 1 },
                { position: Qt.vector3d(4, 2, 3), text: "Kühlung\nAus", color: "#ffffff", size: 2 }
            ]
        }
        Label3D {
            objectName: "Caption"
            text: "North"
            anchorPosition: Qt.vector3d(-3, 1, -4)
            labelOffset: Qt.vector3d(0, 1, 0)
        }

        // Qt's own
        Model {
            objectName: "Drum"
            source: "#Cylinder"
            scale: Qt.vector3d(0.01, 0.02, 0.01)
            position: Qt.vector3d(20, 1, 0)
            eulerRotation: Qt.vector3d(0, 0, 90)
            materials: DefaultMaterial { diffuseColor: "#00aa00" }
        }
        Model {
            source: "#Cube"
            x: 22
            materials: PrincipledMaterial { baseColor: "#aa0000" }
            scale: Qt.vector3d(0.01, 0.01, 0.01)
        }
        Model {
            objectName: "Bolts"
            source: "#Cube"
            x: 100
            scale: Qt.vector3d(0.001, 0.001, 0.001)
            materials: PrincipledMaterial { baseColor: "#ffffff" }
            instancing: InstanceList {
                instances: [
                    InstanceListEntry { position: Qt.vector3d(-20, 0, 0); color: "#ff0000" },
                    InstanceListEntry { position: Qt.vector3d(-20, 0, 1); color: "#808080"; eulerRotation: Qt.vector3d(0, 45, 0) },
                    InstanceListEntry { position: Qt.vector3d(-20, 0, 2); color: "#0000ff"; scale: Qt.vector3d(2, 2, 2) }
                ]
            }
        }
        DynamicVoxelMap {
            objectName: "Voxels"
            x: 30
            voxelSize: 0.5
            voxelCountX: 2; voxelCountY: 2; voxelCountZ: 2
            showEdges: false
            Component.onCompleted: {
                set(0, 0, 0, "#ff0000")
                set(1, 1, 1, "#00ff00")
            }
        }
        // With a shader of its own, whose colour is called as its author likes
        Model {
            objectName: "Shaded"
            source: "#Cube"
            position: Qt.vector3d(27, 0, 0)
            scale: Qt.vector3d(0.01, 0.01, 0.01)
            materials: CustomMaterial { property color edgeTint: "#000000"; property real shine: 1; property color tint: "#336699" }
        }
        Model {
            objectName: "Colourless"
            source: "#Cube"
            position: Qt.vector3d(29, 0, 0)
            scale: Qt.vector3d(0.01, 0.01, 0.01)
            materials: CustomMaterial { property real shine: 1 }
        }
        // From a file of Qt's asset importer
        Model {
            source: root.meshFile
            position: Qt.vector3d(25, 0, 0)
            scale: Qt.vector3d(0.01, 0.01, 0.01)
            materials: PrincipledMaterial { baseColor: "#112233" }
        }
        StaticVoxelMap {
            id: _rock
            objectName: "Rock"
            x: 35
            voxelSize: 1
            voxelCountX: 2; voxelCountY: 1; voxelCountZ: 1
            showEdges: false
            Component.onCompleted: {
                set(0, 0, 0, "#ff0000")
                set(1, 0, 0, "#0000ff")
            }
        }
        // A text along a line, twice, and a line between two things
        LineBatch3D {
            id: _road
            objectName: "Road"
            widthUnits: LineBatch3D.World
            lines: [{ points: [Qt.vector3d(0, 0, 20), Qt.vector3d(0, 0, 10)], color: "#444444", width: 1 }]
        }
        PathLabel3D {
            objectName: "Road name"
            lines: _road
            text: "Main Street"
            worldHeight: 0.5
            repeatEvery: 4
            at: 2
        }
        ConnectorLayer3D {
            objectName: "Links"
            color: "#ff8800"
            Connector3D { from: _from; to: _to }
            Connector3D { from: _from }
        }
        Node { id: _from; x: 40 }
        Node { id: _to; x: 42; y: 1 }

        // Stretched without being a part, with something turned in it
        Node {
            x: -20
            scale: Qt.vector3d(1, 1, 3)
            Box3D { objectName: "Skewed"; eulerRotation.y: 45 }
        }

        // What cannot be written, or is not to be seen
        Box3D { objectName: "Hidden"; visible: false }
        Model { objectName: "Gone"; source: "nowhere.mesh"; materials: PrincipledMaterial {} }
        Node { objectName: "Board"; Rectangle { width: 10; height: 10 } }
        Model { objectName: "Flat"; source: "#Cube"; scale: Qt.vector3d(1, 0, 1); materials: PrincipledMaterial {} }
        Node { objectName: "Nothing in it" }

        CadView3D {
            id: _plant
            x: 50
            file: CadFile { source: root.plantFile }
        }
    }
}
