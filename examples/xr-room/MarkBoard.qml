// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The question after the course: how sick do you feel, from 0 to 10. It keeps
// the last mark of each way of moving, so two can be compared in the headset.

import QtQuick
import Clayground.Storage

Rectangle {
    id: board

    property string preset: ""      // the way of moving the course was done with
    property bool answered: false

    signal marked(int mark)
    signal done()

    function ask(forPreset) {
        preset = forPreset;
        answered = false;
        _marks = JSON.parse(store.get("marks", "{}"));
    }

    property var _marks: ({})
    readonly property var _names: ({
        "comfortable": qsTr("Comfortable"), "default": qsTr("Default"),
        "advanced": qsTr("Advanced"), "custom": qsTr("Your own")
    })

    function _take(mark) {
        const marks = Object.assign({}, _marks);
        marks[preset] = mark;
        _marks = marks;
        store.set("marks", JSON.stringify(marks));
        answered = true;
        marked(mark);
    }

    KeyValueStore { id: store; name: "xr-room-course" }

    width: 860; height: 330
    radius: 18
    color: "#1c2333"
    border { color: "#53617e"; width: 2 }

    component Say: Text {
        width: board.width - 60; x: 30
        wrapMode: Text.WordWrap
        color: "#dfe6f3"
        font.pixelSize: 26
    }
    component Button: Rectangle {
        id: button
        property alias text: caption.text
        signal picked()
        height: 64
        radius: 10
        color: area.containsMouse ? "#3d7bd9" : "#2a3449"
        Text { id: caption; anchors.centerIn: parent; color: "white"; font.pixelSize: 28 }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: button.picked() }
    }

    Say {
        y: 24
        font { pixelSize: 34; bold: true }
        text: board.answered ? qsTr("Noted") : qsTr("How uncomfortable do you feel?")
    }
    Say {
        y: 84
        text: board.answered
              ? Object.keys(board._marks)
                    .map(k => qsTr("%1: %2 of 10").arg(board._names[k]).arg(board._marks[k]))
                    .join("\n")
              : qsTr("0 is not at all, 10 is sick enough to stop. You moved with \"%1\".")
                    .arg(board._names[board.preset] || "")
    }
    Row {
        visible: !board.answered
        x: 30; y: 200; spacing: 8
        Repeater {
            model: 11
            Button {
                required property int index
                objectName: "mark:" + index
                width: (board.width - 60 - 80) / 11
                text: index
                onPicked: board._take(index)
            }
        }
    }
    Button {
        objectName: "close"
        visible: board.answered
        anchors { right: parent.right; bottom: parent.bottom; margins: 24 }
        width: 150
        text: qsTr("Done")
        onPicked: board.done()
    }
}
