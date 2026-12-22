// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What is sent about a body and what is made of it (#702), without a network.

import QtQuick
import QtTest
import "../poses.js" as Poses

TestCase {
    name: "XrMeetPoses"

    function body(ms) { return Poses.madeUp(ms); }
    function apart(a, b) { return a.minus(b).length(); }
    // Between two rotations, in degrees
    function turned(a, b) {
        const d = Math.abs(a.scalar * b.scalar + a.x * b.x + a.y * b.y + a.z * b.z);
        return 2 * Math.acos(Math.min(1, d)) * 180 / Math.PI;
    }

    function test_a_body_comes_out_as_it_went_in() {
        const sent = body(1234);
        const back = Poses.unpack(JSON.parse(JSON.stringify(Poses.pack(sent, null))));
        for (const part of Poses.parts) {
            verify(apart(back[part].p, sent[part].p) < 0.02, part);
            verify(turned(back[part].q, sent[part].q) < 0.1, part);
        }
        verify(back.leftSeen && back.rightSeen);
        const lost = Object.assign({}, sent, { leftSeen: false });
        verify(!Poses.unpack(Poses.pack(lost, null)).leftSeen);
    }

    // A whole turn: a rotation is q or -q, and a headset hands out the one of
    // the two whose first number is positive, so it changes over on the way. Blended halfway, the head must look
    // between the two and not backwards.
    function test_a_blend_never_turns_the_long_way() {
        let before = null, most = 0, flips = 0;
        for (let ms = 0; ms < 16000; ms += 20) {
            const now = body(ms);
            const q = now.head.q;
            if (q.scalar < 0) now.head.q = Qt.quaternion(-q.scalar, -q.x, -q.y, -q.z);
            const plain = Poses.pack(now, null);
            const sent = Poses.pack(now, before);
            if (plain.headS !== sent.headS) flips++;
            if (before) {
                const half = {};
                for (const key in sent) half[key] = (sent[key] + before[key]) / 2;
                most = Math.max(most, turned(Poses.unpack(half).head.q, body(ms - 10).head.q));
            }
            before = sent;
        }
        verify(flips > 0, "the case comes up");
        verify(most < 0.5, "off by " + most + " degrees");
    }

    function test_only_whole_messages_are_drawn() {
        const good = Poses.pack(body(0), null);
        verify(Poses.complete(good));
        verify(!Poses.complete(null));
        verify(!Poses.complete("hello"));
        verify(!Poses.complete({}));
        verify(!Poses.complete(Object.assign({}, good, { rightX: "1" })));
        verify(!Poses.complete(Object.assign({}, good, { headY: NaN })));
        verify(!Poses.complete(Object.assign({}, good, { headY: 1e9 })));
        // A rotation of nothing is none, not a division by zero
        const flat = Poses.unpack(Object.assign({}, good, { headS: 0, headI: 0, headJ: 0, headK: 0 }));
        compare(flat.head.q, Qt.quaternion(1, 0, 0, 0));
    }

    function test_a_teleport_is_told_from_a_walk() {
        const at = (x) => ({ headX: x, headY: 165, headZ: 0 });
        verify(Poses.jumped(at(0), at(200), 16));
        verify(!Poses.jumped(at(0), at(2), 16), "a step");
        verify(!Poses.jumped(at(0), at(25), 16), "a leaning head");
        verify(!Poses.jumped(at(0), at(100), 1000), "a metre while nothing came");
    }

    function test_a_gap_is_glided_over() {
        const shown = body(0), arrived = body(400);
        const gap = Poses.gapTo(shown, arrived);
        verify(apart(shown.right.p, arrived.right.p) > 20, "there is a gap");
        const first = Poses.bridged(arrived, gap, Poses.shareLeft(gap, 0));
        verify(apart(first.right.p, shown.right.p) < 0.01, "it starts where the hand is");
        verify(turned(first.right.q, shown.right.q) < 0.1);
        const last = Poses.bridged(arrived, gap, Poses.shareLeft(gap, gap.ms));
        verify(apart(last.right.p, arrived.right.p) < 0.01, "and ends where it should be");
        verify(turned(last.right.q, arrived.right.q) < 0.1);
        // The longer the way, the longer it takes: about 4 m/s at the fastest
        verify(gap.ms > 150 && gap.ms <= 400, gap.ms);
        compare(Poses.gapTo(shown, body(5)).ms, 150);
        let before = 1;
        for (let ms = 0; ms <= gap.ms; ms += 10) {
            const share = Poses.shareLeft(gap, ms);
            verify(share <= before);
            before = share;
        }
    }

    function test_nobody_starts_inside_the_other() {
        compare(Poses.freeSpot([]), Poses.spots[0]);
        compare(Poses.freeSpot([Poses.spots[0].p]), Poses.spots[1], "face to face");
        // Wherever the first one has walked to, the second is a metre away or
        // more
        for (let x = -300; x <= 300; x += 20)
            for (let z = -300; z <= 300; z += 20) {
                const p = Poses.freeSpot([Qt.vector3d(x, 0, z)]).p;
                verify(Math.hypot(p.x - x, p.z - z) >= 100, x + " " + z);
            }
    }
}
