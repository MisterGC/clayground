// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The board both meet through: open a room, or take one that was found. Large
// enough to hit with a controller's ray, and with nothing to type; the number
// pad is for a Wi-Fi in which the search finds nothing.

import QtQuick
import Clayground.Network

Rectangle {
    id: board

    required property Meeting meeting
    property bool byNumber: false
    property string typed: ""
    readonly property string stage: meeting.stage

    signal done()

    onStageChanged: if (stage !== "alone") { byNumber = false; typed = ""; }

    width: 860; height: 520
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
        width: 370; height: 72
        radius: 10
        color: area.containsMouse ? "#3d7bd9" : "#2a3449"
        Text {
            id: caption
            objectName: "caption"
            anchors.centerIn: parent
            textFormat: Text.PlainText      // a room's name comes from another device
            color: "white"
            font.pixelSize: 28
        }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: button.picked() }
    }

    Say {
        y: 24
        font { pixelSize: 34; bold: true }
        text: ({ "alone": board.byNumber ? qsTr("Join by number") : qsTr("Meet somebody"),
                 "opening": qsTr("Opening a room"), "waiting": qsTr("Your room is open"),
                 "joining": qsTr("Joining"), "together": qsTr("You are together") })[board.stage]
    }
    Say {
        objectName: "text"
        y: 84
        color: board.meeting.notice !== "" || board.stage === "waiting" && board.meeting.trouble
               ? "#ffcc80" : "#dfe6f3"
        text: board.stage === "waiting"
              ? (board.meeting.notice !== "" ? board.meeting.notice + "\n" : "")
                + (board.meeting.trouble === LanRooms.PortTaken
                   ? qsTr("Nobody can find it: another app on this device is in the way. Close the room and the other app, then open the room again.")
                   : board.meeting.trouble === LanRooms.NoBroadcasts
                   ? qsTr("The other one will not see it on their board, only join by the number %1.\nWaiting ...")
                   : qsTr("The other one sees \"Room %1\" on their board, or joins by the number %1.\nWaiting ...")
                  ).replace(/%1/g, board.meeting.number)
            : board.meeting.notice !== "" ? board.meeting.notice
            : board.stage === "together" ? qsTr("The A button brings this board back.")
            : board.stage !== "alone" ? qsTr("A moment ...")
            : board.byNumber ? qsTr("The number the other one's board shows")
            : qsTr("Both headsets have to be on the same Wi-Fi. One opens a room, the other joins.")
    }

    // ---------------------------------------------------- nobody there yet

    Item {
        anchors.fill: parent
        visible: board.stage === "alone" && !board.byNumber
        Button {
            objectName: "open"
            x: 30; y: 200
            text: qsTr("Open a room")
            onPicked: board.meeting.openRoom()
        }
        Button {
            objectName: "byNumber"
            x: 30; y: 288
            text: qsTr("Join by number")
            onPicked: { board.meeting.notice = ""; board.byNumber = true; }
        }
        Column {
            x: 460; y: 200; spacing: 16
            Repeater {
                // As many as there is room for
                model: board.meeting.rooms.found.slice(0, 3)
                Button {
                    required property var modelData
                    required property int index
                    objectName: "found:" + index
                    text: qsTr("Join %1").arg(modelData.name)
                    onPicked: board.meeting.join(modelData.code)
                }
            }
            Text {
                visible: board.meeting.rooms.found.length === 0
                width: 370
                wrapMode: Text.WordWrap
                color: "#93a1bd"
                font.pixelSize: 24
                text: qsTr("Looking for open rooms ...")
            }
        }
    }

    // ---------------------------------------------------- by number

    Item {
        anchors.fill: parent
        visible: board.stage === "alone" && board.byNumber
        Text {
            objectName: "typed"
            x: 560; y: 200
            color: "white"
            font { pixelSize: 64; bold: true }
            text: board.typed === "" ? "_" : board.typed
        }
        Grid {
            x: 30; y: 136; columns: 3; spacing: 10
            Repeater {
                model: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "\u2190", "0"]
                Button {
                    required property string modelData
                    objectName: "key:" + modelData
                    width: 150; height: 80
                    text: modelData
                    onPicked: {
                        if (modelData === "\u2190") board.typed = board.typed.slice(0, -1);
                        else if (board.typed.length < 3) board.typed += modelData;
                    }
                }
            }
        }
        Button {
            objectName: "joinNumber"
            x: 560; y: 316; width: 270
            text: qsTr("Join")
            onPicked: if (board.typed !== "") board.meeting.joinNumber(Number(board.typed))
        }
        Button {
            objectName: "back"
            x: 560; y: 404; width: 270
            text: qsTr("Back")
            onPicked: { board.meeting.notice = ""; board.byNumber = false; board.typed = ""; }
        }
    }

    // ---------------------------------------------------- open, joining, together

    Button {
        objectName: "leave"
        visible: board.stage !== "alone"
        x: 30; y: 404
        text: board.stage === "waiting" ? qsTr("Close the room")
            : board.stage === "together" ? qsTr("Leave") : qsTr("Cancel")
        onPicked: board.meeting.leave()
    }
    Button {
        objectName: "close"
        visible: board.stage === "together"
        x: 460; y: 404
        text: qsTr("Go on")
        onPicked: board.done()
    }
}
