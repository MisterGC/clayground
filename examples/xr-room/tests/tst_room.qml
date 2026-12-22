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

        property real elapsed: 0
        property real landed: -1
        Connections {
            target: room.physics
            function onFrameDone(ms) {
                test.elapsed += ms / 1000;
                // the ball is 30 cm across: within a centimetre of the floor
                if (test.landed < 0 && room.ball.position.y < 16) test.landed = test.elapsed;
            }
        }

        function test_ball_falls_two_metres_in_real_time() {
            // A frame of the start first, then the clock of the simulation
            tryVerify(() => elapsed > 0, 5000, "the physics world runs");
            room.dropAgain();
            tryVerify(() => room.ball.position.y > 205, 2000, "back at the top");
            elapsed = 0;
            landed = -1;
            tryVerify(() => landed > 0, 5000, "it lands");
            // sqrt(2 * 2 m / 9.81 m/s^2) = 0.64 s; two steps of 33 ms either way
            verify(Math.abs(landed - 0.64) < 0.07, "fell for " + landed.toFixed(3) + " s");
        }
    }
}
