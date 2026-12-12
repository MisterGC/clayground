// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What the 3D world reload test reads (#661): the speed of every named
// dynamic body, measured here from the last two frames of the physics world
// and not taken from the world, which measures it the same way to keep it.

import QtQuick

QtObject {
    id: motion
    property var world: null
    property int frames: 0
    property var last: ({})

    property Connections _frames: Connections {
        target: motion.world ? motion.world.physics : null
        function onFrameDone(ms) {
            ++motion.frames;
            for (const c of motion.world.root.children) {
                if (!c || !c.objectName || typeof c.reset !== "function" || c.isKinematic) continue;
                const p = c.position;
                let m = motion.last[c.objectName];
                if (!m) m = motion.last[c.objectName] = { prev: null, cur: null, dt: 0 };
                m.prev = m.cur;
                m.cur = [p.x, p.y, p.z];
                m.dt = ms / 1000;
            }
        }
    }

    function speedOf(name) {
        const m = last[name];
        if (!m || !m.prev || !(m.dt > 0)) return null;
        const d = [m.cur[0] - m.prev[0], m.cur[1] - m.prev[1], m.cur[2] - m.prev[2]];
        return Math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / m.dt;
    }

    // Every named entity of the world: its kind, place, turn (a quaternion,
    // w first) and the speed measured above.
    function probe() {
        const out = {};
        for (const c of world.root.children) {
            if (!c || !c.objectName) continue;
            const kind = typeof c.teleport === "function" ? "character"
                       : typeof c.reset === "function" ? (c.isKinematic ? "kinematic" : "dynamic")
                       : "static";
            const p = c.position, q = c.rotation;
            out[c.objectName] = { kind: kind, p: [p.x, p.y, p.z], q: [q.scalar, q.x, q.y, q.z],
                                  speed: speedOf(c.objectName) };
        }
        return out;
    }
}
