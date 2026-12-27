// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief Two people in VR headsets meet in one scene and see each other's head and hands
// @tags 3D, VR, Quest, Networking, Multiplayer
// @category Examples

// The meeting in a window: the other one for somebody in a headset, or two
// windows for a try without any. Moved with the keyboard; the hands go along
// and swing a little. With `madeUp` nobody is needed here at all.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.GameController
import "poses.js" as Poses

Item {
    id: root
    anchors.fill: parent
    focus: true

    property string start: ""
    property bool madeUp: false
    property bool againstMadeUp: false
    property bool boardWanted: true
    readonly property alias meeting: meeting
    readonly property alias walker: walker
    readonly property alias report: report

    Component.onCompleted: {
        keys.forceActiveFocus();
        if (start === "host") meeting.openRoom();
    }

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
        if (event.key !== Qt.Key_B) return;
        boardWanted = !boardWanted || meeting.stage !== "together";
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
            position: Poses.spots[0].p
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
                clipNear: 5
                clipFar: 5000
                fieldOfView: 70
            }
        }
        Locomotion3D {
            id: walker
            origin: viewer
            view: view
            walkSpeed: 1.0
            headRotation: Quaternion.fromEulerAngles(-8, 0, 0)
            handPosition: headPosition.plus(Qt.vector3d(20, -45, -35))
            handRotation: Quaternion.fromEulerAngles(-20, 0, 0)
            moveStick: Qt.vector2d(keys.axisX, keys.axisY)
            turnStick: keys.axisRightX
            teleportAiming: keys.buttonAPressed
        }

        Place {}

        Meeting {
            id: meeting
            ownBody: () => {
                const now = net.sessionTime;
                if (root.madeUp) return Poses.madeUp(now);
                const eyes = walker.headScenePosition();
                const turn = viewer.rotation;
                const hand = (side) => {
                    const swing = 4 * Math.sin(now / 400 + side);
                    return { p: eyes.plus(turn.times(Qt.vector3d(side * 20, -45 + swing, -35))),
                             q: turn.times(walker.handRotation) };
                };
                return { head: { p: eyes, q: turn.times(walker.headRotation) },
                         left: hand(-1), right: hand(1), leftSeen: true, rightSeen: true };
            }
            onPlaced: (point, yaw) => walker.placeHead(point, yaw)
            onStageChanged: root.boardWanted = stage !== "together"
        }
    }
    Report { id: report; meeting: meeting; againstMadeUp: root.againstMadeUp }
    AutoJoin { meeting: root.meeting; active: root.start === "join" }

    MeetBoard {
        anchors.centerIn: parent
        scale: Math.min(1, root.width / (width + 40), root.height / (height + 40))
        visible: root.boardWanted
        meeting: meeting
        onDone: root.boardWanted = false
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
            text: "W A S D  walk, Q E  turn\nSpace  aim, let go to teleport\nB  the board"
        }
    }
}
