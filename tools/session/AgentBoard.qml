// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The talk with the agent as somebody in a headset reads it (#762): a card below
// the line of sight, under the place the node is put at. It takes nothing: a
// pointer's ray goes through it.

import QtQuick
import QtQuick3D

Node {
    id: board

    // Session.agentWords
    property var words: ({})
    property bool lower: false
    // Over the place the node is put at, as over the character's head (#763)
    property bool above: false

    // Of a long answer the end, from the beginning of a word: what is said now
    function _tail(text, most) {
        if (text.length <= most) return text;
        const end = text.slice(-most);
        return "\u2026 " + end.slice(end.indexOf(" ") + 1);
    }

    // A pixel is a millimetre: letters of more than a degree at 130 cm
    scale: Qt.vector3d(0.1, 0.1, 0.1)
    Rectangle {
        enabled: false
        x: -width / 2; y: board.above ? -height : board.lower ? 480 : 150
        width: 900; height: lines.height + 40
        radius: 16
        color: "#e6101420"
        border { color: "#53617e"; width: 2 }
        component Say: Text {
            width: 850
            visible: text !== ""
            wrapMode: Text.Wrap
            textFormat: Text.PlainText      // what a model wrote is no markup
            color: "white"
            font.pixelSize: 30
        }
        Column {
            id: lines
            x: 25; y: 20; spacing: 10
            Say {
                objectName: "agentQuestion"
                text: board.words.question || ""
                color: "#aebbd3"
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Say { objectName: "agentAnswer"; text: board._tail(board.words.answer || "", 320) }
            Say { objectName: "agentDoing"; text: board.words.doing || ""; color: "#8fd0ff"; font.pixelSize: 26 }
            Say { objectName: "agentNotice"; text: board.words.notice || ""; color: "#ffcc80"; font.pixelSize: 26 }
        }
    }
}
