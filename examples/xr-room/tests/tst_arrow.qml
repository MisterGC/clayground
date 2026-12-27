// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The arrow of the comfort check on the still screen (#706): on the side the
// next mark is, gone once the mark is on the picture.

import QtQuick
import QtQuick3D
import QtTest
import ".."

Item {
    Node {
        // The viewer's room, turned a quarter to the left, and what walks for them
        Node { id: room; position: Qt.vector3d(100, 0, 0); eulerRotation.y: 90
            CourseArrow { id: arrow; camera: eye; screen: screen; wanted: true } }
        Node { id: screen; position: Qt.vector3d(0, 160, 0); eulerRotation.y: 90 }
        Node { id: standIn; PerspectiveCamera { id: eye; y: 160 } }
    }

    TestCase {
        name: "CourseArrow"

        function init() {
            standIn.position = Qt.vector3d(0, 0, 0);
            standIn.eulerRotation = Qt.vector3d(0, 0, 0);
            arrow.target = Qt.vector3d(0, 150, -300);
        }

        function test_side_data() {
            // Degrees to the right of where the picture looks
            return [{ tag: "ahead", at: 0, side: 0 }, { tag: "inside, right", at: 29, side: 0 },
                    { tag: "inside, left", at: -29, side: 0 },
                    { tag: "just outside, right", at: 33, side: 1 }, { tag: "just outside, left", at: -33, side: -1 },
                    { tag: "beside, left", at: -80, side: -1 }, { tag: "behind, right", at: 150, side: 1 },
                    { tag: "behind, left", at: -150, side: -1 }];
        }
        function test_side(d) {
            const a = d.at * Math.PI / 180;
            arrow.target = Qt.vector3d(300 * Math.sin(a), 150, -300 * Math.cos(a));
            compare(arrow.side, d.side);
            compare(arrow.shown, d.side !== 0);
        }

        function test_goes_when_the_viewer_turns_to_the_mark() {
            arrow.target = Qt.vector3d(-300, 150, 0);
            compare(arrow.side, -1);
            standIn.eulerRotation.y = 45;
            compare(arrow.side, -1, "45 degrees are left");
            standIn.eulerRotation.y = 90;
            compare(arrow.side, 0);
            verify(!arrow.shown);
        }

        function test_keeps_its_side_straight_behind() {
            for (const side of [-1, 1]) {
                arrow.target = Qt.vector3d(side * 300, 150, 0);
                compare(arrow.side, side);
                arrow.target = Qt.vector3d(-side * 5, 150, 300);
                compare(arrow.side, side, "though it is a little nearer the other way");
            }
        }

        function test_stands_at_the_edge_of_the_screen() {
            arrow.target = Qt.vector3d(300, 150, 0);
            // The screen looks along +X, so its right is towards -Z
            fuzzyCompare(arrow.scenePosition.x, 0, 1e-3);
            fuzzyCompare(arrow.scenePosition.y, 160, 1e-3);
            fuzzyCompare(arrow.scenePosition.z, -52, 1e-3);
            const points = arrow.sceneRotation.times(Qt.vector3d(1, 0, 0));
            fuzzyCompare(points.z, -1, 1e-4, "and points outwards");
            arrow.target = Qt.vector3d(-300, 150, 0);
            fuzzyCompare(arrow.scenePosition.z, 52, 1e-3);
            fuzzyCompare(arrow.sceneRotation.times(Qt.vector3d(1, 0, 0)).z, 1, 1e-4);
            verify(!arrow.castsShadows && !arrow.receivesShadows);
        }

        function test_shows_only_when_wanted() {
            arrow.target = Qt.vector3d(300, 150, 0);
            arrow.wanted = false;
            verify(!arrow.shown && !arrow.visible);
            arrow.ready = true;
            verify(arrow.visible && !arrow.shown, "only prepared");
            verify(arrow.scale.x < 1e-4);
            arrow.wanted = true;
            verify(arrow.shown);
        }
    }
}
