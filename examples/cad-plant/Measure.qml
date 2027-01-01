// (c) Clayground Contributors - MIT License, see "LICENSE" file

// Drives the plant past whoever looks, always along the same way, and logs how
// fast it is drawn. measure.py starts it on a headset for several ways of drawing
// and puts the numbers together. Every line begins with "cad-plant-measure:" and
// goes on as JSON.

import QtQuick
import QtQuick3D

QtObject {
    id: measure

    required property Node world        // is moved
    required property Node head         // stays
    required property var hall
    required property var stats         // a RenderStats
    property string name: ""
    property bool runs: true
    property real seconds: 30
    signal done()

    // The scene runs on its own for two seconds before the model is asked for
    signal load()
    property double _start: 0
    property double _readyAt: 0
    property real _longest: 0           // between two pictures while it loaded
    property int _pictures: 0
    property real _time: 0
    property real _worst: 0
    property int _late: 0               // pictures that took longer than 20 ms
    property int _calls: 0
    property real _gpu: 0
    property int _gpus: 0
    property int _most: 0
    property int _drawn: 0

    function say(what) { console.log("cad-plant-measure: " + JSON.stringify(what)); }

    // A figure of eight between the tanks at the height of the eyes, looking ahead
    // and all around: 44 by 32 m, and two turns
    function _pose(t) {
        const a = t * 2 * Math.PI;
        return { x: Math.sin(a) * 2200, z: Math.sin(2 * a) * 1600, yaw: a * 2 };
    }
    function _put(t) {
        const p = _pose(t), eye = head.scenePosition;
        // The world turned about the head, and moved so that the place on the way
        // is where the head is
        const c = Math.cos(-p.yaw), s = Math.sin(-p.yaw);
        world.eulerRotation = Qt.vector3d(0, -p.yaw * 180 / Math.PI, 0);
        world.position = Qt.vector3d(eye.x - (p.x * c + p.z * s), eye.y - 165, eye.z - (-p.x * s + p.z * c));
    }

    property FrameAnimation _frames: FrameAnimation {
        running: true
        onTriggered: {
            const ms = frameTime * 1000;
            if (!measure._start) {
                // Not before the headset has found itself
                if (!measure.runs) return;
                measure._time += frameTime;
                if (measure._time < 2) return;
                measure._time = 0;
                measure._start = Date.now();
                measure.load();
                return;
            }
            if (!measure._readyAt) {
                measure._longest = Math.max(measure._longest, ms);
                return;
            }
            measure._time += frameTime;
            const t = measure._time - 2;        // to come to rest first
            measure._put(Math.max(0, t) / measure.seconds);
            if (t < 0) return;
            ++measure._pictures;
            measure._worst = Math.max(measure._worst, ms);
            if (ms > 20) ++measure._late;
            measure._calls = Math.max(measure._calls, measure.stats.drawCallCount);
            if (measure.stats.lastCompletedGpuTime > 0) {
                measure._gpu += measure.stats.lastCompletedGpuTime;
                ++measure._gpus;
            }
            const drawn = measure.hall.plant._drawn.pieces.filter(p => p.visible).length;
            measure._drawn += drawn;
            measure._most = Math.max(measure._most, drawn);
            if (t >= measure.seconds) measure._end();
        }
    }
    property Connections _ready: Connections {
        target: measure.hall
        function onReady() {
            if (measure._readyAt || !measure._start) return;
            measure._readyAt = Date.now();
            measure.say({ name: measure.name, event: "ready", ms: measure._readyAt - measure._start,
                          longestPictureMs: Math.round(measure._longest * 10) / 10 });
        }
    }
    property Timer _fails: Timer {
        interval: 120000; running: !measure._readyAt
        onTriggered: { measure.say({ name: measure.name, event: "failed", why: measure.hall.state_ }); measure.done(); }
    }

    Component.onCompleted: stats.extendedDataCollectionEnabled = true

    function _end() {
        _frames.running = false;
        const r = v => Math.round(v * 100) / 100, d = hall.drawing, v = hall.plant._drawn;
        say({ name: name, event: "result", triangles: d.triangleCount, parts: d.partCount, cells: v.pieces.length,
              seconds: r(_time - 2), pictures: _pictures, perSecond: r(_pictures / (_time - 2)),
              worstPictureMs: r(_worst), lateShare: r(_late / _pictures),
              meshesDrawnMean: r(_drawn / _pictures), meshesDrawnMost: _most, drawCallsMost: _calls,
              gpuMsMean: _gpus ? r(_gpu / _gpus) : null, loadMs: _readyAt - _start,
              longestPictureWhileLoadingMs: r(_longest) });
        done();
    }
}
