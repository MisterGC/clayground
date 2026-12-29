// (c) Clayground Contributors - MIT License, see "LICENSE" file

// In the headset on a Quest and, with --xr, on a desktop that has a VR
// runtime; in a window otherwise.

import QtQuick
import QtQuick.Window

QtObject {
    id: main

    readonly property bool inHeadset: Qt.platform.os === "android"
                                      || Qt.application.arguments.indexOf("--xr") > 0
    property QtObject shown: null

    property Component headset: Headset {}
    property Component desktop: Window {
        width: 1280; height: 800
        visible: true
        title: qsTr("XR Voice")
        Sandbox { anchors.fill: parent }
    }

    Component.onCompleted: {
        shown = (inHeadset ? headset : desktop).createObject(null);
        if (Qt.platform.pluginName === "minimal") Qt.quit();
    }
}
