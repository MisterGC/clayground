// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Locomotion3D fed made-up stick, head and hand values, checked by where the
// viewer ends up (#668). No headset, no Qt VR module, no rendering: the room
// is a handful of planes answered by castRay below, and every case steps the
// type by hand with running: false, so each result is exact.
//
// The room: 6 m x 6 m, floor at y = 0, four walls 2.5 m high at x, z = +-300,
// one unit a centimetre. A ramp too steep to stand on rises from x = 60
// towards +x, in the back third of the room (z > 100). `extra` adds planes for
// the cases that go up and down. The viewer starts in the middle, facing -Z, eyes at 1.6 m.
//
// `import ".."` picks up the plugin's QML sources directly, so the suite needs
// no compiled plugin and runs anywhere qmltestrunner does.

import QtQuick
import QtQuick3D
import QtTest
import ".."

Item {
    id: top
    width: 50; height: 50

    // Plane n.p = d, hit from the side its normal faces, inside its bounds.
    readonly property real _rampAngle: 40
    readonly property var planes: {
        const s = Math.sin(_rampAngle * Math.PI / 180);
        const c = Math.cos(_rampAngle * Math.PI / 180);
        return [
            { n: Qt.vector3d(0, 1, 0), d: 0, min: [-300, -1, -300], max: [300, 1, 300] },
            { n: Qt.vector3d(-1, 0, 0), d: -300, min: [299, 0, -300], max: [301, 250, 300] },
            { n: Qt.vector3d(1, 0, 0), d: -300, min: [-301, 0, -300], max: [-299, 250, 300] },
            { n: Qt.vector3d(0, 0, -1), d: -300, min: [-300, 0, 299], max: [300, 250, 301] },
            { n: Qt.vector3d(0, 0, 1), d: -300, min: [-300, 0, -301], max: [300, 250, -299] },
            // the ramp: through (60, 0, z), rising towards +x
            { n: Qt.vector3d(-s, c, 0), d: -s * 60, min: [60, -1, 100], max: [300, 250, 300] }
        ];
    }

    property int casts: 0
    // more planes, for one test at a time
    property var extra: []
    function slope(degrees, x0, y0, min, max) {
        const s = Math.sin(degrees * Math.PI / 180), c = Math.cos(degrees * Math.PI / 180);
        return { n: Qt.vector3d(-s, c, 0), d: -s * x0 + c * y0, min: min, max: max };
    }
    // a block from x0 to x1, h high, right across the front of the room
    function block(x0, x1, h) {
        return [
            { n: Qt.vector3d(0, 1, 0), d: h, min: [x0, h - 1, -300], max: [x1, h + 1, 100] },
            { n: Qt.vector3d(-1, 0, 0), d: -x0, min: [x0 - 1, 0, -300], max: [x0 + 1, h, 100] },
            { n: Qt.vector3d(1, 0, 0), d: x1, min: [x1 - 1, 0, -300], max: [x1 + 1, h, 100] },
            { n: Qt.vector3d(0, 0, 1), d: 100, min: [x0, 0, 99], max: [x1, h, 101] }
        ];
    }

    function castRay(from, dir, length) {
        ++casts;
        let best = { hit: false, distance: Infinity };
        for (const p of planes.concat(extra)) {
            const denom = p.n.dotProduct(dir);
            if (denom > -1e-9) continue;
            const t = (p.d - p.n.dotProduct(from)) / denom;
            if (t < 0 || t > length || t >= best.distance) continue;
            const q = from.plus(dir.times(t));
            const e = 1e-6;
            if (q.x < p.min[0] - e || q.x > p.max[0] + e ||
                q.y < p.min[1] - e || q.y > p.max[1] + e ||
                q.z < p.min[2] - e || q.z > p.max[2] + e) continue;
            best = { hit: true, distance: t, position: q, normal: p.n };
        }
        return best;
    }

    function rot(pitch, yaw) { return Quaternion.fromEulerAngles(pitch, yaw, 0); }

    // A stand-in for View3D: rayPick answers like View3D.rayPick - from the
    // origin along the direction with no length limit, the nearest hit as
    // objectHit/distance/scenePosition/sceneNormal - out of the same planes.
    // A real View3D needs a GPU and a window.
    QtObject {
        id: fakeView
        property int picks: 0
        property real normalLength: 1       // View3D's depends on the model's scale
        function rayPick(origin, direction) {
            ++picks;
            const r = top.castRay(origin, direction, Infinity);
            return r.hit ? { objectHit: fakeView, distance: r.distance,
                             scenePosition: r.position, sceneNormal: r.normal.times(normalLength) }
                         : { objectHit: null, distance: 0 };
        }
    }

    // The rigs are made under a node, not the Item: a node created with an
    // Item for its parent warns that it was not placed in the scene.
    Node { id: holder }

    Component { id: roomComponent; Node {} }

    Component {
        id: rigComponent
        Node {
            id: rig
            property alias room: room
            property alias walker: walker
            Node { id: room }
            Locomotion3D {
                id: walker
                origin: room
                running: false
                castRay: top.castRay
            }
        }
    }

    TestCase {
        name: "Locomotion3D"

        function cleanup() { top.extra = []; fakeView.normalLength = 1; }

        function makeRig(props) {
            const rig = createTemporaryObject(rigComponent, holder);
            verify(rig, "the rig is created");
            for (const k in (props || {})) rig.walker[k] = props[k];
            return rig;
        }

        function run(walker, seconds) {
            // 1/60 s frames, as the frame animation would give them
            const frames = Math.round(seconds * 60);
            for (let i = 0; i < frames; ++i) walker.step(1 / 60);
        }

        function forward(node) { return node.rotation.times(Qt.vector3d(0, 0, -1)); }

        function near(actual, expected, delta, what) {
            fuzzyCompare(actual, expected, delta, what + ": " + actual + " vs " + expected);
        }

        function nearVec(actual, expected, delta, what) {
            near(actual.x, expected.x, delta, what + ".x");
            near(actual.y, expected.y, delta, what + ".y");
            near(actual.z, expected.z, delta, what + ".z");
        }

        // ------------------------------------------------------------ stick walking

        function test_walk_fixed_speed_forward() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1) });
            run(r.walker, 1);
            nearVec(r.room.position, Qt.vector3d(0, 0, -140), 1e-3, "1 s at 1.4 m/s");
            verify(r.walker.walking);
        }

        function test_walk_speed_does_not_follow_stick_by_default() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 0.5) });
            run(r.walker, 1);
            near(r.room.position.z, -140, 1e-3, "half a stick walks at full speed");
        }

        function test_walk_speed_by_stick_option() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 0.5), speedByStick: true });
            run(r.walker, 1);
            near(r.room.position.z, -140 * (0.5 - 0.15) / 0.85, 1e-3, "speed by stick");
        }

        function test_walk_starts_and_stops_at_once() {
            const r = makeRig();
            r.walker.moveStick = Qt.vector2d(0, 1);
            r.walker.step(0.1);
            near(r.room.position.z, -14, 1e-3, "full speed from the first frame");
            r.walker.moveStick = Qt.vector2d(0, 0);
            r.walker.step(0.1);
            near(r.room.position.z, -14, 1e-3, "no coasting after release");
            verify(!r.walker.walking);
        }

        function test_walk_dead_zone() {
            const r = makeRig({ moveStick: Qt.vector2d(0.1, 0.1) });
            run(r.walker, 1);
            nearVec(r.room.position, Qt.vector3d(0, 0, 0), 1e-6, "inside the dead zone");
        }

        function test_walk_strafe_right() {
            const r = makeRig({ moveStick: Qt.vector2d(1, 0) });
            run(r.walker, 1);
            nearVec(r.room.position, Qt.vector3d(140, 0, 0), 1e-3, "stick right");
        }

        function test_walk_follows_hand() {
            // hand points left (+90 yaw: -X), head looks ahead
            const r = makeRig({ moveStick: Qt.vector2d(0, 1), handRotation: rot(0, 90) });
            run(r.walker, 1);
            nearVec(r.room.position, Qt.vector3d(-140, 0, 0), 1e-3, "walks where the hand points");
        }

        function test_walk_follows_head() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1), handRotation: rot(0, 90),
                                steering: "head" });
            run(r.walker, 1);
            nearVec(r.room.position, Qt.vector3d(0, 0, -140), 1e-3, "walks where the head looks");
        }

        function test_walk_keeps_eye_height_when_looking_down() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1), steering: "head",
                                headRotation: rot(-60, 0) });
            run(r.walker, 1);
            nearVec(r.room.position, Qt.vector3d(0, 0, -140), 1e-3,
                    "looking down neither sinks nor slows");
        }

        function test_walk_follows_room_turn() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1) });
            r.room.rotation = rot(0, -90);       // room faces +X
            run(r.walker, 1);
            nearVec(r.room.position, Qt.vector3d(140, 0, 0), 1e-3, "forward turns with the room");
        }

        function test_walk_stops_before_wall() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1) });
            run(r.walker, 4);                    // 5.6 m asked, 2.75 m possible
            near(r.walker.headScenePosition().z, -275, 1e-3, "head stops 25 cm from the wall");
            near(r.room.position.y, 0, 1e-9, "eye height unchanged");
            run(r.walker, 1);
            near(r.walker.headScenePosition().z, -275, 1e-3, "pushing on does not go through");
        }

        function test_walk_slides_along_wall_into_corner() {
            // diagonally ahead-right from 2 m west of the centre: the front
            // wall comes first, at 2.8 s
            const r = makeRig({ moveStick: Qt.vector2d(1, 1) });
            r.room.position = Qt.vector3d(-200, 0, 0);
            run(r.walker, 3.5);
            const h = r.walker.headScenePosition();
            near(h.z, -275, 1e-3, "kept off the front wall");
            verify(h.x > 100, "slid on along the wall, x " + h.x);
            run(r.walker, 4);
            nearVec(r.walker.headScenePosition(), Qt.vector3d(275, 160, -275), 1e-3,
                    "comes to rest in the corner, the radius from both walls");
        }

        function test_walk_shallow_angle_keeps_radius() {
            // nearly parallel to the left wall, 5 degrees in
            const a = 5 * Math.PI / 180;
            const r = makeRig({ moveStick: Qt.vector2d(-Math.sin(a), Math.cos(a)) });
            r.room.position = Qt.vector3d(-250, 0, 250);
            run(r.walker, 4);
            const h = r.walker.headScenePosition();
            verify(h.x >= -275 - 1e-3, "never closer than the radius, x " + h.x);
            verify(h.z < 0, "kept walking along the wall, z " + h.z);
        }

        // ------------------------------------------------------------ real walking

        function test_walk_wall_measured_from_head_not_room() {
            // the person stands 1 m east of the room's centre
            const r = makeRig({ moveStick: Qt.vector2d(1, 0),
                                headPosition: Qt.vector3d(100, 160, 0) });
            run(r.walker, 4);
            near(r.walker.headScenePosition().x, 275, 1e-3, "head keeps the radius");
            near(r.room.position.x, 175, 1e-3, "the room stops 1 m short of it");
        }

        // ------------------------------------------------------------ up and down

        // A ramp of 15 degrees from x = 60 up to x = 160, then a platform at
        // the height it ends at.
        readonly property real rampTop: 100 * Math.tan(15 * Math.PI / 180)
        function ramp() {
            return [ top.slope(15, 60, 0, [60, -1, -300], [160, 250, 100]),
                     { n: Qt.vector3d(0, 1, 0), d: rampTop, min: [160, 0, -300], max: [300, 250, 100] } ];
        }

        function test_stick_walks_up_a_ramp_and_down_again() {
            top.extra = ramp();
            const r = makeRig({ moveStick: Qt.vector2d(1, 0) });
            run(r.walker, 0.5);                  // x = 70, 10 cm onto the ramp
            near(r.room.position.x, 70, 1e-3, "the ramp does not slow the walk");
            near(r.room.position.y, 10 * Math.tan(15 * Math.PI / 180), 1e-3, "on the ramp");
            run(r.walker, 1);                    // x = 210, on the platform
            near(r.room.position.y, rampTop, 1e-3, "on the platform");
            near(r.walker.headScenePosition().y, rampTop + 160, 1e-3, "eyes 1.6 m above it");
            r.walker.moveStick = Qt.vector2d(-1, 0);
            run(r.walker, 1.5);
            near(r.room.position.x, 0, 1e-3, "back where it began");
            near(r.room.position.y, 0, 1e-3, "and down again");
        }

        // Real steps of 10 cm, one a frame
        function stepFor(walker, x, z, steps) {
            for (let i = 0; i < steps; ++i) {
                const h = walker.headPosition;
                walker.headPosition = Qt.vector3d(h.x + x, h.y, h.z + z);
                walker.step(1 / 60);
            }
        }

        function test_a_wall_never_stops_the_person_by_default() {
            const r = makeRig();
            stepFor(r.walker, 0, -10, 35);
            near(r.walker.headScenePosition().z, -350, 1e-3, "through the wall at -300");
        }

        function test_walls_can_hold_real_steps() {
            const r = makeRig({ wallsHoldSteps: true });
            stepFor(r.walker, 0, -10, 20);
            near(r.walker.headScenePosition().z, -200, 1e-3, "one to one in the open");
            nearVec(r.room.position, Qt.vector3d(0, 0, 0), 1e-6, "the room stayed");
            stepFor(r.walker, 0, -10, 15);
            near(r.walker.headScenePosition().z, -275, 1e-2, "25 cm before the wall");
            stepFor(r.walker, 0, 10, 5);
            near(r.walker.headScenePosition().z, -225, 1e-2, "and back one to one");
            stepFor(r.walker, 10, -10, 10);
            near(r.walker.headScenePosition().z, -275, 1e-2, "at an angle it is held as well");
            near(r.walker.headScenePosition().x, 100, 1e-2, "and keeps the part along the wall");
        }

        function test_held_steps_leave_turns_and_teleports_alone() {
            const r = makeRig({ wallsHoldSteps: true, fadeMs: 0 });
            stepFor(r.walker, 0, -10, 5);
            r.walker.turnBy(90);
            nearVec(r.walker.headScenePosition(), Qt.vector3d(0, 160, -50), 1e-2, "turned on the spot");
            r.walker.teleportTo(Qt.vector3d(200, 0, 0));
            r.walker.step(1 / 60);
            near(r.walker.headScenePosition().x, 200, 1e-2, "jumped");
            stepFor(r.walker, 0, -10, 1);
            near(r.walker.headScenePosition().x, 190, 1e-2, "ahead is where the turn left it");
            r.walker.wallsHoldSteps = false;
            r.walker.headPosition = Qt.vector3d(0, 160, -500);
            r.walker.wallsHoldSteps = true;
            r.walker.step(1 / 60);
            near(r.walker.headScenePosition().x, -250, 1e-2, "steps from before do not count");
        }

        function test_real_walking_goes_up_the_ramp() {
            top.extra = ramp();
            const r = makeRig();
            r.walker.step(1 / 60);
            r.walker.headPosition = Qt.vector3d(110, 160, 0);
            r.walker.step(1 / 60);
            nearVec(r.room.position, Qt.vector3d(0, 50 * Math.tan(15 * Math.PI / 180), 0), 1e-3,
                    "the room rises under the person and moves nowhere else");
            r.walker.headPosition = Qt.vector3d(0, 160, 0);
            r.walker.step(1 / 60);
            nearVec(r.room.position, Qt.vector3d(0, 0, 0), 1e-3, "and comes down again");
        }

        function test_nodding_does_not_move_the_room() {
            const r = makeRig();
            r.room.position = Qt.vector3d(0, 20, 0);
            r.walker.step(1 / 60);
            r.walker.headPosition = Qt.vector3d(0, 120, 0);
            r.walker.step(1 / 60);
            near(r.room.position.y, 20, 1e-6, "a head going down is not a walk");
        }

        function test_low_step_is_walked_up() {
            top.extra = top.block(100, 200, 25);
            const r = makeRig({ moveStick: Qt.vector2d(1, 0) });
            run(r.walker, 1);
            near(r.room.position.x, 140, 1e-3, "no stop at a 25 cm step");
            near(r.room.position.y, 25, 1e-3, "on it");
            run(r.walker, 0.75);
            near(r.room.position.y, 0, 1e-3, "and off it again");
        }

        function test_high_block_below_the_eyes_stops_the_walk() {
            top.extra = top.block(100, 200, 40);
            const r = makeRig({ moveStick: Qt.vector2d(1, 0) });
            run(r.walker, 2);
            nearVec(r.room.position, Qt.vector3d(75, 0, 0), 1e-3, "stops 25 cm short of a 40 cm block");
            r.walker.moveStick = Qt.vector2d(1, 1);
            run(r.walker, 0.5);
            near(r.room.position.x, 75, 1e-3, "at an angle it keeps the gap");
            verify(r.room.position.z < -40, "and slides on beside it, z " + r.room.position.z);
        }

        function test_steep_ramp_stops_the_walk() {
            // the room's own 40 degree ramp, from its foot at x = 60
            const r = makeRig({ moveStick: Qt.vector2d(1, 0),
                                headPosition: Qt.vector3d(0, 160, 200) });
            run(r.walker, 2);
            verify(r.room.position.x <= 60 && r.room.position.x > 30,
                   "stops at the foot, x " + r.room.position.x);
            near(r.room.position.y, 0, 1e-3, "without climbing");
        }

        function test_edge_stops_the_walk_and_is_walked_along() {
            top.extra = top.block(-50, 100, 40);
            const r = makeRig({ moveStick: Qt.vector2d(1, 0) });
            r.walker.placeRoom(Qt.vector3d(0, 40, 0));
            run(r.walker, 2);
            verify(r.room.position.x > 95 && r.room.position.x <= 100,
                   "stops at the edge, x " + r.room.position.x);
            near(r.room.position.y, 40, 1e-3, "without falling");
            r.walker.moveStick = Qt.vector2d(1, 1);
            run(r.walker, 0.5);
            verify(r.room.position.x <= 100 && r.room.position.z < -20,
                   "carries on beside it " + r.room.position);
            near(r.room.position.y, 40, 1e-3, "still on top");
        }

        function test_real_walking_over_an_edge_keeps_the_height() {
            top.extra = top.block(-50, 100, 40);
            const r = makeRig();
            r.walker.placeRoom(Qt.vector3d(0, 40, 0));
            r.walker.step(1 / 60);
            r.walker.headPosition = Qt.vector3d(150, 160, 0);
            r.walker.step(1 / 60);
            near(r.room.position.y, 40, 1e-6, "no fall");
            r.walker.moveStick = Qt.vector2d(-1, 0);
            run(r.walker, 0.5);
            near(r.room.position.x, -70, 1e-3, "the stick leads back");
            near(r.room.position.y, 40, 1e-3, "onto the block");
        }

        function test_seated_lift_stays_on_the_ramp() {
            top.extra = ramp();
            const r = makeRig({ moveStick: Qt.vector2d(1, 0), seated: true });
            run(r.walker, 1.5);
            near(r.room.position.y, rampTop + 40, 1e-3, "the platform plus the lift");
            near(r.walker.groundPosition().y, rampTop, 1e-3, "the ground is the platform");
        }

        function test_follow_ground_off_keeps_the_height() {
            top.extra = ramp();
            const r = makeRig({ moveStick: Qt.vector2d(1, 0), followGround: false });
            run(r.walker, 1.5);
            nearVec(r.room.position, Qt.vector3d(210, 0, 0), 1e-3, "straight through");
        }

        function test_no_ground_is_walked_freely() {
            const r = makeRig({ moveStick: Qt.vector2d(1, 0) });
            r.walker.castRay = () => ({ hit: false });
            r.room.position = Qt.vector3d(0, 7, 0);
            run(r.walker, 1);
            nearVec(r.room.position, Qt.vector3d(140, 7, 0), 1e-3, "constant height");
        }

        // ------------------------------------------------------------ placing the viewer

        function test_place_head_data() {
            return [
                { tag: "looking ahead", rotation: rot(0, 0) },
                { tag: "looking left and down", rotation: rot(-40, 70) },
                { tag: "looking back", rotation: rot(10, 180) },
                { tag: "looking straight down, turned", rotation: rot(0, 70).times(rot(-90, 0)) }
            ];
        }

        function test_place_head(d) {
            // the person stands 1 m east and 2 m south of the room's centre
            const r = makeRig({ headPosition: Qt.vector3d(100, 150, 200), headRotation: d.rotation });
            r.room.position = Qt.vector3d(33, 0, 44);
            r.walker.placeHead(Qt.vector3d(-50, 20, 10), 90);
            nearVec(r.walker.headScenePosition(), Qt.vector3d(-50, 170, 10), 1e-3,
                    "the head over the point, at its own height");
            // yaw 90 is to the left: -X; the top of the head when looking down
            const up = d.tag.indexOf("straight") >= 0;
            const f = r.room.rotation.times(d.rotation.times(up ? Qt.vector3d(0, 1, 0)
                                                                : Qt.vector3d(0, 0, -1)));
            const flat = Qt.vector3d(f.x, 0, f.z).normalized();
            nearVec(flat, Qt.vector3d(-1, 0, 0), 1e-3, "facing -X");
        }

        // ------------------------------------------------------------ turning

        function test_step_turn_default_45() {
            const r = makeRig();
            r.walker.turnStick = 1;
            nearVec(forward(r.room), Qt.vector3d(Math.SQRT1_2, 0, -Math.SQRT1_2), 1e-5,
                    "right turns 45 degrees clockwise");
        }

        function test_step_turn_once_per_push() {
            const r = makeRig();
            let turns = [];
            r.walker.turned.connect(d => turns.push(d));
            r.walker.turnStick = 1;
            r.walker.turnStick = 0.8;            // still pushed: no second turn
            run(r.walker, 1);
            compare(turns, [-45], "one turn per push");
            r.walker.turnStick = 0.4;            // not back far enough to re-arm
            r.walker.turnStick = 1;
            compare(turns, [-45], "a half release does not re-arm");
            r.walker.turnStick = 0;
            r.walker.turnStick = -1;
            compare(turns, [-45, 45], "released, then left");
            nearVec(forward(r.room), Qt.vector3d(0, 0, -1), 1e-5, "back where it started");
        }

        function test_step_turn_sizes() {
            for (const stepDeg of [30, 45, 90]) {
                const r = makeRig({ turnStep: stepDeg });
                r.walker.turnStick = -1;         // left
                const a = stepDeg * Math.PI / 180;
                nearVec(forward(r.room), Qt.vector3d(-Math.sin(a), 0, -Math.cos(a)), 1e-5,
                        "left " + stepDeg);
            }
        }

        function test_step_turn_pivots_around_head() {
            const r = makeRig({ headPosition: Qt.vector3d(50, 160, -30) });
            const before = r.walker.headScenePosition();
            r.walker.turnStick = 1;
            nearVec(r.walker.headScenePosition(), before, 1e-3, "the head stays put");
            verify(r.room.position.minus(Qt.vector3d(0, 0, 0)).length() > 1,
                   "the room swung around it");
            r.walker.turnStick = 0;
            r.walker.turnStick = 1;
            nearVec(r.walker.headScenePosition(), before, 1e-3, "after a second turn too");
        }

        function test_smooth_turn() {
            const r = makeRig({ turnMode: "smooth", turnStick: 1 });
            compare(r.walker.turning, false, "nothing before a frame");
            run(r.walker, 0.5);                  // 90 deg/s
            verify(r.walker.turning);
            const a = 45 * Math.PI / 180;
            nearVec(forward(r.room), Qt.vector3d(Math.sin(a), 0, -Math.cos(a)), 1e-4,
                    "half a second turns 45 degrees right");
            r.walker.turnStick = 0;
            run(r.walker, 0.5);
            verify(!r.walker.turning);
            nearVec(forward(r.room), Qt.vector3d(Math.sin(a), 0, -Math.cos(a)), 1e-4,
                    "stops with the stick");
        }

        // ------------------------------------------------------------ speeds (#669)

        function test_speed_is_the_walk_actually_covered() {
            const r = makeRig();
            compare(r.walker.speed, 0, "at rest");
            r.walker.moveStick = Qt.vector2d(0, 1);
            run(r.walker, 0.5);
            near(r.walker.speed, 1.4, 1e-6, "walking freely");
            r.walker.speedByStick = true;
            r.walker.moveStick = Qt.vector2d(0, 0.575);
            r.walker.step(1 / 60);
            near(r.walker.speed, 0.7, 1e-6, "half speed by stick");
            r.walker.speedByStick = false;
            r.walker.moveStick = Qt.vector2d(0, 1);
            run(r.walker, 3);                    // into the front wall
            near(r.walker.speed, 0, 1e-6, "pushing against a wall");
            verify(r.walker.walking, "still walking");
            r.walker.moveStick = Qt.vector2d(0, 0);
            r.walker.step(1 / 60);
            compare(r.walker.speed, 0, "released");
        }

        function test_turn_rate_counts_smooth_turns_only() {
            const r = makeRig();
            r.walker.turnStick = 1;              // a step turn
            run(r.walker, 0.2);
            compare(r.walker.turnRate, 0, "a step turn has no rate");
            r.walker.turnStick = 0;
            r.walker.turnMode = "smooth";
            r.walker.turnStick = -1;
            r.walker.step(1 / 60);
            near(r.walker.turnRate, 90, 1e-9, "smooth, left");
            r.walker.speedByStick = true;
            r.walker.turnStick = 0.575;
            r.walker.step(1 / 60);
            near(r.walker.turnRate, 45, 1e-9, "half rate by stick, right");
            r.walker.turnStick = 0;
            r.walker.step(1 / 60);
            compare(r.walker.turnRate, 0, "released");
        }

        function test_stopping_the_frames_stops_the_viewer() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1), turnMode: "smooth",
                                turnStick: 1 });
            run(r.walker, 0.5);
            verify(r.walker.speed > 1 && r.walker.turnRate > 80,
                   "walking and turning: " + r.walker.speed + ", " + r.walker.turnRate);
            // The rig steps by hand; switched on only to be switched off, as a
            // pause menu would with the stick still held.
            r.walker.running = true;
            r.walker.running = false;
            compare(r.walker.speed, 0, "running off: speed");
            compare(r.walker.turnRate, 0, "running off: turn rate");
            verify(!r.walker.walking && !r.walker.turning, "running off: not moving");

            run(r.walker, 0.5);
            verify(r.walker.speed > 1 && r.walker.turnRate > 80, "stepped again, moving again");
            r.walker.origin = null;
            compare(r.walker.speed, 0, "origin gone: speed");
            compare(r.walker.turnRate, 0, "origin gone: turn rate");
            verify(!r.walker.walking && !r.walker.turning, "origin gone: not moving");
        }

        function test_teleport_has_no_speed() {
            const r = makeRig({ fadeMs: 0 });
            r.walker.teleportTo(Qt.vector3d(0, 0, -200));
            r.walker.step(1 / 60);
            compare(r.walker.speed, 0, "a jump is not a walk");
        }

        function test_smooth_turn_pivots_around_head() {
            const r = makeRig({ turnMode: "smooth", turnStick: -1,
                                headPosition: Qt.vector3d(-40, 150, 70) });
            const before = r.walker.headScenePosition();
            run(r.walker, 1.3);
            nearVec(r.walker.headScenePosition(), before, 1e-3, "the head stays put");
        }

        // ------------------------------------------------------------ teleport

        function aimDown(r, yaw) {
            r.walker.handPosition = Qt.vector3d(20, 130, -20);
            r.walker.handRotation = rot(-45, yaw || 0);
        }

        function test_teleport_aim_shows_arc_and_marker() {
            const r = makeRig();
            aimDown(r);
            r.walker.teleportAiming = true;
            verify(r.walker.targetValid, "the floor ahead is valid");
            near(r.walker.target.y, 0, 1e-4, "the marker is on the floor");
            verify(r.walker.target.z < -100 && r.walker.target.z > -200,
                   "a metre or so ahead, z " + r.walker.target.z);
            near(r.walker.target.x, 20, 1e-6, "straight on from the hand");
            const pts = r.walker.arcPoints;
            verify(pts.length > 2, "an arc of " + pts.length + " points");
            nearVec(pts[0], Qt.vector3d(20, 130, -20), 1e-6, "starts at the hand");
            nearVec(pts[pts.length - 1], r.walker.target, 1e-6, "ends on the marker");
            for (let i = 1; i < pts.length; ++i)
                verify(pts[i].y < pts[i - 1].y, "falls all the way");
        }

        function test_teleport_with_fade_puts_head_on_marker() {
            const r = makeRig();
            aimDown(r);
            r.walker.teleportAiming = true;
            const target = Qt.vector3d(r.walker.target.x, r.walker.target.y,
                                       r.walker.target.z);
            r.walker.teleportAiming = false;
            compare(r.walker.arcPoints.length, 0, "the arc goes on release");
            verify(r.walker.teleporting, "the fade starts");
            r.walker.step(0.075);
            near(r.walker.fade, 0.5, 1e-6, "half dark after half the fade");
            nearVec(r.room.position, Qt.vector3d(0, 0, 0), 1e-6, "no jump while fading out");
            r.walker.step(0.075);
            near(r.walker.fade, 1, 1e-6, "dark after 150 ms");
            const h = r.walker.headScenePosition();
            near(h.x, target.x, 1e-3, "head on the marker x");
            near(h.z, target.z, 1e-3, "head on the marker z");
            near(r.room.position.y, 0, 1e-4, "the room stands on the ground");
            r.walker.step(0.075);
            r.walker.step(0.075);
            near(r.walker.fade, 0, 1e-6, "clear again after another 150 ms");
            verify(!r.walker.teleporting);
        }

        function test_a_given_up_aim_does_not_jump() {
            const r = makeRig({ fadeMs: 0 });
            aimDown(r);
            r.walker.teleportAiming = true;
            verify(r.walker.targetValid);
            r.walker.cancelTeleport();
            compare(r.walker.arcPoints.length, 0, "the arc goes at once");
            r.walker.step(1 / 60);
            verify(!r.walker.targetValid, "and stays away while the stick is held");
            r.walker.teleportAiming = false;
            nearVec(r.room.position, Qt.vector3d(0, 0, 0), 1e-6, "letting go does not jump");
            r.walker.teleportAiming = true;
            verify(r.walker.targetValid, "the next aim is a new one");
            r.walker.teleportAiming = false;
            verify(r.room.position.z < -100, "and jumps, z " + r.room.position.z);
        }

        function test_stopping_the_frames_gives_up_the_aim() {
            const r = makeRig({ fadeMs: 0 });
            r.walker.running = true;
            aimDown(r);
            r.walker.teleportAiming = true;
            // What feeds the sticks stops with the frames, so the aim is let
            // go only once they run again.
            r.walker.running = false;
            r.walker.running = true;
            r.walker.teleportAiming = false;
            nearVec(r.room.position, Qt.vector3d(0, 0, 0), 1e-6, "no jump");
        }

        function test_teleport_puts_head_not_room_centre_on_marker() {
            const r = makeRig({ fadeMs: 0, headPosition: Qt.vector3d(60, 170, -40) });
            r.room.rotation = rot(0, 90);
            r.room.position = Qt.vector3d(-50, 0, 30);
            const t = Qt.vector3d(120, 0, -80);
            r.walker.teleportTo(t);
            const h = r.walker.headScenePosition();
            near(h.x, t.x, 1e-3, "head x");
            near(h.z, t.z, 1e-3, "head z");
            near(h.y, 170, 1e-3, "head at its own height above the ground");
            nearVec(forward(r.room), Qt.vector3d(-1, 0, 0), 1e-5, "facing is kept");
        }

        function test_teleport_without_fade_jumps_at_once() {
            const r = makeRig({ fadeMs: 0 });
            aimDown(r);
            r.walker.teleportAiming = true;
            const target = Qt.vector3d(r.walker.target.x, r.walker.target.y,
                                       r.walker.target.z);
            r.walker.teleportAiming = false;
            verify(!r.walker.teleporting);
            near(r.walker.headScenePosition().z, target.z, 1e-3, "jumped on release");
        }

        function test_teleport_refused_on_wall() {
            const r = makeRig();
            r.walker.handPosition = Qt.vector3d(0, 130, 0);
            r.walker.handRotation = rot(0, 0);   // level: the arc meets the wall
            r.walker.teleportAiming = true;
            verify(!r.walker.targetValid, "a wall is no ground");
            verify(r.walker.arcPoints.length > 2, "the arc is still shown");
            r.walker.teleportAiming = false;
            r.walker.step(0.2);
            nearVec(r.room.position, Qt.vector3d(0, 0, 0), 1e-6, "no jump");
        }

        function test_teleport_refused_on_steep_ramp() {
            const r = makeRig();
            aimDown(r, -90);                     // towards +X, onto the ramp
            r.walker.handPosition = Qt.vector3d(0, 130, 200);
            r.walker.teleportAiming = true;
            const last = r.walker.arcPoints[r.walker.arcPoints.length - 1];
            verify(last.x > 60 && last.y > 0, "the arc lands on the ramp " + last);
            verify(!r.walker.targetValid, "40 degrees is too steep");
            r.walker.maxSlope = 45;
            r.walker.step(0);
            verify(r.walker.targetValid, "allowed once the limit is raised");
        }

        function test_teleport_range() {
            const r = makeRig({ teleportRange: 0.5 });
            aimDown(r);
            r.walker.teleportAiming = true;
            verify(!r.walker.targetValid, "beyond half a metre");
        }

        function test_teleport_aim_follows_hand_each_frame() {
            const r = makeRig();
            aimDown(r);
            r.walker.teleportAiming = true;
            const t = r.walker.target;
            const first = Qt.vector3d(t.x, t.y, t.z);   // a copy, not a reference
            r.walker.handRotation = rot(-60, 0);
            r.walker.step(1 / 60);
            verify(r.walker.target.z > first.z, "aiming steeper lands nearer");
        }

        // ------------------------------------------------------------ rayPick path

        function test_view_raypick_stops_walk_at_wall() {
            const r = makeRig({ castRay: null, view: fakeView,
                                moveStick: Qt.vector2d(0, 1) });
            fakeView.picks = 0;
            run(r.walker, 4);
            verify(fakeView.picks > 0, "the walls were asked of the view");
            near(r.walker.headScenePosition().z, -275, 1e-3,
                 "head stops 25 cm from the wall, as with castRay");
        }

        function test_view_raypick_teleport_matches_castray() {
            // rayPick has no length; a hit beyond a ray's length must not
            // count, or the arc would stop on the floor far ahead of it
            const byCast = makeRig();
            aimDown(byCast);
            byCast.walker.teleportAiming = true;
            const byView = makeRig({ castRay: null, view: fakeView });
            aimDown(byView);
            byView.walker.teleportAiming = true;
            verify(byView.walker.targetValid, "the floor is valid through rayPick");
            nearVec(byView.walker.target, byCast.walker.target, 1e-3,
                    "the same landing point as castRay");
            compare(byView.walker.arcPoints.length, byCast.walker.arcPoints.length,
                    "the same arc");
            byView.walker.handPosition = Qt.vector3d(0, 130, 0);
            byView.walker.handRotation = rot(0, 0);
            byView.walker.step(0);
            verify(!byView.walker.targetValid, "a wall is refused through rayPick too");
        }

        // A cube scaled to three metres gives a normal a third as long, one
        // scaled to twenty centimetres a normal five times as long
        function test_view_raypick_slope_is_not_the_models_size_data() {
            return [ { tag: "large model", normalLength: 1 / 3 },
                     { tag: "small model", normalLength: 5 } ];
        }
        function test_view_raypick_slope_is_not_the_models_size(d) {
            fakeView.normalLength = d.normalLength;
            const props = { castRay: null, view: fakeView, moveStick: Qt.vector2d(0, 1) };
            top.extra = top.block(-300, 300, 20);
            const step = makeRig(props);
            step.walker.placeHead(Qt.vector3d(0, 0, 200), 0);
            run(step.walker, 1.5);
            near(step.walker.groundPosition().y, 20, 1e-3, "a low step is walked up");
            top.extra = [];
            const ramp = makeRig(props);
            ramp.walker.placeHead(Qt.vector3d(0, 0, 200), -90);
            run(ramp.walker, 3);
            near(ramp.walker.groundPosition().y, 0, 1e-3, "a ramp of 40 degrees is not");
        }

        function test_no_rays_no_teleport() {
            const r = makeRig({ castRay: null });
            aimDown(r);
            r.walker.teleportAiming = true;
            verify(!r.walker.targetValid, "nothing to land on");
            r.walker.moveStick = Qt.vector2d(0, 1);
            run(r.walker, 5);
            near(r.room.position.z, -700, 1e-3, "nothing stops the walk either");
        }

        // ------------------------------------------------------------ seated use

        function test_seated_lifts_room() {
            const r = makeRig();
            r.walker.seated = true;
            near(r.room.position.y, 40, 1e-6, "raised by the default 0.4 m");
            r.walker.seatedLift = 0.55;
            near(r.room.position.y, 55, 1e-6, "follows the setting");
            r.walker.seated = false;
            near(r.room.position.y, 0, 1e-6, "back down standing");
        }

        function test_calibrate_seated() {
            const r = makeRig({ headPosition: Qt.vector3d(0, 115, 0) });
            r.walker.calibrateSeated();
            near(r.walker.seatedLift, 0.45, 1e-6, "1.6 m minus a seated 1.15 m");
            r.walker.seated = true;
            near(r.walker.headScenePosition().y, 160, 1e-3, "sees from standing height");
        }

        function test_seated_room_placed_from_outside() {
            // an app puts the viewer on the ground, as the origin docs say:
            // placeRoom() with y at the ground
            const r = makeRig({ seated: true });
            near(r.room.position.y, 40, 1e-6, "seated lifts the room");
            r.walker.placeRoom(Qt.vector3d(100, 0, 100));
            near(r.room.position.y, 40, 1e-6, "placed on the ground, still lifted");
            near(r.room.position.x, 100, 1e-6, "placed where the app said x");
            near(r.room.position.z, 100, 1e-6, "placed where the app said z");
            r.walker.seated = false;
            near(r.room.position.y, 0, 1e-6, "standing again: on the ground, not under it");
            r.walker.placeRoom(Qt.vector3d(0, 20, 0));
            near(r.room.position.y, 20, 1e-6, "standing: placed as written");
        }

        function test_seated_relative_moves_keep_one_lift() {
            // a moving platform or a knockback writes the room's position
            // relative to what it reads from it
            const r = makeRig({ seated: true });
            r.room.position = r.room.position.plus(Qt.vector3d(10, 0, 0));
            near(r.room.position.y, 40, 1e-6, "a relative move keeps one lift");
            for (let i = 0; i < 3; ++i)
                r.room.position = r.room.position.plus(Qt.vector3d(1, 0, 0));
            near(r.room.position.y, 40, 1e-6, "and does not climb with each write");
            r.room.x = 50;
            near(r.room.position.y, 40, 1e-6, "one axis written keeps the lift");
            r.room.position = r.room.position.plus(Qt.vector3d(0, 30, 0));
            near(r.room.position.y, 70, 1e-6, "a lift carrying the room moves it up by its own amount");
            r.walker.seated = false;
            near(r.room.position.y, 30, 1e-6, "standing: the platform's 30, no lift left");
            r.room.position = r.room.position.minus(Qt.vector3d(0, 30, 0));
            near(r.room.position.y, 0, 1e-6, "and back on the ground");
        }

        function test_seated_save_and_restore() {
            // a save reads groundPosition(), a restore hands it to placeRoom()
            const a = makeRig({ seated: true });
            a.walker.placeRoom(Qt.vector3d(120, 0, 80));
            const saved = a.walker.groundPosition();
            near(saved.y, 0, 1e-6, "the save holds the ground, not the lift");
            const b = makeRig({ seated: true });
            b.walker.placeRoom(saved);
            nearVec(b.room.position, Qt.vector3d(120, 40, 80), 1e-6,
                    "restored into a seated rig: lifted once, not twice");
            const c = makeRig();
            c.walker.placeRoom(saved);
            nearVec(c.room.position, Qt.vector3d(120, 0, 80), 1e-6,
                    "restored into a standing rig: on the ground");
        }

        function test_seated_origin_switched_away_and_back() {
            const r = makeRig({ seated: true });
            const otherRoom = createTemporaryObject(roomComponent, holder);
            near(r.room.position.y, 40, 1e-6, "the first room is lifted");
            r.walker.origin = otherRoom;
            near(r.room.position.y, 0, 1e-6, "the room left behind is back on its ground");
            near(otherRoom.position.y, 40, 1e-6, "the new room is lifted");
            r.walker.origin = r.room;
            near(r.room.position.y, 40, 1e-6, "back again: lifted once, not twice");
            near(otherRoom.position.y, 0, 1e-6, "and the other room is on its ground");
        }

        function test_seated_survives_walk_turn_and_teleport() {
            const r = makeRig({ seated: true, fadeMs: 0 });
            near(r.room.position.y, 40, 1e-6, "seated from the start");
            r.walker.moveStick = Qt.vector2d(0, 1);
            run(r.walker, 0.5);
            r.walker.moveStick = Qt.vector2d(0, 0);
            r.walker.turnStick = 1;
            near(r.room.position.y, 40, 1e-6, "after walking and turning");
            r.walker.teleportTo(Qt.vector3d(0, 0, 100));
            near(r.room.position.y, 40, 1e-6, "lift kept on landing");
            r.walker.seated = false;
            near(r.room.position.y, 0, 1e-6, "and removed cleanly");
        }
    }
}
