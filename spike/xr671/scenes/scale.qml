// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671), question 3: one metre is 100 units in Qt's VR. The scene
// is built in "unit" units per metre (--unit, 100 or 1); with --unit 1 the
// run scales the viewer instead (--origin-scale 0.01) or the content
// (--param contentScale=100). The pictures must match the --unit 100 run.
// What it shows: a 1 m cube 2 m ahead, a 1.6 m pole, a 1 m grid on the floor.
// Physics: a 20 cm box dropped from 2 m onto the floor, again every 3 s; each
// fall's time from release to first touch is logged. Free fall from 2 m
// takes 0.64 s at 9.81 m/s^2. Parameter gravity: "metre" (9.81 x unit, the
// right value) or "clay" (9.81, what ClayWorld3d sets whatever the unit).

import QtQuick
import QtQuick3D
import QtQuick3D.Physics
import Clayground.Canvas3D

Node {
    id: scene
    property var rig
    readonly property real u: Probe.unit
    readonly property real cs: Number(Probe.param("contentScale", "1"))
    readonly property string gravityMode: Probe.param("gravity", "metre")
    readonly property real g: gravityMode === "clay" ? 9.81 : 9.81 * u
    property string status: "scale unit=" + u + " contentScale=" + cs + " originScale="
                            + Probe.originScale + " g=" + g.toFixed(2)
                            + " lastFall=" + lastFall.toFixed(3) + "s falls=" + falls
    property real lastFall: 0
    property int falls: 0

    Node {
        id: content
        scale: Qt.vector3d(scene.cs, scene.cs, scene.cs)

        PhysicsWorld {
            id: physics
            scene: content
            gravity: Qt.vector3d(0, -scene.g, 0)
            typicalLength: scene.u
            typicalSpeed: 10 * scene.u
        }

        StaticRigidBody {
            position: Qt.vector3d(0, -0.05 * scene.u, 0)
            collisionShapes: BoxShape { extents: Qt.vector3d(10 * scene.u, 0.1 * scene.u, 10 * scene.u) }
            Model {
                source: "#Cube"
                scale: Qt.vector3d(10 * scene.u / 100, 0.1 * scene.u / 100, 10 * scene.u / 100)
                materials: PrincipledMaterial { baseColor: "#35415a"; roughness: 1 }
            }
        }
        Repeater3D {   // 1 m grid lines on the floor, 5 m each way
            model: 11
            Node {
                required property int index
                Model { source: "#Cube"; position: Qt.vector3d((index - 5) * scene.u, 0.002 * scene.u, 0)
                        scale: Qt.vector3d(0.01 * scene.u / 100, 0.001 * scene.u / 100, 10 * scene.u / 100)
                        materials: PrincipledMaterial { baseColor: "#9fb0d0"; lighting: PrincipledMaterial.NoLighting } }
                Model { source: "#Cube"; position: Qt.vector3d(0, 0.002 * scene.u, (index - 5) * scene.u)
                        scale: Qt.vector3d(10 * scene.u / 100, 0.001 * scene.u / 100, 0.01 * scene.u / 100)
                        materials: PrincipledMaterial { baseColor: "#9fb0d0"; lighting: PrincipledMaterial.NoLighting } }
            }
        }
        Box3D {   // 1 m cube, 2 m ahead
            position: Qt.vector3d(0.6 * scene.u, 0, -2 * scene.u)
            width: scene.u; height: scene.u; depth: scene.u
            color: "#5fb38a"; showEdges: true
        }
        Box3D {   // pole of 1.6 m, eye height
            position: Qt.vector3d(-0.6 * scene.u, 0, -2 * scene.u)
            width: 0.05 * scene.u; height: 1.6 * scene.u; depth: 0.05 * scene.u
            color: "#d8705a"; showEdges: false
        }

        DynamicRigidBody {
            id: box
            readonly property vector3d start: Qt.vector3d(0, 2 * scene.u + 0.1 * scene.u, -1.2 * scene.u)
            position: start
            collisionShapes: BoxShape { extents: Qt.vector3d(0.2 * scene.u, 0.2 * scene.u, 0.2 * scene.u) }
            Model {
                source: "#Cube"
                scale: Qt.vector3d(0.2 * scene.u / 100, 0.2 * scene.u / 100, 0.2 * scene.u / 100)
                materials: PrincipledMaterial { baseColor: "#ffcc33" }
            }
        }
    }

    // reset() lands with the next physics frame, so the clock starts when
    // the box is seen back at the top, not when reset() is called
    property real released: 0
    property bool armed: false
    property bool falling: false
    function drop() {
        box.reset(box.start, Qt.vector3d(0, 0, 0));
        box.setLinearVelocity(Qt.vector3d(0, 0, 0));
        box.setAngularVelocity(Qt.vector3d(0, 0, 0));
        armed = true;
        falling = false;
    }
    Timer { interval: 3000; repeat: true; running: true; triggeredOnStart: true; onTriggered: scene.drop() }
    FrameAnimation {
        running: scene.armed || scene.falling
        onTriggered: {
            const top = box.start.y - 0.01 * scene.u;
            if (scene.armed) {
                if (box.position.y >= top) {
                    scene.armed = false;
                    scene.falling = true;
                    scene.released = Date.now();
                }
                return;
            }
            // bottom of the box within 1 cm of the floor
            if (box.position.y - 0.1 * scene.u <= 0.01 * scene.u) {
                scene.falling = false;
                scene.lastFall = (Date.now() - scene.released) / 1000;
                scene.falls += 1;
                Probe.log("fall " + scene.lastFall.toFixed(3) + " s (g=" + scene.g.toFixed(2)
                          + " unit=" + scene.u + " contentScale=" + scene.cs + ")");
            } else if (Date.now() - scene.released > 2800) {
                scene.falling = false;
                Probe.log("fall not finished after 2.8 s, box " + ((box.start.y - box.position.y) / scene.u).toFixed(3)
                          + " m below its start (" + (box.position.y / scene.u).toFixed(3) + " m up)");
            }
        }
    }
}
