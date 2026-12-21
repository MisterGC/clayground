// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#698): the room of examples/locomotion, shown through an OpenXR
// runtime instead of a window. Locomotion3D moves the XrOrigin from the
// Quest sticks: left stick walks, right stick sideways turns, right stick
// forward aims a teleport and letting go jumps. A panel in the room shows
// the frame rate and what the controllers send; once a second the same goes
// to stdout as one "xrspike:" line, so a run leaves a record.
// Not the design of the VR plugin (#672): no teleport fade, no settings.
//
// It asks for the STAGE space. The floor Qt builds from STAGE (Qt's
// examples use it) ends at eye height with OXRSys: OXRSys moves its LOCAL
// space to the head when the headset connects and says so with an event Qt
// ignores (6.11.1 to dev), so the head sat at y = 0 (seen 20 Dec). Y on the
// left controller switches to that floor and back; setting the space again
// makes Qt build the floor anew.
//
// Changed after the first looks (21 Dec): 4x MSAA, as Qt's xr_input has
// (the edges of xr_simple stair-stepped without it); the narrowing at
// "high", the strongest ComfortVignette3D offers; and still shadows. With
// Qt's defaults the sun's shadow map is 256x256 over up to 50 m and fitted
// to the view anew each frame, so with a head that never stops moving the
// shadow edges crawl. Locked texels, 12 m and 1024x1024 keep them still.
//
// Two comfort switches for a comparison (21 Dec): X on the left controller
// switches the covered edge between black and a grid that stands still; B on
// the right one switches the walk between 1.4 and 1.0 m/s. The vignette's
// full speed follows the walk speed, so "high" still closes fully at 1.0.
//
// A on the right controller switches a monitor mode (21 Dec, the owner's
// idea: "like a monitor in front ... just for the walk"). While the left
// stick walks, the viewer stands still: Locomotion3D moves a stand-in node,
// a camera on it renders the room into a flat screen 1 m ahead, fixed where
// the head faced when the walk started, and the room around dims. When the
// stick lets go, the viewer jumps to where the stand-in got to, like a
// teleport without fade. Teleport, step turns and room-scale walking are
// unchanged; the narrowing is off while the mode is on (it would cover the
// screen).

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Canvas3D

