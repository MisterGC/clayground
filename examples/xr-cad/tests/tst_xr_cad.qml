// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The VR CAD example (#674): which scales a file is offered at, where each
// puts it, and that nobody lands on its table. Runs on the minimal platform:
// nothing is drawn.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Cad
import ".."

Item {
    id: root
    width: 800; height: 600

    Sandbox { id: sandbox }

    TestCase {
        id: test
        name: "XrCad"
        when: windowShown

        readonly property var stage: sandbox.stage
        readonly property var cad: stage.cadView
        readonly property url pulley: Qt.resolvedUrl("../pulley.dxf")

        function near(a, b, what) { verify(Math.abs(a - b) <= 1e-3, what + ": " + a + ", not " + b); }

        function init() {
            stage.yUp = false;
            stage.source = "";
            stage.source = pulley;
            compare(stage.drawing.status, CadFile.Ready, stage.drawing.errorString);
        }

        function test_starts_at_real_size_on_the_table() {
            compare(stage.scaling.text, "1 : 1");
            near(cad.worldSize.x, 33, "33 cm with the line around its foot");
            verify(stage.onTable);
            verify(stage.table.visible);
            verify(cad.y > stage.table.height);
        }

        function test_scale_steps_and_ends() {
            stage.larger();
            compare(stage.scaling.text, "2 : 1");
            near(cad.worldSize.x, 66, "twice the size");
            for (let i = 0; i < 30; ++i) stage.larger();
            compare(stage.scaling.text, "100 : 1");       // 33 m; 200 : 1 is over 60 m
            near(cad.worldSize.x, 3300, "largest");
            for (let i = 0; i < 30; ++i) stage.smaller();
            compare(stage.scaling.text, "1 : 5");         // 6.6 cm; 1 : 10 is under 5 cm
            stage.realSize();
            compare(stage.scaling.text, "1 : 1");
        }

        // The scale a file starts at is its own, whatever was shown before
        function test_another_file_starts_at_its_own_scale() {
            for (let i = 0; i < 30; ++i) stage.larger();
            stage.source = Qt.resolvedUrl("../../cad/pavilion.dxf");
            compare(stage.drawing.status, CadFile.Ready, stage.drawing.errorString);
            compare(stage.scaling.text, "1 : 10");        // some 16 m with its garden
            stage.source = pulley;
            compare(stage.scaling.text, "1 : 1");
        }

        function test_front_edge_stays() {
            stage.realSize();
            near(cad.z + cad.worldSize.z / 2, -10, "on the table, behind its rim");
            while (stage.onTable) stage.larger();
            verify(!stage.table.visible);
            for (let i = 0; i < 4; ++i) {
                near(cad.z + cad.worldSize.z / 2, 0, "on the floor at " + stage.scaling.text);
                verify(cad.y < 1);
                stage.larger();
            }
        }

        function test_y_up() {
            const height = cad.worldSize.y, depth = cad.worldSize.z;
            stage.yUp = true;
            near(cad.worldSize.y, depth, "the file's Y is the height");
            near(cad.worldSize.z, height, "its Z the depth");
        }

        function test_missing_file_is_named() {
            ignoreWarning(/CadFile: none.dxf/);
            stage.source = Qt.resolvedUrl("none.dxf");
            compare(stage.drawing.status, CadFile.Error);
            compare(stage.info[0], "No file shown");
            verify(stage.info[1].length > 0);
            verify(!stage.table.visible);
        }

        function test_keys() {
            keyClick(Qt.Key_Up);
            compare(stage.scaling.text, "2 : 1");
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down);
            compare(stage.scaling.text, "1 : 2");
            keyClick(Qt.Key_R);
            compare(stage.scaling.text, "1 : 1");
        }

        function test_table_top_is_no_ground() {
            const answer = (object) => ({ rayPick: () => ({ objectHit: object, distance: 50,
                scenePosition: Qt.vector3d(0, 75, -20), sceneNormal: Qt.vector3d(0, 1, 0) }) });
            const from = Qt.vector3d(0, 125, -20), down = Qt.vector3d(0, -1, 0);
            const top = stage.castRay(answer(stage.table), from, down, 100);
            verify(top.hit);
            compare(top.normal.y, 0);
            compare(stage.castRay(answer(cad), from, down, 100).normal.y, 1);
            verify(!stage.castRay(answer(cad), from, down, 40).hit, "farther than asked");
        }
    }
}
