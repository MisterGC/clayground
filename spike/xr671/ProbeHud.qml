// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): once a second, one "xrprobe: stats" line with the render
// statistics and the scene's own status, and the same on a panel in the
// scene for whoever wears the headset.

import QtQuick
import QtQuick3D

Node {
    id: hud
    property RenderStats stats
    property var sceneItem
    property string extra
    property string header
    property bool showPanel: true

    readonly property string sceneStatus: sceneItem && sceneItem.status !== undefined ? sceneItem.status : ""

    Binding { target: hud.stats; property: "extendedDataCollectionEnabled"; value: true; when: hud.stats !== null }

    property real t: 0
    function line() {
        const s = stats;
        if (!s) return "no stats";
        return "t=" + t.toFixed(0)
            + " fps=" + s.fps
            + " frame=" + s.frameTime.toFixed(2)
            + " render=" + s.renderTime.toFixed(2)
            + " prepare=" + s.renderPrepareTime.toFixed(2)
            + " sync=" + s.syncTime.toFixed(2)
            + " max=" + s.maxFrameTime.toFixed(2)
            + " gpu=" + s.lastCompletedGpuTime.toFixed(2)
            + " draws=" + s.drawCallCount
            + " verts=" + s.drawVertexCount
            + " passes=" + s.renderPassCount
            + (extra ? " " + extra : "")
            + (sceneStatus ? " | " + sceneStatus : "");
    }
    Timer {
        interval: 1000; running: true; repeat: true
        onTriggered: { hud.t += 1; Probe.log("stats " + hud.line()); }
    }

    Node {
        visible: hud.showPanel
        Rectangle {
            width: 240; height: 60
            color: "#c0101420"
            radius: 3
            Text {
                anchors.fill: parent
                anchors.margins: 4
                color: "#e8e8e8"
                font.pixelSize: 5
                wrapMode: Text.Wrap
                text: hud.header + "\n" + hud.line().split(" ").join("  ")
            }
        }
    }
}
