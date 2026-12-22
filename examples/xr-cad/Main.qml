// (c) Clayground Contributors - MIT License, see "LICENSE" file

// In the headset on a Quest and, with --xr, on a desktop that has a VR
// runtime; in a window otherwise. --file <absolute path> shows a DXF of your
// own, --y-up one whose Y axis points up.

import QtQuick
import QtQuick.Window

QtObject {
    id: main

    readonly property var args: Qt.application.arguments
    readonly property bool inHeadset: Qt.platform.os === "android" || args.indexOf("--xr") > 0
    property QtObject shown: null

    // A path as a URL, with what a URL would read differently spelled out
    function toUrl(path) {
        const p = encodeURI(path.replace(/\\/g, "/")).replace(/#/g, "%23").replace(/\?/g, "%3F");
        return (p.startsWith("/") ? "file://" : "file:///") + p;
    }

    property Component headset: Headset {}
    property Component desktop: Window {
        id: window
        property alias source: sandbox.source
        property alias yUp: sandbox.yUp
        width: 1280; height: 800
        visible: true
        title: qsTr("XR CAD")
        Sandbox { id: sandbox; anchors.fill: parent }
    }

    Component.onCompleted: {
        const settings = { yUp: args.indexOf("--y-up") > 0 };
        const at = args.indexOf("--file");
        if (at > 0 && at + 1 < args.length) settings.source = toUrl(args[at + 1]);
        shown = (inHeadset ? headset : desktop).createObject(null, settings);
        if (Qt.platform.pluginName === "minimal") Qt.quit();
    }
}
