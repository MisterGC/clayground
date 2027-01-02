// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// XrScene where there is no headset (#672): it says so and the app runs on,
// and what it hands out is wired as documented. The runtime this suite is
// started with does not exist (CMakeLists.txt), so it is the same on a
// machine with a simulator or a headset.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Canvas3D
import Clayground.Sound
import Clayground.Xr

Item {
    id: top
    // For the notes; another one on every run
    readonly property string folder: files.folder()
        + "/clay-xrscene-suite-" + Date.now()

    NoteFile { id: files }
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

    Component {
        id: laserFromTheStart
        XrScene { comfort.storeName: ""; laser.on: true; laser.hand: "left"; laser.color: "#40ff80" }
    }

    // The table's size and place, in the way of rays for nobody
    Component { id: plainCube; Model { source: "#Cube"; position: Qt.vector3d(0, 50, 180); scale: Qt.vector3d(0.7, 1, 0.7) } }
    Component { id: noPieces; InstanceList {} }
    Component { id: boardComponent; Node {} }

    // Hears a file, CMakeLists.txt names it: no microphone is opened
    Component { id: recorderComponent; SpeechRecorder {} }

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

        // #760
        function test_whoever_records_the_headset_shows_it() {
            const s = createTemporaryObject(sceneComponent, holder);
            const sign = s._speechSign;
            compare(sign.parent, s.head, "it goes where the head looks");
            verify(!sign.visible);
            const recorder = createTemporaryObject(recorderComponent, holder);
            verify(recorder.start(), recorder.error);
            verify(sign.visible && sign.recording, "nothing in the app has to do anything for it");
            compare(sign.text, "Recording");
            tryVerify(() => recorder.level > 0);
            recorder.stop();
            verify(!sign.visible);
            verify(recorder.wav.byteLength > 44);
        }
        function test_a_volume_of_zero_is_told() {
            const s = createTemporaryObject(sceneComponent, holder);
            const sign = s._speechSign;
            compare(sign.silenced, false, "where the volume is not known nothing is said");
            sign.stay = 100;
            sign.silenced = true;
            verify(!sign.visible, "an app without a voice has nothing to tell");
            s._tracking = true;
            verify(!sign.visible);
            sign.playing = true;
            verify(sign.visible);
            verify(sign.text.indexOf("volume") > 0, sign.text);
            sign.playing = false;
            verify(sign.visible, "long enough to be read");
            tryVerify(() => !sign.visible);
            s.tellsVolume = true;
            verify(sign.visible, "and without a voice where the app asks for it");
            tryVerify(() => !sign.visible);
            sign.silenced = false;
            sign.silenced = true;
            verify(sign.visible, "on every turn down to it");
            sign.silenced = false;
            verify(!sign.visible, "gone with the first step up");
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
            s.comfort.raisedBy = 0.5;
            s.comfort.raised = true;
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

        // Qt 6.10 crashes on a ray where there is no VR session
        function test_pointing_without_a_headset() {
            const s = createTemporaryObject(sceneComponent, holder, { pointing: true });
            s.rightHand.visible = s.leftHand.visible = true;
            verify(s._rightRay.visible);
            wait(100);
            verify(!s._rightRay.meets && !s._leftRay.meets);
        }

        // The panel opens with the main hand's ray each time, so whoever uses
        // the other hand lost a pull on every opening (seen on the Quest 3)
        function test_either_hand_clicks_with_its_first_pull() {
            const s = createTemporaryObject(sceneComponent, holder);
            for (let opening = 1; opening <= 3; ++opening) {
                s.openSettings();
                verify(s._pointer === s.rightHand, "the main hand points");
                s._leftTrigger.read(1);
                verify(s._pointer === s.leftHand, "the click comes from the hand that pulled");
                verify(s._mouse.leftMouseButton, "opening " + opening + ": the first pull clicks");
                s._rightTrigger.read(1);
                verify(s._pointer === s.leftHand, "no change of hands in mid-click");
                s._rightTrigger.read(0);
                verify(s._mouse.leftMouseButton, "nor an end of it");
                s._leftTrigger.read(0);
                verify(!s._mouse.leftMouseButton);
                s.closeSettings();
            }
        }

        // Qt calls a trigger pressed above 0.9 of its way only
        function test_a_light_pull_is_a_click() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.openSettings();
            const t = s._rightTrigger;
            t.read(0.2);
            verify(!s._mouse.leftMouseButton, "a finger that rests on it");
            t.read(0.6);
            verify(s._mouse.leftMouseButton, "pulled a good half");
            t.read(0.4);
            verify(s._mouse.leftMouseButton, "a finger that trembles does not click twice");
            t.read(0.02);
            verify(!s._mouse.leftMouseButton, "let go, though not quite back at 0");
            t.read(0.7);
            verify(s._mouse.leftMouseButton, "and again");
        }

        function test_a_controller_asleep_in_mid_pull_lets_go() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.rightHand.visible = true;             // as Qt does once it is tracked
            s.openSettings();
            s._rightTrigger.read(1);
            verify(s._mouse.leftMouseButton);
            s.rightHand.visible = false;
            verify(!s._mouse.leftMouseButton, "nobody says that it was let go");
            s.rightHand.visible = true;
            s._rightTrigger.read(1);
            verify(s._mouse.leftMouseButton, "the next pull is one");
        }

        function test_a_pull_that_began_before_the_panel_is_not_a_click() {
            const s = createTemporaryObject(sceneComponent, holder);
            s._rightTrigger.read(1);
            s.openSettings();
            verify(!s._mouse.leftMouseButton);
            s._rightTrigger.read(0);
            s._rightTrigger.read(1);
            verify(s._mouse.leftMouseButton, "the next one is");
        }

        // ---------------------------------------------- where the settings stand

        // A box on the ground from (x0, z0) to (x1, z1), h high, as rays see it
        function box(x0, z0, x1, z1, h) { return { a: [x0, 0, z0], b: [x1, h, z1] }; }
        // How far along the way it is met, -1 for never
        function meet(b, from, way) {
            const o = [from.x, from.y, from.z], d = [way.x, way.y, way.z];
            let enter = 0, leave = Infinity;
            for (let k = 0; k < 3; ++k) {
                if (Math.abs(d[k]) < 1e-9) {
                    if (o[k] < b.a[k] || o[k] > b.b[k]) return -1;
                    continue;
                }
                const t = [(b.a[k] - o[k]) / d[k], (b.b[k] - o[k]) / d[k]];
                enter = Math.max(enter, Math.min(...t));
                leave = Math.min(leave, Math.max(...t));
            }
            return enter <= leave ? enter : -1;
        }
        function among(boxes) {
            return (from, dir, length) => {
                const ways = boxes.map(b => meet(b, from, dir)).filter(t => t >= 0 && t <= length);
                if (ways.length === 0) return { hit: false };
                const t = Math.min(...ways);
                return { hit: true, distance: t, position: from.plus(dir.times(t)),
                         normal: Qt.vector3d(0, 1, 0) };
            };
        }
        // A scene that was asked already, with a person whose eyes are that high
        function standing(eyes, boxes) {
            const s = createTemporaryObject(sceneComponent, holder);
            s.comfort.asked = true;
            if (boxes) s.locomotion.castRay = among(boxes);
            s.head.position = Qt.vector3d(0, eyes, 0);
            s._awaitHead();
            return s;
        }
        // Whether an eye sees all of the settings, corner to corner
        function seesAll(s, boxes) {
            const eye = s.locomotion.headScenePosition();
            const place = s._settingsLoader;
            for (let x = -34; x <= 34; x += 4) {
                for (let y = -45; y <= 45; y += 5) {
                    const way = place.mapPositionToScene(Qt.vector3d(x, y, 0)).minus(eye);
                    if (boxes.some(b => { const t = meet(b, eye, way); return t >= 0 && t <= 1; }))
                        return "hidden at " + x + ", " + y;
                }
            }
            return "";
        }
        // As large as ever for the eye, and not further away than a hand reaches
        function looksRight(s) {
            const place = s._settingsLoader;
            const far = place.scenePosition.minus(s.locomotion.headScenePosition());
            const deep = Math.hypot(far.x, far.z);
            verify(deep >= 30 && deep <= 110.01, "at " + deep);
            fuzzyCompare(place.sceneScale.x, deep / 110, 1e-3);
        }

        function test_settings_are_free_data() {
            const table = box(-35, 165, 35, 235, 80);           // its edge 65 ahead
            return [
                { tag: "nothing there", eyes: 165, boxes: [] },
                // The one of examples/xr-meet, by somebody who sits: "Start"
                // stood in it, and the question could not be left
                { tag: "a table lower than the eyes", eyes: 125, boxes: [box(-35, 145, 35, 215, 102)] },
                { tag: "a table close by", eyes: 125, boxes: [table] },
                { tag: "a counter at the belly", eyes: 120, boxes: [box(-200, 200, 200, 275, 95)] },
                { tag: "a wall", eyes: 165, boxes: [box(-400, 210, 400, 230, 250)] },
                { tag: "a wall before the nose", eyes: 165, boxes: [box(-400, 250, 400, 268, 250)] },
                { tag: "a pillar beside the middle", eyes: 165, boxes: [box(20, 215, 40, 235, 250)] },
                { tag: "a corner", eyes: 165, boxes: [box(-400, 240, 400, 260, 250),
                                                       box(30, 100, 50, 400, 250)] }
            ];
        }
        function test_settings_are_free(d) {
            const s = standing(d.eyes, d.boxes);
            s.openSettings();
            compare(seesAll(s, d.boxes), "");
            looksRight(s);
        }

        // Room is kept for the page as large as it is
        function test_settings_are_free_at_any_size() {
            const boxes = [box(-35, 145, 35, 215, 102)];
            const s = standing(150, boxes);
            s.openSettings();
            const panel = s._settingsLoader.item.panel;
            compare(s._pageSize, Qt.size(panel.width / 10, panel.height / 10));
            const before = s._settingsLoader.sceneScale.x;
            panel.height = 1300;
            compare(s._pageSize.height, 130);
            s.recenter();
            verify(s._settingsLoader.sceneScale.x < before - 0.05,
                   "a longer page is put nearer, before the table");
        }

        // An app that puts the person elsewhere while they are asked, as a
        // meeting that is joined at the start does
        function test_settings_are_free_after_a_move() {
            const boxes = [box(-35, -35, 35, 35, 102)];
            const s = createTemporaryObject(sceneComponent, holder);
            s.locomotion.castRay = among(boxes);
            s.head.position = Qt.vector3d(0, 125, 0);
            s._awaitHead();
            verify(s.settingsOpen, "asked in the open");
            looksRight(s);
            s.startPosition = Qt.vector3d(0, 0, -100);
            s.startYaw = 180;
            s.recenter();
            compare(seesAll(s, boxes), "");
        }

        function test_settings_give_way_to_what_comes() {
            const boxes = [];
            const s = standing(165, boxes);
            s.openSettings();
            boxes.push(box(-30, 210, 30, 230, 180));
            s.locomotion.castRay = among(boxes);
            tryVerify(() => seesAll(s, boxes) === "", 3000, "they come before it");
        }

        // What no ray finds covers them all the same
        function test_settings_are_free_of_what_is_not_pickable() {
            const s = standing(125);
            const thing = createTemporaryObject(plainCube, s);
            verify(!thing.pickable);
            s._boundsOf = (model) => ({ minimum: Qt.vector3d(-50, -50, -50),
                                        maximum: Qt.vector3d(50, 50, 50) });
            s.openSettings();
            compare(seesAll(s, [box(-35, 145, 35, 215, 100)]), "");
            looksRight(s);
            s.closeSettings();
            thing.visible = false;
            s.openSettings();
            compare(s._settingsLoader.sceneScale.x, 1, "nothing in the way that is not shown");
            // A sky is around the eye and in front of nothing
            s.closeSettings();
            thing.scale = Qt.vector3d(90, 90, 90);
            thing.visible = true;
            s.openSettings();
            compare(s._settingsLoader.sceneScale.x, 1);
        }

        // An instanced model tells the bounds of one piece, or of a box around
        // all of them: neither is where something stands (#736)
        function test_settings_pass_by_an_instanced_model() {
            const s = standing(125);
            const pieces = createTemporaryObject(plainCube, s);
            s._boundsOf = (model) => ({ minimum: Qt.vector3d(-50, -50, -50),
                                        maximum: Qt.vector3d(50, 50, 50) });
            pieces.instancing = createTemporaryObject(noPieces, s);
            s.openSettings();
            compare(s._settingsLoader.sceneScale.x, 1);
        }

        // ---------------------------------------------- an app's own board

        function test_an_open_board_waits_for_the_settings() {
            const s = standing(165);
            const board = createTemporaryObject(boardComponent, s);
            s.placeInFront(board, 110);
            const there = board.scenePosition;
            const z = there.z;
            compare(board.scale.x, 1);
            s.openSettings();
            verify(board.scale.x < 1e-3, "gone while the settings are there");
            board.visible = false;
            board.visible = true;       // the app may say what it likes
            verify(board.scale.x < 1e-3);
            s.closeSettings();
            compare(board.scale.x, 1, "back");
            compare(board.scenePosition.z, z, "where it was");
        }

        function test_a_board_waits_for_the_question() {
            const s = createTemporaryObject(sceneComponent, holder);
            const board = createTemporaryObject(boardComponent, s);
            // as soon as there is a viewer, as an app would
            s.trackingChanged.connect(() => s.placeInFront(board, 110));
            wear(s);
            verify(s.settingsOpen);
            verify(board.scale.x < 1e-3, "the question comes first");
            s.placeInFront(board, 90);
            verify(board.scale.x < 1e-3, "also for one that comes during it");
            s.head.rotation = Quaternion.fromEulerAngles(0, 90, 0);
            s.closeSettings();
            fuzzyCompare(board.scenePosition.x, -90, 1e-2, "then it is where they look now");
            compare(board.scale.x, 1);
        }

        function test_only_the_settings_are_reached_while_they_are_open() {
            const boxes = [box(-60, 150, 60, 230, 80)];
            const s = standing(150, boxes);
            const place = s._settingsLoader;
            s.openSettings();
            // A hand below the table's top, aiming up at the panel through it
            const at = place.mapPositionToScene(Qt.vector3d(10, -30, 0));
            s.rightHand.position = Qt.vector3d(20, 60, -20);
            const way = at.minus(s.rightHand.scenePosition).normalized();
            s.rightHand.rotation = Quaternion.lookAt(Qt.vector3d(0, 0, 0), way);
            s._rightTrigger.read(1);
            const from = place.mapPositionFromScene(s._mouse.source.scenePosition);
            fuzzyCompare(from.x, 10, 0.05, "the mouse is right before what is aimed at");
            fuzzyCompare(from.y, -30, 0.05);
            verify(from.z > 0 && from.z < 2, "with nothing in between, z " + from.z);
            s._rightTrigger.read(0);
            // beside the panel: nothing, and nothing of the scene behind it
            s.rightHand.rotation = Quaternion.fromEulerAngles(0, 60, 0);
            s._rightTrigger.read(1);
            verify(s._mouse.source.scenePosition.y < -1e4);
            s.closeSettings();
            s.pointing = true;
            verify(s._mouse.source === s.rightHand, "an app's board is used from the hand");
        }

        function test_teleport_fade_covers_the_view() {
            const s = createTemporaryObject(sceneComponent, holder);
            s.locomotion.running = false;
            s.locomotion.teleportTo(Qt.vector3d(0, 0, 0));
            s.locomotion.step(0.075);
            fuzzyCompare(s.vignette.fade, 0.5, 1e-6);
        }

        // ------------------------------------------------ the laser pointer (#734)

        SignalSpy { id: moved; signalName: "moved" }

        // A floor and a wall as rayPick would answer for them, by what is asked
        function answers(s) {
            s._pick = (from, dir) => {
                const r = floorAndWall(from, dir, Infinity);
                if (!r.hit) return { hitType: PickResult.Null };
                return { hitType: PickResult.Model, distance: r.distance, scenePosition: r.position,
                         sceneNormal: r.normal.times(100), objectHit: wall, itemHit: null };
            };
        }
        Model { id: wall }
        // Somebody at (0, 0, 300) with a hand at (20, 120, 280) that points ahead
        function laserScene(props) {
            const s = monitorScene(Object.assign({ narrowingLook: "grid" }, props || {}));
            s.rightHand.position = Qt.vector3d(40, 120, -20);
            s.leftHand.position = Qt.vector3d(0, 120, -20);
            s.rightHand.visible = s.leftHand.visible = true;    // as Qt does once they are tracked
            answers(s);
            moved.target = s.laser;
            moved.clear();
            return s;
        }
        function press(button) { button.read(1); button.read(0); }
        function point(hand, up, left) {
            hand.rotation = Quaternion.fromEulerAngles(up, left, 0);
        }

        function test_the_grip_switches_the_laser() {
            const s = laserScene();
            const l = s.laser, b = s._laserButtons;
            verify(!l.on && !l.shown && !l.hit && !s._rightRay.visible, "off at the start");
            press(b.rightGrip);
            verify(l.on && l.shown && s._rightRay.visible && !s._leftRay.visible);
            compare(l.hand, "right");
            press(b.leftGrip);
            verify(l.on && s._leftRay.visible && !s._rightRay.visible, "over to the other hand");
            compare(l.hand, "left");
            press(b.leftGrip);
            verify(!l.on && !l.shown && !l.hit && !s._leftRay.visible);
            press(b.leftStick);
            verify(!l.on, "the stick is not its button");
        }

        // The finger under the grip holds on to the controller
        function test_holding_the_controller_is_no_press() {
            const s = laserScene();
            const b = s._laserButtons.rightGrip;
            b.read(0.6);
            verify(!s.laser.on);
            b.read(0.75);
            verify(s.laser.on);
            b.read(0.5);
            b.read(0.8);
            verify(s.laser.on, "a press that trembles is one");
            b.read(0.1);
            verify(s.laser.on, "and letting go is none");
        }

        function test_an_app_chooses_the_button() {
            const s = laserScene();
            const b = s._laserButtons;
            s.laser.button = "stick";
            press(b.rightGrip);
            verify(!s.laser.on);
            press(b.rightStick);
            verify(s.laser.on);
            s.laser.button = "none";
            press(b.rightStick);
            press(b.rightGrip);
            verify(s.laser.on, "the person cannot");
            s.laser.on = false;
            verify(!s.laser.shown, "the app can");
            s.laser.toggle("left");
            verify(s.laser.shown);
            compare(s.laser.hand, "left");
            ignoreWarning(new RegExp("LaserPointer: no hand"));
            s.laser.toggle("both");
            compare(s.laser.hand, "left");
        }

        function test_an_app_can_have_it_on_from_the_start() {
            const s = createTemporaryObject(laserFromTheStart, holder);
            verify(s.laser.on && !s.laser.shown, "no controller yet");
            s.leftHand.visible = true;
            verify(s.laser.shown && s._leftRay.visible);
            verify(!s.laser.hit, "there is no picture to look into");
        }

        function test_the_main_hand_has_it_until_a_grip_is_pressed() {
            const s = laserScene({ mainHand: "left" });
            s.laser.on = true;
            compare(s.laser.hand, "left");
            press(s._laserButtons.rightGrip);
            s.comfort.mainHand = "right";
            s.comfort.mainHand = "left";
            compare(s.laser.hand, "right", "the hand that was pressed keeps it");
        }

        function test_the_laser_says_what_it_meets() {
            const s = laserScene();
            const l = s.laser;
            press(s._laserButtons.rightGrip);
            compareVec(l.position, Qt.vector3d(20, 120, -100), "on the wall");
            compareVec(l.normal, Qt.vector3d(0, 0, 1), "of length 1");
            verify(l.hit && l.object === wall && l.item === null);
            fuzzyCompare(s._rightRay.reach, 380, 1e-3, "the beam ends there");
            verify(s._rightRay.meets, "in a dot");
            verify(moved.count >= 1);

            moved.clear();
            s._aimLaser();
            compare(moved.count, 0, "nothing new, nothing said");
            let seen = null;
            const look = () => { seen = { at: l.position.y, up: l.normal.y, hand: l.hand }; };
            l.moved.connect(look);
            point(s.rightHand, -45, 0);
            s._aimLaser();
            compare(moved.count, 1, "once for all of it");
            fuzzyCompare(seen.at, 0, 1e-2);
            fuzzyCompare(seen.up, 1, 1e-4);
            compare(seen.hand, "right");
            press(s._laserButtons.leftGrip);
            compare(seen.hand, "left");
            verify(l.hit);
            press(s._laserButtons.leftGrip);
            compare(seen.at, 0);
            verify(!l.hit && l.object === null, "told when it goes");
            l.moved.disconnect(look);
        }

        function test_a_surface_seen_from_behind_faces_me() {
            const s = laserScene();
            const ask = s._pick;
            s._pick = (from, dir) => { const r = ask(from, dir); r.sceneNormal = r.sceneNormal.times(-1); return r; };
            s.laser.on = true;
            compareVec(s.laser.normal, Qt.vector3d(0, 0, 1), "to the hand");
        }

        // ------------------------------------------ a thing with many parts (#856)

        // Answers for a board that stands 200 cm before the hand, as a CAD file does
        Component {
            id: shelf
            Node {
                objectName: "shelf"
                property int index: 7
                property string name: "Valve DN100"
                property real at: 80
                property alias board: board
                Model { id: board }
                function castRay(from, direction, length) {
                    const t = (at - from.z) / direction.z;
                    if (!(t > 0) || t > length) return { hit: false };
                    return { hit: true, distance: t, position: from.plus(direction.times(t)),
                             normal: Qt.vector3d(0, 0, 1), object: board,
                             part: { index: index, name: name, attributes: { TAG: "V-101" },
                                     within: ["Bay 3"], complete: true } };
                }
                Component.onCompleted: SceneHub.add(this)
            }
        }

        function test_the_laser_names_a_part() {
            const s = laserScene();
            const l = s.laser;
            const thing = shelf.createObject(s);
            l.on = true;
            verify(l.hit);
            compareVec(l.position, Qt.vector3d(20, 120, 80), "on the shelf, before the wall");
            compare(l.part.name, "Valve DN100");
            verify(l.object === thing.board);
            fuzzyCompare(s._rightRay.reach, 200, 1e-3);
            compare(s._partSign.title, "Valve DN100");
            compare(s._partSign.below, "V-101  \u00b7  in Bay 3");
            verify(s._partSign.visible);

            moved.clear();
            s._aimLaser();
            compare(moved.count, 0, "the same part is nothing new");
            thing.index = 8;
            thing.name = "Flange\n" + "x".repeat(300);
            s._aimLaser();
            compare(moved.count, 1, "another one at the same place is");
            compare(l.part.index, 8);
            verify(s._partSign.title.length <= 60 && s._partSign.title.indexOf("\n") < 0, s._partSign.title);

            // Behind the wall it is not met, and nobody names the wall
            thing.at = -500;
            s._aimLaser();
            verify(l.hit && l.object === wall && l.part === null);
            verify(!s._partSign.visible);
            thing.at = 80;
            l.showsNames = false;
            s._aimLaser();
            verify(l.part !== null && !s._partSign.visible, "an app writes it itself");
            l.showsNames = true;
            thing.visible = false;
            s._aimLaser();
            compare(l.part, null);
            thing.visible = true;
            l.on = false;
            verify(!l.hit && l.part === null && !s._partSign.visible);
            thing.destroy();
        }

        function test_a_note_is_about_a_part() {
            const s = noteScene();
            answers(s);
            const thing = shelf.createObject(s);
            s.rightHand.visible = true;
            point(s.rightHand, 0, 0);
            pull(s._rightTrigger);
            compare(s.notes._draftObject, "Valve DN100");
            thing.destroy();
        }

        // Whoever can leave out what is not seen has to know from where
        function test_the_scene_knows_the_head() {
            const s = laserScene();
            verify(SceneHub.headset === s.head);
            const thing = shelf.createObject(s);
            verify(SceneHub.seenByHeadsetAlone(thing));
            thing.parent = holder;
            thing.destroy();
        }

        function test_the_beam_ends_somewhere_where_nothing_is() {
            const s = laserScene();
            point(s.rightHand, 60, 180);
            s.laser.on = true;
            verify(s.laser.shown && !s.laser.hit && !s._rightRay.meets, "no dot, no place");
            compare(s.laser.position, Qt.vector3d(0, 0, 0));
            compare(s.laser.object, null);
            compare(s._rightRay.reach, 1000);
            // further than the camera shows is nothing either
            point(s.rightHand, -0.2, 90);
            s._aimLaser();
            verify(!s.laser.hit, "the floor 340 m away");
        }

        function test_a_controller_asleep_takes_its_beam_along() {
            const s = laserScene();
            s.laser.on = true;
            moved.clear();
            s.rightHand.visible = false;
            verify(!s._rightRay.visible && !s.laser.shown && !s.laser.hit);
            compare(moved.count, 1);
            verify(s.laser.on, "it is still switched on");
            s.rightHand.visible = true;
            verify(s._rightRay.visible && s.laser.hit, "back with the controller");
        }

        function test_the_settings_come_before_the_laser() {
            const s = laserScene();
            press(s._laserButtons.rightGrip);
            s.openSettings();
            verify(!s.laser.shown && !s.laser.hit && s.laser.on);
            verify(!s._rightRay.laser && s._rightRay.visible, "the ray is the settings'");
            press(s._laserButtons.rightGrip);
            press(s._laserButtons.leftGrip);
            verify(s.laser.on, "the grip waits");
            compare(s.laser.hand, "right");
            s._rightTrigger.read(1);
            verify(s._mouse.leftMouseButton, "and the trigger clicks");
            s._rightTrigger.read(0);
            s.closeSettings();
            verify(s.laser.shown && s.laser.hit && s._rightRay.laser, "back afterwards");
            verify(!s._leftRay.visible);
        }

        function test_the_laser_leaves_the_trigger_alone() {
            const s = laserScene();
            s.laser.on = true;
            verify(!s._mouseOn);
            s._rightTrigger.read(1);
            verify(!s._mouse.leftMouseButton, "for the app");
            s._rightTrigger.read(0);
            // With a panel of the app's the trigger clicks, and both show
            s.pointing = true;
            verify(s._rightRay.laser && s._leftRay.visible && !s._leftRay.laser);
            s._rightTrigger.read(1);
            verify(s._mouse.leftMouseButton);
            s._rightTrigger.read(0);
            s.laser.on = false;
            verify(s._rightRay.visible && !s._rightRay.laser, "the panel's ray stays");
        }

        // For buttons and levers of the scene, whoever exchanges it (#789)
        SignalSpy { id: pulls; signalName: "triggerPressed" }
        SignalSpy { id: ends; signalName: "triggerReleased" }
        function test_a_scene_is_told_of_the_trigger() {
            const s = laserScene();
            pulls.target = ends.target = s;
            pulls.clear();
            ends.clear();
            s._leftTrigger.read(0.6);
            compare(pulls.count, 1);
            compare(pulls.signalArguments[0][0], "left");
            s._leftTrigger.read(1);
            s._rightTrigger.read(1);
            compare(pulls.count, 2, "each hand for itself, and once");
            compare(pulls.signalArguments[1][0], "right");
            s._leftTrigger.read(0);
            compare(ends.count, 1);
            compare(ends.signalArguments[0][0], "left");
            s.openSettings();
            compare(ends.count, 1);
            s._rightTrigger.read(0);
            compare(ends.count, 2, "let go, though a page is open by now");
            s._rightTrigger.read(1);
            s._rightTrigger.read(0);
            compare([pulls.count, ends.count], [2, 2], "a click on the page is the page's");
            s.closeSettings();
            s.pointing = true;
            s._rightTrigger.read(1);
            s._rightTrigger.read(0);
            s.pointing = false;
            compare([pulls.count, ends.count], [2, 2], "and one on a panel the panel's");
            s.notes.folder = top.folder;
            s.notes.scene = "trigger";
            s.notes.on = true;
            verify(s.notes.active);
            s._rightTrigger.read(1);
            s._rightTrigger.read(0);
            compare([pulls.count, ends.count], [2, 2], "and with notes it leaves one");
            pulls.target = ends.target = null;
        }

        // What a tool puts beside the scene is asked first (#811)
        Component {
            id: takerComponent
            QtObject {
                property real far: -1
                property var told: []
                function meets(from, direction) { return far; }
                function pulled(hand) { told.push("+" + hand); }
                function letGo(hand) { told.push("-" + hand); }
            }
        }
        function test_what_is_beside_the_scene_is_asked_before_it() {
            failOnWarning(/TypeError/);
            const s = laserScene();
            const near = createTemporaryObject(takerComponent, top), far = createTemporaryObject(takerComponent, top);
            pulls.target = ends.target = s;
            pulls.clear();
            ends.clear();
            const pull = () => { s._rightTrigger.read(1); s._rightTrigger.read(0); };
            s._askFirst(far);
            s._askFirst(near);
            pull();
            compare([pulls.count, ends.count], [1, 1], "aimed at neither, it is the scene's");
            // Without the beam. The scene has a wall in this hand's way.
            verify(!s.laser.on);
            const wall = s._pick(s.rightHand.scenePosition, s.rightHand.forward).distance;
            far.far = wall - 1;
            near.far = wall - 50;
            pull();
            compare(near.told, ["+right", "-right"], "the nearer one has it");
            // One that follows the hand compares with where it was
            const was = s._aimOf("right"), hand = Qt.vector3d(s.rightHand.position.x, s.rightHand.position.y, s.rightHand.position.z);
            fuzzyCompare(was.from.minus(s.rightHand.scenePosition).length(), 0, 1e-3);
            fuzzyCompare(was.direction.minus(s.rightHand.forward).length(), 0, 1e-3);
            s.rightHand.position = hand.plus(Qt.vector3d(50, 0, 0));
            fuzzyCompare(was.from.minus(s.rightHand.scenePosition).length(), 50, 1e-2, "and that stays as it was");
            s.rightHand.position = hand;
            compare(far.told, []);
            compare([pulls.count, ends.count], [1, 1], "and the scene nothing");
            near.far = far.far = wall + 1;
            pull();
            compare(near.told.length, 2, "behind something of the scene it is that thing's");
            compare([pulls.count, ends.count], [2, 2]);

            near.far = wall - 50;
            s.openSettings();
            pull();
            s.closeSettings();
            s.pointing = true;
            pull();
            s.pointing = false;
            s.notes.folder = top.folder;
            s.notes.scene = "takers";
            s.notes.on = true;
            pull();
            s.notes.on = false;
            compare(near.told.length, 2, "a panel and the notes come before it");

            s._rightTrigger.read(1);
            s.openSettings();
            s._rightTrigger.read(0);
            s.closeSettings();
            compare(near.told, ["+right", "-right", "+right", "-right"], "let go, though a page is open by now");
            // It goes while it is held, as the text does
            s._rightTrigger.read(1);
            s._askNoMore(near);
            near.destroy();
            wait(0);
            s._rightTrigger.read(0);
            far.far = -1;
            pull();
            compare([pulls.count, ends.count], [3, 3], "and the next pull is the scene's again");
            pulls.target = ends.target = null;
        }

        function test_with_the_laser_on_i_move_as_before() {
            const s = laserScene();
            press(s._laserButtons.rightGrip);
            walk(s, 0.5);
            fuzzyCompare(at(s.head).z, 250, 1e-2, "walked");
            s._aimLaser();
            fuzzyCompare(s._rightRay.reach, 330, 1e-2, "and the beam came along");
            letGo(s);
            s._readSticks(0, 0, 1, 0);
            fuzzyCompare(s.head.sceneRotation.times(Qt.vector3d(0, 0, -1)).x, Math.SQRT1_2, 1e-4, "turned");
            s._readSticks(0, 0, 0, 0);
            point(s.rightHand, -45, 0);
            s._readSticks(0, 0, 0, 1);
            s.locomotion.step(1 / 60);
            verify(s.locomotion.targetValid);
            const target = s.locomotion.target;
            s._readSticks(0, 0, 0, 0);
            s.locomotion.step(1 / 60);
            fuzzyCompare(at(s.head).x, target.x, 1e-2, "teleported");
            fuzzyCompare(at(s.head).z, target.z, 1e-2);
            s._aimLaser();
            verify(s.laser.shown && s.laser.hit);
            s.openSettings();
            verify(s.settingsOpen);
        }

        // The screen is a metre ahead of the eye, 120 wide, at z = 200 here
        function aimAt(hand, place) {
            const way = place.minus(hand.scenePosition).normalized();
            hand.rotation = Quaternion.lookAt(Qt.vector3d(0, 0, 0), way);
        }
        function test_the_laser_on_the_still_screen() {
            const s = laserScene({ narrowingLook: "monitor" });
            walk(s, 1);
            verify(s.monitorShown);
            aimAt(s.rightHand, Qt.vector3d(10, 165 - 20, 200));
            s.laser.on = true;
            const ray = s._rightRay;
            compare(ray.over, "screen");
            const dot = ray.mapPositionToScene(Qt.vector3d(0, 0, -ray.reach));
            compareVec(dot, Qt.vector3d(10, 145, 200), "the dot is on the screen");
            // The walk has come from z = 300 to 200: the picture shows the wall
            // 300 from there, three times as far as the screen
            const walked = s.locomotion.headScenePosition();
            const far = (walked.z + 100) / 100;
            compareVec(s.laser.position, Qt.vector3d(10 * far, 165 - 20 * far, -100), "what is under it");
            // The same, asked of the camera that takes the picture
            const under = s.laser.position.minus(s.monitorCamera.scenePosition);
            fuzzyCompare(under.x / -under.z, 10 / 100, 1e-3);
            fuzzyCompare(under.y / -under.z, -20 / 100, 1e-3);
            letGo(s);
            tryVerify(() => !s.monitorShown, 1000);
            s._aimLaser();
            compare(ray.over, "");
        }

        function test_the_laser_beside_the_still_screen() {
            const s = laserScene({ narrowingLook: "monitor" });
            walk(s, 1);
            s.laser.on = true;
            const ray = s._rightRay;
            // Left of it, at the wall of the room that stands still
            aimAt(s.rightHand, Qt.vector3d(-300, 150, -100));
            s._aimLaser();
            compare(ray.over, "room");
            verify(s.laser.hit && ray.meets);
            compareVec(s.laser.position, Qt.vector3d(-300, 150, -100), "where it is");
            compareVec(ray.mapPositionToScene(Qt.vector3d(0, 0, -ray.reach)), s.laser.position, "the dot too");
            // Below the screen and up behind it: the eye does not see that spot
            aimAt(s.rightHand, Qt.vector3d(0, 130, -100));
            s._aimLaser();
            compare(ray.over, "room");
            verify(!s.laser.hit && !ray.meets, "nothing I could see");
            // On the frame, half a chin below the picture
            aimAt(s.rightHand, Qt.vector3d(0, 165 - 33.75 - 2, 200));
            s._aimLaser();
            compare(ray.over, "screen");
            verify(!s.laser.hit && !ray.meets);
        }

        function test_the_beam_is_not_on_the_picture() {
            const s = laserScene({ narrowingLook: "monitor" });
            if (!s._still.possible) skip("needs Qt 6.11");
            walk(s, 0.1);
            s.laser.on = true;              // during the walk
            for (const part of s._rightRay.children)
                compare(part.layers, s._still._hiddenLayer);
        }

        // ------------------------------------------------ notes (#735)

        // Somebody at (0, 0, 300) again, the wall at z = -100, the floor at 0
        SignalSpy { id: pointed; signalName: "_pointedNoteChanged" }
        property int noteRuns: 0
        function noteScene(props) {
            const s = laserScene(props);
            s.notes.folder = top.folder;
            s.notes.scene = "hall" + (++noteRuns);
            s.notes.on = true;
            verify(s.laser.shown, "the pointer comes on with it");
            return s;
        }
        function pull(trigger) { trigger.read(1); trigger.read(0); }
        function notePage(s) { return s._noteOpen && !s.settingsOpen ? s._settingsLoader.item.panel : null; }
        function named(item, name) {
            if (item.objectName === name) return item;
            for (const child of item.children) {
                const found = named(child, name);
                if (found) return found;
            }
            return null;
        }
        // A button of the open page, as its click does it
        function click(s, name) {
            named(s._settingsLoader.item.panel, name).picked();
            wait(0);
        }
        function leaveNote(s, hand, place, text) {
            aimAt(hand, place);
            pull(hand === s.leftHand ? s._leftTrigger : s._rightTrigger);
            verify(notePage(s), "the page is open");
            click(s, "phrase:" + text);
            verify(!notePage(s), "and gone");
        }
        function texts(s) { return s.notes.ids().map(id => s.notes.note(id).text).join("|"); }

        // Nothing drawn, nothing taken from the controllers
        function test_notes_are_off_until_asked_for_data() {
            return [
                { tag: "an app that says nothing", scene: "", on: false },
                { tag: "on without a scene", scene: "", on: true },
                { tag: "a scene, and switched off", scene: "off", on: false }
            ];
        }
        function test_notes_are_off_until_asked_for(d) {
            const plain = laserScene();
            const parts = plain.children.length;
            const s = laserScene();
            s.notes.folder = top.folder;
            s.notes.scene = d.scene;
            if (d.scene) s.notes.add(Qt.vector3d(20, 120, -100), "there");
            s.notes.on = d.on;
            verify(!s._noteMarks.item, "nothing is drawn");
            compare(s.children.length, parts);
            verify(!s.laser.shown && !s._rightRay.visible && !s._leftRay.visible);
            aimAt(s.rightHand, Qt.vector3d(20, 120, -100));
            pull(s._rightTrigger);
            verify(!s._noteOpen && !s._mouseOn, "the trigger is the app's");
            press(s._laserButtons.rightGrip);
            verify(s.laser.on && s.laser.shown);
            compare(s._rightRay.color, s.laser.color);
            compare(s.laser.object, wall);
            press(s._laserButtons.rightGrip);
            verify(!s.laser.on, "the grip works as without");
            s.openSettings();
            compare(named(s._settingsLoader.item.panel, "notes").visible, d.scene !== "");
        }

        function test_the_settings_switch_the_note_mode() {
            const s = noteScene();
            s.notes.on = false;
            s.openSettings();
            click(s, "notes");
            verify(s.notes.on && !s.settingsOpen, "one pull, and I can point");
            verify(s.laser.shown && !s.laser.on, "the beam is the mode's");
            verify(Qt.colorEqual(s._rightRay.color, s.notes.color), "and looks like it");
            s.openSettings();
            click(s, "notes");
            verify(!s.notes.on && !s.laser.shown && !s.laser.on && !s._rightRay.visible, "as before");
            // A pointer that was on stays on
            press(s._laserButtons.leftGrip);
            s.notes.on = true;
            s.notes.on = false;
            verify(s.laser.on && s.laser.shown);
            compare(s.laser.hand, "left");
        }

        function test_a_pull_leaves_a_note() {
            const s = noteScene();
            wall.objectName = "gable";
            const place = Qt.vector3d(-60, 180, -100);
            aimAt(s.rightHand, place);
            s._rightTrigger.read(1);
            const p = notePage(s);
            verify(p, "it opens with the pull");
            verify(!s._mouse.leftMouseButton, "which is no click on it");
            verify(named(p, "about").text.includes("gable"));
            verify(!s.laser.shown, "only the page is pointed at");
            s._rightTrigger.read(0);
            s._rightTrigger.read(1);
            verify(s._mouse.leftMouseButton, "the next one clicks");
            s._rightTrigger.read(0);
            compare(s.notes.count, 0);
            click(s, "phrase:too low");
            wall.objectName = "";
            verify(!notePage(s) && s.laser.shown, "back to pointing");
            const note = s.notes.note(s.notes.ids()[0]);
            compare(note.text, "too low");
            compare(note.object, "gable");
            compareVec(note.position, place, "where I pointed");
            compareVec(note.normal, Qt.vector3d(0, 0, 1), "off the wall");
            const mark = s._noteMarks.item._drawnAt(0);
            compare(mark.count, 1);
            compareVec(mark.place, place, "the mark");
            compareVec(mark.way, Qt.vector3d(0, 0, 1), "stands off it");
        }

        function test_a_note_that_is_not_stored_is_said_in_front_of_me() {
            const s = noteScene();
            verify(files.write(top.folder + "/in-the-way", "x"));
            s.notes.folder = top.folder + "/in-the-way";
            ignoreWarning(new RegExp("SceneNotes: cannot write "));
            aimAt(s.rightHand, Qt.vector3d(-60, 180, -100));
            pull(s._rightTrigger);
            click(s, "phrase:too low");
            const p = notePage(s);
            verify(p, "the page stays");
            verify(named(p, "failed").visible);
            click(s, "close");
            verify(!notePage(s) && s.laser.shown);
            compare(texts(s), "too low", "there until the app ends");
        }

        function test_a_pull_on_a_note_opens_it_data() {
            return [{ tag: "from 3 m", z: 200 }, { tag: "from 20 m", z: 1900 }];
        }
        function test_a_pull_on_a_note_opens_it(d) {
            const s = noteScene();
            s.locomotion.placeHead(Qt.vector3d(0, 0, d.z), 0);
            const place = Qt.vector3d(-60, 180, -100);
            leaveNote(s, s.rightHand, place, "too low");
            s._noteMarks.item.look();
            aimAt(s.rightHand, place.plus(Qt.vector3d(1, 1, 2)));
            s._aimLaser();
            compare(s._pointedNote, s.notes.ids()[0]);
            verify(s._rightRay.meets && s._rightRay.reach < s.laser.position.minus(s.rightHand.scenePosition).length(),
                   "the beam ends on the mark");
            // Its text is made once, and not anew for every picture
            pointed.target = s;
            pointed.clear();
            for (let i = 0; i < 5; ++i) s._aimLaser();
            compare(pointed.count, 0);
            pull(s._rightTrigger);
            compare(notePage(s).notes._draftId, s.notes.ids()[0]);
            click(s, "phrase:too high");
            compare(texts(s), "too high");
            pull(s._rightTrigger);
            click(s, "remove");
            compare(s.notes.count, 0);
            compare(s._pointedNote, 0);
            verify(!notePage(s));
        }

        function test_a_text_can_be_pulled_at_too() {
            const s = noteScene();
            const place = Qt.vector3d(20, 150, -100);
            leaveNote(s, s.rightHand, place, "wrong label");
            s.locomotion.placeHead(Qt.vector3d(0, 0, 60), 0);       // 1.6 m away
            const marks = s._noteMarks.item;
            marks.look();
            marks._choose();
            compare(marks._labels.count, 1, "its text shows");
            const label = marks._labels.objectAt(0);
            aimAt(s.rightHand, label.scenePosition);
            s._aimLaser();
            compare(s._pointedNote, s.notes.ids()[0]);
            // Over the text and beside the mark, so the text it was
            aimAt(s.rightHand, label.scenePosition.plus(Qt.vector3d(0, 30, 0)));
            s._aimLaser();
            compare(s._pointedNote, 0);
            const facing = label.sceneRotation.times(Qt.vector3d(0, 0, 1));
            const to = s.locomotion.headScenePosition().minus(place).normalized();
            verify(facing.dotProduct(to) > 0.999, "it faces me");
            verify(label.scenePosition.z > -100 + 10, "clear of the wall");
        }

        function test_the_other_hand_fetches_the_beam() {
            const s = noteScene();
            aimAt(s.leftHand, Qt.vector3d(-60, 180, -100));
            pull(s._leftTrigger);
            verify(!notePage(s) && s._leftRay.visible && !s._rightRay.visible, "first I see where it points");
            pull(s._leftTrigger);
            verify(notePage(s));
            click(s, "cancel");
            compare(s.notes.count, 0);
            const b = s._laserButtons;
            press(b.rightGrip);
            compare(s.laser.hand, "right");
            press(b.rightGrip);
            verify(s.laser.shown, "the grip does not end it");
            verify(!s.laser.on);
        }

        function test_where_nothing_is_there_is_no_note() {
            const s = noteScene();
            point(s.rightHand, 60, 180);
            s._aimLaser();
            pull(s._rightTrigger);
            verify(!notePage(s));
            s.rightHand.visible = false;
            pull(s._rightTrigger);
            verify(!notePage(s));
        }

        function test_an_open_note_stops_the_sticks() {
            const s = noteScene();
            const w = s.locomotion;
            s._readSticks(0, 1, 0, 0);
            aimAt(s.rightHand, Qt.vector3d(0, 150, -100));
            pull(s._rightTrigger);
            verify(notePage(s));
            const before = at(s.head);
            w.step(1 / 60);
            compare(w.moveStick, Qt.vector2d(0, 0));
            compareVec(at(s.head), before, "stands still");
            s.head.rotation = Quaternion.fromEulerAngles(0, 90, 0);
            s.recenter();
            const page = s._settingsLoader.scenePosition;
            verify(page.minus(at(s.head)).length() < 130, "the page comes along");
        }

        // The settings come first, and the note is as it was afterwards
        function test_the_settings_over_an_open_note() {
            const s = noteScene();
            const board = createTemporaryObject(boardComponent, s);
            s.placeInFront(board, 110);
            aimAt(s.rightHand, Qt.vector3d(-60, 180, -100));
            pull(s._rightTrigger);
            verify(board.scale.x < 1e-3, "an app's board waits for a note, too");
            const keyG = named(notePage(s), "key:g");
            keyG.typed();
            keyG.typed();
            s.openSettings();
            verify(s.settingsOpen && !notePage(s));
            verify(named(s._settingsLoader.item.panel, "preset:default"), "the settings are there");
            verify(board.scale.x < 1e-3);
            s.closeSettings();
            const p = notePage(s);
            verify(p, "and the note again");
            compare(named(p, "text").text, "gg");
            compare(named(p, "text").cursorPosition, 2);
            verify(board.scale.x < 1e-3);
            click(s, "keep");
            compare(texts(s), "gg");
            compare(board.scale.x, 1, "the board is back");
            // Switched off from there, an open note is given up
            pull(s._rightTrigger);
            s.openSettings();
            click(s, "notes");
            verify(!s.notes.on && !s.settingsOpen && !notePage(s));
            compare(texts(s), "gg");
            compare(board.scale.x, 1);
        }

        function test_an_apps_panel_comes_before_notes() {
            const s = noteScene();
            aimAt(s.rightHand, Qt.vector3d(-60, 180, -100));
            s.pointing = true;
            s._rightTrigger.read(1);
            verify(s._mouse.leftMouseButton && !notePage(s), "the trigger clicks");
            s._rightTrigger.read(0);
            s.pointing = false;
            pull(s._rightTrigger);
            verify(notePage(s));
        }

        // It is about a place. What it was about is in its text and its name.
        function test_a_note_stays_when_its_thing_moves_or_goes() {
            const s = noteScene();
            const thing = plainCube.createObject(s, { objectName: "crate" });
            const place = Qt.vector3d(0, 50, 145);
            const answer = s._pick;
            s._pick = () => ({ hitType: PickResult.Model, distance: place.minus(s.rightHand.scenePosition).length(),
                               scenePosition: place, sceneNormal: Qt.vector3d(0, 1, 0),
                               objectHit: thing, itemHit: null });
            aimAt(s.rightHand, place);
            pull(s._rightTrigger);
            click(s, "phrase:missing");
            s._pick = answer;
            const mark = () => s._noteMarks.item._drawnAt(0).place;
            thing.position = Qt.vector3d(500, 0, 0);
            compareVec(mark(), place, "moved");
            thing.destroy();
            wait(0);
            compareVec(mark(), place, "gone");
            s._noteMarks.item.look();
            aimAt(s.rightHand, place.plus(Qt.vector3d(0, 2, 0)));
            pull(s._rightTrigger);
            verify(named(notePage(s), "about").text.includes("crate"), "it still says what it was about");
        }

        function test_the_nearest_name_is_what_it_is_about() {
            const s = noteScene();
            s.content.objectName = "machine";
            const part = createTemporaryObject(plainCube, s.content);
            compare(s._nameOf(part), "machine");
            part.objectName = "wheel";
            compare(s._nameOf(part), "wheel");
            compare(s._nameOf(null), "");
        }

        function test_many_notes() {
            const s = noteScene();
            const all = [];
            for (let i = 0; i < 200; ++i)
                all.push(Qt.vector3d(-200 + (i % 20) * 20, 20 + Math.floor(i / 20) * 22, -100));
            for (const p of all) s.notes.add(p, "note", Qt.vector3d(0, 0, 1));
            s.locomotion.placeHead(Qt.vector3d(0, 0, 80), 0);
            const marks = s._noteMarks.item;
            marks.look();
            marks._choose();
            compare(marks._drawnAt(199).count, 200);
            compare(marks._labels.count, 12, "a dozen texts, not two hundred");
            for (const i of [0, 77, 199]) {
                aimAt(s.rightHand, all[i].plus(Qt.vector3d(0, 0, 3)));
                s._aimLaser();
                // A text of a neighbour may hang in between, near as I am
                marks._shown = [];
                s._aimLaser();
                compare(s._pointedNote, s.notes.ids()[i]);
            }
            const rounds = 300;
            let started = Date.now();
            for (let i = 0; i < rounds; ++i) marks.meets(s.rightHand.scenePosition, s.rightHand.forward, 5000);
            const one = (Date.now() - started) / rounds;
            started = Date.now();
            for (let i = 0; i < rounds; ++i) marks._choose();
            console.log("200 notes: " + one.toFixed(3) + " ms to find the one on the beam, "
                        + ((Date.now() - started) / rounds).toFixed(3) + " ms to choose the texts");
            verify(one < 5, one + " ms");
        }

        // What somebody else leaves in a session is seen without the mode (#747)
        function test_notes_of_others_show_without_the_mode() {
            const s = noteScene();
            s.notes.on = false;
            s.notes._keeper = createTemporaryObject(keeperComponent, top);
            verify(!s._noteMarks.item);
            s.notes._take("hall", [{ id: 1, text: "too low", position: [20, 120, -100], by: "Anna" }]);
            verify(s._noteMarks.item);
            compareVec(s._noteMarks.item._drawnAt(0).place, Qt.vector3d(20, 120, -100), "where it was left");
            verify(!s.laser.shown, "and the controllers do what they did");
            s.notes._clear("Anna");
            verify(!s._noteMarks.item);
        }
        Component { id: keeperComponent; QtObject { property bool ready: true; property string away: "" } }

        // Five hundred, and one more: only what is new is built (#742, #747)
        function test_one_more_note_builds_a_few() {
            const s = noteScene();
            const list = [];
            for (let i = 1; i <= 500; ++i) list.push({ id: i, text: "note", position: [i, 100, -100] });
            s.notes._keeper = createTemporaryObject(keeperComponent, top);
            s.notes._take("hall", list);
            const marks = s._noteMarks.item;
            compare(marks._due.length, 19, "a group a picture");
            tryVerify(() => marks._due.length === 0);
            compare(marks._drawnAt(499).count, 500);
            compareVec(marks._drawnAt(321).place, Qt.vector3d(322, 100, -100), "each at its place");
            const timed = (what) => { const t = Date.now(); what(); return Date.now() - t; };
            const added = timed(() => s.notes._put({ id: 501, text: "x", position: [9, 9, 9] }));
            compare(marks._due.length, 0);
            compare(marks._drawnAt(500).count, 501);
            const opened = timed(() => s.notes._begin(Qt.vector3d(0, 100, -100), Qt.vector3d(0, 1, 0), ""));
            const closed = timed(() => s.notes._drop());
            s.notes._lose(1, "");
            compare(marks._due.length, 0, "one group");
            compare(marks._drawnAt(0).count, 500);
            compareVec(marks._drawnAt(0).place, Qt.vector3d(2, 100, -100), "the others stay");
            console.log("500 notes: one more took " + added + " ms, a page opened " + opened + " and closed " + closed);
        }

        function test_notes_on_the_still_screen() {
            const s = noteScene({ narrowingLook: "monitor" });
            walk(s, 1);
            verify(s.monitorShown);
            // Under this spot of the picture is a spot of the wall, 300 from there
            const spot = Qt.vector3d(10, 165 - 20, 200);
            aimAt(s.rightHand, spot);
            s._aimLaser();
            const place = at({ scenePosition: s.laser.position });
            pull(s._rightTrigger);
            verify(notePage(s) && !s.monitorShown, "the walk ends for the page");
            click(s, "phrase:ask");
            compareVec(s.notes.note(s.notes.ids()[0]).position, place, "the place the picture showed");
            // On the picture again, the note there is met
            letGo(s);
            walk(s, 0.5);
            verify(s.monitorShown);
            s._noteMarks.item.look();
            const out = place.plus(Qt.vector3d(0, 0, 3)).minus(s.monitorCamera.scenePosition);
            const eye = s._still.place.scenePosition, k = s.monitorDistance / -out.z;
            aimAt(s.rightHand, eye.plus(Qt.vector3d(out.x * k, out.y * k, 0)));
            s._aimLaser();
            compare(s._pointedNote, s.notes.ids()[0]);
            compare(s._rightRay.over, "screen");
            verify(s._viewerNodes.indexOf(s._noteMarks) < 0, "the marks are on the picture");
        }

        // ------------------------------------------------ the still screen (#706)

        // A floor at 0 and a wall across the way at z = -100
        function floorAndWall(from, dir, length) {
            let best = { hit: false, distance: Infinity };
            const down = dir.y < 0 ? -from.y / dir.y : Infinity;
            if (down <= length)
                best = { hit: true, distance: down, position: from.plus(dir.times(down)),
                         normal: Qt.vector3d(0, 1, 0) };
            const ahead = dir.z < 0 ? (-100 - from.z) / dir.z : Infinity;
            if (ahead >= 0 && ahead <= length && ahead < best.distance)
                best = { hit: true, distance: ahead, position: from.plus(dir.times(ahead)),
                         normal: Qt.vector3d(0, 0, 1) };
            return best;
        }

        // Someone standing 20 cm right of the real room's middle, with the
        // look picked, over (0, 0, 300) and looking along -Z. Qt 6.10 cannot
        // draw the screen; everything else about it is the same there.
        function monitorScene(props) {
            const s = createTemporaryObject(sceneComponent, holder);
            s._monitorWorks = true;
            s.comfort.asked = true;
            s.comfort.narrowingLook = "monitor";
            for (const k in (props || {})) s.comfort[k] = props[k];
            s.locomotion.running = false;
            s.locomotion.fadeMs = 0;
            s.locomotion.castRay = floorAndWall;
            s.head.position = Qt.vector3d(20, 165, 0);
            s.rightHand.position = Qt.vector3d(40, 120, -20);
            s._awaitHead();
            return s;
        }
        function walk(s, seconds) {
            s._readSticks(0, 1, 0, 0);
            for (let i = 0; i < Math.round(seconds * 60); ++i) s.locomotion.step(1 / 60);
        }
        function letGo(s) {
            s._readSticks(0, 0, 0, 0);
            s.locomotion.step(1 / 60);
        }
        function at(node) {
            return Qt.vector3d(node.scenePosition.x, node.scenePosition.y, node.scenePosition.z);
        }
        function compareVec(actual, expected, what) {
            fuzzyCompare(actual.x, expected.x, 1e-2, what + " x: " + actual);
            fuzzyCompare(actual.y, expected.y, 1e-2, what + " y: " + actual);
            fuzzyCompare(actual.z, expected.z, 1e-2, what + " z: " + actual);
        }

        function test_monitor_shows_the_walk_and_leaves_me_standing_data() {
            return [{ tag: "as I am", raised: false, eye: 165 },
                    { tag: "raised", raised: true, eye: 205 }];
        }
        function test_monitor_shows_the_walk_and_leaves_me_standing(d) {
            const s = monitorScene({ raised: d.raised });
            verify(!s.monitorShown);
            const before = at(s.head);
            compareVec(before, Qt.vector3d(0, d.eye, 300), "before");
            walk(s, 1 / 60);
            verify(s.monitorShown, "from the first step on");
            compareVec(at(s.head), before, "and that step did not move me");
            walk(s, 1);
            compareVec(at(s.head), before, "nor a second of walking");
            const walked = s.locomotion.headScenePosition();
            compareVec(walked, Qt.vector3d(0, d.eye, 300 - 100 * 61 / 60), "the walk went on");
            letGo(s);
            tryVerify(() => !s.monitorShown, 1000);
            compareVec(at(s.head), walked, "I stand where it ended");
            verify(s.locomotion.origin === s.xrOrigin, "and the headset's origin moves again");
            compareVec(s.locomotion.headScenePosition(), walked, "as the movement has it");
            s.locomotion.step(1 / 60);
            compareVec(at(s.head), walked, "and nothing follows after");
        }

        function test_monitor_stands_ahead_of_where_i_faced() {
            const s = monitorScene();
            s.head.rotation = Quaternion.fromEulerAngles(-30, 90, 0);   // left, looking down
            walk(s, 0.5);
            const screen = s._still.children.find(c => c.castsShadows !== undefined);
            compareVec(at(screen), Qt.vector3d(-100, 165, 300), "a metre to the left, upright");
            const out = screen.sceneRotation.times(Qt.vector3d(0, 0, 1));
            fuzzyCompare(out.x, 1, 1e-4, "facing me");
            verify(!screen.castsShadows && !screen.receivesShadows);
            s.head.rotation = Quaternion.fromEulerAngles(0, -40, 0);
            walk(s, 0.1);
            compareVec(at(screen), Qt.vector3d(-100, 165, 300), "and stays there when I look away");
        }

        function test_monitor_survives_a_wobble_of_the_stick() {
            const s = monitorScene();
            walk(s, 0.2);
            letGo(s);
            verify(!s.locomotion.walking && s.monitorShown);
            walk(s, 0.1);
            wait(250);
            verify(s.monitorShown, "the walk goes on");
        }

        function test_step_turn_during_the_walk() {
            const s = monitorScene();
            const facing = () => s.head.sceneRotation.times(Qt.vector3d(0, 0, -1));
            walk(s, 0.5);
            const spot = s.locomotion.headScenePosition();
            s._readSticks(0, 0, 1, 0);          // to the right, the walk ends
            compareVec(s.locomotion.headScenePosition(), spot, "turned about the head");
            fuzzyCompare(facing().z, -1, 1e-4, "not me yet");
            letGo(s);
            tryVerify(() => !s.monitorShown, 1000);
            fuzzyCompare(facing().x, Math.SQRT1_2, 1e-4, "45 degrees to the right afterwards");
            compareVec(at(s.head), spot, "on the same spot");
        }

        function test_turns_and_teleports_without_a_walk_are_as_before() {
            const s = monitorScene();
            s._readSticks(0, 0, 1, 0);
            verify(!s.monitorShown);
            fuzzyCompare(s.head.sceneRotation.times(Qt.vector3d(0, 0, -1)).x, Math.SQRT1_2, 1e-4);
            s._readSticks(0, 0, 0, 0);
            s._readSticks(0, 0, 0, 1);
            s.locomotion.step(1 / 60);
            verify(s.locomotion.teleportAiming && s.locomotion.targetValid);
            const target = s.locomotion.target;
            s._readSticks(0, 0, 0, 0);
            s.locomotion.step(1 / 60);
            verify(!s.monitorShown);
            fuzzyCompare(at(s.head).x, target.x, 1e-2);
            fuzzyCompare(at(s.head).z, target.z, 1e-2);
        }

        function test_teleport_during_the_walk() {
            const s = monitorScene();
            s.rightHand.rotation = Quaternion.fromEulerAngles(-60, 0, 0);
            walk(s, 0.2);
            s._readSticks(0, 1, 0, 1);
            s.locomotion.step(1 / 60);
            verify(s.locomotion.targetValid);
            const target = s.locomotion.target;
            s._readSticks(0, 0, 0, 0);
            s.locomotion.step(1 / 60);
            tryVerify(() => !s.monitorShown, 1000);
            fuzzyCompare(at(s.head).x, target.x, 1e-2, "the jump holds afterwards");
            fuzzyCompare(at(s.head).z, target.z, 1e-2);
        }

        function test_real_steps_during_the_walk_count() {
            const s = monitorScene();
            walk(s, 1);
            s.head.position = Qt.vector3d(80, 165, 0);      // 60 cm to the right
            walk(s, 0.5);
            letGo(s);
            tryVerify(() => !s.monitorShown, 1000);
            compareVec(at(s.head), Qt.vector3d(60, 165, 150), "walk plus steps");
        }

        function test_real_steps_during_the_walk_end_at_a_wall() {
            const s = monitorScene();
            walk(s, 5);
            fuzzyCompare(s.locomotion.headScenePosition().z, -75, 0.1, "the stick stops before the wall");
            for (let i = 1; i <= 10; ++i) {     // a metre on, for real
                s.head.position = Qt.vector3d(20, 165, -10 * i);
                walk(s, 1 / 60);
            }
            letGo(s);
            tryVerify(() => !s.monitorShown, 1000);
            fuzzyCompare(at(s.head).z, -75, 0.1, "not in the wall, nor behind it");
        }

        function test_what_ends_the_walk_at_once_data() {
            return [{ tag: "settings", act: s => s.openSettings() },
                    { tag: "recenter", act: s => s.recenter() },
                    { tag: "placeInFront", act: s => s.placeInFront(s.content, 110) }];
        }
        function test_what_ends_the_walk_at_once(d) {
            const s = monitorScene();
            walk(s, 1);
            d.act(s);
            verify(!s.monitorShown);
            const there = at(s.head);
            fuzzyCompare(there.z, d.tag === "recenter" ? 300 : 200, 1e-2);
            if (d.tag === "settings") return;
            walk(s, 0.2);
            verify(!s.monitorShown, "the stick still held does nothing");
            compareVec(at(s.head), there, "I stay");
            letGo(s);
            walk(s, 0.2);
            verify(s.monitorShown, "the next push walks");
        }

        function test_other_looks_walk_as_before_data() {
            return [{ tag: "grid", set: { narrowingLook: "grid" } },
                    { tag: "black", set: { narrowingLook: "black" } },
                    { tag: "nothing covered", set: { narrowing: "off" } }];
        }
        function test_other_looks_walk_as_before(d) {
            const s = monitorScene(d.set);
            walk(s, 0.5);
            verify(!s.monitorShown);
            fuzzyCompare(at(s.head).z, 250, 1e-2);
            compare(s.vignette.strength, s.comfort.narrowing);
            compare(s.vignette.fade, 0);
            verify(!s._still._picture.item, "and there is no second view");
        }

        function test_without_layers_the_look_is_the_grid() {
            const s = monitorScene();
            s._monitorWorks = false;                // Qt 6.10
            walk(s, 0.5);
            verify(!s.monitorShown);
            fuzzyCompare(at(s.head).z, 250, 1e-2);
            compare(s.vignette.look, "grid");
            compare(s.vignette.strength, "high");
            s.openSettings();
            verify(!panel(s).offersMonitor);
        }

        function test_the_room_is_darkened_while_the_screen_shows() {
            const s = monitorScene();
            walk(s, 0.1);
            compare(s.vignette.strength, "off", "nothing covers the screen's edge");
            tryCompare(s.vignette, "fade", 0.6, 1000);
            letGo(s);
            tryCompare(s.vignette, "fade", 0, 1000);
            compare(s.vignette.strength, "high");
        }

        function test_hands_are_not_on_the_picture() {
            const s = monitorScene();
            if (!s._still.possible) skip("needs Qt 6.11");
            const held = Qt.createQmlObject("import QtQuick3D; Node { layers: 4; Model {} }", s.rightHand);
            held.parent = s.rightHand;
            walk(s, 0.1);
            const hidden = s._still._hiddenLayer;
            compare(s.rightHand.layers, hidden);
            compare(held.layers, hidden);
            compare(held.children[0].layers, hidden, "with everything in them");
            compare(s.content.layers, 1, "the scene is");
            letGo(s);
            tryVerify(() => !s.monitorShown, 1000);
            compare(held.layers, 4, "as it was");
            compare(held.children[0].layers, 1);
            compare(s.rightHand.layers, 1);
        }

        function test_a_held_thing_may_go_during_the_walk() {
            const s = monitorScene();
            const held = Qt.createQmlObject("import QtQuick3D; Node {}", s.rightHand);
            held.parent = s.rightHand;
            walk(s, 0.1);
            held.destroy();
            wait(20);
            letGo(s);
            tryVerify(() => !s.monitorShown, 1000);
            compare(s.rightHand.visible !== undefined && s._still._hidden.length, 0);
        }
    }
}
