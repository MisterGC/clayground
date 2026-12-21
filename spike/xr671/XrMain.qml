// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): the probe in an XrView. The scene comes from scenes/ or
// from --url; it gets a rig object with the view (for rayPick), the head, the
// origin, both hands and the sticks. STAGE space, App Nap off (run.sh) and
// locked shadow texels, as #698 found a VR scene needs.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr

XrView {
    id: xr
    referenceSpace: XrView.ReferenceSpaceStage

    onInitializeFailed: (errorString) => Probe.log("initializeFailed " + errorString)

    environment: SceneEnvironment {
        clearColor: "#1b2030"
        backgroundMode: SceneEnvironment.Color
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
    }

    readonly property real s: Probe.originScale
    xrOrigin: originNode
    XrOrigin {
        id: originNode
        scale: Qt.vector3d(xr.s, xr.s, xr.s)
        camera: headCam
        XrCamera {
            id: headCam
            // in scene units: a scaled origin does not scale the clip planes
            // (21 Dec: with origin scale 0.01 and clipNear 5, all nearer than
            // 5 m was cut); "clipScale" 0 keeps 5 / 10000 whatever the scale
            readonly property real k: Probe.param("clipScale", "1") === "1" ? xr.s : 1
            clipNear: 5 * k
            clipFar: 10000 * k
        }
        XrController {
            id: leftCtl
            controller: XrController.LeftController
            poseSpace: XrController.AimPose
            Model { source: "#Cube"; scale: Qt.vector3d(0.05, 0.05, 0.05)
                    materials: PrincipledMaterial { baseColor: "#3d7be0"; lighting: PrincipledMaterial.NoLighting } }
        }
        XrController {
            id: rightCtl
            controller: XrController.RightController
            poseSpace: XrController.AimPose
            Model { source: "#Cube"; scale: Qt.vector3d(0.05, 0.05, 0.05)
                    materials: PrincipledMaterial { baseColor: "#e0483d"; lighting: PrincipledMaterial.NoLighting } }
        }
        // the panel under the origin, so it keeps the origin's centimetres
        ProbeHud {
            id: hud
            stats: xr.renderStats
            sceneItem: loader.item
            extra: "head " + headCam.position.x.toFixed(0) + " " + headCam.position.y.toFixed(0) + " "
                   + headCam.position.z.toFixed(0) + " multiview " + xr.multiViewRenderingEnabled
            // the panel at about 2 m, a little left and low
            position: Qt.vector3d(-120, 100, -200)
            header: "On " + xr.runtimeInfo.runtimeName + " " + xr.runtimeInfo.runtimeVersion
                    + " with " + xr.runtimeInfo.graphicsApiName
                    + (xr.multiViewRenderingEnabled ? ", multiview" : ", no multiview")
        }
    }

    component Act: XrInputAction {}
    Act { id: leftX; controller: XrInputAction.LeftController; actionId: [XrInputAction.ThumbstickX] }
    Act { id: leftY; controller: XrInputAction.LeftController; actionId: [XrInputAction.ThumbstickY] }
    Act { id: rightX; controller: XrInputAction.RightController; actionId: [XrInputAction.ThumbstickX] }
    Act { id: rightY; controller: XrInputAction.RightController; actionId: [XrInputAction.ThumbstickY] }
    Act { id: btnA; controller: XrInputAction.RightController; actionId: [XrInputAction.Button1Pressed] }

    QtObject {
        id: rig
        readonly property var view: xr
        readonly property bool xr: true
        readonly property Node head: headCam
        readonly property Node origin: originNode
        readonly property Node leftHand: leftCtl
        readonly property Node rightHand: rightCtl
        readonly property vector2d moveStick: Qt.vector2d(leftX.value, leftY.value)
        readonly property real turnStick: rightX.value
        readonly property real aimStick: rightY.value
        readonly property bool buttonA: btnA.pressed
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

    Loader3D {
        id: loader
        source: Probe.url !== "" ? Probe.url : "scenes/" + Probe.scene + ".qml"
        onStatusChanged: {
            if (status === Loader3D.Ready) Probe.log("scene loaded " + source);
            if (status === Loader3D.Error) Probe.log("scene failed " + source);
        }
        onLoaded: item.rig = rig
    }

    Component.onCompleted: Probe.log("runtime " + xr.runtimeInfo.runtimeName + " "
                                     + xr.runtimeInfo.runtimeVersion + " api "
                                     + xr.runtimeInfo.graphicsApiName
                                     + " multiviewSupported " + xr.multiViewRenderingSupported)
}
