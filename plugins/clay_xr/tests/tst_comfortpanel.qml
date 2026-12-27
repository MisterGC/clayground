// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// ComfortPanel (#673) clicked like XrScene's ray clicks it: by mouse events.
// Every setting can be reached, and choosing to sit measures the height.

import QtQuick
import QtTest
import Clayground.Canvas3D
import Clayground.Xr

Item {
    id: top
    width: 700; height: 920

    ComfortSettings { id: comfort; storeName: "" }
    Locomotion3D { id: walker; running: false }

    Component { id: page; ComfortPanel { settings: comfort; locomotion: walker } }

    TestCase {
        name: "ComfortPanel"
        when: windowShown

        SignalSpy { id: done; signalName: "done" }

        function init() {
            comfort.applyPreset("default");
            comfort.steering = "hand";
            comfort.mainHand = "right";
            comfort.raised = false;
            comfort.raisedBy = 0.4;
            walker.headPosition = Qt.vector3d(0, 160, 0);
        }

        function make(asking) {
            const p = createTemporaryObject(page, top, { asking: asking });
            waitForRendering(p, 200);
            return p;
        }

        // The button of that name that is shown; both pages have some
        function button(item, name) {
            if (!item.visible) return null;
            if (item.objectName === name) return item;
            for (const child of item.children) {
                const found = button(child, name);
                if (found) return found;
            }
            return null;
        }
        function press(p, name) {
            const b = button(p, name);
            verify(b, name + " is on the page");
            const at = b.mapToItem(p, 0, 0);
            verify(at.x >= 0 && at.x + b.width <= p.width, name + " fits: x " + at.x);
            verify(at.y >= 0 && at.y + b.height <= p.height, name + " fits: y " + at.y);
            mouseClick(b);
        }

        function test_every_setting_data() {
            return [
                { tag: "movement:teleport", key: "movement", value: "teleport" },
                { tag: "movement:stick", key: "movement", value: "stick" },
                { tag: "turning:smooth", key: "turning", value: "smooth" },
                { tag: "turnAngle:30", key: "turnAngle", value: 30 },
                { tag: "turnAngle:90", key: "turnAngle", value: 90 },
                { tag: "speedByStick:true", key: "speedByStick", value: true },
                { tag: "narrowing:off", key: "narrowing", value: "off" },
                { tag: "narrowing:low", key: "narrowing", value: "low" },
                { tag: "narrowing:medium", key: "narrowing", value: "medium" },
                { tag: "narrowingLook:black", key: "narrowingLook", value: "black" },
                { tag: "steering:head", key: "steering", value: "head" },
                { tag: "mainHand:left", key: "mainHand", value: "left" },
                { tag: "raised:true", key: "raised", value: true },
                { tag: "preset:comfortable", key: "preset", value: "comfortable" },
                { tag: "preset:advanced", key: "preset", value: "advanced" }
            ];
        }
        function test_every_setting(d) {
            const p = make(false);
            press(p, d.tag);
            compare(comfort[d.key], d.value);
        }

        function test_monitor_is_offered_where_it_can_be_shown() {
            const p = make(false);
            comfort.narrowingLook = "monitor";      // stored by the headset
            verify(!button(p, "narrowingLook:monitor"), "not in a window");
            verify(button(p, "narrowingLook:grid").chosen, "which shows the grid instead");
            press(p, "narrowingLook:black");
            compare(comfort.narrowingLook, "black");
            p.offersMonitor = true;
            waitForRendering(p, 200);
            press(p, "narrowingLook:monitor");
            compare(comfort.narrowingLook, "monitor");
            verify(button(p, "narrowingLook:monitor").chosen);
            verify(!button(p, "narrowingLook:grid").chosen);
            press(p, "narrowingLook:grid");
            compare(comfort.narrowingLook, "grid");
        }

        function test_question_of_the_first_start() {
            const p = make(true);
            verify(!button(p, "turning:smooth"), "only what has to be asked");
            press(p, "preset:comfortable");
            compare(comfort.preset, "comfortable");
            press(p, "mainHand:left");
            compare(comfort.mainHand, "left");
            verify(!button(p, "raised:true"), "nothing about the height");
            done.clear();
            done.target = p;
            press(p, "done");
            compare(done.count, 1);
        }

        function test_nothing_overlaps_data() {
            return [{ tag: "question", asking: true }, { tag: "settings", asking: false }];
        }
        function test_nothing_overlaps(d) {
            comfort.raised = true;      // the longest the page gets
            const p = make(d.asking);
            const lowest = button(p, d.asking ? "mainHand:left" : "raise");
            const last = button(p, "done");
            const bottom = lowest.mapToItem(p, 0, lowest.height).y;
            const foot = last.mapToItem(p, 0, 0).y;
            verify(bottom <= foot, "the settings end at " + bottom + ", the foot begins at " + foot);
        }

        function test_raised_starts_at_a_standing_height() {
            const p = make(false);
            walker.headPosition = Qt.vector3d(0, 118, 0);
            press(p, "raised:true");
            verify(comfort.raised);
            fuzzyCompare(comfort.raisedBy, 0.42, 1e-6);
            // the row of the height appears with the next layout
            tryVerify(() => button(p, "raise").mapToItem(p, 0, 0).y
                            > button(p, "raised:true").mapToItem(p, 0, 0).y, 1000);
            press(p, "raise");
            fuzzyCompare(comfort.raisedBy, 0.47, 1e-6);
            press(p, "lower");
            press(p, "lower");
            fuzzyCompare(comfort.raisedBy, 0.37, 1e-6);
            press(p, "raised:false");
            verify(!comfort.raised);
            verify(!button(p, "raise"), "no amount for someone who is as they are");
        }

        function test_someone_still_standing_keeps_the_stored_height() {
            const p = make(false);
            walker.headPosition = Qt.vector3d(0, 165, 0);
            press(p, "raised:true");
            fuzzyCompare(comfort.raisedBy, 0.4, 1e-6);
        }
    }
}
