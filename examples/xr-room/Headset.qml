// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The room in a headset. The movement is XrScene's own: walk for real, left
// stick walks, right stick turns and teleports.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr

XrScene {
    id: scene
    startPosition: Qt.vector3d(0, 0, 250)

    Room { id: room }

    // A lets the boxes and the ball fall again, B puts you back at the start
    XrInputAction {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button1Pressed]
        onPressedChanged: if (pressed) room.dropAgain()
    }
    XrInputAction {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button2Pressed]
        onPressedChanged: if (pressed) scene.recenter()
    }

    // Without a headset this app has nothing to show
    onInitializeFailed: Qt.exit(1)

    Timer {
        interval: 5000; repeat: true; running: scene.error === ""
        onTriggered: {
            const h = scene.locomotion.headScenePosition();
            console.log("xr-room: " + scene.renderStats.fps + " pictures a second, "
                        + scene.eyePixelSize.width + "x" + scene.eyePixelSize.height + " an eye, head at "
                        + h.x.toFixed(0) + " " + h.y.toFixed(0) + " " + h.z.toFixed(0)
                        + ", ground " + scene.locomotion.groundPosition().y.toFixed(0));
        }
    }
}
