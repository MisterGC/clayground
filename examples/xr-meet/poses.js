// (c) Clayground Contributors - MIT License, see "LICENSE" file

// What one person sends the other about their body, and what is made of it.
// A pose is where something is and how it is turned, in the scene: {p, q}.
// A body is {head, left, right, leftSeen, rightSeen}; a controller the
// headset has lost is not seen. Whoever points at something has a pointer as
// well, {from, end, meets}: what it comes from, "left", "right" or "window",
// the place it ends at, and whether it meets something there. The place is
// sent and not only the way to it: the others may see another scene for a
// moment, and are shown where this person points all the same (#746).

.pragma library

const parts = ["head", "left", "right"];
// As numbers from 1
const beams = ["left", "right", "window"];
// Farther than this is no place somebody could be at or point to
const farthest = 1e6;

// Flat numbers, as a StateInterpolator blends them. A tenth of a millimetre
// and a hundredth of a degree are finer than the headset is.
// `before` is what was sent last: a rotation can be written in two ways, q
// and -q, and the one nearer to the last is sent, or the blend between two
// messages would turn the long way around.
function pack(body, before) {
    const m = {};
    for (const part of parts) {
        const p = body[part].p;
        let q = body[part].q;
        if (before) {
            const dot = q.scalar * before[part + "S"] + q.x * before[part + "I"]
                      + q.y * before[part + "J"] + q.z * before[part + "K"];
            if (dot < 0) q = Qt.quaternion(-q.scalar, -q.x, -q.y, -q.z);
        }
        m[part + "X"] = round(p.x, 100);
        m[part + "Y"] = round(p.y, 100);
        m[part + "Z"] = round(p.z, 100);
        m[part + "S"] = round(q.scalar, 10000);
        m[part + "I"] = round(q.x, 10000);
        m[part + "J"] = round(q.y, 10000);
        m[part + "K"] = round(q.z, 10000);
    }
    m.leftSeen = body.leftSeen ? 1 : 0;
    m.rightSeen = body.rightSeen ? 1 : 0;
    // Nothing of it is sent while nobody points
    const pointer = body.pointer;
    if (pointer && isPlace(pointer.end.x, pointer.end.y, pointer.end.z)) {
        m.beam = beams.indexOf(pointer.from) + 1;
        m.meets = pointer.meets ? 1 : 0;
        m.endX = round(pointer.end.x, 100);
        m.endY = round(pointer.end.y, 100);
        m.endZ = round(pointer.end.z, 100);
    }
    return m;
}

// What must not be blended: a hand that comes back is there at once and does
// not fly in from where it was lost
const stepped = ["leftSeen", "rightSeen", "beam", "meets"];

function unpack(m) {
    const body = { leftSeen: m.leftSeen === 1, rightSeen: m.rightSeen === 1,
                   pointer: m.beam ? { from: beams[m.beam - 1], meets: m.meets === 1,
                                       end: endOf(m) } : null };
    for (const part of parts) {
        body[part] = {
            p: Qt.vector3d(m[part + "X"], m[part + "Y"], m[part + "Z"]),
            q: unit(m[part + "S"], m[part + "I"], m[part + "J"], m[part + "K"])
        };
    }
    return body;
}

function endOf(m) { return Qt.vector3d(m.endX, m.endY, m.endZ); }

// Every number there and finite: what comes from outside is drawn
function complete(m) {
    if (!m || typeof m !== "object") return false;
    for (const part of parts)
        for (const axis of ["X", "Y", "Z", "S", "I", "J", "K"])
            if (!isPlace(m[part + axis])) return false;
    return m.beam === undefined
        || (beams[m.beam - 1] !== undefined && (m.meets === 0 || m.meets === 1)
            && isPlace(m.endX, m.endY, m.endZ));
}
function isPlace(...numbers) {
    return numbers.every(v => Number.isFinite(v) && Math.abs(v) <= farthest);
}

// Whether somebody got from one message to the next by a jump, a teleport,
// and not by moving: faster than 10 m/s and by more than 30 cm. A jump is
// shown as one; a slide through the room would be a lie.
function jumped(from, to, ms) {
    const way = Math.hypot(to.headX - from.headX, to.headY - from.headY, to.headZ - from.headZ);
    return way > 30 && way > Math.max(0, ms);          // 10 m/s is 1 cm in 1 ms
}

// ---------------------------------------------------------------- after a gap

// Once messages come again after a gap, the body is somewhere else than where
// it was last shown. What lies between is taken over and worked off, so that a
// hand glides there: within 150 ms, or as long as 4 m/s need for the way, and
// never longer than 400 ms.
function gapTo(shown, arrived) {
    const gap = {};
    let way = 0;
    for (const part of parts) {
        gap[part] = { p: shown[part].p.minus(arrived[part].p),
                      q: shown[part].q.times(arrived[part].q.inverted()) };
        way = Math.max(way, gap[part].p.length());
    }
    // In the middle it is half as fast again as on average
    gap.ms = Math.min(400, Math.max(150, 1.5 * way / 0.4));
    // The place pointed at glides along, however far it is: a small turn of a
    // hand moves it by metres
    if (shown.pointer && arrived.pointer)
        gap.end = shown.pointer.end.minus(arrived.pointer.end);
    return gap;
}

