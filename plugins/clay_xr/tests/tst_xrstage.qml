// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// XrStage (#700): the scene of a View3D goes into the headset's view and out
// again, and the person stays where they are. There is no headset here: where
// the head is and what is below it is made up.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Xr

Item {
    id: top
    width: 200; height: 200

    NoteFile { id: files }
    Node { id: holder }

    Component {
        id: stageComponent
        XrStage { comfort.storeName: ""; askAtFirstStart: false }
    }

    // What a sandbox looks like: the camera in a node, something on the camera
    Component {
        id: sandbox
        Item {
            id: sbx
            property alias view: view
            property alias camera: cam
            property alias viewer: viewer
            property alias lamp: lamp
            property alias sky: sky
            width: 200; height: 200
            View3D {
                id: view
                anchors.fill: parent
                camera: cam
                environment: SceneEnvironment { id: sky; clearColor: "#3060a0" }
                Node {
                    id: viewer
                    position: Qt.vector3d(100, 0, 40)
                    PerspectiveCamera {
                        id: cam
                        position: Qt.vector3d(0, 500, 0)
                        eulerRotation: Qt.vector3d(-30, 90, 0)
                        PointLight { id: lamp }
                    }
                }
                PerspectiveCamera {}
                Model { source: "#Cube" }
            }
        }
    }
    Component {
        id: noCameraNamed
        Item {
            property alias view: view
            View3D {
                id: view
                Node { PerspectiveCamera { position: Qt.vector3d(7, 100, 9) } }
            }
        }
    }

    TestCase {
        name: "XrStage"
        when: windowShown

        SignalSpy { id: arrived; signalName: "arrived" }

        function makeStage() {
            const s = createTemporaryObject(stageComponent, holder);
            verify(s, "the stage is made");
            arrived.target = s;
            arrived.clear();
            // A head somewhere in its room, 160 cm up
            s.locomotion.headPosition = Qt.vector3d(30, 160, -20);
            s._tracking = true;
            return s;
        }
        function ground(height) {
            return (from, dir, length) => dir.y < 0 && from.y > height
                ? { hit: true, distance: from.y - height, normal: Qt.vector3d(0, 1, 0),
                    position: Qt.vector3d(from.x, height, from.z) }
                : { hit: false };
        }
        function near(a, b, what) {
            verify(Math.abs(a - b) < 0.01, what + ": " + a + " instead of " + b);
        }
        function standsAt(s, x, ground, z, yaw) {
            const head = s.locomotion.headScenePosition();
            near(head.x, x, "x");
            near(head.z, z, "z");
            near(s.locomotion.groundPosition().y, ground, "the ground");
            near(head.y, ground + 160, "the head");
            near(s.locomotion.origin.eulerRotation.y, yaw, "the direction");
        }

        function test_it_says_there_is_no_headset() {
            const s = createTemporaryObject(stageComponent, holder);
            verify(!s.works(), "known at once, before initializeFailed");
            verify(!s.quitOnSessionEnd, "a tool goes on when the session ends");
        }

        function test_the_scene_moves_in() {
            const s = makeStage();
            const sbx = createTemporaryObject(sandbox, top);
            const nodes = [];
            for (let i = 0; i < sbx.view.scene.children.length; ++i)
                nodes.push(sbx.view.scene.children[i]);
            verify(nodes.length >= 3);
            s.takeOver(sbx.view, true);
            compare(sbx.view.scene.children.length, 1, "a plain sky is all that is left in the view");
            compare(sbx.view.scene.children[0], sbx.view.environment);
            for (const n of nodes) compare(n.parent, s.content);
            compare(sbx.lamp.parent, sbx.camera, "what hangs on the camera still does");
            compare(s._sky, sbx.sky, "the sky comes along");
            compare(sbx.sky.antialiasingMode, SceneEnvironment.MSAA);
        }

        // The Dojo takes pictures for its agent in the window of this view (#798). It
        // finds the parts by these names (tools/loader/agentpicture.cpp), and without
        // one of them it only says that there is no picture.
        function test_what_the_dojo_takes_pictures_with() {
            const s = makeStage();
            verify("_still" in s && s._still, "the still screen");
            verify("canvas" in s._still, "the item beside the headset's picture");
            compare(s._still.canvas, null, "none while nothing is drawn");
            verify(s._sky instanceof SceneEnvironment, "what the headset shows as its sky");
            verify("head" in s && s.head, "the eyes");
            verify(s.head.clipNear > 0 && s.head.clipFar > s.head.clipNear, "how far they see");
        }

        function test_an_antialiasing_of_its_own_is_kept() {
            const s = makeStage();
            const sbx = createTemporaryObject(sandbox, top);
            sbx.sky.antialiasingMode = SceneEnvironment.SSAA;
            s.takeOver(sbx.view, true);
            compare(sbx.sky.antialiasingMode, SceneEnvironment.SSAA);
        }

        function test_the_view_keeps_its_camera() {
            const s = makeStage();
            const sbx = createTemporaryObject(sandbox, top);
            s.takeOver(sbx.view, true);
            compare(sbx.view.camera, sbx.camera);
        }

        // The camera is 500 up at (100, 40), looking along -X
        function test_start_on_the_ground_under_the_camera_data() {
            return [
                { tag: "a terrain above 0", height: 220 },
                { tag: "a floor below 0", height: -80 }
            ];
        }
        function test_start_on_the_ground_under_the_camera(data) {
            const s = makeStage();
            s.locomotion.castRay = ground(data.height);
            const sbx = createTemporaryObject(sandbox, top);
            s.takeOver(sbx.view, true);
            tryCompare(arrived, "count", 1);
            standsAt(s, 100, data.height, 40, 90);
            compare(s.startPosition.y, data.height, "recenter() comes back to the same ground");
        }

        function test_without_ground_the_start_is_at_0() {
            const s = makeStage();
            s.locomotion.castRay = () => ({ hit: false });
            const sbx = createTemporaryObject(sandbox, top);
            s.takeOver(sbx.view, true);
            standsAt(s, 100, 0, 40, 90);
            tryCompare(arrived, "count", 1);
            standsAt(s, 100, 0, 40, 90);
            verify(!s.arriving);
        }

        // What a scene loads by itself is there a few pictures later
        function test_ground_that_comes_late_is_found() {
            const s = makeStage();
            let looks = 0;
            s.locomotion.castRay = (from, dir, length) =>
                dir.y < 0 && ++looks > 4 ? ground(120)(from, dir, length) : { hit: false };
            const sbx = createTemporaryObject(sandbox, top);
            s.takeOver(sbx.view, true);
            tryCompare(arrived, "count", 1);
            standsAt(s, 100, 120, 40, 90);
        }

        function test_a_camera_nobody_named_is_found() {
            const s = makeStage();
            s.locomotion.castRay = () => ({ hit: false });
            const sbx = createTemporaryObject(noCameraNamed, top);
            s.takeOver(sbx.view, true);
            standsAt(s, 7, 0, 9, 0);
        }

        // The point of it all: a reload does not move the person, wherever they
        // walked and turned, and however the new scene's camera stands
        function test_the_next_scene_leaves_the_person_where_they_are() {
            const s = makeStage();
            s.locomotion.castRay = ground(0);
            const first = createTemporaryObject(sandbox, top);
            s.takeOver(first.view, true);
            tryCompare(arrived, "count", 1);

            s.locomotion.placeHead(Qt.vector3d(-250, 35, 600), -60);
            s.locomotion.headPosition = Qt.vector3d(-55, 160, 80);   // a step for real
            const head = s.locomotion.headScenePosition();
            const room = s.locomotion.origin.position;
            const turned = s.locomotion.origin.rotation;

            const second = createTemporaryObject(sandbox, top);
            second.viewer.position = Qt.vector3d(9000, 0, 0);
            s.letGo();
            first.destroy();
            s.takeOver(second.view, false);
            wait(100);
            compare(arrived.count, 1, "no new start");
            compare(s.locomotion.headScenePosition(), head);
            compare(s.locomotion.origin.position, room);
            compare(s.locomotion.origin.rotation, turned);
            compare(second.camera.parent.parent, s.content);
            compare(s.content.children.length, 4, "only the second scene is in it");
        }

        // A save, for the person in the headset: another scene, the same notes (#735)
        function test_notes_stay_when_the_scene_is_exchanged() {
            const s = makeStage();
            s.notes.folder = files.folder()
                + "/clay-xrstage-suite-" + Date.now();
            s.locomotion.castRay = ground(0);
            s.notes.scene = "sandbox";
            s.notes.on = true;
            const first = createTemporaryObject(sandbox, top);
            s.takeOver(first.view, true);
            const place = Qt.vector3d(10, 20, 30);
            s.notes.add(place, "too low", Qt.vector3d(0, 0, 1), "cube");
            s.notes._begin(Qt.vector3d(1, 2, 3), Qt.vector3d(0, 1, 0), "");
            s.notes._draftText = "half a";

            const second = createTemporaryObject(sandbox, top);
            s.letGo();
            first.destroy();
            s.notes.scene = "sandbox";
            s.takeOver(second.view, false);
            wait(50);
            compare(s.notes.count, 1);
            compare(s._noteMarks.item._drawnAt(0).place, place, "where it was");
            verify(s.notes.on && s.notes.writing, "in the middle of writing one");
            compare(s.notes._draftText, "half a");
            s.notes.scene = "another";
            compare(s.notes.count, 0, "another sandbox has its own");
            verify(!s.notes.writing);
        }

        function test_letting_go_leaves_a_sky() {
            const s = makeStage();
            const own = s._sky;
            verify(own);
            const sbx = createTemporaryObject(sandbox, top);
            s.takeOver(sbx.view, true);
            s.letGo();
            compare(s._sky, own);
            compare(s.content.children.length, 0);
        }
    }
}
