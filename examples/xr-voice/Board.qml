// (c) Clayground Contributors - MIT License, see "LICENSE" file

// What the booth says about itself: whether it listens, how loud it hears you,
// what the last recording was like, and how loud the headset is set.

import QtQuick

Rectangle {
    id: board

    required property var recorder      // a SpeechRecorder
    property bool playing: false
    property string problem: ""
    property real volume: -1            // 0 to 1, -1 where it is not known
    property string how: ""

    readonly property string phase: recorder.recording ? "recording"
                                   : playing ? "playing"
                                   : recorder.permission === "denied" ? "denied" : "ready"
    readonly property string title: ({
        recording: qsTr("Recording"), playing: qsTr("Playing"),
        denied: qsTr("The microphone is not allowed"), ready: qsTr("Hear yourself")
    })[phase]
    readonly property string text: {
        if (phase === "denied")
            return qsTr("Everything else here works without it. To allow it, open the settings of the "
                        + "system and look for this app's permissions.");
        if (phase === "recording") return qsTr("%1 s. Let go to hear it.").arg((recorder.duration / 1000).toFixed(1));
        if (phase === "playing") return "";
        const trouble = recorder.error || problem;
        return trouble ? how + "\n" + qsTr("Last time: %1.").arg(trouble) : how;
    }
    readonly property string last: {
        if (recorder.wav.byteLength <= 44) return "";
        const peak = recorder.peak;
        const word = peak <= -100 ? qsTr("silence") : peak < -40 ? qsTr("very quiet")
                   : peak > -1 ? qsTr("too loud") : qsTr("loud enough");
        // 16000 samples a second, two bytes each, after the 44 of the header
        return qsTr("The last recording: %1 s, %2 (%3 dB at its loudest)")
               .arg(((recorder.wav.byteLength - 44) / 32000).toFixed(1)).arg(word).arg(peak.toFixed(0));
    }
    readonly property string volumeText: volume < 0 ? ""
        : volume === 0 ? qsTr("The volume of the headset is at 0. Turn it up with the buttons on the headset.")
                       : qsTr("Volume of the headset: %1 %").arg(Math.round(volume * 100))

    width: 1000; height: 480
    radius: 18
    color: "#1c2333"
    border { color: recorder.recording ? "#ff2020" : "#53617e"; width: recorder.recording ? 8 : 2 }

    component Say: Text {
        width: board.width - 80
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
        color: "#dfe6f3"
        font.pixelSize: 32
    }
    Row {
        x: 40; y: 32; spacing: 20
        Rectangle {
            visible: board.recorder.recording
            anchors.verticalCenter: parent.verticalCenter
            width: 32; height: 32; radius: 16
            color: "#ff2020"
        }
        Say { width: 800; font { pixelSize: 46; bold: true } text: board.title }
    }
    Say { x: 40; y: 112; text: board.text }

    // How loud it hears you
    Rectangle {
        x: 40; y: 270
        width: board.width - 80; height: 28; radius: 14
        color: "#2a3449"
        Rectangle {
            width: Math.max(height, parent.width * Math.sqrt(board.recorder.level))
            height: parent.height; radius: 14
            visible: board.recorder.recording
            color: board.recorder.level > 0.9 ? "#ff7043" : "#3ddc97"
        }
    }
    Say { x: 40; y: 320; text: board.last }
    Say {
        x: 40; y: 380
        text: board.volumeText
        color: board.volume === 0 ? "#ffcc80" : "#9fb0cc"
    }
}