// `share` of the gap is left, 1 to 0
function bridged(body, gap, share) {
    const out = { leftSeen: body.leftSeen, rightSeen: body.rightSeen, pointer: body.pointer };
    if (gap.end && body.pointer)
        out.pointer = Object.assign({}, body.pointer, { end: body.pointer.end.plus(gap.end.times(share)) });
    for (const part of parts) {
        const q = gap[part].q;
        const sign = q.scalar < 0 ? -1 : 1;             // the short way around
        const rest = unit(1 - share + share * sign * q.scalar,
                          share * sign * q.x, share * sign * q.y, share * sign * q.z);
        out[part] = { p: body[part].p.plus(gap[part].p.times(share)),
                      q: rest.times(body[part].q) };
    }
    return out;
}

// What is left of a gap `ms` after it ended; gentle at both ends
function shareLeft(gap, ms) {
    const t = Math.min(1, Math.max(0, ms / gap.ms));
    return 1 - t * t * (3 - 2 * t);
}

// ---------------------------------------------------------------- a beam

// Where the beam of a body with a pointer starts: in the hand, or at the lower
// edge of the screen somebody at a window looks out of
function beamStart(body) {
    if (body.pointer.from !== "window") return body[body.pointer.from].p;
    return body.head.p.plus(body.head.q.times(Qt.vector3d(0, -12, -22)));
}

// How something at `from` is turned so that its own -z goes to `to`, the short
// way around, and how far that is
function toward(from, to) {
    const way = to.minus(from), length = way.length();
    if (length < 1e-6) return { q: Qt.quaternion(1, 0, 0, 0), length: 0 };
    const d = way.times(1 / length);
    // Straight back there are many short ways
    if (d.z > 0.999999) return { q: Qt.quaternion(0, 0, 1, 0), length: length };
    return { q: unit(1 - d.z, d.y, -d.x, 0), length: length };
}

// ---------------------------------------------------------------- where to stand

// Around the middle of the place, 1.2 m from it and facing it: two people
// look at each other over 2.4 m
const spots = [
    { p: Qt.vector3d(0, 0, 120), yaw: 0 },
    { p: Qt.vector3d(0, 0, -120), yaw: 180 },
    { p: Qt.vector3d(120, 0, 0), yaw: 90 },
    { p: Qt.vector3d(-120, 0, 0), yaw: -90 }
];

// The spot farthest from everybody who is there already, wherever they have
// walked to; the first one when there is nobody
function freeSpot(heads) {
    let best = spots[0], far = -1;
    if (heads.length === 0) return best;
    for (const spot of spots) {
        const nearest = Math.min(...heads.map(h => Math.hypot(h.x - spot.p.x, h.z - spot.p.z)));
        if (nearest > far + 1) { far = nearest; best = spot; }
    }
    return best;
}

// ---------------------------------------------------------------- a made-up person

// Somebody who walks in a circle and waves, for a test with nobody there. The
// place depends on the time alone, so whoever has the same clock can say where
// each hand should be at any moment. A hand moves at up to 2.5 m/s, a brisk
// wave; the head walks at 0.8 m/s.
function madeUp(ms) {
    const t = ms / 1000;
    const a = t * 80 / 70;                              // on a circle of 70 cm, off the table
    const yaw = -a - Math.PI / 2;
    const turn = quaternionY(yaw + 0.4 * Math.sin(t * 1.3));
    const body = quaternionY(yaw);
    const head = Qt.vector3d(70 * Math.cos(a), 165 + 2 * Math.sin(t * 11),
                             -190 + 70 * Math.sin(a));
    const hand = (side, phase) => ({
        p: head.plus(body.times(Qt.vector3d(side * (28 + 25 * Math.sin(t * 9 + phase)),
                                            -25 + 12 * Math.cos(t * 9 + phase), -35))),
        q: body.times(quaternionZ(-side * 0.6 * Math.sin(t * 9 + phase)))
    });
    return { head: { p: head, q: turn }, left: hand(-1, 1), right: hand(1, 0),
             leftSeen: true, rightSeen: true };
}

// ---------------------------------------------------------------- little helpers

function round(v, steps) { return Math.round(v * steps) / steps; }
function unit(s, x, y, z) {
    const n = Math.hypot(s, x, y, z);
    return n > 1e-6 ? Qt.quaternion(s / n, x / n, y / n, z / n) : Qt.quaternion(1, 0, 0, 0);
}
function quaternionY(a) { return Qt.quaternion(Math.cos(a / 2), 0, Math.sin(a / 2), 0); }
function quaternionZ(a) { return Qt.quaternion(Math.cos(a / 2), 0, 0, Math.sin(a / 2)); }
