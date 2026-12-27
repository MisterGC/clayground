// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The hall (#736): what stands in it has a name a ray finds, the gallery can be
// climbed, the round ends before each exhibit, and its colours are encoded once.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Canvas3D
import Clayground.Xr
import "../sizes.js" as Sizes
import ".."

Item {
    id: top
    width: 100; height: 100

    Node {
        Node { id: viewer }
        Hall { id: hall }
        Locomotion3D { id: walker; origin: viewer; running: false }
    }
    Component { id: inHeadset; XrScene { property alias hall: shown; Hall { id: shown } } }

    TestCase {
        name: "XrHall"
        when: windowShown

        function named(name) {
            const found = [];
            const look = (node) => {
                if (node instanceof Model && node.objectName === name) found.push(node);
                for (const child of node.children) look(child);
            };
            look(hall);
            return found;
        }

        function test_exhibits_can_be_pointed_at_by_name() {
            for (const e of Sizes.exhibits) {
                compare(named(e.name).length, 1, e.name);
                verify(named(e.name)[0].pickable, e.name);
            }
            compare(hall.columns.instances.length, Sizes.columns.across * Sizes.columns.along);
        }

        function test_the_stairs_reach_the_gallery() {
            const tops = named("Stairs").map(s => s.top).sort((a, b) => a - b).concat(Sizes.gallery.height);
            tops.forEach((top, i) => compare(top - (i ? tops[i - 1] : 0), Sizes.stairs.rise));
            verify(Sizes.stairs.rise <= walker.stepHeight * walker.unitsPerMeter);
        }

        function test_the_round_ends_before_each_exhibit() {
            Sizes.exhibits.forEach((e, n) => {
                hall.visit(walker, n);
                const head = walker.headScenePosition();
                compare([head.x, walker.groundPosition().y], [e.at[0], e.floor], e.name);
                verify(head.z - e.at[1] > e.size[2] / 2 + 50, e.name);
            });
        }

        function test_colours_are_encoded_once() {
            verify(!hall.linear, "in a window");
            ignoreWarning(new RegExp("XrScene: not shown in a headset"));
            const scene = createTemporaryObject(inHeadset, top);
            compare(scene.hall.headset, scene);
            compare(scene.hall.linear, scene.encodesColors);
        }
    }
}
