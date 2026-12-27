// (c) Clayground Contributors - MIT License, see "LICENSE" file

// Lines of text on a tag above a controller, the first one large. It is held
// like the controller, tilted towards the eyes.

import QtQuick
import QtQuick3D

Node {
    id: label
    property var lines: []

    position: Qt.vector3d(0, 4, -4)
    eulerRotation.x: -50
    // The tag is laid out in pixels, 20 of them a centimetre
    scale: Qt.vector3d(0.05, 0.05, 0.05)

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: text.implicitWidth + 40
        height: text.implicitHeight + 24
        radius: 10
        color: "#e0161b26"
        Column {
            id: text
            anchors.centerIn: parent
            spacing: 4
            Repeater {
                model: label.lines
                Text {
                    required property int index
                    required property string modelData
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(implicitWidth, 600)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    text: modelData
                    color: index === 0 ? "#ffffff" : "#c3cad6"
                    font.pixelSize: index === 0 ? 48 : 26
                }
            }
        }
    }
}
