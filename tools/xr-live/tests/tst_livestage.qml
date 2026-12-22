// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The stage of the app itself (#676), not a stand-in: what it adds to XrStage
// must leave alone what XrStage does. There is no headset here: where the head
// is is made up.

import QtQuick
import QtQuick3D
import QtTest
import ".."

Item {
    id: top
    width: 200; height: 200

    Node { id: holder }

    Component {
        id: stageComponent
        LiveStage { comfort.storeName: ""; askAtFirstStart: false }
    }
    Component {
        id: sandbox
        Item {
            property alias view: view
            property alias sky: sky
            property alias thing: thing
            View3D {
                id: view
                environment: SceneEnvironment { id: sky; clearColor: "#3060a0" }
                PerspectiveCamera { y: 200 }
                Model { id: thing; source: "#Cube" }
            }
        }
    }

    TestCase {
        name: "LiveStage"
        when: windowShown

        function makeStage() {
            const s = createTemporaryObject(stageComponent, holder);
            verify(s, "the stage is made");
            s.locomotion.headPosition = Qt.vector3d(0, 160, 0);
            return s;
        }
        function test_a_sandbox_shows_with_its_own_sky_data() {
            return [ { tag: "nothing to say", message: "" },
                     { tag: "with the board up", message: "Sandbox.qml:3 wrong" } ];
        }
        function test_a_sandbox_shows_with_its_own_sky(data) {
            const s = makeStage();
            s._tracking = true;
            s.message = data.message;
            const own = s._sky;
            const first = createTemporaryObject(sandbox, top);
            s.takeOver(first.view, true);
            verify(first.thing.parent === s.content, "the scene is on the stage");
            verify(s._sky === first.sky, "and its sky is what the headset shows");
            const second = createTemporaryObject(sandbox, top);
            s.takeOver(second.view, false);
            verify(s._sky === second.sky, "the next one's after a save");
            s.letGo();
            verify(s._sky === own, "an empty stage has its own again");
        }

        function test_the_board_waits_for_a_head_and_then_shows() {
            const s = makeStage();
            s.message = "Sandbox.qml:3 wrong";
            const board = s.board;
            verify(!board.visible, "nobody is there yet");
            s._tracking = true;
            verify(board.visible, "it shows once there is a head");
            verify(board.scenePosition.minus(s.locomotion.headScenePosition()).length() > 50,
                   "in front of the person, not in their face");
            s.message = "";
            verify(!board.visible, "and goes with the reason");
        }
    }
}
