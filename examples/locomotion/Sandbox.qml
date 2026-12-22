// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief Walk, turn and teleport through a small room, the way a VR viewer moves
// @tags 3D, Locomotion, VR, Comfort, GameController
// @category Examples

// The desktop stand-in for a headset: Locomotion3D moves the room node that
// carries the camera, from keyboard or gamepad values. The head stays at a
// fixed place in the room and the "hand" points a little down from the eyes,
// so the teleport arc lands a few metres ahead. One unit is one centimetre.
// While walking or turning smoothly, ComfortVignette3D covers the edge of the
// view, the way a VR app keeps motion sickness down.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.GameController

Item {
    id: root
    anchors.fill: parent
    focus: true

    // Sitting down drops the head to this height; seated mode lifts it back.
    property bool sitting: false
    property real handPitch: -20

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
        switch (event.key) {
        case Qt.Key_T:
            walker.turnMode = walker.turnMode === "step" ? "smooth" : "step"; break;
        case Qt.Key_G:
            walker.turnStep = walker.turnStep === 30 ? 45 : walker.turnStep === 45 ? 90 : 30; break;
        case Qt.Key_C:
            root.sitting = !root.sitting; break;
        case Qt.Key_V:
            walker.calibrateSeated();
            walker.seated = !walker.seated; break;
        case Qt.Key_R:
            root.handPitch = Math.min(0, root.handPitch + 5); break;
        case Qt.Key_F:
            root.handPitch = Math.max(-80, root.handPitch - 5); break;
        case Qt.Key_N: {
            const s = ["off", "low", "medium", "high"];
            vignette.strength = s[(s.indexOf(vignette.strength) + 1) % s.length]; break;
        }
        case Qt.Key_L:
            vignette.look = vignette.look === "black" ? "grid" : "black"; break;
        default:
            return;
        }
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
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-60, -30, 0)
            castsShadow: true
            shadowFactor: 60
            brightness: 1.2
        }
        DirectionalLight {
            eulerRotation: Qt.vector3d(-20, 150, 0)
            brightness: 0.4
        }

        // ---------------------------------------------------- the viewer

        Node {
            id: room
            position: Qt.vector3d(0, 0, 300)
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
                clipNear: 5
                clipFar: 5000
                fieldOfView: 70
                ComfortVignette3D {
                    id: vignette
                    locomotion: walker
                }
            }
        }

        Locomotion3D {
            id: walker
            origin: room
            view: view
            headPosition: Qt.vector3d(0, (root.sitting ? 1.15 : 1.6) * unitsPerMeter, 0)
            headRotation: Quaternion.fromEulerAngles(-8, 0, 0)
            handPosition: headPosition.plus(Qt.vector3d(15, -45, -30))
            handRotation: Quaternion.fromEulerAngles(root.handPitch, 0, 0)
            moveStick: Qt.vector2d(root.clamp1(keys.axisX + pad.axisX),
                                   root.clamp1(keys.axisY + pad.axisY))
            turnStick: root.clamp1(keys.axisRightX + pad.axisRightX)
            teleportAiming: keys.buttonAPressed || pad.buttonAPressed ||
                            pad.axisRightY > 0.7
        }

        // ---------------------------------------------------- the room, 8 m x 8 m

        component Block: Box3D {
            pickable: true
            useToonShading: true
            showEdges: true
            edgeColorFactor: 0.6
        }

        Block {   // floor, its top at y = 0
            y: -2
            width: 800; depth: 800; height: 2
            color: "#3a4a63"
            showEdges: false
        }
        // floor tiles, for a sense of motion; not pickable, the floor answers
        Repeater3D {
            model: 64
            Model {
                required property int index
                source: "#Rectangle"
                visible: (index + Math.floor(index / 8)) % 2 === 0
                eulerRotation.x: -90
                position: Qt.vector3d(-350 + (index % 8) * 100, 0.2,
                                      -350 + Math.floor(index / 8) * 100)
                materials: PrincipledMaterial { baseColor: "#45587a"; roughness: 1 }
            }
        }

        Block { z: -400; width: 800; height: 250; depth: 20; color: "#c9b79c" }
        Block { z:  400; width: 800; height: 250; depth: 20; color: "#c9b79c" }
        Block { x: -400; width: 20; height: 250; depth: 800; color: "#b8a68b" }
        Block { x:  400; width: 20; height: 250; depth: 800; color: "#b8a68b" }

        // a platform you can teleport onto; at 40 cm too high to walk onto
        Block { x: 220; z: -220; width: 150; height: 40; depth: 150; color: "#5fb38a" }
        // a ramp too steep to land or walk on (30 degrees, the limit is 25)
        Block {
            x: -220; y: 30; z: -180
            width: 220; height: 10; depth: 160
            eulerRotation.z: 30
            color: "#d8705a"
        }
        // pillars to walk around
        Block { x: 170; z: 60; width: 40; height: 250; depth: 40; color: "#8c7fd0" }
        Block { x: -170; z: 0; width: 40; height: 250; depth: 40; color: "#8c7fd0" }
    }

    // The teleport fade
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: walker.fade
    }

    // ---------------------------------------------------- help and state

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
            font.family: Qt.platform.os === "osx" ? "Menlo" :
                         Qt.platform.os === "windows" ? "Consolas" : "DejaVu Sans Mono"
            text: "W A S D   walk        (left stick)\n" +
                  "Q E       turn        (right stick sideways)\n" +
                  "Space     aim, release to teleport  (A, right stick up)\n" +
                  "R F       aim farther / nearer\n" +
                  "T         turn: " + walker.turnMode +
                      (walker.turnMode === "step" ? " " + walker.turnStep + "°  (G changes)" : "") + "\n" +
                  "C         " + (root.sitting ? "sitting" : "standing") + "\n" +
                  "V         seated mode: " + (walker.seated ? "on, lift " +
                      walker.seatedLift.toFixed(2) + " m" : "off") + "\n" +
                  "N         narrowing: " + vignette.strength + "\n" +
                  "L         look: " + vignette.look + "\n" +
                  "eyes      " + (walker.headScenePosition().y / 100).toFixed(2) + " m" +
                      (walker.walking ? "   walking" : "") +
                      (walker.teleportAiming ? (walker.targetValid ? "   target ok" : "   no target") : "")
        }
    }
}
