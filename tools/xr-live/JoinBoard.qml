// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The board somebody in a headset joins a session with (#743): the digits of
// the code, the question whose program may run here, and the way out. Large
// enough to hit with a controller's ray. It decides nothing; joining.cpp says
// which page it shows and hears what is picked.

import QtQuick

Rectangle {
    id: board

    // "code", "busy", "ask" or "inside"
    property string page: "code"
    property string title: ""
    property string text: ""
    property string notice: ""
    // What this app was built from: the other one's Dojo has to be the same
    property string build: ""
    // The digits so far. They stay while it is tried, also when that is stopped.
    property string typed: ""

    signal entered(string code)
    signal agreed()
    signal leaveAsked()
    signal closed()

    width: 860; height: 640
    radius: 18
    color: "#1c2333"
    border { color: "#53617e"; width: 2 }

    component Say: Text {
        width: board.width - 60; x: 30
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText      // names in it come from somebody else
        color: "#dfe6f3"
        font.pixelSize: 26
    }
    component Button: Rectangle {
        id: button
        property alias text: caption.text
        signal picked()
        width: 370; height: 72
        radius: 10
        opacity: enabled ? 1 : 0.4
        color: area.containsMouse ? "#3d7bd9" : "#2a3449"
        Text {
            id: caption
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: 28
        }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: button.picked() }
    }

    Say {
        objectName: "title"
        y: 24
        font { pixelSize: 34; bold: true }
        maximumLineCount: 1
        elide: Text.ElideRight
        text: board.title
    }
    Column {
        y: 84; spacing: 14
        Say { objectName: "text"; text: board.text; visible: text !== "" }
        Say { objectName: "notice"; text: board.notice; visible: text !== ""; color: "#ffcc80" }
    }

    // ---------------------------------------------------- the code

    Item {
        anchors.fill: parent
        visible: board.page === "code"
        Text {
            objectName: "typed"
            x: 440; y: 290; width: 390
            wrapMode: Text.WordWrap
            color: "white"
            font { pixelSize: 44; bold: true }
            text: board.typed === "" ? "_" : board.typed.replace(/(...)(?=.)/g, "$1 ")
        }
        Grid {
            x: 30; y: 280; columns: 3; spacing: 10
            Repeater {
                model: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "\u2190", "0", "Clear"]
                Button {
                    required property string modelData
                    objectName: "key:" + modelData
                    width: 120; height: 74
                    text: modelData
                    onPicked: {
                        if (modelData === "\u2190") board.typed = board.typed.slice(0, -1);
                        // Six and twelve, for a session over the internet
                        else if (modelData === "Clear") board.typed = "";
                        else if (board.typed.length < 18) board.typed += modelData;
                    }
                }
            }
        }
        Button {
            objectName: "find"
            x: 440; y: 532; width: 390
            // Twelve, with up to three for the number of the host's address
            enabled: (board.typed.length >= 12 && board.typed.length <= 15) || board.typed.length === 18
            text: "Find it"
            onPicked: board.entered(board.typed)
        }
        Text {
            objectName: "build"
            x: 30; y: 609; width: 800
            horizontalAlignment: Text.AlignRight
            textFormat: Text.PlainText
            color: "#9fb0cc"
            font.pixelSize: 20
            text: board.build
        }
    }

    // ---------------------------------------------------- the rest

    // The two answers stand apart, and neither where the hand was on the page
    // before: nobody agrees by pulling the trigger once more
    Button {
        objectName: "no"
        visible: board.page === "ask" || board.page === "inside"
        x: 30; y: 532
        text: board.page === "ask" ? "No" : "Leave the session"
        onPicked: board.leaveAsked()
    }
    // Where no other page has a button: the trigger pulled once more, or just
    // when the next page comes up, neither agrees nor changes the code
    Button {
        objectName: "stop"
        visible: board.page === "busy"
        x: 460; y: 360
        text: "Stop"
        onPicked: board.leaveAsked()
    }
    Button {
        objectName: "yes"
        visible: board.page === "ask"
        x: 460; y: 452
        text: "Join and run it here"
        onPicked: board.agreed()
    }
    Button {
        objectName: "close"
        visible: board.page === "inside"
        x: 460; y: 532
        text: "Go on"
        onPicked: board.closed()
    }
}
