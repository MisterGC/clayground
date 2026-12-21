// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): the probe's scenes in a window instead of a headset, one
// eye's picture (1512x1680, OXRSys's per-eye size, #698) with a Quest-like
// field of view, a head at 1.6 m. For numbers the XR path cannot give on the
// Mac: Qt's GPU time needs a window's swap chain, and an XrView has none
// (run.sh sets QSG_RHI_PROFILE=1 for the timestamps). --shot <png> saves the
// window after the "shotAt" parameter's seconds (default 3).

import QtQuick
import QtQuick3D

Window {
    id: win
    width: deskSize.width
    height: deskSize.height
    visible: true
    title: "xr_probe desk " + Probe.scene

    View3D {
        id: view
        anchors.fill: parent
        environment: SceneEnvironment {
            clearColor: "#1b2030"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        Node {
            id: originNode
            readonly property real s: Probe.originScale
            scale: Qt.vector3d(s, s, s)
            PerspectiveCamera {
                id: headCam
                y: Number(Probe.param("eye", "160"))
                eulerRotation.x: Number(Probe.param("pitch", "0"))
                fieldOfView: 96
                fieldOfViewOrientation: PerspectiveCamera.Vertical
                clipNear: 5
                clipFar: 10000
            }
        }

        QtObject {
            id: rig
            readonly property var view: view
            readonly property bool xr: false
            readonly property Node head: headCam
            readonly property Node origin: originNode
            readonly property Node leftHand: null
            readonly property Node rightHand: null
            readonly property vector2d moveStick: Qt.vector2d(0, 0)
            readonly property real turnStick: 0
            readonly property real aimStick: 0
            readonly property bool buttonA: false
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-60, -30, 0)
            castsShadow: true
            shadowFactor: 50
            shadowMapQuality: Light.ShadowMapQualityHigh
            shadowMapFar: 1500
            lockShadowmapTexels: true
            brightness: 1.1
        }
        DirectionalLight { eulerRotation: Qt.vector3d(-20, 150, 0); brightness: 0.4 }

        // something always moving, so the view renders every frame and the
        // numbers are per frame, not per change
        Model {
            source: "#Cube"
            position: Qt.vector3d(0, -500, 0)
            scale: Qt.vector3d(0.01, 0.01, 0.01)
            NumberAnimation on eulerRotation.y { from: 0; to: 360; duration: 4000; loops: Animation.Infinite }
        }

        Loader3D {
            id: loader
            source: Probe.url !== "" ? Probe.url : "scenes/" + Probe.scene + ".qml"
            onStatusChanged: {
                if (status === Loader3D.Ready) Probe.log("scene loaded " + source);
                if (status === Loader3D.Error) Probe.log("scene failed " + source);
            }
            onLoaded: item.rig = rig
        }

        ProbeHud {
            stats: view.renderStats
            sceneItem: loader.item
            showPanel: false
            extra: "size " + win.width + "x" + win.height
        }
    }

    Timer {
        running: Probe.shot !== ""
        interval: Number(Probe.param("shotAt", "3")) * 1000
        onTriggered: Probe.log("shot " + Probe.shot + " " + Probe.grab(win, Probe.shot))
    }
}
