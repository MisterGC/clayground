// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Physics reload sandbox (#646): can bodies be put back after a reload?
//
// Ten crates bounce without gravity, friction or loss inside four walls. Two
// of them are held together by a distance joint, and a sensor in the middle
// counts the crates inside it. The root hands every named crate over by
// hand through viewState() and applyViewState(): position and rotation are
// written to the item, the velocities to the body, once, after the crate
// exists. A crate the game spawned is created again inside applyViewState()
// and takes its state when it completes, or later, when the game creates it
// only then (a late pickup: the state waits for the crate).
//
// run_physics_reload_test.py drives it through the loader's inspector. By
// hand: ./build/bin/claydojo --sbx tools/loader/tests/reload/physics/Sandbox.qml,
// let it run, save this file, and the crates carry on from where they were
// instead of starting over.

import QtQuick
import Box2D
import Clayground.World
import Clayground.Physics

Item {
    id: root
    width: 800; height: 600

    readonly property real ppu: 20

    ClayWorld2d {
        id: theWorld
        anchors.fill: parent
        components: new Map()
        gravity: Qt.point(0, 0)
        xWuMin: 0; xWuMax: 40
        yWuMin: 0; yWuMax: 30
        pixelPerUnit: root.ppu

        // The arena: x 1..39, y 1..29 inside the walls.
        RectBoxBody { xWu: 0; yWu: 30; widthWu: 40; heightWu: 1; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { xWu: 0; yWu: 1; widthWu: 40; heightWu: 1; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { xWu: 0; yWu: 30; widthWu: 1; heightWu: 30; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { xWu: 39; yWu: 30; widthWu: 1; heightWu: 30; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }

        // The sensor: static, it only counts.
        RectBoxBody {
            id: sensor
            xWu: 15; yWu: 20; widthWu: 10; heightWu: 10
            bodyType: Body.Static
            sensor: true
            color: "#3044aa66"
            property int inside: 0
            property int begins: 0
            Connections {
                target: sensor.fixture
                function onBeginContact(other) {
                    if (!root._isCrate(other.getBody().target)) return;
                    ++sensor.inside;
                    ++sensor.begins;
                }
                function onEndContact(other) {
                    if (!root._isCrate(other.getBody().target)) return;
                    --sensor.inside;
                }
            }
        }

        // Eight crates of different sizes and speeds. Their world comes from
        // the ClayWorld2d, as for any entity declared in it.
        Crate { objectName: "c0"; keeper: root; xWu: 3;  yWu: 27; widthWu: 1;   heightWu: 1;   linearVelocity: Qt.point(7, 3);   angularVelocity: 40 }
        Crate { objectName: "c1"; keeper: root; xWu: 8;  yWu: 25; widthWu: 1.5; heightWu: 1;   linearVelocity: Qt.point(-5, 6);  angularVelocity: -90 }
        Crate { objectName: "c2"; keeper: root; xWu: 30; yWu: 26; widthWu: 2;   heightWu: 1.5; linearVelocity: Qt.point(-4, -7); angularVelocity: 15 }
        Crate { objectName: "c3"; keeper: root; xWu: 34; yWu: 8;  widthWu: 1;   heightWu: 2;   linearVelocity: Qt.point(6, -5);  angularVelocity: 0 }
        Crate { objectName: "c4"; keeper: root; xWu: 5;  yWu: 6;  widthWu: 1.2; heightWu: 1.2; linearVelocity: Qt.point(8, 8);   angularVelocity: 120 }
        Crate { objectName: "c5"; keeper: root; xWu: 18; yWu: 17; widthWu: 1;   heightWu: 1;   linearVelocity: Qt.point(-6, 2);  angularVelocity: -30 }
        Crate { objectName: "c6"; keeper: root; xWu: 22; yWu: 14; widthWu: 0.8; heightWu: 0.8; linearVelocity: Qt.point(3, -9);  angularVelocity: 60 }
        Crate { objectName: "c7"; keeper: root; xWu: 26; yWu: 4;  widthWu: 1.6; heightWu: 0.8; linearVelocity: Qt.point(-9, 4);  angularVelocity: -10 }

        // The jointed pair.
        Crate { id: bellA; objectName: "a"; keeper: root; xWu: 10; yWu: 14; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(4, 5); angularVelocity: 0; color: "#3c7dc5" }
        Crate { id: bellB; objectName: "b"; keeper: root; xWu: 13; yWu: 14; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(4, -5); angularVelocity: 0; color: "#3c7dc5" }
    }

    DistanceJoint {
        id: joint
        bodyA: bellA.body
        bodyB: bellB.body
        length: 3 * root.ppu
    }

    Component { id: crateComponent; Crate {} }

    function _isCrate(o) { return !!o && ("keeper" in o) && !!o.objectName; }

    // The crates that keep their state, in the room's child order.
    function crates() {
        var out = [];
        var kids = theWorld.room.children;
        for (var i = 0; i < kids.length; ++i)
            if (_isCrate(kids[i])) out.push(kids[i]);
        return out;
    }

    function findCrate(name) {
        var all = crates();
        for (var i = 0; i < all.length; ++i)
            if (all[i].objectName === name) return all[i];
        return null;
    }

    // What the game does when it spawns a crate during play. rec: name, w, h,
    // x, y, vx, vy (world units), and later: true for a crate the game
    // creates only after the scene is up (by a timer, a trigger, ...).
    function spawn(rec) {
        return crateComponent.createObject(theWorld.room, {
            objectName: rec.name, keeper: root, spawnRecord: rec,
            widthWu: rec.w, heightWu: rec.h, xWu: rec.x, yWu: rec.y,
            linearVelocity: Qt.point(rec.vx || 0, rec.vy || 0),
            color: "#8b3cc5"
        });
    }

    // n small crates in a grid at the bottom of the arena, for the size and
    // timing measurement with 200 bodies.
    function spawnMany(n) {
        for (var i = 0; i < n; ++i) {
            spawn({ name: "m" + i, w: 0.4, h: 0.4,
                    x: 2 + (i % 30) * 1.2, y: 2 + Math.floor(i / 30) * 0.9 + 0.5,
                    vx: ((i * 7) % 11) - 5, vy: ((i * 5) % 9) - 4 });
        }
        return crates().length;
    }

    // ---- the state, by hand --------------------------------------------

    function viewState() {
        var bodies = {};
        var spawned = [];
        var all = crates();
        for (var i = 0; i < all.length; ++i) {
            var c = all[i];
            var v = c.linearVelocity;
            bodies[c.objectName] = { x: c.xWu, y: c.yWu, r: c.rotation,
                                     vx: v.x, vy: v.y, w: c.angularVelocity };
            if (c.spawnRecord) spawned.push(c.spawnRecord);
        }
        return { bodies: bodies, spawned: spawned, begins: sensor.begins };
    }

    // Body states not yet given to a crate; a crate that completes later
    // takes its own (pickUp from Crate.onCompleted).
    property var _pending: ({})
    // name -> "apply" | "creation" | "late": when each crate got its state
    property var pickedUp: ({})
    // name -> how often x, y, rotation, xWu, yWu changed during its restore
    property var restoreChanges: ({})
    property var _lateQueue: []
    property bool _inApply: false

    function applyViewState(s) {
        _inApply = true;
        _pending = Object.assign({}, s.bodies || {});
        pickedUp = {};
        restoreChanges = {};
        // the world part: every crate that exists
        var all = crates();
        for (var i = 0; i < all.length; ++i) pickUp(all[i], "apply");
        // the game part: what it spawned, created again; each takes its
        // state as it completes
        var spawned = s.spawned || [];
        for (var k = 0; k < spawned.length; ++k) {
            var rec = spawned[k];
            if (findCrate(rec.name)) continue;
            if (rec.later) { _lateQueue.push(rec); Qt.callLater(_spawnQueued); }
            else spawn(rec);
        }
        if (s.begins !== undefined) sensor.begins = s.begins;
        _inApply = false;
    }

    function _spawnQueued() {
        var q = _lateQueue;
        _lateQueue = [];
        for (var i = 0; i < q.length; ++i)
            if (!findCrate(q[i].name)) spawn(q[i]);
    }

    function pickUp(c, how) {
        var st = _pending[c.objectName];
        if (!st) return;
        delete _pending[c.objectName];
        var before = [c.xChanges, c.yChanges, c.rotationChanges, c.xWuChanges, c.yWuChanges];
        c.xWu = st.x;
        c.yWu = st.y;
        c.rotation = st.r;
        c.linearVelocity = Qt.point(st.vx, st.vy);
        c.angularVelocity = st.w;
        restoreChanges[c.objectName] = {
            x: c.xChanges - before[0], y: c.yChanges - before[1],
            rotation: c.rotationChanges - before[2],
            xWu: c.xWuChanges - before[3], yWu: c.yWuChanges - before[4] };
        // a crate that completes outside applyViewState() was spawned later
        pickedUp[c.objectName] = how === "creation" && !_inApply ? "late" : how;
    }

    // ---- what the test reads -------------------------------------------

    function probe() {
        var out = {};
        var all = crates();
        for (var i = 0; i < all.length; ++i) {
            var c = all[i];
            var v = c.linearVelocity;
            out[c.objectName] = {
                px: c.x, py: c.y, x: c.xWu, y: c.yWu, r: c.rotation,
                vx: v.x, vy: v.y, w: c.angularVelocity,
                changes: [c.xChanges, c.yChanges, c.rotationChanges, c.xWuChanges, c.yWuChanges],
                world: c.createdInWorld, bodies: c.bodiesCreated };
        }
        var dx = bellA.x - bellB.x, dy = bellA.y - bellB.y;
        return {
            crates: out,
            world: String(theWorld.physics),
            inside: sensor.inside, begins: sensor.begins,
            // the joint is made in the new scene and holds its two crates;
            // undefined === body is false for anything that is no joint
            jointBodies: joint.bodyA === bellA.body && joint.bodyB === bellB.body,
            // the pair's centre distance (same size, so the corners' distance)
            jointGap: Math.sqrt(dx * dx + dy * dy) / root.ppu,
            pickedUp: pickedUp, restoreChanges: restoreChanges };
    }

    // ms per call of n captures and n applies of the current state, and its
    // size as JSON
    function measure(n) {
        var t0 = Date.now(), s = null;
        for (var i = 0; i < n; ++i) s = viewState();
        var t1 = Date.now();
        for (var k = 0; k < n; ++k) applyViewState(s);
        var t2 = Date.now();
        return { bodies: Object.keys(s.bodies).length,
                 captureMs: (t1 - t0) / n, applyMs: (t2 - t1) / n,
                 bytes: JSON.stringify(s).length };
    }
}
