// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// SceneState parts and the Clayground singleton's captureState() and
// applyState() (#647): what is captured, in which order parts get their
// state back, the late pickup of a part that registers afterwards, and what
// happens to a part that fails, has no name or shares one.
//
// All test functions share one engine and so one singleton; every name is
// used by one test only, and init() clears what an earlier test left waiting.

import QtQuick
import QtTest
import Clayground.Common

Item {
    id: root

    QtObject {
        id: hero
        property int health: 100
        property string label: "start"
        property var bag: []
        property int shown: health * 2
    }

    SceneState {
        id: heroPart
        name: "t-hero"; target: hero
        properties: ["health", "label", "bag"]
    }

    SceneState {
        name: "t-plain"
        save: () => ({ n: 1 })
    }

    Component {
        id: partComponent
        SceneState {
            property var got: undefined
            property int loads: 0
            save: () => ({ v: 1 })
            load: (s) => { got = s; ++loads }
        }
    }

    TestCase {
        name: "SceneState"

        function init() { Clayground.applyState({}) }

        function test_capture_lists_the_named_properties() {
            hero.health = 42
            hero.label = "changed"
            hero.bag = ["key", { gem: 3 }]
            const s = Clayground.captureState()
            compare(s["t-hero"], { health: 42, label: "changed", bag: ["key", { gem: 3 }] })
            verify(!("shown" in s["t-hero"]), "a property not listed is not captured")
            compare(s["t-plain"], { n: 1 })
        }

        function test_apply_puts_the_properties_back() {
            hero.health = 5; hero.label = "x"; hero.bag = []
            verify(Clayground.applyState({ "t-hero": { health: 77, label: "back", bag: [1, 2] } }))
            compare(hero.health, 77)
            compare(hero.label, "back")
            compare(hero.bag, [1, 2])
            compare(hero.shown, 154, "a bound property not listed follows the restored value")
        }

        // Registration is completion: parts created one after the other load
        // in that order. Two parts declared in one file complete in an order
        // QML does not promise (the last one first, today), which is why the
        // manual tells a part not to rely on another of its file.
        function test_parts_load_in_registration_order() {
            const order = []
            const made = []
            for (const n of ["t-o1", "t-o2", "t-o3"])
                made.push(createTemporaryObject(partComponent, root, {
                    name: n, load: (s) => order.push(n) }))
            verify(Clayground.applyState({ "t-o3": {}, "t-o1": {}, "t-o2": {} }))
            compare(order, ["t-o1", "t-o2", "t-o3"])
        }

        function test_capture_is_a_copy() {
            hero.bag = [1]
            const s = Clayground.captureState()
            s["t-hero"].bag.push(2)
            compare(hero.bag, [1])
        }

        function test_a_late_part_takes_its_state_when_it_registers() {
            Clayground.applyState({ "t-late": { hp: 3 } })
            const p = createTemporaryObject(partComponent, root, { name: "t-late" })
            compare(p.got, { hp: 3 })
            compare(p.loads, 1)
        }

        function test_a_state_is_handed_out_once() {
            Clayground.applyState({ "t-once": { hp: 9 } })
            const a = createTemporaryObject(partComponent, root, { name: "t-once" })
            compare(a.got, { hp: 9 })
            a.destroy()
            wait(0)
            const b = createTemporaryObject(partComponent, root, { name: "t-once" })
            compare(b.loads, 0, "the second part of that name finds nothing waiting")
        }

        function test_the_next_apply_replaces_what_is_waiting() {
            Clayground.applyState({ "t-replaced": { hp: 1 } })
            Clayground.applyState({ "t-other": { hp: 2 } })
            const p = createTemporaryObject(partComponent, root, { name: "t-replaced" })
            compare(p.loads, 0)
        }

        function test_a_part_made_inside_a_load_is_restored() {
            const made = []
            const maker = createTemporaryObject(partComponent, root, {
                name: "t-maker",
                load: (list) => {
                    for (const n of list)
                        made.push(partComponent.createObject(root, { name: n }))
                }
            })
            verify(Clayground.applyState({ "t-maker": ["t-kid1", "t-kid2"],
                                           "t-kid1": { hp: 11 }, "t-kid2": { hp: 12 } }))
            compare(made.length, 2)
            compare(made[0].got, { hp: 11 })
            compare(made[1].got, { hp: 12 })
            for (const m of made) m.destroy()
        }

        function test_a_failing_part_does_not_stop_the_others() {
            const bad = createTemporaryObject(partComponent, root, {
                name: "t-bad", load: (s) => { throw new Error("boom") } })
            const good = createTemporaryObject(partComponent, root, { name: "t-good" })
            ignoreWarning(/SceneState 't-bad': load failed: Error: boom/)
            verify(!Clayground.applyState({ "t-bad": {}, "t-good": { hp: 4 } }))
            compare(good.got, { hp: 4 })
        }

        function test_a_destroyed_part_is_not_captured() {
            const p = createTemporaryObject(partComponent, root, { name: "t-gone" })
            verify("t-gone" in Clayground.captureState())
            p.destroy()
            wait(0)
            verify(!("t-gone" in Clayground.captureState()))
        }

        function test_a_part_without_a_name_is_left_out() {
            ignoreWarning("SceneState without a name: its state is not kept")
            createTemporaryObject(partComponent, root, {})
            verify(!("" in Clayground.captureState()))
        }

        function test_of_two_parts_with_one_name_the_first_counts() {
            const a = createTemporaryObject(partComponent, root, {
                name: "t-twice", save: () => ({ who: "a" }) })
            ignoreWarning(/SceneState 't-twice' is declared twice/)
            const b = createTemporaryObject(partComponent, root, {
                name: "t-twice", save: () => ({ who: "b" }) })
            compare(Clayground.captureState()["t-twice"], { who: "a" })
            Clayground.applyState({ "t-twice": { hp: 1 } })
            compare(a.loads, 1)
            compare(b.loads, 0)
        }

        // #648: game code can tell that a restore is under way
        function test_restoring_is_true_while_parts_load() {
            verify(!Clayground.restoring)
            const p = createTemporaryObject(partComponent, root, {
                name: "t-restoring", load: (s) => { p.got = Clayground.restoring } })
            Clayground.applyState({ "t-restoring": { hp: 1 } })
            compare(p.got, true, "true inside a part's load")
            verify(!Clayground.restoring, "nothing holds it on: false once applyState returned")
        }

        function test_restoring_is_true_while_a_late_part_loads() {
            Clayground.applyState({ "t-restoring-late": { hp: 1 } })
            verify(!Clayground.restoring)
            let seen = undefined
            createTemporaryObject(partComponent, root, {
                name: "t-restoring-late", load: (s) => { seen = Clayground.restoring } })
            compare(seen, true, "true inside the late part's load")
            verify(!Clayground.restoring, "and false after it")
        }

        function test_restoring_holds_until_every_holder_lets_go() {
            const a = {}, b = {}
            Clayground._holdRestore(a)
            Clayground._holdRestore(b)
            Clayground._holdRestore(a)
            verify(Clayground.restoring)
            Clayground._releaseRestore(a)
            verify(Clayground.restoring, "b still holds it")
            Clayground._releaseRestore(a)
            Clayground._releaseRestore(b)
            verify(!Clayground.restoring, "released by both; a second release changes nothing")
        }
    }
}
