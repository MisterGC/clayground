// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief An empty room in which an agent builds what you ask for
// @tags 3D, VR, Quest, Agent, Physics
// @category Examples

// The room in a window. In a headset the Dojo or Clayground Live moves what is
// in the View3D over, and their own movement takes the place of this one.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.Common
import Clayground.GameController

Item {
    id: root
    anchors.fill: parent
    focus: true

    property alias room: room
    property alias view: view
    property alias walker: walker

    // Where you look, in degrees: to the left, and up
    property real yaw: 0
    property real pitch: -6

    // Every change of the agent is a reload: you stay where you are
    SceneState {
        name: "viewer"
        save: () => {
            const head = walker.headScenePosition();
            return { x: head.x, z: head.z, turned: walker.origin.eulerRotation.y, yaw: root.yaw, pitch: root.pitch };
        }
        load: (was) => {
            root.yaw = was.yaw;
            root.pitch = was.pitch;
            walker.placeHead(Qt.vector3d(was.x, 0, was.z), was.turned + was.yaw);
        }
    }

    Component.onCompleted: keys.forceActiveFocus()
    GameController {
        id: keys
        layout: "full"
        focus: true
        Component.onCompleted: selectKeyboard({ axisX: [Qt.Key_A, Qt.Key_D], axisY: [Qt.Key_S, Qt.Key_W],
                                                axisRightX: [Qt.Key_Q, Qt.Key_E], buttonA: Qt.Key_Space })
    }

    View3D {
        id: view
        anchors.fill: parent
        camera: head
        environment: SceneEnvironment {
            clearColor: room.sky
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
            // Meta's simulator makes the colours lighter once more, see XrScene
            tonemapMode: room.headset && room.headset.encodesColors ? SceneEnvironment.TonemapModeNone
                                                                    : SceneEnvironment.TonemapModeLinear
        }
        Node {
            id: viewer
            position: Qt.vector3d(0, 0, 300)
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
                clipNear: 5; clipFar: 10000
                fieldOfView: 60
            }
        }
        Locomotion3D {
            id: walker
            origin: viewer
            view: view
            walkSpeed: 1.6
            headRotation: Quaternion.fromEulerAngles(root.pitch, root.yaw, 0)
            handPosition: headPosition.plus(Qt.vector3d(0, -45, 0))
            handRotation: Quaternion.fromEulerAngles(root.pitch - 10, root.yaw, 0)
            moveStick: Qt.vector2d(keys.axisX, keys.axisY)
            turnStick: keys.axisRightX
            teleportAiming: keys.buttonAPressed
        }
        Room { id: room; view: root.view }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        property point last
        function ray() {
            const near = view.mapTo3DScene(Qt.vector3d(mouseX, mouseY, 1));
            return { from: near, along: view.mapTo3DScene(Qt.vector3d(mouseX, mouseY, 100)).minus(near).normalized() };
        }
        onPressed: {
            last = Qt.point(mouseX, mouseY);
            const at = ray();
            room.hands.take("mouse", at.from, at.along);
            keys.forceActiveFocus();
        }
        onReleased: room.hands.letGo("mouse")
        onCanceled: room.hands.letGo("mouse")
        onPositionChanged: {
            if (!pressed) return;
            if (room.hands.holds("mouse")) {
                const at = ray();
                room.hands.move("mouse", at.from, at.along);
                return;
            }
            // Drag to look around, as if the picture were held
            root.yaw += (mouseX - last.x) * 0.15;
            root.pitch = Math.max(-80, Math.min(80, root.pitch + (mouseY - last.y) * 0.15));
            last = Qt.point(mouseX, mouseY);
        }
    }
    // Not only when the mouse moves: whoever walks points somewhere else, too
    Timer {
        interval: 100; repeat: true
        running: room.headset === null && mouse.containsMouse
        onRunningChanged: if (!running && room.headset === null) room.pointAtFloor(null)
        onTriggered: {
            const at = mouse.ray(), met = view.rayPick(at.from, at.along);
            room.pointAtFloor(met.objectHit === room.floor ? met.scenePosition : null, walker.headScenePosition());
        }
    }

    Text {
        x: 14; y: 12
        color: "#6b7684"
        font.pixelSize: 14
        text: "W A S D  walk, drag  look around, click or drag a handle to use it"
    }
}
