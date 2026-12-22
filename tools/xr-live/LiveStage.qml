// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The headset's view, made once, and the board that says what is going on.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr

XrStage {
    id: stage

    // Closing it in the headset ends the app, as with any other
    quitOnSessionEnd: true

    // What there is to say, empty for nothing. Set by main.cpp.
    property string message: ""

    // Where the person looks when it comes up, and then it stays there: text
    // that moves with the head is hard to read and makes people sick.
    onMessageChanged: _showBoard()
    onTrackingChanged: _showBoard()
    onArrived: _showBoard()
    // Not _show(): that is how XrStage puts up the sandbox's sky, and a function
    // of the same name here takes its place there too
    function _showBoard() { if (tracking && message !== "") placeInFront(messageBoard, 130); }

    readonly property Node board: messageBoard
    Node {
        id: messageBoard
        visible: stage.tracking && stage.message !== ""
        Node {
            // A pixel is a millimetre
            scale: Qt.vector3d(0.1, 0.1, 0.1)
            Rectangle {
                x: -width / 2; y: 120
                width: 800; height: text.height + 48
                radius: 16
                color: "#e61b2030"
                border { color: "#8fa3bf"; width: 2 }
                Text {
                    id: text
                    x: 24; y: 24; width: parent.width - 48
                    text: stage.message
                    color: "white"
                    font.pixelSize: 32
                    wrapMode: Text.Wrap
                    maximumLineCount: 8
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
            }
        }
    }
}
