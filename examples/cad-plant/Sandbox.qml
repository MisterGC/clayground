// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief A plant of 6,000 parts at real size: walk through it and point at a part to read its name
// @tags 3D, CAD, DXF, VR, Quest
// @category Examples

// The plant in a window. In a session, and with --xr, the headset shows the same
// scene, and its laser pointer names the parts.

import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Canvas3D
import Clayground.GameController

Item {
    id: root
    anchors.fill: parent
    focus: true

    property alias source: hall.source
    readonly property alias hall: hall
    readonly property alias view: view
    readonly property alias walker: walker
    // What the mouse is on, or null
    property var part: null

    function pointAt(x, y) { part = hall.plant.partAt(view, x, y) }

    Component.onCompleted: keys.forceActiveFocus()

    GameController {
        id: keys
        layout: "full"
        focus: true
        Component.onCompleted: selectKeyboard({
            axisX: [Qt.Key_A, Qt.Key_D],
            axisY: [Qt.Key_S, Qt.Key_W],
            axisRightX: [Qt.Key_Q, Qt.Key_E],
            buttonA: Qt.Key_Space
        })
    }

    View3D {
        id: view
        anchors.fill: parent
        camera: head
        environment: SceneEnvironment {
            clearColor: "#1b2030"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        Node {
            id: viewer
            // Before the plant, where a way leads into it
            position: Qt.vector3d(-900, 0, 2700)
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
                clipNear: 5
                clipFar: 10000
                fieldOfView: 70
                // What is not in the picture is not drawn
                frustumCullingEnabled: true
            }
        }

        Locomotion3D {
            id: walker
            origin: viewer
            view: view
            walkSpeed: 2
            handPosition: headPosition.plus(Qt.vector3d(15, -45, -30))
            handRotation: Quaternion.fromEulerAngles(-20, 0, 0)
            moveStick: Qt.vector2d(keys.axisX, keys.axisY)
            turnStick: keys.axisRightX
            teleportAiming: keys.buttonAPressed
        }

        Hall {
            id: hall
            viewportSize: Qt.vector2d(view.width, view.height)
        }
    }

    HoverHandler { id: mouse }
    // The scene moves under a mouse that rests, too
    Timer {
        interval: 50; repeat: true; running: mouse.hovered
        onTriggered: root.pointAt(mouse.point.position.x, mouse.point.position.y)
        onRunningChanged: if (!running) root.part = null
    }

    Rectangle {
        visible: root.part !== null
        x: Math.min(mouse.point.position.x + 18, root.width - width - 8)
        y: Math.min(mouse.point.position.y + 18, root.height - height - 8)
        width: words.implicitWidth + 20
        height: words.implicitHeight + 14
        radius: 6
        color: "#e0161b26"
        Column {
            id: words
            x: 10; y: 7
            spacing: 2
            Text {
                objectName: "partName"
                text: hall.describe(root.part)[0]
                textFormat: Text.PlainText
                color: "white"
                font { pixelSize: 17; bold: true }
            }
            Text {
                objectName: "partMore"
                text: hall.describe(root.part)[1]
                textFormat: Text.PlainText
                color: "#c3cad6"
                font.pixelSize: 13
            }
        }
    }

    Rectangle {
        anchors { left: parent.left; top: parent.top; margins: 12 }
        width: Math.min(help.implicitWidth, root.width * 0.6) + 20
        height: help.height + 16
        radius: 6
        color: "#c0101420"
        Text {
            id: help
            objectName: "state"
            x: 10; y: 8
            width: parent.width - 20
            wrapMode: Text.Wrap
            color: "#e8e8e8"
            font.pixelSize: 13
            textFormat: Text.PlainText
            text: hall.state_ + "\n\n" + qsTr("Point at a part to read its name\nW A S D  walk, Q E  turn\nSpace  aim, let go to teleport")
        }
    }
}
