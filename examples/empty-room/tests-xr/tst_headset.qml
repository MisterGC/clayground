// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The empty room on the stage that the Dojo and Clayground Live show a sandbox
// with in a headset (#789): it finds the controllers there, a trigger operates
// what is in it, and after a change the next room does, too.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Xr
import "../kit"
import ".."

Item {
    id: top
    width: 200; height: 200

    Component { id: stageComponent; XrStage { comfort.storeName: ""; askAtFirstStart: false } }
    Component { id: sandboxComponent; Sandbox { anchors.fill: undefined; width: 200; height: 200 } }
    Component { id: toggleComponent; Toggle {} }

    TestCase {
        name: "EmptyRoomInAHeadset"
        when: windowShown

        function pull(stage, room) {
            const toggle = toggleComponent.createObject(room);
            // Without a headset there is no picture and so no ray
            room.hands.cast = () => ({ objectHit: toggle.children[0], scenePosition: toggle.scenePosition });
            for (const trigger of [stage._rightTrigger, stage._leftTrigger]) {
                const was = toggle.on;
                trigger.read(1);
                verify(toggle.held);
                trigger.read(0);
                verify(!toggle.held);
                compare(toggle.on, !was);
            }
        }

        function test_the_trigger_operates_and_does_so_after_a_change() {
            ignoreWarning(new RegExp("XrScene: not shown in a headset"));
            const stage = createTemporaryObject(stageComponent, top);
            // Qt 6.10 crashes on a ray where there is no VR session
            stage.locomotion.castRay = () => ({ hit: false });
            stage._tracking = true;
            const first = sandboxComponent.createObject(top);
            const room = first.room;
            stage.takeOver(first.view, true);
            compare(room.headset, stage);
            compare(stage.startPosition.z, 300, "where one begins in a window, too");
            compare(String(stage._sky.clearColor), String(room.sky));
            pull(stage, room);

            const next = sandboxComponent.createObject(top);
            stage.letGo();
            compare(room.headset, null);
            stage.takeOver(next.view, false);
            first.destroy();
            wait(50);
            compare(next.room.headset, stage);
            pull(stage, next.room);
            stage.letGo();
            next.destroy();
            wait(0);
        }
    }
}
