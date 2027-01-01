// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief A CAD file in a 3D scene, with its layers and its scale
// @tags 3D, CAD, DXF
// @category Examples

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d
import Clayground.Canvas3D

// Shows pavilion.dxf, a drawing written for this example by
// make_pavilion.py: a list switches its layers on and off, a slider draws it
// at another size beside a figure 1.8 m tall. See the manual page
// "CAD Files" for what a file brings in and what it does not.
Item {
    id: root
    anchors.fill: parent

    readonly property color panelColor: "#e6161b26"
    readonly property color textColor: "#e8e8ec"
    readonly property color dimTextColor: "#9a9aa6"

    // The size the drawing is shown at, as a factor of its real size: its
    // unit says millimetres, so at 1 one world unit is one metre of it.
    property real scaleFactor: Math.pow(2, scaleSlider.value)

    // What tests/tst_cad_example.qml reaches from outside
    readonly property alias cadView: cad
    readonly property alias figure: figure
    readonly property alias layerList: layerList
    readonly property alias scaleSlider: scaleSlider
    readonly property alias notRead: notRead

    View3D {
        id: view
        anchors.fill: parent
        camera: orbit.camera

        environment: SceneEnvironment {
            clearColor: "#c9d6df"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-50, 35, 0)
            brightness: 1.1
        }
        DirectionalLight {
            eulerRotation: Qt.vector3d(-20, -140, 0)
            brightness: 0.45
        }
        // From below, so the underside of the roof is not black
        DirectionalLight {
            eulerRotation: Qt.vector3d(70, 0, 0)
            brightness: 0.25
        }

        Model {
            source: "#Rectangle"
            eulerRotation.x: -90
            scale: Qt.vector3d(4, 4, 1)
            y: -0.01
            materials: PrincipledMaterial { baseColor: "#b7c2a6"; roughness: 1 }
        }

        CadView3D {
            id: cad
            file: CadFile { id: drawing; source: "pavilion.dxf" }
            fileUnitsPerWorldUnit: (drawing.metersPerUnit > 0
                                    ? 1 / drawing.metersPerUnit : 1) / root.scaleFactor
            viewportSize: Qt.vector2d(view.width, view.height)
            // Framed once; after a change of scale the button frames again
            property bool framedOnce: false
            onReady: if (!framedOnce) { framedOnce = true; frame(orbit) }
        }

        // A figure 1.8 m tall, to judge the drawing's size by. It stands
        // 1 m in front of the pavilion's left corner, at (-1000, -1000) in
        // the file's millimetres, so it stays there at any scale: the file's
        // X is the scene's x, its Y points away from the viewer, and both
        // are relative to the file's centre.
        Box3D {
            id: figure
            x: (-1000 - drawing.origin.x) / cad.fileUnitsPerWorldUnit
            z: (drawing.origin.y + 1000) / cad.fileUnitsPerWorldUnit
            width: 0.45; depth: 0.3; height: 1.8
            color: "#e0703a"
        }

        OrbitCamera3D {
            id: orbit
            view: view
            yaw: 30
            pitch: 28
        }
    }

    Rectangle {
        id: panel
        anchors { left: parent.left; top: parent.top; margins: 12 }
        width: 270
        height: content.implicitHeight + 24
        radius: 6
        color: root.panelColor

        ColumnLayout {
            id: content
            anchors { fill: parent; margins: 12 }
            spacing: 6

            Label {
                text: drawing.source.toString().split("/").pop()
                color: root.textColor
                font.bold: true
                font.pixelSize: 15
            }
            Label {
                text: drawing.status === CadFile.Error
                      ? drawing.errorString
                      : drawing.status === CadFile.Loading
                      ? qsTr("Reading the drawing: %1 %").arg(Math.round(drawing.progress * 100))
                      : qsTr("%1 · %2 triangles · %3 line pieces")
                        .arg(drawing.unit).arg(drawing.triangleCount)
                        .arg(drawing.segmentCount)
                color: root.dimTextColor
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            Label { text: qsTr("Layers"); color: root.textColor; font.bold: true; Layout.topMargin: 6 }
            Repeater {
                id: layerList
                model: cad.layers
                // A layer the file switches off starts unchecked; one with
                // nothing read on it - layer "0", or texts only - says so.
                delegate: RowLayout {
                    id: layerRow
                    required property var modelData
                    property alias toggle: box
                    Layout.fillWidth: true
                    spacing: 6
                    CheckBox {
                        id: box
                        checked: layerRow.modelData.visible
                        onClicked: cad.setLayerVisible(layerRow.modelData.name, checked)
                    }
                    Rectangle {
                        width: 12; height: 12; radius: 2
                        color: layerRow.modelData.color
                    }
                    Label {
                        text: layerRow.modelData.name
                        color: root.textColor
                        Layout.fillWidth: true
                    }
                    Label {
                        readonly property var l: layerRow.modelData
                        text: l.triangles > 0 ? qsTr("%1 triangles").arg(l.triangles)
                            : l.polylines > 0 ? qsTr("%1 lines").arg(l.polylines)
                            : qsTr("nothing read")
                        color: root.dimTextColor
                    }
                }
            }

            Label { text: qsTr("Scale"); color: root.textColor; font.bold: true; Layout.topMargin: 6 }
            Slider {
                id: scaleSlider
                Layout.fillWidth: true
                from: -3; to: 3; stepSize: 0.5
                value: 0
            }
            Label {
                text: qsTr("%1 real size · %2 × %3 × %4 m in the scene")
                      .arg(root.scaleFactor >= 1 ? root.scaleFactor + " ×"
                                                 : "1/" + (1 / root.scaleFactor) + " of")
                      .arg(cad.worldSize.x.toFixed(1)).arg(cad.worldSize.z.toFixed(1))
                      .arg(cad.worldSize.y.toFixed(1))
                color: root.dimTextColor
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Frame the drawing")
                onClicked: cad.frame(orbit)
            }

            Label {
                text: qsTr("Not read")
                color: root.textColor
                font.bold: true
                Layout.topMargin: 6
                visible: notRead.text.length > 0
            }
            Label {
                id: notRead
                text: Object.keys(drawing.unknownEntities)
                      .map(k => k + " " + drawing.unknownEntities[k]).join(", ")
                color: root.dimTextColor
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                visible: text.length > 0
            }
        }
    }
}
