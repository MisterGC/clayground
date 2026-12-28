// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The booth in a headset. B on the right controller, held, records; A plays the
// sound file. XrScene shows by itself that the microphone is open.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr

XrScene {
    id: scene
    startPosition: Qt.vector3d(0, 0, 170)
    tellsVolume: true

    Booth {
        id: booth
        how: qsTr("Hold B on the right controller and speak. A plays a sound file.")
    }

    XrInputAction {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button2Pressed]
        onPressedChanged: booth.held = pressed
    }
    // One that is laid down and falls asleep never says that it was let go
    Connections {
        target: scene.rightHand
        function onVisibleChanged() { if (!scene.rightHand.visible) booth.held = false; }
    }
    XrInputAction {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button1Pressed]
        onPressedChanged: if (pressed) booth.chime()
    }

    // Without a headset this app has nothing to show
    onInitializeFailed: Qt.exit(1)
}
