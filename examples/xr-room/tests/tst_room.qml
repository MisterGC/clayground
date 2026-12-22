// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The example room (#672): bodies fall at real speed in a scene where one
// unit is a centimetre.

import QtQuick
import QtQuick3D
import QtTest
import ".."

Item {
    width: 100; height: 100

    // no view: the physics world needs none, and there is no GPU here
    Node { Room { id: room } }

    TestCase {
        id: test
        name: "XrRoom"
        when: windowShown

        // The simulation's own clock from the ball's first step at the top to
        // the lowest place it is seen at. The ball arrives at 6 m/s and moves
        // up to 20 cm in a step, so it bounces off between two steps without
        // ever being seen on the floor: what tells the landing is that it
        // goes up again.
        property bool armed: false
        property bool falling: false
        property real elapsed: 0
        property real lastHeight: 0
        property real landed: -1

        Connections {
            target: room.physics
            function onFrameDone(ms) {
                const y = room.ball.position.y;
                if (test.armed && y > 205) {
                    test.armed = false;
                    test.falling = true;
                    test.elapsed = 0;
                } else if (test.falling && y >= test.lastHeight) {
                    test.falling = false;
                    test.landed = test.elapsed;
                } else if (test.falling) {
                    test.elapsed += ms / 1000;
                }
                test.lastHeight = y;
            }
        }

        function test_ball_falls_two_metres_in_real_time() {
            // The scene starts with a fall of its own. Once that is over, a
            // ball seen at the top is one that was put back there.
            tryVerify(() => room.ball.position.y < 100, 5000, "the physics world runs");
            armed = true;
            room.dropAgain();
            tryVerify(() => landed > 0, 5000, "it lands");
            // sqrt(2 * 2 m / 9.81 m/s^2) = 0.64 s; two steps of 33 ms either way
            verify(Math.abs(landed - 0.64) < 0.07, "fell for " + landed.toFixed(3) + " s");
        }
    }
}
