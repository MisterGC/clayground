// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief A CAD file to walk around in a VR headset at a scale you choose
// @tags 3D, VR, Quest, CAD, DXF
// @category Examples

// The CAD file in a window, for working on it without a headset: the same
// scene and the same movement as Headset.qml, fed from the keyboard.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.GameController

Item {
    id: root
    anchors.fill: parent
    focus: true

    property alias source: stage.source
    property alias yUp: stage.yUp

    readonly property alias walker: walker
    readonly property alias stage: stage
    readonly property alias view: view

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

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Up) stage.larger();
        else if (event.key === Qt.Key_Down) stage.smaller();
        else if (event.key === Qt.Key_R) stage.realSize();
        else if (event.key === Qt.Key_B) walker.placeHead(Qt.vector3d(0, 0, 150), 0);
        else return;
        event.accepted = true;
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
            position: Qt.vector3d(0, 0, 150)
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
                clipNear: 5
                clipFar: 10000
                fieldOfView: 70
                ComfortVignette3D {
                    locomotion: walker
                    strength: "high"
                    look: "grid"
                    fullSpeed: walker.walkSpeed
                    fade: walker.fade
                }
            }
        }

        Locomotion3D {
            id: walker
            origin: viewer
            castRay: (from, direction, length) => stage.castRay(view, from, direction, length)
            walkSpeed: 1.0
            headRotation: Quaternion.fromEulerAngles(-20, 0, 0)
            handPosition: headPosition.plus(Qt.vector3d(15, -45, -30))
            handRotation: Quaternion.fromEulerAngles(-20, 0, 0)
            moveStick: Qt.vector2d(keys.axisX, keys.axisY)
            turnStick: keys.axisRightX
            teleportAiming: keys.buttonAPressed
        }

        Stage {
            id: stage
            viewportSize: Qt.vector2d(view.width, view.height)
        }
    }

    Rectangle {
        anchors { left: parent.left; top: parent.top; margins: 12 }
        width: help.implicitWidth + 20
        height: help.implicitHeight + 16
        radius: 6
        color: "#c0101420"
        Text {
            id: help
            x: 10; y: 8
            color: "#e8e8e8"
            font.pixelSize: 13
            textFormat: Text.PlainText
            text: stage.info.join("\n")
                  + "\n\nUp, Down  larger, smaller\nR  real size, B  to the start"
                  + "\nW A S D  walk, Q E  turn\nSpace  aim, let go to teleport"
        }
    }
}
