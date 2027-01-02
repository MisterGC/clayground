// (c) Clayground Contributors - MIT License, see "LICENSE" file

// In the headset on a Quest and, with --xr, on a desktop that has a VR runtime;
// in a window otherwise.
//
//   --file <absolute path>   a DXF of your own in place of the plant
//   --measure <name>         drive along a fixed way, log how fast, and end
//   --empty                  with --measure: without the plant
//   --seconds <n>            as long as that (30)
//   --cells <n>              at most so many cells, 1 for one mesh
//   --copies <n>             shapes at n places or more as copies

import QtQuick
import QtQuick.Window
import QtQuick3D

QtObject {
    id: main

    readonly property var args: Qt.application.arguments
    readonly property bool inHeadset: Qt.platform.os === "android" || args.indexOf("--xr") > 0
    property QtObject shown: null

    function arg(name, otherwise) {
        const at = args.indexOf(name);
        return at > 0 && at + 1 < args.length ? args[at + 1] : otherwise;
    }
    // A path as a URL, with what a URL would read differently spelled out
    function toUrl(path) {
        const p = encodeURI(path.replace(/\\/g, "/")).replace(/#/g, "%23").replace(/\?/g, "%3F");
        return (p.startsWith("/") ? "file://" : "file:///") + p;
    }

    property Component headset: Headset { source: "" }
    property Component desktop: Window {
        property alias source: sandbox.source
        property alias hall: sandbox.hall
        property alias view: sandbox.view
        property alias walker: sandbox.walker
        width: 1280; height: 800
        visible: true
        title: qsTr("CAD plant")
        Sandbox { id: sandbox; anchors.fill: parent; source: "" }
    }
    property Component measuring: Measure {
        name: main.arg("--measure", "")
        seconds: +main.arg("--seconds", 30)
        empty: main.args.indexOf("--empty") > 0
        file: main.arg("--file", "")
        onLoad: main._show()
        onDone: Qt.callLater(Qt.quit)
    }

    Component.onCompleted: {
        shown = (inHeadset ? headset : desktop).createObject(null);
        const plant = shown.hall.plant;
        plant.mostCells = +arg("--cells", plant.mostCells);
        if (plant.mostCells === 1) plant.cellTriangles = 100000000;
        plant.copiesFrom = +arg("--copies", 0);
        const measures = args.indexOf("--measure") > 0;
        // The ground moves then, and whoever walks would follow it
        if (measures) (inHeadset ? shown.locomotion : shown.walker).running = false;
        if (!measures) _show();
        else if (inHeadset)
            measuring.createObject(main, { world: shown.world, head: shown.head, hall: shown.hall, stats: shown.renderStats,
                                           runs: Qt.binding(() => shown.tracking) });
        else
            measuring.createObject(main, { world: shown.hall, head: shown.view.camera, hall: shown.hall,
                                           stats: shown.view.renderStats });
        if (Qt.platform.pluginName === "minimal") Qt.quit();
    }
    function _show() {
        const file = arg("--file", "");
        shown.source = file ? toUrl(file) : Qt.resolvedUrl("plant.dxf");
    }
}
