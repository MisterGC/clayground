// (c) Clayground Contributors - MIT License, see "LICENSE" file

// A place to hear yourself: it records while `held` is true and plays the
// recording when it is let go. The same in a headset and in a window.

import QtQuick
import QtQuick3D
import Clayground.Sound

Node {
    id: booth

    property bool held: false
    // How the person holds it, for the board
    property string how: ""
    // How loud a voice is played, 0 to 1. The headset's own volume comes on top.
    property alias volume: player.volume

    readonly property alias recorder: recorder
    readonly property alias player: player
    readonly property alias board: board

    // The first press may only bring up the question whether it may listen;
    // the next one records.
    onHeldChanged: {
        if (!held) { recorder.stop(); return; }
        player.stop();          // it would be in the recording
        recorder.start();
    }
    function chime() {
        if (!recorder.recording) player.play();
    }

    SpeechRecorder {
        id: recorder
        onRecorded: (wav) => player.play(wav)
    }
    SpeechPlayer {
        id: player
        source: "chime.wav"
    }

    DirectionalLight {
        eulerRotation: Qt.vector3d(-55, -30, 0)
        ambientColor: "#707880"
    }
    Model {
        source: "#Rectangle"
        eulerRotation.x: -90
        scale: Qt.vector3d(12, 12, 1)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#39424f"; roughness: 0.9 }
    }
    Repeater3D {
        model: 5
        Model {
            required property int index
            readonly property real angle: (index - 2) * 32 * Math.PI / 180
            source: "#Cylinder"
            position: Qt.vector3d(Math.sin(angle) * 260, 110, -Math.cos(angle) * 260 + 60)
            scale: Qt.vector3d(0.3, 2.2, 0.3)
            pickable: true
            materials: PrincipledMaterial { baseColor: index % 2 ? "#5b86b0" : "#c98b4a"; roughness: 0.7 }
        }
    }

    Node {
        position: Qt.vector3d(0, 150, 0)
        // A pixel is a millimetre
        scale: Qt.vector3d(0.1, 0.1, 0.1)
        Board {
            id: board
            x: -width / 2; y: -height / 2
            recorder: recorder
            playing: player.playing
            problem: player.error
            volume: SpeechState.deviceVolume
            how: booth.how
        }
    }
}
