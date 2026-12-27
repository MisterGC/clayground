// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// XrSticks fed made-up stick values (#672): what the right stick means when it
// is not pushed straight, and that one push means one thing.

import QtQuick
import QtTest
import Clayground.Xr

TestCase {
    name: "XrSticks"

    Component { id: sticksComponent; XrSticks {} }

    function make() { return createTemporaryObject(sticksComponent, this); }

    function test_rest() {
        const s = make();
        s.read(0, 0, 0, 0);
        compare(s.moveStick, Qt.vector2d(0, 0));
        compare(s.turnStick, 0);
        verify(!s.teleportAiming);
    }

    function test_left_stick_walks() {
        const s = make();
        s.read(0.25, -0.5, 0, 0);
        compare(s.moveStick, Qt.vector2d(0.25, -0.5));
    }

    function test_right_stick_data() {
        return [
            { tag: "sideways turns",             x: 0.9,  y: 0.1,  turn: 0.9,  aims: false },
            { tag: "to the left too",            x: -0.8, y: -0.3, turn: -0.8, aims: false },
            { tag: "a little sideways",          x: 0.4,  y: 0.1,  turn: 0.4,  aims: false },
            { tag: "forward aims",               x: 0.1,  y: 0.9,  turn: 0,    aims: true },
            { tag: "diagonal, further forward",  x: 0.68, y: 0.74, turn: 0,    aims: true },
            { tag: "diagonal, further sideways", x: 0.74, y: 0.72, turn: 0.74, aims: false },
            { tag: "half forward does nothing",  x: 0.1,  y: 0.5,  turn: 0,    aims: false },
            { tag: "backward does nothing",      x: 0.1,  y: -1,   turn: 0,    aims: false }
        ];
    }

    function test_right_stick(d) {
        const s = make();
        s.read(0, 0, d.x, d.y);
        compare(s.turnStick, d.turn);
        compare(s.teleportAiming, d.aims);
    }

    function test_aiming_never_turns() {
        const s = make();
        s.read(0, 0, 0, 1);
        s.read(0, 0, 0.9, 0.3);
        verify(s.teleportAiming, "swept sideways, still aiming");
        compare(s.turnStick, 0);
        s.read(0, 0, 0.1, 0.1);
        verify(!s.teleportAiming, "let go");
        s.read(0, 0, 0.9, 0.1);
        compare(s.turnStick, 0.9, "the next push turns");
    }

    function test_turning_never_aims() {
        const s = make();
        s.read(0, 0, 0.9, 0);
        s.read(0, 0, 0.1, 0.95);
        verify(!s.teleportAiming, "swept forward, still no teleport");
        s.read(0, 0, 0, 0);
        s.read(0, 0, 0, 0.95);
        verify(s.teleportAiming, "the next push aims");
    }

    function test_left_main_hand_swaps_the_sticks() {
        const s = make();
        s.mainHand = "left";
        s.read(0.9, 0.1, 0.25, -0.5);
        compare(s.moveStick, Qt.vector2d(0.25, -0.5), "the right one walks");
        compare(s.turnStick, 0.9, "the left one turns");
        s.read(0, 0, 0, 0);
        s.read(0, 1, 0, 0);
        verify(s.teleportAiming, "and aims");
    }

    function test_teleport_only() {
        const s = make();
        s.movement = "teleport";
        s.read(0, 1, 0.1, 0.9);
        compare(s.moveStick, Qt.vector2d(0, 0), "no stick walk");
        verify(s.teleportAiming);
    }

    function test_stick_only() {
        const s = make();
        s.movement = "stick";
        s.read(0, 1, 0.1, 0.9);
        compare(s.moveStick, Qt.vector2d(0, 1));
        verify(!s.teleportAiming, "a push forward aims nothing");
        s.read(0, 1, 0.9, 0.3);
        compare(s.turnStick, 0, "and does not become a turn");
        s.read(0, 0, 0, 0);
        s.read(0, 0, 0.9, 0);
        compare(s.turnStick, 0.9);
    }

    function test_release() {
        const s = make();
        s.read(0, 1, 0, 1);
        s.release();
        compare(s.moveStick, Qt.vector2d(0, 0));
        verify(!s.teleportAiming);
    }
}
