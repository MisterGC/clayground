// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief An exhibition hall to walk through in a VR headset or a window
// @tags 3D, VR, Quest, Locomotion, Instancing
// @category Examples

// The hall in a window: the same scene and the same movement as Headset.qml, fed
// from the keyboard.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.GameController
import "sizes.js" as Sizes

Item {
    id: root
    anchors.fill: parent
    focus: true

    property alias walker: walker
    property alias hall: hall
    property alias view: view
    property int at: -1

    Component.onCompleted: {
        walker.placeHead(Qt.vector3d(0, 0, 800), 0);
        keys.forceActiveFocus();
    }
    GameController {
        id: keys
        layout: "full"
        focus: true
        Component.onCompleted: selectKeyboard({ axisX: [Qt.Key_A, Qt.Key_D], axisY: [Qt.Key_S, Qt.Key_W],
                                                axisRightX: [Qt.Key_Q, Qt.Key_E], buttonA: Qt.Key_Space })
    }
    Keys.onPressed: (event) => {
        if (event.key !== Qt.Key_N) return;
        at = (at + 1) % Sizes.exhibits.length;
        hall.visit(walker, at);
        event.accepted = true;
    }

    View3D {
        id: view
        anchors.fill: parent
        camera: head
        environment: SceneEnvironment {
            clearColor: hall.sky
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
            // A tool may show this scene in a headset, see Hall.qml
            tonemapMode: hall.linear ? SceneEnvironment.TonemapModeNone : SceneEnvironment.TonemapModeLinear
        }
        Node {
            id: viewer
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
                clipNear: 5; clipFar: 5000
                fieldOfView: 70
            }
        }
        Locomotion3D {
            id: walker
            origin: viewer
            view: view
            headRotation: Quaternion.fromEulerAngles(-4, 0, 0)
            handPosition: headPosition.plus(Qt.vector3d(15, -45, -30))
            handRotation: Quaternion.fromEulerAngles(-16, 0, 0)
            moveStick: Qt.vector2d(keys.axisX, keys.axisY)
            turnStick: keys.axisRightX
            teleportAiming: keys.buttonAPressed
        }
        DirectionalLight { eulerRotation: Qt.vector3d(-50, 30, 0); ambientColor: "#808890" }    // for the controllers
        Hall { id: hall }
    }

    Text {
        x: 12; y: 10
        color: "#303840"
        font.pixelSize: 14
        text: "W A S D  walk, Q E  turn, Space  aim, let go to teleport, N  the next exhibit"
    }
}
