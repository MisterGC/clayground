// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The scene itself: a floor with a line every metre and a CAD file on it, one
// unit a centimetre. It names no view and no camera, so Headset.qml shows it
// in a headset and Sandbox.qml in a window.

import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d
import Clayground.Canvas3D

Node {
    id: stage

    // The file, and whether its Y axis points up; CAD files mostly have Z up
    property alias source: drawing.source
    property bool yUp: false

    // The picture's size in pixels, for the width of the file's lines
    property alias viewportSize: cad.viewportSize

    readonly property alias drawing: drawing
    readonly property alias cadView: cad
    readonly property alias table: table

    // ---------------------------------------------------- the scale

    // The scales of drawings, 1 : 1000 to 1000 : 1, that leave this file
    // between 5 cm and 60 m: smaller is a speck, and at 60 m its far corner
    // is close to the 100 m a headset's camera sees. Each {factor, text}.
    readonly property var scales: _offered(_realExtent)
    function _offered(real) {
        const all = [];
        for (const n of [1000, 500, 200, 100, 50, 20, 10, 5, 2])
            all.push({ factor: 1 / n, text: "1 : " + n });
        all.push({ factor: 1, text: "1 : 1" });
        for (const n of [2, 5, 10, 20, 50, 100, 200, 500, 1000])
            all.push({ factor: n, text: n + " : 1" });
        const fit = all.filter(s => real * s.factor >= 5 && real * s.factor <= 6000);
        return fit.length > 0 ? fit : [{ factor: 1, text: "1 : 1" }];
    }
    property int scaleIndex: 0
    readonly property var scaling: scales[Math.max(0, Math.min(scaleIndex, scales.length - 1))]

    function larger() { scaleIndex = Math.min(scaleIndex + 1, scales.length - 1); }
    function smaller() { scaleIndex = Math.max(scaleIndex - 1, 0); }

    // Real size, or the nearest to it that is offered
    function realSize() { scaleIndex = _nearestToReal(scales); }
    function _nearestToReal(list) {
        let best = 0;
        for (let i = 1; i < list.length; ++i)
            if (Math.abs(Math.log(list[i].factor)) < Math.abs(Math.log(list[best].factor)))
                best = i;
        return best;
    }

    // What the viewer is told: the scale and how large that makes the file
    readonly property var info: {
        if (drawing.status === CadFile.Error)
            return ["No file shown", drawing.errorString];
        if (drawing.status === CadFile.Loading)
            return ["Reading the file", Math.round(drawing.progress * 100) + " %"];
        const s = cad.worldSize;
        const m = Math.max(s.x, s.y, s.z) >= 100;
        const n = (v) => m ? (v / 100).toFixed(2) : v.toFixed(1);
        return [scaling.text,
                n(s.x) + " x " + n(s.z) + " x " + n(s.y) + (m ? " m" : " cm")
                + (drawing.metersPerUnit > 0 ? "" : ", unit not named: read as metres")];
    }

    // The largest side at real size, in centimetres
    readonly property real _realExtent: _measure()
    function _measure() {
        return drawing.status === CadFile.Ready
            ? Math.max(drawing.size.x, drawing.size.y, drawing.size.z) * _cmPerUnit() : 0;
    }
    function _cmPerUnit() { return 100 * (drawing.metersPerUnit > 0 ? drawing.metersPerUnit : 1); }

    // A new file starts at real size when that is something to stand before,
    // 20 cm to 10 m, and else at the largest scale that keeps it within 2 m.
    // Works out its own list: when this is called for a new file, `scales`
    // can still be the one of the file before.
    function _start() {
        const real = _measure(), list = _offered(real);
        if (real >= 20 && real <= 1000) { scaleIndex = _nearestToReal(list); return; }
        let at = 0;
        for (let i = 0; i < list.length; ++i)
            if (real * list[i].factor <= 200) at = i;
        scaleIndex = at;
    }
    Component.onCompleted: _start()

    // ---------------------------------------------------- the file

    // On a table while it is small enough for one, on the floor otherwise. Its
    // front edge stays where it is at every scale, so it grows away from
    // someone at the start.
    readonly property bool onTable: Math.max(cad.worldSize.x, cad.worldSize.z) <= 150
                                    && cad.worldSize.y <= 120
    readonly property real _rim: 10

    CadView3D {
        id: cad
        file: CadFile {
            id: drawing
            source: "pulley.dxf"
            onDrawingChanged: stage._start()
        }
        upAxis: stage.yUp ? CadView3D.YUp : CadView3D.ZUp
        fileUnitsPerWorldUnit: 1 / (stage._cmPerUnit() * stage.scaling.factor)
        // Half a centimetre up: a face at the file's foot would flicker with
        // the floor it lies in
        position: Qt.vector3d(0, (stage.onTable ? table.height : 0) + 0.5,
                              -worldSize.z / 2 - (stage.onTable ? stage._rim : 0))
    }

    Model {
        id: table
        readonly property real height: 75
        readonly property real width: cad.worldSize.x + 2 * stage._rim
        readonly property real depth: cad.worldSize.z + 2 * stage._rim
        source: "#Cube"
        visible: stage.onTable && drawing.status === CadFile.Ready
        pickable: visible
        position: Qt.vector3d(0, height / 2, -depth / 2)
        scale: Qt.vector3d(width / 100, height / 100, depth / 100)
        materials: PrincipledMaterial { baseColor: "#6b7486"; roughness: 0.9 }
    }

    // ---------------------------------------------------- where one can go

    // The ray Locomotion3D asks for ground and walls with. The table's top is
    // level, but nobody should land on it: it answers as a wall. The file
    // itself is not pickable: a ray against every triangle in every frame is
    // not worth it, so one walks through it.
    function castRay(view, from, direction, length) {
        const r = view.rayPick(from, direction);
        if (!r || !r.objectHit || r.distance > length) return { hit: false };
        const top = r.objectHit === table && r.sceneNormal.y > 0.5;
        return { hit: true, distance: r.distance, position: r.scenePosition,
                 normal: top ? Qt.vector3d(0, 0, 1) : r.sceneNormal };
    }

    // 140 m square: 40 m on the start's side, 100 m where the file grows to
    readonly property real _half: 7000
    readonly property real _mid: -3000
    Model {
        source: "#Rectangle"
        z: stage._mid
        eulerRotation.x: -90
        scale: Qt.vector3d(stage._half / 50, stage._half / 50, 1)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#39465c"; roughness: 1 }
    }

    // A line every metre in the 20 m around the start, one every 10 m beyond:
    // a sense of motion, and a measure for the file. Farther out the thin
    // ones would be narrower than a pixel and flicker with the head.
    LineBatch3D {
        y: 0.2
        widthUnits: LineBatch3D.World
        orientation: LineBatch3D.Flat
        lines: {
            const out = [], h = stage._half, mid = stage._mid;
            const add = (ax, az, bx, bz, width, color) => out.push({
                points: [Qt.vector3d(ax, 0, az), Qt.vector3d(bx, 0, bz)], width: width, color: color });
            for (let i = -10; i <= 10; ++i) {
                if (i % 10 === 0) continue;
                add(i * 100, -1000, i * 100, 1000, 1.5, "#52627e");
                add(-1000, i * 100, 1000, i * 100, 1.5, "#52627e");
            }
            for (let d = -h; d <= h; d += 1000) {
                add(d, mid - h, d, mid + h, 4, "#6b7fa3");
                add(-h, mid + d, h, mid + d, 4, "#6b7fa3");
            }
            return out;
        }
    }

    // ---------------------------------------------------- light

    // No shadows: they would draw every triangle of the file a second time,
    // on a headset that has 14 ms for a picture. The light from below keeps
    // an underside from being black.
    DirectionalLight { eulerRotation: Qt.vector3d(-50, 35, 0); brightness: 0.8 }
    DirectionalLight { eulerRotation: Qt.vector3d(-20, -140, 0); brightness: 0.35 }
    DirectionalLight { eulerRotation: Qt.vector3d(70, 0, 0); brightness: 0.2 }
}
