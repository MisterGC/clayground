// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// World reload sandbox, loaded from an SVG map (#648). The arena, the sensor
// and the crates come from map.svg; each crate is named after its SVG
// element id ("crate-1" ...), except the one whose map entry gives it the
// name "hero". The world keeps them across a reload by those names; the
// state comes back before the map is loaded, and each crate takes its own
// when the map makes it.
//
// Nothing moves until kick() gives every crate a velocity: run by the test,
// or by a click. By hand: ./build/bin/claydojo --sbx
// tools/loader/tests/reload/world2d/map/Sandbox.qml, click, save this file.

import QtQuick
import Box2D
import Clayground.Common
import Clayground.World
import Clayground.Physics
import ".."

Item {
    id: root
    width: 800; height: 600

    Component { id: crateComp; Crate {} }
    Component { id: wallComp; RectBoxBody { bodyType: Body.Static; restitution: 1; friction: 0; color: "#445" } }
    Component { id: sensorComp; Sensor {} }

    ClayWorld2d {
        id: theWorld
        anchors.fill: parent
        scene: "map.svg"
        components: new Map([["Crate", crateComp], ["Wall", wallComp], ["Sensor", sensorComp]])
        gravity: Qt.point(0, 0)
        pixelPerUnit: 20
        onMapEntityCreated: (obj, groupId, compName) => { if (compName === "Sensor") root.sensor = obj }
    }

    property var sensor: null

    // The sensor's hits: an effect, kept by the game.
    SceneState {
        name: "hits"
        save: () => ({ hits: root.sensor ? root.sensor.hits : 0 })
        load: (s) => { root._hits = s.hits; if (root.sensor) root.sensor.hits = s.hits }
    }
    property int _hits: -1
    onSensorChanged: if (sensor && _hits >= 0) sensor.hits = _hits

    function crates() {
        const out = [];
        for (const c of theWorld.room.children)
            if (c && c.objectName && ("body" in c) && c.bodyType === Body.Dynamic) out.push(c);
        return out;
    }

    function kick() {
        const all = crates();
        for (let i = 0; i < all.length; ++i) {
            all[i].body.linearVelocity = Qt.point(((i * 7) % 13) - 6, ((i * 5) % 11) - 5);
            all[i].body.angularVelocity = ((i * 37) % 120) - 60;
        }
        return all.length;
    }

    MouseArea { anchors.fill: parent; onClicked: root.kick() }

    function probe() {
        const out = {};
        for (const c of crates()) {
            const v = c.body.linearVelocity;
            out[c.objectName] = { px: c.x, py: c.y, r: c.rotation,
                                  vx: v.x, vy: v.y, w: c.body.angularVelocity };
        }
        return { crates: out,
                 names: theWorld.room.children.filter(c => c && c.objectName).map(c => c.objectName),
                 inside: sensor ? sensor.inside : -1, hits: sensor ? sensor.hits : -1,
                 skipped: sensor ? sensor.skipped : -1, restoring: Clayground.restoring,
                 hasViewState: typeof root.viewState === "function" };
    }
}
