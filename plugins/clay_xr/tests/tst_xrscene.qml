// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// XrScene where there is no headset (#672): it says so and the app runs on,
// and what it hands out is wired as documented. The runtime this suite is
// started with does not exist (CMakeLists.txt), so it is the same on a
// machine with a simulator or a headset.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Xr

Item {
    Node { id: holder }

    Component {
        id: sceneComponent
        XrScene {
            property alias content: content
            startPosition: Qt.vector3d(0, 0, 300)
            Node { id: content }
        }
    }
    Component {
        id: ownSettings
        XrScene {
            locomotion.walkSpeed: 1.4
            locomotion.turnStep: 30
            vignette.strength: "low"
        }
    }

    TestCase {
        name: "XrScene"

        SignalSpy { id: failed; signalName: "initializeFailed" }

        function test_without_a_runtime_it_says_why() {
            ignoreWarning(new RegExp("XrScene: not shown in a headset"));
            const s = createTemporaryObject(sceneComponent, holder);
            verify(s, "the scene is created");
            failed.target = s;
            tryVerify(() => failed.count === 1, 5000, "initializeFailed is emitted");
            verify(s.error !== "", "error: " + s.error);
            verify(!s.tracking);
        }

        function test_default_movement() {
            const s = createTemporaryObject(sceneComponent, holder);
            compare(s.locomotion.walkSpeed, 1.0);
            compare(s.locomotion.turnMode, "step");
            compare(s.locomotion.turnStep, 45);
            verify(s.locomotion.followGround);
            compare(s.vignette.strength, "high");
            compare(s.vignette.look, "grid");
            compare(s.vignette.fullSpeed, 1.0);
            compare(s.vignette.parent, s.head);
            verify(s.locomotion.origin === s.xrOrigin, "the headset's origin is what moves");
            verify(s.locomotion.view === s, "walls and ground come from this scene");
            verify(s.content.parent === s, "the content is in the scene");
        }

        // Qt hides an untracked controller itself; what is drawn in it only
        // follows showControllers (#674)
        function test_controllers_are_drawn() {
            const s = createTemporaryObject(sceneComponent, holder);
            for (const hand of [s.leftHand, s.rightHand]) {
                const grip = hand.children[0];
                verify(grip.visible, "a grip in a tracked controller shows");
                s.showControllers = false;
                verify(!grip.visible, "and is left out when switched off");
                s.showControllers = true;
            }
        }

        function test_settings_reach_the_movement() {
            const s = createTemporaryObject(ownSettings, holder);
            compare(s.locomotion.walkSpeed, 1.4);
            compare(s.locomotion.turnStep, 30);
            compare(s.vignette.strength, "low");
            compare(s.vignette.fullSpeed, 1.4, "the cover follows the speed");
        }

        function test_viewer_starts_at_the_start() {
            const s = createTemporaryObject(sceneComponent, holder);
            // As the headset would say it: 40 cm beside the room's centre,
            // looking back. Stepped by hand, since frames stop with the error.
            verify(!s.tracking);
            s._awaitHead();
            verify(!s.tracking, "no pose yet");
            s.head.position = Qt.vector3d(40, 165, 10);
            s.head.rotation = Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0), 180);
            s._awaitHead();
            verify(s.tracking);
            const h = s.locomotion.headScenePosition();
            fuzzyCompare(h.x, 0, 1e-3);
            fuzzyCompare(h.y, 165, 1e-3);
            fuzzyCompare(h.z, 300, 1e-3);
            const f = s.xrOrigin.rotation.times(s.head.rotation.times(Qt.vector3d(0, 0, -1)));
            fuzzyCompare(f.z, -1, 1e-3, "and ahead in the scene");
            // From here on the head moves the viewer one to one: half a metre
            // to the real room's right is to the left of someone facing back.
            s.head.position = Qt.vector3d(90, 165, -20);
            const w = s.head.scenePosition;
            fuzzyCompare(w.x, -50, 1e-3);
            fuzzyCompare(w.z, 330, 1e-3);
        }

        function test_teleport_fade_covers_the_view() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.locomotion.running = false;
            s.locomotion.teleportTo(Qt.vector3d(0, 0, 0));
            s.locomotion.step(0.075);
            fuzzyCompare(s.vignette.fade, 0.5, 1e-6);
        }
    }
}
