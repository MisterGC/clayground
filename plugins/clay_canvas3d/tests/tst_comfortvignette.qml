// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// ComfortVignette3D driven by a Locomotion3D with made-up sticks, checked by
// how far the hole is closed (#669). No rendering: tst_comfortvignette_render
// checks the picture. Every case steps both types by hand with running:
// false, in 1/60 s frames, so each result is exact.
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

    Node { id: holder }

    Component {
        id: rigComponent
        Node {
            property alias room: room
            property alias walker: walker
            property alias vignette: vignette
            Node {
                id: room
                PerspectiveCamera {
                    id: head
                    position: walker.headPosition
                    rotation: walker.headRotation
                    clipNear: 5
                    ComfortVignette3D {
                        id: vignette
                        locomotion: walker
                        running: false
                    }
                }
            }
            // No rays: nothing stops the walk.
            Locomotion3D {
                id: walker
                origin: room
                running: false
                showArc: false
            }
        }
    }

    TestCase {
        name: "ComfortVignette3D"

        function makeRig(walkerProps, vignetteProps) {
            const rig = createTemporaryObject(rigComponent, holder);
            verify(rig, "the rig is created");
            for (const k in (walkerProps || {})) rig.walker[k] = walkerProps[k];
            for (const k in (vignetteProps || {})) rig.vignette[k] = vignetteProps[k];
            return rig;
        }

        function frames(rig, n) {
            for (let i = 0; i < n; ++i) {
                rig.walker.step(1 / 60);
                rig.vignette.step(1 / 60);
            }
        }

        function near(actual, expected, delta, what) {
            fuzzyCompare(actual, expected, delta, what + ": " + actual + " vs " + expected);
        }

        function shell(rig) {
            for (let i = 0; i < rig.vignette.children.length; ++i) {
                const c = rig.vignette.children[i];
                if (c.source !== undefined) return c;
            }
            return null;
        }

        // ------------------------------------------------------------ at rest

        function test_rest_covers_nothing() {
            const r = makeRig();
            frames(r, 30);
            compare(r.vignette.narrowing, 0, "open");
            near(r.vignette.holeAngle, 75, 1e-9, "wider than any view");
            compare(shell(r).visible, false, "the shell is not drawn");
        }

        function test_head_moving_in_the_room_covers_nothing() {
            const r = makeRig();
            for (let i = 0; i < 60; ++i) {
                r.walker.headPosition = Qt.vector3d(i * 2, 160, 0);
                r.walker.headRotation = Quaternion.fromEulerAngles(0, i * 3, 0);
                frames(r, 1);
            }
            compare(r.vignette.narrowing, 0, "real walking is not narrowed");
        }

        // ------------------------------------------------------------ walking

        function test_walking_narrows_to_the_strength() {
            const angles = { low: 55, medium: 45, high: 35 };
            for (const s in angles) {
                const r = makeRig({ moveStick: Qt.vector2d(0, 1) }, { strength: s });
                frames(r, 30);
                near(r.vignette.narrowing, 1, 1e-6, s + " fully narrowed");
                near(r.vignette.holeAngle, angles[s], 1e-4, s + " hole");
                verify(shell(r).visible, s + ": the shell is drawn");
            }
        }

        function test_default_strength_is_medium() {
            const r = makeRig();
            compare(r.vignette.strength, "medium");
            near(r.vignette.narrowestAngle, 45, 1e-9, "medium");
        }

        function test_off_never_narrows() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1), turnMode: "smooth", turnStick: 1 },
                              { strength: "off" });
            frames(r, 60);
            compare(r.vignette.narrowing, 0, "off");
            compare(shell(r).visible, false, "nothing drawn");
        }

        function test_narrows_by_speed() {
            // 0.575 on the stick is half speed with speedByStick: 0.7 m/s
            const r = makeRig({ moveStick: Qt.vector2d(0, 0.575), speedByStick: true },
                              { strength: "high" });
            frames(r, 30);
            near(r.vignette.narrowing, 0.5, 1e-6, "half speed, half narrowed");
            near(r.vignette.holeAngle, 75 + (35 - 75) * 0.5, 1e-4, "hole halfway");
        }

        function test_closes_within_close_ms() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1) });
            frames(r, 1);
            near(r.vignette.narrowing, (1 / 60) / 0.1, 1e-6, "one frame of 100 ms");
            frames(r, 5);
            near(r.vignette.narrowing, 1, 1e-6, "closed after 6 frames, 100 ms");
        }

        function test_opens_again_at_rest_within_open_ms() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1) });
            frames(r, 30);
            r.walker.moveStick = Qt.vector2d(0, 0);
            frames(r, 17);
            verify(r.vignette.narrowing > 0, "still closing at 283 ms: " + r.vignette.narrowing);
            frames(r, 1);
            compare(r.vignette.narrowing, 0, "open at 300 ms");
            compare(shell(r).visible, false, "and no longer drawn");
        }

        function test_opens_when_the_locomotion_stops_stepping() {
            // The vignette keeps its own clock; the locomotion stops, first by
            // running going off, then by losing its origin.
            for (const how of ["running", "origin"]) {
                const r = makeRig({ moveStick: Qt.vector2d(0, 1), turnMode: "smooth",
                                    turnStick: 1 });
                frames(r, 30);
                near(r.vignette.narrowing, 1, 1e-6, how + ": narrowed while moving");
                if (how === "running") {
                    r.walker.running = true;     // stepped by hand until now
                    r.walker.running = false;
                } else {
                    r.walker.origin = null;
                }
                for (let i = 0; i < 18; ++i) r.vignette.step(1 / 60);
                compare(r.vignette.narrowing, 0, how + ": open within openMs, 300 ms");
            }
        }

        function test_open_time_is_a_setting() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 1) }, { openMs: 0 });
            frames(r, 30);
            r.walker.moveStick = Qt.vector2d(0, 0);
            frames(r, 1);
            compare(r.vignette.narrowing, 0, "openMs 0 opens in the next frame");
        }

        function test_wall_opens_the_view() {
            // pushing against a wall moves nothing, so nothing is narrowed
            const r = makeRig({ moveStick: Qt.vector2d(0, 1),
                                castRay: (from, dir, len) => len >= 10
                                    ? { hit: true, distance: 0, position: from,
                                        normal: dir.times(-1) }
                                    : { hit: false } });
            frames(r, 30);
            verify(r.walker.walking, "the stick is pushed");
            compare(r.vignette.narrowing, 0, "but the viewer does not move");
        }

        // ------------------------------------------------------------ turning

        function test_smooth_turn_narrows_by_its_rate() {
            const r = makeRig({ turnMode: "smooth", turnStick: 1 }, { strength: "high" });
            frames(r, 30);
            near(r.vignette.narrowing, 1, 1e-9, "90 deg/s, fully narrowed");
            near(r.vignette.holeAngle, 35, 1e-9, "as walking at full speed");
            r.walker.speedByStick = true;
            r.walker.turnStick = 0.575;          // 45 deg/s
            frames(r, 30);
            near(r.vignette.narrowing, 0.5, 1e-6, "half the rate, half narrowed");
        }

        function test_step_turn_does_not_narrow() {
            const r = makeRig();
            for (let i = 0; i < 4; ++i) {
                r.walker.turnStick = 1;
                frames(r, 5);
                r.walker.turnStick = 0;
                frames(r, 5);
            }
            compare(r.vignette.narrowing, 0, "four step turns");
        }

        function test_faster_of_walk_and_turn_counts() {
            const r = makeRig({ moveStick: Qt.vector2d(0, 0.575), speedByStick: true,
                                turnMode: "smooth", turnStick: 0.83 });
            frames(r, 30);
            near(r.vignette.narrowing, (0.83 - 0.15) / 0.85, 1e-6, "the turn is faster");
        }

        function test_teleport_does_not_narrow() {
            const r = makeRig({ fadeMs: 0 });
            r.walker.teleportTo(Qt.vector3d(0, 0, -300));
            frames(r, 10);
            compare(r.vignette.narrowing, 0, "the fade covers a teleport, not the shell");
        }

        // ------------------------------------------------------------ inputs by hand

        function test_without_locomotion() {
            const r = makeRig();
            r.vignette.locomotion = null;
            r.vignette.speed = 2.8;              // faster than full counts as full
            frames(r, 10);
            near(r.vignette.narrowing, 1, 1e-9, "speed bound by hand");
            r.vignette.speed = 0;
            r.vignette.turnRate = -45;           // either way
            frames(r, 60);
            near(r.vignette.narrowing, 0.5, 1e-9, "turn rate bound by hand");
        }

        // ------------------------------------------------------------ the grid

        function test_grid_stands_still_in_the_room() {
            const r = makeRig({ turnMode: "smooth", turnStick: 1,
                                moveStick: Qt.vector2d(0.3, 1) },
                              { look: "grid" });
            const before = r.vignette._gridRotation;
            const b = Qt.quaternion(before.scalar, before.x, before.y, before.z);
            frames(r, 50);                       // 75 degrees of turn, 1.2 m
            const after = r.vignette._gridRotation;
            verify(Math.abs(after.dotProduct(b)) > 1 - 1e-6,
                   "stick turning and walking do not move the grid: " + after + " vs " + b);
            r.walker.headRotation = Quaternion.fromEulerAngles(0, 30, 0);
            const turned = r.vignette._gridRotation;
            verify(Math.abs(turned.dotProduct(b)) < 0.99,
                   "turning the head in the room does: " + turned);
        }

        function test_grid_rest_frame_defaults_to_the_origin() {
            const r = makeRig();
            compare(r.vignette.restFrame, r.room, "the room the person stands in");
        }

        // ------------------------------------------------------------ the shell

        function test_shell_radius_follows_the_near_plane() {
            const r = makeRig();
            near(r.vignette.radius, 20, 1e-9, "four times clipNear 5");
            near(shell(r).scale.x, 0.4, 1e-9, "#Sphere is 100 units across");
        }
    }
}
