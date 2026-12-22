// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The CAD file in a headset. The movement is XrScene's own: walk for real,
// left stick walks, right stick turns and teleports. The buttons choose the
// scale, which is written above the left controller.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr

XrScene {
    id: scene

    property alias source: stage.source
    property alias yUp: stage.yUp

    startPosition: Qt.vector3d(0, 0, 150)
    locomotion.castRay: (from, direction, length) => stage.castRay(scene, from, direction, length)

    Stage {
        id: stage
        viewportSize: Qt.vector2d(scene.eyePixelSize.width, scene.eyePixelSize.height)
    }

    HandLabel {
        parent: scene.leftHand
        lines: stage.info.concat(["Y larger, X smaller", "A real size, B to the start"])
    }

    component Button: XrInputAction {
        id: button
        signal pushed()
        onPressedChanged: if (button.pressed) button.pushed()
    }
    Button {
        controller: XrInputAction.LeftController
        actionId: [XrInputAction.Button1Pressed]
        onPushed: stage.smaller()
    }
    Button {
        controller: XrInputAction.LeftController
        actionId: [XrInputAction.Button2Pressed]
        onPushed: stage.larger()
    }
    Button {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button1Pressed]
        onPushed: stage.realSize()
    }
    Button {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button2Pressed]
        onPushed: scene.recenter()
    }

    // Without a headset this app has nothing to show
    onInitializeFailed: Qt.exit(1)

    Timer {
        interval: 5000; repeat: true; running: scene.error === ""
        onTriggered: {
            const h = scene.locomotion.headScenePosition();
            console.log("xr-cad: " + scene.renderStats.fps + " pictures a second, "
                        + stage.drawing.triangleCount + " triangles at " + stage.scaling.text
                        + ", head at " + h.x.toFixed(0) + " " + h.y.toFixed(0) + " " + h.z.toFixed(0));
        }
    }
}
