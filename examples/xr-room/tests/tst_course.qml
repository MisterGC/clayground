// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The comfort check (#673): two minutes whatever is reached, places counted in
// their order, and a mark kept for each way of moving. That the way is clear
// for a stick walk needs the room's rays, which need a GPU: it was walked in
// the window version.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Canvas3D
import Clayground.Storage
import ".."

Item {
    id: top
    width: 900; height: 400

    Node { id: viewer }
    Locomotion3D { id: walker; origin: viewer; running: false }
    Node { Course { id: course; walker: walker } }
    MarkBoard { id: board }
    KeyValueStore { id: store; name: "xr-room-course" }

    TestCase {
        name: "XrRoomCourse"
        when: windowShown

        SignalSpy { id: finished; target: course; signalName: "finished" }
        SignalSpy { id: marked; target: board; signalName: "marked" }

        function init() {
            finished.clear();
            marked.clear();
            store.remove("marks");
            walker.placeRoom(Qt.vector3d(0, 0, 250));
        }
        function cleanupTestCase() { store.remove("marks"); }

        function stand(p) { walker.placeRoom(Qt.vector3d(p.x, p.y, p.z)); }

        function test_takes_two_minutes() {
            course.start();
            for (let i = 0; i < 119; ++i) course.step(1);
            verify(course.running);
            compare(finished.count, 0);
            course.step(1);
            verify(!course.running);
            compare(finished.count, 1);
            compare(course.reached, 0, "nobody moved");
        }

        function test_places_in_order() {
            course.start();
            const first = course.place;
            stand({ x: first.x + 60, y: 0, z: first.z });
            course.step(0.1);
            compare(course.reached, 0, "beside it");
            stand(first);
            course.step(0.1);
            compare(course.reached, 1);
            verify(course.place !== first, "the next one is marked");
            course.step(0.1);
            compare(course.reached, 1, "and has to be gone to");
            course.stop();
        }

        function test_the_platform_counts_from_above_only() {
            course.start();
            while (course.place.y === 0) { stand(course.place); course.step(0.1); }
            const up = course.place;
            const before = course.reached;
            stand({ x: up.x, y: 0, z: up.z });
            course.step(0.1);
            compare(course.reached, before);
            stand(up);
            course.step(0.1);
            compare(course.reached, before + 1);
            course.stop();
        }

        function test_marks_are_kept_for_each_preset() {
            board.ask("default");
            mouseClick(findChild(board, "mark:3"));
            compare(marked.count, 1);
            compare(marked.signalArguments[0][0], 3);
            verify(board.answered);
            board.ask("comfortable");
            verify(!board.answered);
            mouseClick(findChild(board, "mark:0"));
            const marks = JSON.parse(store.get("marks", "{}"));
            compare(marks["default"], 3);
            compare(marks["comfortable"], 0);
        }
    }
}
