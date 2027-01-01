// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The example with the large plant (#856): all of it is read, and what the mouse
// is on says its name. Runs on the minimal platform: nothing is drawn.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Cad
import ".."

Item {
    id: root
    width: 800; height: 600

    Sandbox { id: sandbox }
    SignalSpy { id: ready; target: sandbox.hall; signalName: "ready" }

    TestCase {
        name: "CadPlant"
        when: windowShown

        function test_all_of_the_plant() {
            tryVerify(() => ready.count > 0, 60000);
            const hall = sandbox.hall;
            compare(hall.drawing.partCount, 6372);
            verify(hall.drawing.triangleCount > 1000000, String(hall.drawing.triangleCount));
            compare(hall.drawing.incompletePartCount, 0);
            verify(hall.plant._drawn.pieces.length <= 64, "few enough to draw");
            compare(hall.plant._drawn.shownTriangles, hall.drawing.triangleCount);
            verify(hall.state_.startsWith("6,372 parts"), hall.state_);
            // Six by six bays of 9 by 7 m
            fuzzyCompare(hall.plant.worldSize.x, 5400, 200);
            fuzzyCompare(hall.plant.worldSize.z, 4200, 200);
            // From above onto a tank
            const tank = hall.plant.findNamed("Tank", Qt.vector3d(0, 0, 0));
            verify(tank.hit);
            const met = hall.plant.castRay(tank.middle.plus(Qt.vector3d(0, 1000, 0)), Qt.vector3d(0, -1, 0), 5000);
            compare(met.part.name, "Tank");
            const words = hall.describe(met.part);
            compare(words[0], "Tank");
            verify(/^CONTENT (Water|Oil)  \u00b7  TAG T-\d+  \u00b7  in Bay \d+  \u00b7  layer Tanks$/.test(words[1]), words[1]);
            compare(hall.describe(null), ["", ""]);
        }
    }
}
