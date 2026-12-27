// (c) Clayground Contributors - MIT License, see "LICENSE" file

// In the headset on a Quest and, with --xr, on a desktop that has a VR
// runtime; in a window otherwise. Behind it:
//   --host      opens a room right away
//   --join      joins the first room that is found
//   --made-up   a window with a made-up person who walks and waves
//   --measure   the other one is such a person: the log says how true they show

import QtQuick
import QtQuick.Window

QtObject {
    id: main

    readonly property var args: Qt.application.arguments
    readonly property bool inHeadset: Qt.platform.os === "android" || args.indexOf("--xr") > 0
    readonly property string start: args.indexOf("--host") > 0 ? "host"
                                  : args.indexOf("--join") > 0 ? "join" : ""
    readonly property bool measure: args.indexOf("--measure") > 0
    property QtObject shown: null

    property Component headset: Headset { start: main.start; againstMadeUp: main.measure }
    property Component desktop: Window {
        width: 1000; height: 640
        visible: true
        title: qsTr("XR Meet")
        Sandbox {
            anchors.fill: parent
            start: main.start
            madeUp: main.args.indexOf("--made-up") > 0
            againstMadeUp: main.measure
        }
    }

    Component.onCompleted: {
        shown = (inHeadset ? headset : desktop).createObject(null);
        if (Qt.platform.pluginName === "minimal") Qt.quit();
    }
}
