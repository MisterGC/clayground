// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// World reload sandbox, declared in QML (#648): a ClayWorld2d keeps its
// entities across a reload without code in the game.
//
// Eight named crates bounce inside four walls, and a sensor in the middle
// counts them. The root has neither viewState() nor applyViewState(): the
// world keeps the place, rotation and velocity of every named crate on its
// own. What the game adds is only what the world cannot know - which crates
// it spawned (the part "spawned" creates them again, the world then puts
// them back) and the sensor's hits (the part "hits").
//
// run_world2d_reload_test.py drives it through the loader's inspector. By
// hand: ./build/bin/claydojo --sbx tools/loader/tests/reload/world2d/Sandbox.qml,
// click to spawn a crate, save this file, and the crates carry on.

import QtQuick
import Box2D
import Clayground.Common
import Clayground.World
import Clayground.Physics

Item {
    id: root
    width: 800; height: 600

    ClayWorld2d {
        id: theWorld
        anchors.fill: parent
        components: new Map()
        gravity: Qt.point(0, 0)
        xWuMin: 0; xWuMax: 40
        yWuMin: 0; yWuMax: 30
        pixelPerUnit: 20

        // The arena: x 1..39, y 1..29 inside the walls. Named, but static:
        // the world leaves them where the code puts them.
        RectBoxBody { objectName: "wall-top"; xWu: 0; yWu: 30; widthWu: 40; heightWu: 1; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { objectName: "wall-bottom"; xWu: 0; yWu: 1; widthWu: 40; heightWu: 1; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { objectName: "wall-left"; xWu: 0; yWu: 30; widthWu: 1; heightWu: 30; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }
        RectBoxBody { objectName: "wall-right"; xWu: 39; yWu: 30; widthWu: 1; heightWu: 30; bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" }

        Sensor { id: sensor; xWu: 14; yWu: 20; widthWu: 12; heightWu: 10 }

        Crate { objectName: "c0"; xWu: 3;  yWu: 27; widthWu: 1;   heightWu: 1;   linearVelocity: Qt.point(7, 3);   angularVelocity: 40 }
        Crate { objectName: "c1"; xWu: 8;  yWu: 25; widthWu: 1.5; heightWu: 1;   linearVelocity: Qt.point(-5, 6);  angularVelocity: -90 }
        Crate { objectName: "c2"; xWu: 30; yWu: 26; widthWu: 2;   heightWu: 1.5; linearVelocity: Qt.point(-4, -7); angularVelocity: 15 }
        Crate { objectName: "c3"; xWu: 34; yWu: 8;  widthWu: 1;   heightWu: 2;   linearVelocity: Qt.point(6, -5);  angularVelocity: 0 }
        Crate { objectName: "c4"; xWu: 5;  yWu: 6;  widthWu: 1.2; heightWu: 1.2; linearVelocity: Qt.point(8, 8);   angularVelocity: 120 }
        Crate { objectName: "c5"; xWu: 18; yWu: 17; widthWu: 1;   heightWu: 1;   linearVelocity: Qt.point(-6, 2);  angularVelocity: -30 }
        Crate { objectName: "c6"; xWu: 22; yWu: 14; widthWu: 0.8; heightWu: 0.8; linearVelocity: Qt.point(3, -9);  angularVelocity: 60 }
        Crate { objectName: "c7"; xWu: 26; yWu: 4;  widthWu: 1.6; heightWu: 0.8; linearVelocity: Qt.point(-9, 4);  angularVelocity: -10 }
    }

    // ---- what the game adds ---------------------------------------------

    Component { id: crateComponent; Crate { color: "#8b3cc5" } }

    // What the game spawned, as records: name, x, y, vx, vy; later: true for
    // a crate the game creates only a turn after the restore.
    property var spawned: []

    function spawn(rec) {
        if (!spawned.some(r => r.name === rec.name))
            spawned = spawned.concat([rec]);
        return crateComponent.createObject(theWorld.room, {
            objectName: rec.name, widthWu: 1, heightWu: 1, xWu: rec.x, yWu: rec.y,
            linearVelocity: Qt.point(rec.vx, rec.vy) });
    }

    function find(name) {
        for (const c of theWorld.room.children)
            if (c && c.objectName === name) return c;
        return null;
    }

    // The game creates its crates again; the world then puts each back
    // where it was, as soon as its body is made.
    SceneState {
        name: "spawned"
        save: () => root.spawned
        load: (list) => {
            root.spawned = list;
            for (const rec of list) {
                if (root.find(rec.name)) continue;
                if (rec.later) Qt.callLater(() => { if (!root.find(rec.name)) root.spawn(rec) });
                else root.spawn(rec);
            }
        }
    }

    SceneState { name: "hits"; target: sensor; properties: ["hits"] }

    MouseArea {
        anchors.fill: parent
        onClicked: (m) => root.spawn({ name: "s" + root.spawned.length,
                                       x: m.x / 20, y: (root.height - m.y) / 20,
                                       vx: 6, vy: -4 })
    }

    // ---- what the test reads --------------------------------------------

    function probe() {
        const out = {};
        for (const c of theWorld.room.children) {
            if (!c || !c.objectName || !("body" in c) || c.bodyType !== Body.Dynamic) continue;
            const v = c.body.linearVelocity;
            out[c.objectName] = { px: c.x, py: c.y, r: c.rotation,
                                  vx: v.x, vy: v.y, w: c.body.angularVelocity };
        }
        return { crates: out, inside: sensor.inside, hits: sensor.hits,
                 skipped: sensor.skipped, restoring: Clayground.restoring,
                 hasViewState: typeof root.viewState === "function" };
    }
}
