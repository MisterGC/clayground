// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief A room to walk in a VR headset, and in a window with the keyboard
// @tags 3D, VR, Quest, Locomotion, Physics
// @category Examples

// The room in a window, for working on it without a headset: the same scene
// and the same movement as Headset.qml, fed from keyboard or gamepad.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.GameController
import Clayground.Xr

Item {
    id: root
    anchors.fill: parent
    focus: true

    property alias walker: walker
    property alias room: room
    property alias view: view
    property alias comfort: comfort
    property alias course: course
    property bool settingsOpen: false
    property bool marking: false

    // The same settings as in the headset, bound by hand: XrScene does this
    // for itself
    ComfortSettings { id: comfort }
    readonly property bool handsOff: settingsOpen || marking
    onHandsOffChanged: if (handsOff) walker.cancelTeleport()

    function startCourse() {
        if (course.running) { course.stop(); return; }
        walker.placeHead(Qt.vector3d(0, 0, 250), 0);
        room.dropAgain();
        board.ask(comfort.preset);
        course.start();
    }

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
    GameController {
        id: pad
        layout: "full"
        function pick() { if (numConnectedGamepads > 0) selectGamepad(0, true); }
        Component.onCompleted: pick()
        onNumConnectedGamepadsChanged: pick()
    }
    function clamp1(v) { return Math.max(-1, Math.min(1, v)); }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_X) room.dropAgain();
        else if (event.key === Qt.Key_M) settingsOpen = !settingsOpen;
        else if (event.key === Qt.Key_C && !handsOff) startCourse();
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
            position: Qt.vector3d(0, 0, 250)
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
                clipNear: 5
                clipFar: 5000
                fieldOfView: 70
                ComfortVignette3D {
                    locomotion: walker
                    strength: comfort.narrowing
                    // a window has no still screen
                    look: comfort.narrowingLook === "black" ? "black" : "grid"
                    fullSpeed: walker.walkSpeed
                    fade: walker.fade
                }
            }
        }

        Locomotion3D {
            id: walker
            origin: viewer
            view: view
            walkSpeed: 1.0
            headRotation: Quaternion.fromEulerAngles(-8, 0, 0)
            handPosition: headPosition.plus(Qt.vector3d(15, -45, -30))
            handRotation: Quaternion.fromEulerAngles(-20, 0, 0)
            moveStick: root.handsOff || comfort.movement === "teleport" ? Qt.vector2d(0, 0)
                     : Qt.vector2d(root.clamp1(keys.axisX + pad.axisX),
                                   root.clamp1(keys.axisY + pad.axisY))
            turnStick: root.handsOff ? 0 : root.clamp1(keys.axisRightX + pad.axisRightX)
            teleportAiming: !root.handsOff && comfort.movement !== "stick"
                            && (keys.buttonAPressed || pad.buttonAPressed)
            steering: comfort.steering
            turnMode: comfort.turning
            turnStep: comfort.turnAngle
            speedByStick: comfort.speedByStick
            seated: comfort.seated
            seatedLift: comfort.seatedLift
        }

        Room { id: room }
        Course { id: course; walker: walker; onFinished: root.marking = true }
    }

    ComfortPanel {
        anchors.centerIn: parent
        scale: Math.min(1, root.height / (height + 20))
        visible: root.settingsOpen
        settings: comfort
        locomotion: walker
        hint: qsTr("M opens and closes this.")
        onDone: root.settingsOpen = false
    }
    MarkBoard {
        id: board
        anchors.centerIn: parent
        visible: root.marking
        onDone: root.marking = false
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
            text: "W A S D  walk, Q E  turn\nSpace  aim, let go to teleport\nX  let things fall again"
                  + "\nM  comfort settings\nC  two-minute comfort check"
        }
    }
}
