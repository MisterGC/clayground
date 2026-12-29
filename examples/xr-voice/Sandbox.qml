// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief Record what you say and hear it, on a Mac and in a Quest 3
// @tags 3D, VR, Quest, Sound, Microphone
// @category Examples

// The booth in a window: hold the space bar, or the mouse on the button, and
// speak. In Clayground Live on a Quest, where this file is the scene, B and A on
// the right controller do the same as in Headset.qml.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Sound

Item {
    id: root
    anchors.fill: parent
    focus: true

    property alias booth: booth
    property bool _key: false
    property bool _button: false
    function _hold() { booth.held = _key || press.pressed || _button; }

    Component.onCompleted: forceActiveFocus()
    Keys.onPressed: (event) => {
        if (event.key !== Qt.Key_Space && event.key !== Qt.Key_P) return;
        event.accepted = true;
        if (event.isAutoRepeat) return;
        if (event.key === Qt.Key_P) { booth.chime(); return; }
        _key = true;
        _hold();
    }
    Keys.onReleased: (event) => {
        if (event.key !== Qt.Key_Space || event.isAutoRepeat) return;
        event.accepted = true;
        _key = false;
        _hold();
    }
    // Who goes to another window lets go of the key there
    onActiveFocusChanged: if (!activeFocus) { _key = false; _hold(); }

    View3D {
        id: view
        anchors.fill: parent
        camera: head
        environment: SceneEnvironment {
            clearColor: "#1b2030"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }
        PerspectiveCamera { id: head; position: Qt.vector3d(0, 155, 170); clipNear: 5; fieldOfView: 60 }
        Booth {
            id: booth
            how: Qt.platform.os === "android"
                 ? qsTr("Hold B on the right controller and speak. A plays a sound file.")
                 : qsTr("Hold the space bar and speak. P plays a sound file.")
        }
    }

    // Not at once: when a save replaces this scene, the one before is still
    // there, and Qt 6.11 takes every action on a button away with the first one
    // that goes.
    Loader {
        id: buttons
        active: false
        sourceComponent: Item {
            XrInputAction {
                controller: XrInputAction.RightController
                actionId: [XrInputAction.Button2Pressed]
                onPressedChanged: { root._button = pressed; root._hold(); }
            }
            XrInputAction {
                controller: XrInputAction.RightController
                actionId: [XrInputAction.Button1Pressed]
                onPressedChanged: if (pressed) booth.chime()
            }
        }
    }
    Timer { interval: 1000; running: true; onTriggered: buttons.active = true }

    Rectangle {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; margins: 24 }
        width: 260; height: 56; radius: 28
        color: SpeechState.recording ? "#c62828" : "#2a3449"
        Text {
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: 20
            text: SpeechState.recording ? qsTr("Recording") : qsTr("Hold to speak")
        }
        MouseArea {
            id: press
            anchors.fill: parent
            onPressedChanged: root._hold()
        }
    }
}