XrView {
    id: xrView
    referenceSpace: XrView.ReferenceSpaceStage

    XrErrorDialog { id: err }
    onInitializeFailed: (errorString) => {
        console.log("xrspike: initializeFailed " + errorString);
        err.run("XRView", errorString);
    }

    environment: SceneEnvironment {
        clearColor: "#1b2030"
        backgroundMode: SceneEnvironment.Color
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
    }

    // ---------------------------------------------------- the viewer

    xrOrigin: room
    XrOrigin {
        id: room
        position: Qt.vector3d(0, 0, 300)
        camera: head

        XrCamera {
            id: head
            clipNear: 5
            clipFar: 5000
            ComfortVignette3D {
                id: vignette
                locomotion: walker
                strength: xrView.monitorMode ? "off" : "high"
                fullSpeed: walker.walkSpeed
            }
        }

        // the dimmed surround while the screen shows the walk; the screen is
        // at 1 m, inside this 1.5 m shell, so it stays bright
        Model {
            position: head.position
            source: "#Sphere"
            scale: Qt.vector3d(3, 3, 3)
            visible: xrView.monitoring
            materials: PrincipledMaterial {
                baseColor: "black"
                lighting: PrincipledMaterial.NoLighting
                cullMode: Material.NoCulling
                alphaMode: PrincipledMaterial.Blend
                opacity: 0.6
            }
        }

        XrController {
            id: leftHand
            controller: XrController.LeftController
            poseSpace: XrController.AimPose
            HandCube { color: "#3d7be0" }
        }
        XrController {
            id: rightHand
            controller: XrController.RightController
            poseSpace: XrController.AimPose
            HandCube { color: "#e0483d" }
        }
    }

    component HandCube: Model {
        property alias color: cubeMaterial.baseColor
        source: "#Cube"
        scale: Qt.vector3d(0.05, 0.05, 0.05)
        materials: PrincipledMaterial { id: cubeMaterial; lighting: PrincipledMaterial.NoLighting }
    }

    // ---------------------------------------------------- the controllers

    component Act: XrInputAction {}
    Act { id: leftX; controller: XrInputAction.LeftController; actionId: [XrInputAction.ThumbstickX] }
    Act { id: leftY; controller: XrInputAction.LeftController; actionId: [XrInputAction.ThumbstickY] }
    Act { id: rightX; controller: XrInputAction.RightController; actionId: [XrInputAction.ThumbstickX] }
    Act { id: rightY; controller: XrInputAction.RightController; actionId: [XrInputAction.ThumbstickY] }
    Act { id: leftTrigger; controller: XrInputAction.LeftController; actionId: [XrInputAction.TriggerPressed] }
    Act { id: rightTrigger; controller: XrInputAction.RightController; actionId: [XrInputAction.TriggerPressed] }
    Act { id: leftSqueeze; controller: XrInputAction.LeftController; actionId: [XrInputAction.SqueezePressed] }
    Act { id: rightSqueeze; controller: XrInputAction.RightController; actionId: [XrInputAction.SqueezePressed] }
    Act {
        id: buttonX
        controller: XrInputAction.LeftController
        actionId: [XrInputAction.Button1Pressed]
        onPressedChanged: if (pressed) {
            vignette.look = vignette.look === "grid" ? "black" : "grid";
            console.log("xrspike: look " + vignette.look);
        }
    }
    Act {
        id: buttonY
        controller: XrInputAction.LeftController
        actionId: [XrInputAction.Button2Pressed]
        onPressedChanged: if (pressed) {
            xrView.referenceSpace = xrView.referenceSpace === XrView.ReferenceSpaceStage
                    ? XrView.ReferenceSpaceLocalFloor : XrView.ReferenceSpaceStage;
            console.log("xrspike: reference space " + xrView.spaceName);
        }
    }
    Act {
        id: buttonA
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button1Pressed]
        onPressedChanged: if (pressed) {
            if (xrView.monitoring) xrView.stopMonitor();
            xrView.monitorMode = !xrView.monitorMode;
            console.log("xrspike: monitor " + (xrView.monitorMode ? "on" : "off"));
        }
    }
    Act {
        id: buttonB
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button2Pressed]
        onPressedChanged: if (pressed) {
            walker.walkSpeed = walker.walkSpeed > 1.2 ? 1.0 : 1.4;
            console.log("xrspike: walk " + walker.walkSpeed.toFixed(1));
        }
    }

    readonly property string buttons:
        (leftTrigger.pressed ? " LT" : "") + (leftSqueeze.pressed ? " LG" : "") +
        (buttonX.pressed ? " X" : "") + (buttonY.pressed ? " Y" : "") +
        (rightTrigger.pressed ? " RT" : "") + (rightSqueeze.pressed ? " RG" : "") +
        (buttonA.pressed ? " A" : "") + (buttonB.pressed ? " B" : "")
    onButtonsChanged: console.log("xrspike: buttons [" + buttons.trim() + "]")

    readonly property string spaceName:
        referenceSpace === XrView.ReferenceSpaceStage ? "stage" :
        referenceSpace === XrView.ReferenceSpaceLocalFloor ? "floor" : "other"

    function v3(v) { return "(" + v.x.toFixed(0) + " " + v.y.toFixed(0) + " " + v.z.toFixed(0) + ")"; }
    function st(x, y) { return "(" + x.toFixed(2) + " " + y.toFixed(2) + ")"; }

    readonly property string status:
        "fps " + (xrView.renderStats ? xrView.renderStats.fps : 0) +
        "  space " + xrView.spaceName +
        "  look " + vignette.look +
        "  walk " + walker.walkSpeed.toFixed(1) +
        "  monitor " + (monitorMode ? (monitoring ? "showing" : "on") : "off") +
        "  head " + v3(head.position) +
        "  left " + v3(leftHand.position) + " stick " + st(leftX.value, leftY.value) +
        "  right " + v3(rightHand.position) + " stick " + st(rightX.value, rightY.value) +
        "  buttons [" + buttons.trim() + "]" +
        (walker.walking ? "  walking" : "") + (walker.turning ? "  turning" : "") +
        (walker.teleportAiming ? (walker.targetValid ? "  target ok" : "  no target") : "")

    Timer {
        interval: 1000; running: true; repeat: true
        onTriggered: console.log("xrspike: " + xrView.status)
    }

    // ---------------------------------------------------- the monitor mode

    property bool monitorMode: false
    property bool monitoring: false
    readonly property bool stickWalks: Math.hypot(leftX.value, leftY.value) > walker.deadZone
    onStickWalksChanged: {
        if (!monitorMode) return;
        if (stickWalks) { monitorStop.stop(); startMonitor(); }
        else monitorStop.restart();
    }
    // a short grace, so a stick that wobbles through the dead zone does not jump
    Timer { id: monitorStop; interval: 150; onTriggered: if (!xrView.stickWalks) xrView.stopMonitor() }

    function startMonitor() {
        if (monitoring) return;
        stand.position = room.position;
        stand.rotation = room.rotation;
        const yaw = head.eulerRotation.y;
        monitorCam.eulerRotation = Qt.vector3d(0, yaw, 0);
        const sceneYaw = (room.eulerRotation.y + yaw) * Math.PI / 180;
        const eye = room.mapPositionToScene(head.position);
        screen.position = Qt.vector3d(eye.x - Math.sin(sceneYaw) * 100, eye.y,
                                      eye.z - Math.cos(sceneYaw) * 100);
        screen.eulerRotation = Qt.vector3d(0, room.eulerRotation.y + yaw, 0);
        monitoring = true;
    }
    function stopMonitor() {
        if (!monitoring) return;
        room.position = stand.position;
        room.rotation = stand.rotation;
        monitoring = false;
    }

    // the screen: fixed in the scene, never inside world (it shows world).
    // The View3D sits as a Qt Quick item directly under the node, the way the
    // panel's text does, at 1280x720 pixels scaled to 120x67.5 cm. Used as a
    // Texture.sourceItem instead it stayed white in the headset (21 Dec): an
    // inline source item is put into Qt XR's window hidden, and nothing there
    // renders the View3D's picture, which happens in the scene graph's
    // preprocess step. Items under a node are drawn by Qt Quick 3D's own
    // renderer, which runs that step.
    Node {
        id: screen
        visible: xrView.monitoring
        scale: Qt.vector3d(120 / 1280, 120 / 1280, 1)
        View3D {
            id: monitorView
            x: -640; y: -360
            width: 1280; height: 720
            importScene: world
            camera: monitorCam
            environment: SceneEnvironment {
                clearColor: "#1b2030"
                backgroundMode: SceneEnvironment.Color
                antialiasingMode: SceneEnvironment.MSAA
                antialiasingQuality: SceneEnvironment.High
            }
        }
    }

    // ---------------------------------------------------- the movement

    Locomotion3D {
        id: walker
        origin: xrView.monitoring ? stand : room
        view: xrView
        headPosition: head.position
        headRotation: head.rotation
        handPosition: rightHand.position
        handRotation: rightHand.rotation
        moveStick: Qt.vector2d(leftX.value, leftY.value)
        turnStick: rightX.value
        teleportAiming: rightY.value > 0.7
    }

    // everything the screen shows: the lights, the room, and the stand-in
    // that walks for the viewer in monitor mode (with the screen's camera)
    Node {
        id: world

        Node {
            id: stand
            PerspectiveCamera {
                id: monitorCam
                position: head.position
                fieldOfView: 45
                clipNear: 5
                clipFar: 5000
            }
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-60, -30, 0)
            castsShadow: true
            shadowFactor: 60
            shadowMapQuality: Light.ShadowMapQualityHigh
            shadowMapFar: 1200
            lockShadowmapTexels: true
            brightness: 1.2
        }
        DirectionalLight {
            eulerRotation: Qt.vector3d(-20, 150, 0)
            brightness: 0.4
        }

        // ---------------------------------------------------- the room, 8 m x 8 m (as examples/locomotion)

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

        Block { x: 220; z: -220; width: 150; height: 40; depth: 150; color: "#5fb38a" }
        Block {
            x: -220; y: 30; z: -180
            width: 220; height: 10; depth: 160
            eulerRotation.z: 30
            color: "#d8705a"
        }
        Block { x: 170; z: 60; width: 40; height: 250; depth: 40; color: "#8c7fd0" }
        Block { x: -170; z: 0; width: 40; height: 250; depth: 40; color: "#8c7fd0" }
    }   // world

    // ---------------------------------------------------- the panel

    Node {
        position: Qt.vector3d(-150, 190, -385)
        Rectangle {
            width: 300; height: 70
            color: "#c0101420"
            radius: 4
            Text {
                anchors.fill: parent
                anchors.margins: 6
                color: "#e8e8e8"
                font.pixelSize: 6
                wrapMode: Text.Wrap
                text: "On " + xrView.runtimeInfo.runtimeName + " " +
                      xrView.runtimeInfo.runtimeVersion + " with " +
                      xrView.runtimeInfo.graphicsApiName + "\n" +
                      xrView.status.split("  ").join("\n")
            }
        }
    }
}
