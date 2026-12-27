// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// ComfortSettings (#673): what the presets set, when the values stop being a
// preset, and that a second object of the same store - what a restarted app
// makes - starts with what the first one was left at.

import QtQuick
import QtTest
import Clayground.Storage
import Clayground.Xr

Item {
    id: top
    readonly property string storeName: "clay-xr-comfort-suite"

    KeyValueStore { id: store; name: top.storeName }

    Component { id: settings; ComfortSettings { storeName: top.storeName } }
    Component { id: unstored; ComfortSettings { storeName: "" } }
    Component {
        id: appDefaults
        ComfortSettings { storeName: top.storeName; turnAngle: 30; narrowing: "low" }
    }

    TestCase {
        name: "ComfortSettings"

        function init() { store.remove("comfort"); }
        function cleanupTestCase() { store.remove("comfort"); }

        function stored() { return JSON.parse(store.get("comfort", "null")); }

        function test_starts_with_the_default() {
            const c = createTemporaryObject(settings, top);
            compare(c.preset, "default");
            compare(c.movement, "both");
            compare(c.turning, "step");
            compare(c.turnAngle, 45);
            compare(c.speedByStick, false);
            compare(c.narrowing, "high");
            compare(c.narrowingLook, "grid");
            compare(c.steering, "hand");
            compare(c.mainHand, "right");
            compare(c.raised, false);
            compare(c.asked, false);
            wait(20);
            compare(stored(), null, "nothing is stored that nobody chose");
        }

        function test_presets_data() {
            return [
                { tag: "comfortable", movement: "teleport", turning: "step", byStick: false },
                { tag: "default", movement: "both", turning: "step", byStick: false },
                { tag: "advanced", movement: "both", turning: "smooth", byStick: true }
            ];
        }
        function test_presets(d) {
            const c = createTemporaryObject(unstored, top);
            c.movement = "stick";
            c.turning = "smooth";
            c.turnAngle = 90;
            c.narrowing = "off";
            c.narrowingLook = "black";
            c.mainHand = "left";
            c.raised = true;
            compare(c.preset, "custom");
            c.applyPreset(d.tag);
            compare(c.preset, d.tag);
            compare(c.movement, d.movement);
            compare(c.turning, d.turning);
            compare(c.speedByStick, d.byStick);
            compare(c.turnAngle, 45);
            compare(c.narrowing, "high");
            compare(c.narrowingLook, "grid");
            compare(c.mainHand, "left", "the hand is the person's");
            verify(c.raised, "and so is the height");
        }

        function test_what_leaves_a_preset() {
            const c = createTemporaryObject(unstored, top);
            c.applyPreset("advanced");
            c.narrowing = "off";
            compare(c.preset, "advanced", "advanced may go without narrowing");
            c.applyPreset("default");
            c.turnAngle = 30;
            compare(c.preset, "default", "the angle is free");
            c.narrowing = "off";
            compare(c.preset, "custom", "the default narrows");
            c.movement = "teleport";
            compare(c.preset, "comfortable", "nothing is left to narrow");
        }

        function test_unknown_preset() {
            const c = createTemporaryObject(unstored, top);
            ignoreWarning(new RegExp("no preset \"wild\""));
            c.applyPreset("wild");
            compare(c.preset, "default");
        }

        function test_kept_for_the_next_start() {
            const c = createTemporaryObject(settings, top);
            c.applyPreset("advanced");
            c.narrowing = "low";
            c.turnAngle = 90;
            c.steering = "head";
            c.mainHand = "left";
            c.raised = true;
            c.raisedBy = 0.55;
            c.asked = true;
            tryVerify(() => stored() !== null, 1000, "stored without being told to");
            compare(stored().preset, "advanced");

            const next = createTemporaryObject(settings, top);
            compare(next.preset, "advanced");
            compare(next.narrowing, "low");
            compare(next.turnAngle, 90);
            compare(next.steering, "head");
            compare(next.mainHand, "left");
            verify(next.raised);
            fuzzyCompare(next.raisedBy, 0.55, 1e-9);
            verify(next.asked);
        }

        function test_monitor_is_kept_and_leaves_the_preset() {
            const c = createTemporaryObject(settings, top);
            c.narrowingLook = "monitor";
            tryVerify(() => stored() !== null, 1000);
            const next = createTemporaryObject(settings, top);
            compare(next.narrowingLook, "monitor");
            compare(next.preset, "default", "the look is free in every preset");
        }

        function test_an_unknown_look_is_left_at_the_default() {
            store.set("comfort", JSON.stringify({ narrowingLook: "hologram", mainHand: "left" }));
            const c = createTemporaryObject(settings, top);
            compare(c.narrowingLook, "grid");
            compare(c.mainHand, "left");
        }

        function test_a_change_right_before_the_end_is_kept() {
            const c = settings.createObject(top);
            c.mainHand = "left";
            c.destroy();
            tryVerify(() => stored() !== null, 1000);
            compare(stored().mainHand, "left");
        }

        function test_the_person_wins_over_the_app() {
            const first = createTemporaryObject(appDefaults, top);
            compare(first.turnAngle, 30, "nothing stored: the app's");
            first.turnAngle = 90;
            tryVerify(() => stored() !== null, 1000);
            const next = createTemporaryObject(appDefaults, top);
            compare(next.turnAngle, 90, "stored: the person's");
            compare(next.narrowing, "low");
        }

        // Stored when the choice was still "Standing" or "Sitting"
        function test_who_sat_is_still_raised_data() {
            return [{ tag: "sitting", stored: { seated: true, seatedLift: 0.35 }, raised: true, by: 0.35 },
                    { tag: "standing", stored: { seated: false, seatedLift: 0.4 }, raised: false, by: 0.4 },
                    { tag: "nothing about it", stored: { mainHand: "left" }, raised: false, by: 0.4 },
                    { tag: "both", stored: { seated: true, seatedLift: 0.35, raised: false, raisedBy: 0.2 },
                      raised: false, by: 0.2 }];
        }
        function test_who_sat_is_still_raised(d) {
            store.set("comfort", JSON.stringify(d.stored));
            const c = createTemporaryObject(settings, top);
            compare(c.raised, d.raised);
            fuzzyCompare(c.raisedBy, d.by, 1e-9);
            c.turnAngle = 90;           // stored again, under the names of today
            tryVerify(() => stored().turnAngle === 90, 1000);
            compare(stored().raised, d.raised);
            verify(stored().seated === undefined);
        }

        function test_bad_values_are_left_out() {
            store.set("comfort", JSON.stringify({
                movement: "fly", turnAngle: "45", raisedBy: 40, narrowing: "low", asked: 1 }));
            const c = createTemporaryObject(settings, top);
            compare(c.movement, "both");
            compare(c.turnAngle, 45);
            compare(c.raisedBy, 0.4);
            compare(c.narrowing, "low", "the good one is taken");
            compare(c.asked, false);
        }

        function test_unreadable_store() {
            store.set("comfort", "{ not json");
            ignoreWarning(new RegExp("cannot be read"));
            const c = createTemporaryObject(settings, top);
            compare(c.preset, "default");
            c.mainHand = "left";
            tryVerify(() => stored0() === "left", 1000, "and the next change mends it");
        }
        function stored0() {
            try { return stored().mainHand; } catch (e) { return ""; }
        }

        // A preset chosen under an earlier version follows what it is now
        function test_a_stored_preset_is_kept_by_name() {
            store.set("comfort", JSON.stringify({
                preset: "default", movement: "both", turning: "step", speedByStick: false,
                narrowing: "medium" }));
            const c = createTemporaryObject(settings, top);
            compare(c.preset, "default");
            compare(c.narrowing, "high");
        }
    }
}
