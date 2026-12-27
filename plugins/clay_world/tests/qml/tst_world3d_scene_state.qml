// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtTest 1.2
import QtQuick
import QtQuick3D
import QtQuick3D.Physics
import Clayground.Common
import Clayground.World

// A ClayWorld3d keeps the place, rotation and velocity of its named moving
// entities across a reload, with no code in the game (#661). A reload builds
// a new world; here a second world built after the first is gone stands in
// for it, and Clayground.captureState()/applyState() carry the state as the
// loader does.
//
// A 3D physics world cannot be stepped: it simulates in real time while it
// runs, also under the suite's "minimal" platform, where nothing is drawn.
// So the checks stop the world (physics.running) where a place must hold
// still, and measure a velocity from the world's own frames. The worlds have
// no gravity, so a ball flies straight at the speed it was given.
TestCase {
    id: testCase
    name: "World3dSceneState"
    when: windowShown

    readonly property real cm: 0.01     // a world unit is a metre: gravity 9.81
    readonly property real degree: 1.0
    readonly property real speedShare: 0.05

    component Ball: DynamicRigidBody {
        property real width: 1
        property real depth: 1
        gravityEnabled: false
        collisionShapes: SphereShape { diameter: 1 }
    }

    component Character: CharacterController {
        gravity: Qt.vector3d(0, 0, 0)
        collisionShapes: CapsuleShape { diameter: 1; height: 1 }
    }

    Component { id: ballComp; Ball {} }
    Component {
        id: pillarComp
        StaticRigidBody {
            property real width: 1
            property real depth: 1
            position.y: 3
            collisionShapes: BoxShape { extents: Qt.vector3d(1, 1, 1) }
        }
    }

    // A world as a sandbox declares it: a named ball that flies and turns, a
    // named kinematic platform, a named character, a named static wall, a
    // ball without a name and a box that opts out. Everything floats well
    // above the world's floor.
    Component {
        id: declaredWorld
        ClayWorld3d {
            id: w
            width: 200; height: 200
            components: new Map()
            physics.gravity: Qt.vector3d(0, 0, 0)
            property bool startRunning: true
            Component.onCompleted: physics.running = startRunning

            Ball { parent: w.root; objectName: "d0"; position: Qt.vector3d(0, 10, 0) }
            DynamicRigidBody {
                parent: w.root; objectName: "k0"; isKinematic: true
                kinematicPosition: Qt.vector3d(3, 10, 0)
                collisionShapes: BoxShape { extents: Qt.vector3d(1, 1, 1) }
            }
            Character { parent: w.root; objectName: "ch"; position: Qt.vector3d(-6, 10, 0) }
            StaticRigidBody {
                parent: w.root; objectName: "wall"; position: Qt.vector3d(0, 10, -8)
                collisionShapes: BoxShape { extents: Qt.vector3d(4, 1, 1) }
            }
            Ball { parent: w.root; position: Qt.vector3d(8, 10, 8) }
            Box3DBody {
                parent: w.root; objectName: "optout"; keepState: false
                position: Qt.vector3d(-8, 10, 8); width: 1; height: 1; depth: 1
                gravityEnabled: false
            }
        }
    }

    // A world with two lifts: one whose pose the game writes, one whose pose
    // is bound to a clock of the game's.
    Component {
        id: liftWorld
        ClayWorld3d {
            id: lw
            width: 200; height: 200
            components: new Map()
            physics.gravity: Qt.vector3d(0, 0, 0)
            property real clock: 0
            Component.onCompleted: physics.running = false

            DynamicRigidBody {
                parent: lw.root; objectName: "written"; isKinematic: true
                kinematicPosition: Qt.vector3d(0, 10, 0)
                collisionShapes: BoxShape { extents: Qt.vector3d(1, 1, 1) }
            }
            DynamicRigidBody {
                parent: lw.root; objectName: "bound"; isKinematic: true
                kinematicPosition: Qt.vector3d(5 + lw.clock, 10, 0)
                kinematicEulerRotation: Qt.vector3d(0, 10 * lw.clock, 0)
                collisionShapes: BoxShape { extents: Qt.vector3d(1, 1, 1) }
            }
        }
    }

    // A world filled from an SVG map.
    Component {
        id: mapWorld
        ClayWorld3d {
            width: 200; height: 200
            components: new Map([["Ball", ballComp], ["Pillar", pillarComp]])
            physics.gravity: Qt.vector3d(0, 0, 0)
            onMapEntityCreated: (obj) => { obj.position.y = 3 }
        }
    }

    // The last two frames of one body, measured here and not by the world:
    // the speed it flies at and how fast it turns.
    Component {
        id: trackerComp
        QtObject {
            property var world
            property var body
            property var prev: null
            property var cur: null
            property var prevQ: null
            property var curQ: null
            property real dt: 0
            property int frames: 0
            property Connections c: Connections {
                target: world ? world.physics : null
                function onFrameDone(ms) {
                    const p = body.position, q = body.rotation;
                    prev = cur; cur = [p.x, p.y, p.z];
                    prevQ = curQ; curQ = Qt.quaternion(q.scalar, q.x, q.y, q.z);
                    dt = ms / 1000; ++frames;
                }
            }
            function velocity() {
                return [(cur[0] - prev[0]) / dt, (cur[1] - prev[1]) / dt, (cur[2] - prev[2]) / dt];
            }
            // In degrees per second, scene axes: the turn of the last frame,
            // d = cur * conjugate(prev), as an axis times its angle.
            function angularVelocity() {
                let d = curQ.times(prevQ.conjugated());
                if (d.scalar < 0) d = Qt.quaternion(-d.scalar, -d.x, -d.y, -d.z);
                const s = Math.sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                if (s < 1e-9) return [0, 0, 0];
                const k = 2 * Math.atan2(s, d.scalar) * 180 / Math.PI / dt / s;
                return [d.x * k, d.y * k, d.z * k];
            }
        }
    }

    function entity(world, name) {
        for (const c of world.root.children)
            if (c && c.objectName === name) return c;
        return null;
    }

    function len(v) { return Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

    function framesOf(world, n) {
        const t = createTemporaryObject(trackerComp, testCase, { world: world, body: world.root });
        tryVerify(() => t.frames >= n, 3000, n + " physics frames");
        t.destroy();
    }

    // Stops the world and waits until no frame comes any more.
    function stopWorld(world) {
        world.physics.running = false;
        wait(100);
    }

    function pose(e, kinematic) {
        const p = kinematic ? e.kinematicPosition : e.position;
        const r = kinematic ? e.kinematicEulerRotation : e.eulerRotation;
        return { p: [p.x, p.y, p.z], r: [r.x, r.y, r.z] };
    }

    function comparePose(got, want, tag) {
        for (let i = 0; i < 3; ++i) {
            verify(Math.abs(got.p[i] - want.p[i]) <= cm,
                   tag + ": within 1 cm (" + JSON.stringify(got.p) + " vs " + JSON.stringify(want.p) + ")");
            // an euler angle near the poles may come back in another form;
            // these turn about one axis
            verify(Math.abs(got.r[i] - want.r[i]) <= degree,
                   tag + ": within 1 degree (" + JSON.stringify(got.r) + " vs " + JSON.stringify(want.r) + ")");
        }
    }

    function loadMap(world) {
        const spy = createTemporaryObject(spyComp, testCase, { target: world });
        world._sceneLoader.sceneSource =
            Qt.resolvedUrl("world3d_state_map.svg").toString().replace(/^file:\/\//, "");
        if (spy.count === 0) spy.wait(2000);
    }
    Component { id: spyComp; SignalSpy { signalName: "mapLoaded" } }
    SignalSpy { id: restoringSpy; target: Clayground; signalName: "restoringChanged" }

    function cleanup() {
        wait(0);
        Clayground.paused = false;
        Clayground.applyState({});
    }

    function test_declaredEntitiesComeBack() {
        let world = createTemporaryObject(declaredWorld, testCase);
        const d0 = entity(world, "d0");
        const given = [2, 0, 1];
        d0.setLinearVelocity(Qt.vector3d(given[0], given[1], given[2]));
        // about a tilted axis, so a swapped axis shows as much as a wrong unit
        d0.setAngularVelocity(Qt.vector3d(0.4, 1.5, -0.7));
        const k0 = entity(world, "k0");
        k0.kinematicPosition = Qt.vector3d(4, 10, -2);
        k0.kinematicEulerRotation = Qt.vector3d(0, 30, 0);
        const ch = entity(world, "ch");
        ch.teleport(Qt.vector3d(-5, 11, 1));
        ch.eulerRotation = Qt.vector3d(0, 45, 0);
        entity(world, "optout").setLinearVelocity(Qt.vector3d(1, 0, 0));
        const t0 = createTemporaryObject(trackerComp, testCase, { world: world, body: d0 });
        tryVerify(() => d0.position.x > 0.5 && t0.frames >= 2, 3000, "the ball flies");
        stopWorld(world);
        const turnBefore = t0.angularVelocity();

        const before = { d0: pose(d0), k0: pose(k0, true), ch: pose(ch) };
        const state = Clayground.captureState();
        verify(state.world, "the world declares a part named 'world'");
        compare(Object.keys(state.world.entities).sort(), ["ch", "d0", "k0"],
                "named moving entities only: no static wall, no unnamed ball, no opt-out");
        const v = state.world.entities.d0.linearVelocity;
        const off = len([v[0] - given[0], v[1] - given[1], v[2] - given[2]]);
        console.log("measured velocity " + JSON.stringify(v) + " for a given " + JSON.stringify(given)
                    + ": off by " + off.toExponential(2) + " m/s, "
                    + (100 * off / len(given)).toFixed(4) + " % of the speed; angular "
                    + JSON.stringify(state.world.entities.d0.angularVelocity) + " deg/s for a given "
                    + (1.5 * 180 / Math.PI).toFixed(3));
        verify(off <= speedShare * len(given), "the measured velocity is the given one");
        verify(Math.abs(state.world.entities.d0.angularVelocity[1] - 1.5 * 180 / Math.PI) <= 5,
               "the measured angular velocity is about the given one: "
               + JSON.stringify(state.world.entities.d0.angularVelocity));
        compare(state.world.entities.k0.linearVelocity, undefined, "a kinematic body keeps no velocity");
        world.destroy();
        wait(0);

        // The new world starts stopped: the restored poses show at once.
        world = createTemporaryObject(declaredWorld, testCase, { startRunning: false });
        verify(Math.abs(entity(world, "d0").position.x) < 1e-6, "the new world starts declared");
        Clayground.applyState(state);
        comparePose(pose(entity(world, "d0")), before.d0, "d0");
        comparePose(pose(entity(world, "k0"), true), before.k0, "k0 kinematic pose");
        comparePose(pose(entity(world, "ch")), before.ch, "ch");
        verify(Clayground.restoring, "restoring until the world simulated the restore");

        // It runs: the ball flies on from its place at its speed.
        const t = createTemporaryObject(trackerComp, testCase, { world: world, body: entity(world, "d0") });
        world.physics.running = true;
        tryVerify(() => t.frames >= 6, 3000, "the world runs");
        verify(!Clayground.restoring, "the world's frames end the restore");
        const speed = len(t.velocity());
        console.log("speed after the restore " + speed.toFixed(4) + " for " + len(v).toFixed(4)
                    + " before");
        verify(Math.abs(speed - len(v)) <= speedShare * len(v),
               "the ball flies at its speed after the restore: " + speed + " vs " + len(v));
        verify(entity(world, "d0").position.x > before.d0.p[0], "from where it was, onwards");
        // ... and it turns as fast as before, about the same axis
        const turnAfter = t.angularVelocity();
        const turnOff = len([turnAfter[0] - turnBefore[0], turnAfter[1] - turnBefore[1],
                             turnAfter[2] - turnBefore[2]]);
        console.log("angular velocity after the restore " + JSON.stringify(turnAfter)
                    + " deg/s for " + JSON.stringify(turnBefore) + " before: off by "
                    + (100 * turnOff / len(turnBefore)).toFixed(3) + " %");
        verify(turnOff <= speedShare * len(turnBefore),
               "the ball turns at its angular velocity after the restore: "
               + JSON.stringify(turnAfter) + " vs " + JSON.stringify(turnBefore));
        comparePose(pose(entity(world, "ch")), before.ch, "ch, running");
        comparePose(pose(entity(world, "k0")), { p: before.k0.p, r: before.k0.r }, "k0's node follows");
        const wall = entity(world, "wall");
        compare([wall.position.x, wall.position.y, wall.position.z], [0, 10, -8],
                "the static wall stands where the code puts it");
        t.destroy();
        world.destroy();
    }

    // A kinematic pose the game writes comes back; one bound to the game's
    // own state keeps its binding, so the lift goes on following it.
    function test_aBoundKinematicPoseKeepsItsBinding() {
        let world = createTemporaryObject(liftWorld, testCase);
        const written = entity(world, "written");
        written.kinematicPosition = Qt.vector3d(2, 11, -3);
        written.kinematicEulerRotation = Qt.vector3d(0, 25, 0);
        world.clock = 3;
        const state = Clayground.captureState();
        compare(state.world.entities.bound.position, [8, 10, 0], "the bound lift is kept too");
        world.destroy();
        wait(0);

        world = createTemporaryObject(liftWorld, testCase);
        Clayground.applyState(state);
        comparePose(pose(entity(world, "written"), true), { p: [2, 11, -3], r: [0, 25, 0] },
                    "the written lift comes back where the game put it");
        const bound = entity(world, "bound");
        comparePose(pose(bound, true), { p: [5, 10, 0], r: [0, 0, 0] },
                    "the bound lift stands where its binding puts it");
        world.clock = 2;
        comparePose(pose(bound, true), { p: [7, 10, 0], r: [0, 20, 0] },
                    "and follows its binding after the restore");
        compare([bound.position.x, bound.position.y, bound.position.z], [5, 10, 0],
                "its node is not moved to the saved place either");
    }

    function test_staticBodiesStartWhereTheCodePutsThem() {
        const world = createTemporaryObject(declaredWorld, testCase, { startRunning: false });
        Clayground.applyState({ world: { entities: {
            wall: { position: [7, 7, 7], eulerRotation: [0, 90, 0] } } } });
        const wall = entity(world, "wall");
        compare([wall.position.x, wall.position.y, wall.position.z], [0, 10, -8],
                "a saved state for a static body is not taken");
        verify(!Clayground.restoring, "nothing put back: over when applyState returns");
        world.destroy();
    }

    function test_entityCreatedAfterTheRestore() {
        const saved = { position: [-2.5, 5.25, 4], eulerRotation: [0, 33, 0],
                        linearVelocity: [0, 0, 3], angularVelocity: [0, 0, 0] };
        const world = createTemporaryObject(declaredWorld, testCase);
        framesOf(world, 3);
        Clayground.applyState({ world: { entities: { late: saved } } });
        verify(!Clayground.restoring, "nothing of the declared world was put back");
        restoringSpy.clear();

        const late = ballComp.createObject(world.root, {
            objectName: "late", position: Qt.vector3d(-9, 9, -9) });
        tryVerify(() => Math.abs(late.position.x + 2.5) <= cm, 1000,
                  "the late ball takes its place once it is in root with its name");
        const t = createTemporaryObject(trackerComp, testCase, { world: world, body: late });
        tryVerify(() => t.frames >= 4, 3000, "the world runs on");
        // the world runs on its own, so the flag may be down again by now
        compare(restoringSpy.count, 2, "a late restore raised the flag again ...");
        verify(!Clayground.restoring, "... until the world simulated it");
        const vz = t.velocity()[2];
        verify(Math.abs(vz - 3) <= speedShare * 3, "it flies at its saved speed: " + vz);

        // a state is taken once: a second ball of that name starts declared
        const again = ballComp.createObject(world.root, {
            objectName: "late", position: Qt.vector3d(-9, 9, -9) });
        wait(50);
        compare(again.position.x, -9, "the state was handed out once");
        t.destroy();
        world.destroy();
    }

    function test_mapEntitiesComeBack() {
        let world = createTemporaryObject(mapWorld, testCase);
        loadMap(world);
        const names = world.root.children.filter(c => c && c.objectName).map(c => c.objectName);
        for (const n of ["ball-1", "ball-2", "hero", "pillar"])
            verify(names.indexOf(n) >= 0, "map entity named after its SVG id: " + n + " in " + names);
        entity(world, "ball-1").setLinearVelocity(Qt.vector3d(1, 0, 0));
        entity(world, "hero").setLinearVelocity(Qt.vector3d(0, 0, -2));
        const z0 = entity(world, "hero").position.z;
        tryVerify(() => entity(world, "hero").position.z < z0 - 0.3, 3000, "the hero flies");
        stopWorld(world);
        const before = { b1: pose(entity(world, "ball-1")), hero: pose(entity(world, "hero")) };
        const state = Clayground.captureState();
        compare(Object.keys(state.world.entities).sort(), ["ball-1", "ball-2", "hero"],
                "the map's moving entities, by their names; the static pillar is left out");
        world.destroy();
        wait(0);

        // The state comes back before the map is loaded: each entity takes
        // its own when the map makes it.
        world = createTemporaryObject(mapWorld, testCase);
        world.physics.running = false;
        Clayground.applyState(state);
        loadMap(world);
        comparePose(pose(entity(world, "ball-1")), before.b1, "ball-1");
        comparePose(pose(entity(world, "hero")), before.hero, "hero");
        verify(Clayground.restoring, "restoring until the world ran");
        world.physics.running = true;
        const t = createTemporaryObject(trackerComp, testCase, { world: world, body: entity(world, "hero") });
        tryVerify(() => t.frames >= 6, 3000, "the world runs");
        const vz = t.velocity()[2];
        verify(Math.abs(vz + 2) <= speedShare * 2, "the hero flies at its speed: " + vz);
        t.destroy();
        world.destroy();
    }
}
