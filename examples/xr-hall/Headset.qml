// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The hall in a headset, moved through as in xr-room. A on the right controller
// goes to the next exhibit, B back to the entrance.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr
import "sizes.js" as Sizes

XrScene {
    id: scene
    startPosition: Qt.vector3d(0, 0, 800)
    notes.scene: "xr-hall"

    environment: SceneEnvironment {
        clearColor: hall.sky
        backgroundMode: SceneEnvironment.Color
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
        // For Qt's own materials, the controllers: as flat.frag writes its colours
        tonemapMode: hall.linear ? SceneEnvironment.TonemapModeNone : SceneEnvironment.TonemapModeLinear
    }

    Hall { id: hall }
    DirectionalLight { eulerRotation: Qt.vector3d(-50, 30, 0); ambientColor: "#808890" }    // for the controllers

    property int at: -1
    component Press: XrInputAction {
        signal done()
        controller: XrInputAction.RightController
        onPressedChanged: if (pressed && scene.tracking && !scene.settingsOpen && !scene.monitorShown) done()
    }
    Press {
        actionId: [XrInputAction.Button1Pressed]
        onDone: {
            scene.at = (scene.at + 1) % Sizes.exhibits.length;
            hall.visit(scene.locomotion, scene.at);
        }
    }
    Press {
        actionId: [XrInputAction.Button2Pressed]
        onDone: { scene.at = -1; scene.recenter(); }
    }

    // Without a headset this app has nothing to show
    onInitializeFailed: Qt.exit(1)

    Timer {
        interval: 5000; repeat: true; running: scene.error === ""
        onTriggered: console.log("xr-hall: " + scene.renderStats.fps + " pictures a second"
                                 + (scene.at < 0 ? "" : ", at " + Sizes.exhibits[scene.at].name)
                                 + (scene.laser.hit && scene.laser.object ? ", laser on " + scene.laser.object.objectName : ""))
    }
}
