// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Which entities a 2D world keeps across a reload, and how long their state
// waits (#657).
//
// The game uses objectName as a type tag: its four enemies are all named
// "enemy", and the world is told to file their state under stateKey instead
// (entityKey). A decoy moves like them but opts out (keepState: false), so a
// reload puts it where the code does. Crates the game spawns during play are
// created again in the part "spawned"; one it spawns only for the moment
// (transient) is not, so its saved state waits for nobody and is dropped
// after the world's stateWaitMs.
//
// run_world2d_keys_test.py drives it through the loader's inspector. By hand:
// ./build/bin/claydojo --sbx tools/loader/tests/reload/world2dkeys/Sandbox.qml

import QtQuick
import Box2D
import Clayground.Common
import Clayground.World
import Clayground.Physics

Item {
    id: root
    width: 800; height: 600

    component Enemy: Crate { objectName: "enemy"; property string stateKey: "" }

    ClayWorld2d {
        id: theWorld
        anchors.fill: parent
        components: new Map()
        gravity: Qt.point(0, 0)
        xWuMin: 0; xWuMax: 40
        yWuMin: 0; yWuMax: 30
        pixelPerUnit: 20
        entityKey: "stateKey"

        RectBoxBody { xWu: 0; yWu: 30; widthWu: 40; heightWu: 1; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { xWu: 0; yWu: 1; widthWu: 40; heightWu: 1; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { xWu: 0; yWu: 30; widthWu: 1; heightWu: 30; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { xWu: 39; yWu: 30; widthWu: 1; heightWu: 30; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }

        Enemy { stateKey: "e0"; xWu: 3;  yWu: 27; widthWu: 1;   heightWu: 1;   linearVelocity: Qt.point(7, 3);   angularVelocity: 40 }
        Enemy { stateKey: "e1"; xWu: 8;  yWu: 25; widthWu: 1.5; heightWu: 1;   linearVelocity: Qt.point(-5, 6);  angularVelocity: -90 }
        Enemy { stateKey: "e2"; xWu: 30; yWu: 26; widthWu: 2;   heightWu: 1.5; linearVelocity: Qt.point(-4, -7); angularVelocity: 15 }
        Enemy { stateKey: "e3"; xWu: 34; yWu: 8;  widthWu: 1;   heightWu: 2;   linearVelocity: Qt.point(6, -5);  angularVelocity: 0 }

        Enemy { id: decoy; stateKey: "decoy"; keepState: false; color: "#888"
                xWu: 20; yWu: 15; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(5, 5) }
    }

    // ---- what the game adds ---------------------------------------------

    Component { id: crateComponent; Enemy { color: "#8b3cc5" } }

    // What the game spawned and creates again after a reload: key, x, y,
    // vx, vy. A transient crate is not listed.
    property var spawned: []

    function spawn(rec) {
        if (!rec.transient && !spawned.some(r => r.key === rec.key))
            spawned = spawned.concat([rec]);
        return crateComponent.createObject(theWorld.room, {
            stateKey: rec.key, widthWu: 1, heightWu: 1, xWu: rec.x, yWu: rec.y,
            linearVelocity: Qt.point(rec.vx, rec.vy) });
    }

    function find(key) {
        for (const c of theWorld.room.children)
            if (c && c.stateKey === key) return c;
        return null;
    }

    SceneState {
        name: "spawned"
        save: () => root.spawned
        load: (list) => {
            root.spawned = list;
            for (const rec of list)
                if (!root.find(rec.key)) root.spawn(rec);
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: (m) => root.spawn({ key: "s" + root.spawned.length,
                                       x: m.x / 20, y: (root.height - m.y) / 20,
                                       vx: 6, vy: -4 })
    }

    // ---- what the test reads --------------------------------------------

    function probe() {
        const out = {};
        for (const c of theWorld.room.children) {
            if (!c || !c.stateKey) continue;
            const v = c.body.linearVelocity;
            out[c.stateKey] = { px: c.x, py: c.y, xWu: c.xWu, yWu: c.yWu, r: c.rotation,
                                vx: v.x, vy: v.y, w: c.body.angularVelocity };
        }
        const st = theWorld.clayInspect().entityStates;
        return { crates: out, restoring: Clayground.restoring,
                 waiting: st.waiting, watched: st.watched,
                 stateWaitMs: theWorld.stateWaitMs };
    }
}
