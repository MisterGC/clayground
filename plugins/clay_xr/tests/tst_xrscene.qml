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
            comfort.storeName: ""
            Node { id: content }
        }
    }
    Component {
        id: ownSettings
        XrScene {
            locomotion.walkSpeed: 1.4
            comfort.storeName: ""
            comfort.turnAngle: 30
            comfort.narrowing: "low"
        }
    }

    Component {
        id: pointingFromTheStart
        XrScene { comfort.storeName: ""; pointing: true }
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

        // As the headset would say it for the first time
        function wear(s) {
            s.head.position = Qt.vector3d(0, 165, 0);
            s._awaitHead();
            verify(s.tracking);
        }
        function panel(s) { return s.settingsOpen ? s._settingsLoader.item.panel : null; }

        function test_comfort_settings_reach_the_movement() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.comfort.applyPreset("advanced");
            compare(s.locomotion.turnMode, "smooth");
            compare(s.locomotion.speedByStick, true);
            s.comfort.narrowing = "off";
            s.comfort.narrowingLook = "black";
            compare(s.vignette.strength, "off");
            compare(s.vignette.look, "black");
            s.comfort.steering = "head";
            compare(s.locomotion.steering, "head");
            s.comfort.seatedLift = 0.5;
            s.comfort.seated = true;
            fuzzyCompare(s.xrOrigin.position.y, 50, 1e-3, "raised");

            s.leftHand.position = Qt.vector3d(-20, 100, 0);
            s.rightHand.position = Qt.vector3d(20, 100, 0);
            compare(s.locomotion.handPosition.x, 20);
            s.comfort.mainHand = "left";
            compare(s.locomotion.handPosition.x, -20, "the left hand aims");
        }

        function test_first_start_asks_once() {
            const s = createTemporaryObject(sceneComponent, holder);
            verify(!s.settingsOpen, "not before there is a head to show it to");
            wear(s);
            verify(s.settingsOpen);
            const p = panel(s);
            verify(p && p.asking, "the question");
            p.done();
            tryVerify(() => !s.settingsOpen, 1000);
            verify(s.comfort.asked);
            s.openSettings();
            verify(!panel(s).asking, "from then on the settings");
        }

        function test_whoever_was_asked_is_not_again() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.comfort.asked = true;
            wear(s);
            verify(!s.settingsOpen);
        }

        function test_an_app_can_leave_the_question_out() {
            const s = createTemporaryObject(sceneComponent, holder, { askAtFirstStart: false });
            wear(s);
            verify(!s.settingsOpen);
        }

        function test_panel_is_in_front_of_the_viewer() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.comfort.asked = true;
            wear(s);
            s.head.rotation = Quaternion.fromEulerAngles(-20, 90, 0);    // to the left
            s.openSettings();
            const at = s._settingsLoader.scenePosition;
            fuzzyCompare(at.x, -110, 1e-2);
            fuzzyCompare(at.y, 154, 1e-2);
            fuzzyCompare(at.z, 300, 1e-2);
            const out = s._settingsLoader.sceneRotation.times(Qt.vector3d(0, 0, 1));
            fuzzyCompare(out.x, 1, 1e-4, "and faces them");
        }

        function test_opening_the_settings_lets_the_sticks_go() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.comfort.asked = true;
            wear(s);
            const w = s.locomotion;
            w.running = false;
            w.fadeMs = 0;
            w.castRay = (from, dir, length) => {
                const t = dir.y < 0 ? -from.y / dir.y : Infinity;
                return t <= length ? { hit: true, distance: t, position: from.plus(dir.times(t)),
                                       normal: Qt.vector3d(0, 1, 0) } : { hit: false };
            };
            s.rightHand.position = Qt.vector3d(0, 130, 0);
            const sticks = s._stickLogic;
            sticks.read(0, 1, 0, 1);
            verify(w.teleportAiming && w.targetValid, "aiming at the floor, and walking");
            const before = Qt.vector3d(s.xrOrigin.x, s.xrOrigin.y, s.xrOrigin.z);
            s.openSettings();
            verify(!w.teleportAiming);
            w.step(1 / 60);
            fuzzyCompare(s.xrOrigin.z, before.z, 1e-6, "neither walked nor jumped");
            compare(w.moveStick, Qt.vector2d(0, 0));
        }

        function test_a_trigger_held_while_the_settings_close_is_let_go() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.openSettings();
            s._trigger(s.rightHand, true);
            verify(s._mouse.leftMouseButton, "pulled");
            s.closeSettings();                      // by the menu button
            verify(!s._mouse.leftMouseButton, "up with the panel gone");
            s._trigger(s.rightHand, false);
            s.openSettings();
            verify(!s._mouse.leftMouseButton, "up on the next panel");
            s._trigger(s.rightHand, true);
            verify(s._mouse.leftMouseButton, "so its first pull is a press");
            s._trigger(s.rightHand, false);
            s.closeSettings();

            // and for an app's own panel
            s.pointing = true;
            verify(s._mouseOn);
            s._trigger(s.rightHand, true);
            s.pointing = false;
            verify(!s._mouse.leftMouseButton, "up with pointing off");
        }

        function test_pointing_from_the_start() {
            const s = createTemporaryObject(sceneComponent, holder, { pointing: true });
            verify(s._mouseOn);
            const t = createTemporaryObject(pointingFromTheStart, holder);
            verify(t._mouseOn, "declared by the app");
        }

        function test_the_other_hand_takes_the_ray_over_before_it_clicks() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.openSettings();
            verify(s._mouse.source === s.rightHand, "the main hand points");
            s._trigger(s.leftHand, true);
            verify(s._mouse.source === s.leftHand, "the first pull moves the ray");
            verify(!s._mouse.leftMouseButton, "and clicks nothing");
            s._trigger(s.leftHand, false);
            s._trigger(s.leftHand, true);
            verify(s._mouse.leftMouseButton, "the second one clicks");
            s._trigger(s.rightHand, true);
            verify(s._mouse.source === s.leftHand, "no change of hands in mid-click");
            s._trigger(s.rightHand, false);
            s._trigger(s.leftHand, false);
            verify(!s._mouse.leftMouseButton);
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
