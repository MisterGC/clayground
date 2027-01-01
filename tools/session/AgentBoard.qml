// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The talk with the agent as somebody in a headset reads it (#762): a card below
// the line of sight, under the place the node is put at. A pointer's ray goes
// through it, and a pull of the trigger on it closes it (#811).

import QtQuick
import QtQuick3D

Node {
    id: board

    // Session.agentWords
    property var words: ({})
    property bool lower: false
    // Over the place the node is put at, as over the character's head (#763)
    property bool above: false

    // The XrStage that asks it before the scene, and whether it can be seen there
    property var stage: null
    property bool shown: true
    signal closed()
    property var _asker: null
    onStageChanged: _register()
    Component.onCompleted: _register()
    Component.onDestruction: if (_asker) _asker._askNoMore(board)
    function _register() {
        if (_asker) _asker._askNoMore(board);
        _asker = stage && stage._askFirst ? stage : null;
        if (_asker) _asker._askFirst(board);
    }
    // How far along a ray its front is met, or -1
    function meets(from, direction) {
        if (!shown) return -1;
        const at = mapPositionFromScene(from), way = mapPositionFromScene(from.plus(direction)).minus(at);
        if (at.z <= 0 || way.z >= -1e-6) return -1;
        const far = -at.z / way.z, x = at.x + way.x * far, y = -(at.y + way.y * far);
        return x >= card.x && x <= card.x + card.width && y >= card.y && y <= card.y + card.height ? far : -1;
    }
    function pulled(hand) { closed(); }
    function letGo(hand) {}

    // Of a long answer the end, from the beginning of a word: what is said now
    function _tail(text, most) {
        if (text.length <= most) return text;
        const end = text.slice(-most);
        return "\u2026 " + end.slice(end.indexOf(" ") + 1);
    }

    // A pixel is a millimetre: letters of more than a degree at 130 cm
    scale: Qt.vector3d(0.1, 0.1, 0.1)
    Rectangle {
        id: card
        objectName: "agentText"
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
