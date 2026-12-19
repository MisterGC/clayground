// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtTest 1.2
import QtQuick
import Box2D
import Clayground.Common
import Clayground.Physics
import Clayground.World

// A ClayWorld2d keeps the place, rotation and velocity of its named moving
// entities across a reload, with no code in the game (#648). A reload builds
// a new world; here a second world built after the first is gone stands in
// for it, and Clayground.captureState()/applyState() carry the state as the
// loader does. The worlds step by hand (running: false), one 1/60 s step at
// a time. Which entities a world keeps - entityKey, keepState - and how long
// a state waits for its entity - stateWaitMs - are #657.
TestCase {
    id: testCase
    name: "World2dSceneState"
    when: windowShown

    readonly property real pixel: 1.0

    component Crate: RectBoxBody {
        bodyType: Body.Dynamic
        density: 1; friction: 0; restitution: 1
        linearDamping: 0; angularDamping: 0
        color: "#c58b3c"
    }

    // objectName is the type tag of a game like that, stateKey the key
    component KeyedCrate: Crate { objectName: "enemy"; property string stateKey: "" }

    Component { id: crateComp; Crate {} }
    Component { id: namedCrateComp; Crate { objectName: "declared-in-component" } }
    Component { id: wallComp; RectBoxBody { bodyType: Body.Static; color: "#445" } }
    Component {
        id: shardComp
        VisualizedPolyBody { bodyType: Body.Dynamic; density: 1; fillColor: "#3c7dc5" }
    }

    // A world as a sandbox declares it: three named crates, a named static
    // wall, one crate without a name.
    Component {
        id: declaredWorld
        ClayWorld2d {
            width: 800; height: 600
            components: new Map()
            gravity: Qt.point(0, 0)
            running: false
            xWuMin: 0; xWuMax: 40; yWuMin: 0; yWuMax: 30
            pixelPerUnit: 20

            Crate { objectName: "c0"; xWu: 4; yWu: 26; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(7, 3); angularVelocity: 40 }
            Crate { objectName: "c1"; xWu: 20; yWu: 15; widthWu: 2; heightWu: 1; linearVelocity: Qt.point(-5, 6); angularVelocity: -90 }
            Crate { objectName: "c2"; xWu: 30; yWu: 6; widthWu: 1; heightWu: 2; linearVelocity: Qt.point(-4, -7); angularVelocity: 15 }
            RectBoxBody { objectName: "wall"; xWu: 0; yWu: 1; widthWu: 40; heightWu: 1; bodyType: Body.Static }
            Crate { xWu: 10; yWu: 10; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(1, 1) }
        }
    }

    // A world told to keep its entities by stateKey: four enemies of one
    // objectName, one that opts out, one without a key.
    Component {
        id: keyedWorld
        ClayWorld2d {
            width: 800; height: 600
            components: new Map()
            gravity: Qt.point(0, 0)
            running: false
            xWuMin: 0; xWuMax: 40; yWuMin: 0; yWuMax: 30
            pixelPerUnit: 20
            entityKey: "stateKey"

            KeyedCrate { stateKey: "e0"; xWu: 4; yWu: 26; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(7, 3); angularVelocity: 40 }
            KeyedCrate { stateKey: "e1"; xWu: 20; yWu: 15; widthWu: 2; heightWu: 1; linearVelocity: Qt.point(-5, 6); angularVelocity: -90 }
            KeyedCrate { stateKey: "e2"; xWu: 30; yWu: 6; widthWu: 1; heightWu: 2; linearVelocity: Qt.point(-4, -7); angularVelocity: 15 }
            KeyedCrate { stateKey: "decoy"; keepState: false; xWu: 10; yWu: 10; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(3, 3) }
            KeyedCrate { xWu: 15; yWu: 20; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(-2, 1) }
            Crate { objectName: "named-but-no-key"; xWu: 25; yWu: 20; widthWu: 1; heightWu: 1; linearVelocity: Qt.point(1, -2) }
        }
    }

    // A second world that never steps, as a minimap or a preview: its own
    // part name, nothing named that moves.
    Component {
        id: minimapWorld
        ClayWorld2d {
            width: 200; height: 150
            stateName: "minimap"
            components: new Map()
            running: false
            RectBoxBody { objectName: "minimap-frame"; xWu: 0; yWu: 1; widthWu: 10; heightWu: 1; bodyType: Body.Static }
        }
    }

    // A world filled from an SVG map.
    Component {
        id: mapWorld
        ClayWorld2d {
            width: 800; height: 600
            components: new Map([["Crate", crateComp], ["NamedCrate", namedCrateComp],
                                 ["Wall", wallComp], ["Shard", shardComp]])
            gravity: Qt.point(0, 0)
            running: false
            pixelPerUnit: 20
        }
    }

    function entity(world, name) {
        for (const c of world.room.children)
            if (c && c.objectName === name) return c;
        return null;
    }

    function stepWorld(world, n) {
        for (let i = 0; i < n; ++i) world.physics.step();
    }

    function snap(e) {
        const v = e.body.linearVelocity;
        return { px: e.x, py: e.y, r: e.rotation, vx: v.x, vy: v.y, w: e.body.angularVelocity };
    }

    function compareSnap(got, want, tag) {
        verify(Math.abs(got.px - want.px) <= pixel && Math.abs(got.py - want.py) <= pixel,
               tag + ": within 1 px (" + JSON.stringify([got.px, got.py]) + " vs "
               + JSON.stringify([want.px, want.py]) + ")");
        fuzzyCompare(got.r, want.r, 0.01, tag + ": rotation");
        fuzzyCompare(got.vx, want.vx, 1e-4, tag + ": velocity x");
        fuzzyCompare(got.vy, want.vy, 1e-4, tag + ": velocity y");
        fuzzyCompare(got.w, want.w, 1e-3, tag + ": angular velocity");
    }

    function loadMap(world) {
        tryVerify(() => world._sceneLoader.active, 1000, "the map loader is active");
        const spy = createTemporaryObject(spyComp, testCase, { target: world });
        world._sceneLoader.sceneSource =
            Qt.resolvedUrl("world2d_state_map.svg").toString().replace(/^file:\/\//, "");
        spy.wait(2000);
    }
    Component { id: spyComp; SignalSpy { signalName: "mapLoaded" } }

    function cleanup() {
        // a world a test destroyed is gone before the next starts, and what
        // one test left waiting must not reach the next
        wait(0);
        Clayground.applyState({});
    }

    function test_declaredEntitiesComeBack() {
        let world = declaredWorld.createObject(testCase);
        stepWorld(world, 45);
        const names = ["c0", "c1", "c2"];
        const before = {};
        for (const n of names) before[n] = snap(entity(world, n));
        verify(before.c0.r !== 0, "the crates turned while stepping");

        const state = Clayground.captureState();
        verify(state.world, "the world declares a part named 'world'");
        compare(Object.keys(state.world.entities).sort(), names,
                "named moving entities only: no static wall, no unnamed crate");
        world.destroy();
        wait(0);

        world = declaredWorld.createObject(testCase);
        verify(Math.abs(entity(world, "c0").xWu - 4) < 1e-6, "the new world starts declared");
        Clayground.applyState(state);
        for (const n of names) compareSnap(snap(entity(world, n)), before[n], n);
        // nothing moves on its own while the world does not step
        wait(50);
        for (const n of names) compareSnap(snap(entity(world, n)), before[n], n + " after 50 ms");
        // the bodies follow their items on the next step
        verify(Clayground.restoring, "restoring until the first step");
        stepWorld(world, 1);
        verify(!Clayground.restoring, "the first step ends the restore");
        const c0 = entity(world, "c0");
        fuzzyCompare(c0.x, before.c0.px + before.c0.vx * world.pixelPerUnit / 60, 0.5,
                     "c0 moved on from its restored place at its restored speed");
        world.destroy();
    }

    function test_entityCreatedAfterTheRestore() {
        const saved = { xWu: 12.5, yWu: 9.25, rotation: 33, linearVelocity: [3, -2], angularVelocity: 25 };
        let world = declaredWorld.createObject(testCase);
        Clayground.applyState({ world: { entities: { late: saved, late2: saved } } });
        stepWorld(world, 1);
        verify(!Clayground.restoring, "the restore of the declared world ended");

        // the game creates it again, into the room ...
        const late = crateComp.createObject(world.room, {
            objectName: "late", xWu: 1, yWu: 1, widthWu: 1, heightWu: 1,
            linearVelocity: Qt.point(0, 0) });
        fuzzyCompare(late.xWu, saved.xWu, 1e-6, "place x as soon as it exists");
        fuzzyCompare(late.yWu, saved.yWu, 1e-6, "place y as soon as it exists");
        fuzzyCompare(late.rotation, saved.rotation, 1e-6, "rotation");
        fuzzyCompare(late.body.linearVelocity.x, 3, 1e-6, "velocity x");
        fuzzyCompare(late.body.linearVelocity.y, -2, 1e-6, "velocity y");
        fuzzyCompare(late.body.angularVelocity, 25, 1e-4, "angular velocity");
        verify(Clayground.restoring, "a late restore raises the flag again");
        stepWorld(world, 1);
        verify(!Clayground.restoring, "... until the next step");

        // ... or into the world, which moves it into the room
        const late2 = crateComp.createObject(world, {
            objectName: "late2", xWu: 1, yWu: 1, widthWu: 1, heightWu: 1 });
        compare(late2.parent, world.room);
        fuzzyCompare(late2.xWu, saved.xWu, 1e-6, "created into the world: place");
        fuzzyCompare(late2.body.linearVelocity.x, 3, 1e-6, "created into the world: velocity");

        // a state is taken once: a third crate of that name starts declared
        const again = crateComp.createObject(world.room, { objectName: "late", xWu: 2, yWu: 2 });
        fuzzyCompare(again.xWu, 2, 1e-6, "the state was handed out once");
        world.destroy();
    }

    function test_restoringWithoutWorldEndsWithApply() {
        verify(!Clayground.restoring);
        Clayground.applyState({ nobody: { a: 1 } });
        verify(!Clayground.restoring, "no world, nothing to step: over when applyState returns");
    }

    function test_restoringEndsWithItsWorld() {
        const world = declaredWorld.createObject(testCase);
        const c0 = { xWu: 5, yWu: 5, rotation: 0, linearVelocity: [1, 0], angularVelocity: 0 };
        Clayground.applyState({ world: { entities: { c0: c0 } } });
        verify(Clayground.restoring, "a world that put an entity back holds the flag");
        world.destroy();
        wait(0);
        verify(!Clayground.restoring, "a world destroyed before it stepped lets go of it");
    }

    function test_aWorldThatRestoredNothingDoesNotHoldTheFlag() {
        let world = declaredWorld.createObject(testCase);
        let minimap = minimapWorld.createObject(testCase);
        stepWorld(world, 10);
        const state = Clayground.captureState();
        compare(state.minimap, { entities: {} }, "the minimap keeps nothing");
        world.destroy();
        minimap.destroy();
        wait(0);

        world = declaredWorld.createObject(testCase);
        minimap = minimapWorld.createObject(testCase);
        Clayground.applyState(state);
        verify(Clayground.restoring, "the world put its crates back");
        stepWorld(world, 1);
        verify(!Clayground.restoring,
               "the world's first step ends it - the minimap, which never steps, holds nothing");

        // the same with nothing to put back in either world
        Clayground.applyState({ world: { entities: {} }, minimap: { entities: {} } });
        verify(!Clayground.restoring, "no entity put back: over when applyState returns");
        world.destroy();
        minimap.destroy();
    }

    function test_mapEntitiesAreNamedAfterTheirSvgId() {
        const world = mapWorld.createObject(testCase);
        loadMap(world);
        verify(entity(world, "box-a"), "box-a named after its SVG id");
        verify(entity(world, "box-b"), "box-b named after its SVG id");
        verify(entity(world, "named-in-map"), "a name from the map's properties wins");
        verify(!entity(world, "box-c"), "... over the SVG id");
        verify(entity(world, "declared-in-component"), "a name the component declares wins");
        verify(!entity(world, "box-d"), "... over the SVG id");
        verify(entity(world, "ground"), "a static entity is named too");
        verify(entity(world, "shard"), "a polygon entity is named too");
        world.destroy();
    }

    function test_mapEntitiesComeBack() {
        let world = mapWorld.createObject(testCase);
        loadMap(world);
        const names = ["box-a", "box-b", "declared-in-component", "named-in-map", "shard"];
        const pushes = { "box-a": [6, 2, 30], "box-b": [-3, 5, -60], "named-in-map": [-2, -4, 10],
                         "declared-in-component": [4, 4, 90], "shard": [2, -3, 45] };
        for (const n of names) {
            const e = entity(world, n);
            verify(e, n + " is there");
            e.body.linearVelocity = Qt.point(pushes[n][0], pushes[n][1]);
            e.body.angularVelocity = pushes[n][2];
        }
        stepWorld(world, 40);
        const before = {};
        for (const n of names) before[n] = snap(entity(world, n));
        const state = Clayground.captureState();
        compare(Object.keys(state.world.entities).sort(), names.slice().sort(),
                "every moving map entity, by name; the static ground is left out");
        world.destroy();
        wait(0);

        // The state arrives before the map is loaded, as after a reload: the
        // entities take theirs as the map makes them.
        world = mapWorld.createObject(testCase);
        Clayground.applyState(state);
        loadMap(world);
        for (const n of names) compareSnap(snap(entity(world, n)), before[n], n);
        world.destroy();
    }

    function keyed(world, key) {
        for (const c of world.room.children)
            if (c && c.stateKey === key) return c;
        return null;
    }

    function test_entityKeyNamesAnotherProperty() {
        let world = keyedWorld.createObject(testCase);
        stepWorld(world, 45);
        const keys = ["e0", "e1", "e2"];
        const before = {};
        for (const k of keys) before[k] = snap(keyed(world, k));

        const state = Clayground.captureState();
        compare(Object.keys(state.world.entities).sort(), keys,
                "filed by stateKey although all are named 'enemy'; no decoy, no entity without a key");
        world.destroy();
        wait(0);

        world = keyedWorld.createObject(testCase);
        Clayground.applyState(state);
        for (const k of keys) compareSnap(snap(keyed(world, k)), before[k], k);
        world.destroy();
    }

    function test_keepStateFalseOptsOut() {
        const saved = { xWu: 12.5, yWu: 9.25, rotation: 33, linearVelocity: [3, -2], angularVelocity: 25 };
        let world = declaredWorld.createObject(testCase);
        // a state under its name, as if it had been kept before the opt-out
        Clayground.applyState({ world: { entities: { opted: saved, kept: saved } } });
        const opted = crateComp.createObject(world.room, {
            objectName: "opted", keepState: false, xWu: 2, yWu: 3, widthWu: 1, heightWu: 1 });
        fuzzyCompare(opted.xWu, 2, 1e-6, "an entity that opts out starts at its own place");
        fuzzyCompare(opted.yWu, 3, 1e-6, "... y too");
        const kept = crateComp.createObject(world.room, {
            objectName: "kept", xWu: 2, yWu: 3, widthWu: 1, heightWu: 1 });
        fuzzyCompare(kept.xWu, saved.xWu, 1e-6, "one of the same kind without the opt-out takes its state");
        stepWorld(world, 10);
        verify(!("opted" in Clayground.captureState().world.entities),
               "the opted-out entity is not saved either");
        world.destroy();
    }

    function test_aStateNoEntityTookIsDroppedAfterStateWaitMs() {
        const saved = { xWu: 12.5, yWu: 9.25, rotation: 33, linearVelocity: [3, -2], angularVelocity: 25 };
        const world = declaredWorld.createObject(testCase, { stateWaitMs: 200 });
        Clayground.applyState({ world: { entities: { c0: saved, gone: saved } } });
        stepWorld(world, 1);
        verify(!Clayground.restoring, "the restore of c0 ended with the first step");
        compare(world.clayInspect().entityStates.waiting, 1, "the state of 'gone' waits");
        verify(world.clayInspect().entityStates.watched > 0, "the world watches its entities meanwhile");

        wait(100);
        compare(world.clayInspect().entityStates.waiting, 1, "it still waits before stateWaitMs is over");
        tryVerify(() => world.clayInspect().entityStates.waiting === 0, 1000,
                  "it is dropped after stateWaitMs");
        compare(world.clayInspect().entityStates.watched, 0, "the world watches no entity any more");

        const late = crateComp.createObject(world.room, {
            objectName: "gone", xWu: 2, yWu: 3, widthWu: 1, heightWu: 1,
            linearVelocity: Qt.point(1, 1) });
        fuzzyCompare(late.xWu, 2, 1e-6, "an entity created later under the old name starts at its own place");
        fuzzyCompare(late.body.linearVelocity.x, 1, 1e-6, "... with its own velocity");
        verify(!Clayground.restoring, "... and does not raise Clayground.restoring");

        for (let i = 0; i < 20; ++i)
            crateComp.createObject(world.room, { objectName: "p" + i, xWu: 5 + i, yWu: 5 });
        stepWorld(world, 2);
        compare(world.clayInspect().entityStates.watched, 0,
                "entities that enter during play are not watched: the list does not grow");
        world.destroy();
    }

    function test_takingTheLastStateEndsTheWatch() {
        const saved = { xWu: 12.5, yWu: 9.25, rotation: 0, linearVelocity: [0, 0], angularVelocity: 0 };
        const world = declaredWorld.createObject(testCase);
        Clayground.applyState({ world: { entities: { late: saved } } });
        verify(world.clayInspect().entityStates.watched > 0, "watching while 'late' waits");
        crateComp.createObject(world.room, { objectName: "late", xWu: 1, yWu: 1 });
        compare(world.clayInspect().entityStates.waiting, 0, "its state was taken");
        compare(world.clayInspect().entityStates.watched, 0,
                "nothing waits any more: the world lets go of every watched entity at once");
        world.destroy();
    }

    function test_theWaitCountsFromTheEndOfTheMapLoad() {
        const saved = { xWu: 12.5, yWu: 9.25, rotation: 0, linearVelocity: [0, 0], angularVelocity: 0 };
        const world = mapWorld.createObject(testCase, { stateWaitMs: 150 });
        tryVerify(() => world._sceneLoader.active, 1000, "the map loader is active");
        Clayground.applyState({ world: { entities: { ghost: saved } } });
        // a map that takes longer than stateWaitMs to load
        world.mapAboutToBeLoaded();
        wait(400);
        compare(world.clayInspect().entityStates.waiting, 1, "the state waits while the map loads");
        world.mapLoaded();
        wait(50);
        compare(world.clayInspect().entityStates.waiting, 1,
                "... and for stateWaitMs after the map finished loading");
        tryVerify(() => world.clayInspect().entityStates.waiting === 0, 1000, "then it is dropped");
        world.destroy();
    }

    // The rule lives in ClayWorldBase: a 3D world has it without a copy.
    // Its entity here is anything with the key property, as a 3D body is.
    Component { id: entity3dComp; QtObject { property string stateKey: ""; property bool keepState: true } }

    function test_world3dSharesTheRule() {
        const world = Qt.createQmlObject(
            'import Clayground.World; ClayWorld3d { components: new Map(); stateWaitMs: 100 }', testCase);
        compare(world.entityKey, "objectName", "a 3D world keys by objectName by default");
        world.entityKey = "stateKey";
        const e = entity3dComp.createObject(null, { stateKey: "k1" });
        compare(world._entityKeyOf(e), "k1", "and by the property entityKey names");
        e.keepState = false;
        compare(world._entityKeyOf(e), "", "an entity with keepState: false has no key");
        e.keepState = true;
        world._waitForEntities({ k1: { a: 1 }, k2: { a: 2 } });
        compare(world._takeWaitingState(e), { a: 1 }, "a waiting state is handed out by key");
        compare(world._takeWaitingState(e), undefined, "... once");
        tryVerify(() => !world._anyEntityWaiting(), 1000, "what no entity took is dropped after stateWaitMs");
        e.destroy();
        world.destroy();
    }
}
