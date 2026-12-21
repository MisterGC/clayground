// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671), question 5: walking by stick into a wall at 45 degrees,
// two ways, chosen by the "mode" parameter:
//   rays      - Locomotion3D as it is (#668): rays from View3D/XrView.rayPick
//               against the room's Box3D walls, bodyRadius 0.25 m
//   character - Qt Quick 3D Physics' CharacterController, a capsule of
//               radius 25 cm moved at 1.4 m/s; the walls are StaticRigidBody
//               boxes in a PhysicsWorld
// The stick is scripted: (0.7, 0.7), forward-right, for "seconds" (default 6)
// starting 1 s after load; the wall stands at x = 150 cm along z, a pillar
// at (100, -250). Every 0.25 s one "walk" line with the viewer's place, so a
// log shows whether it stops at the wall, how far from it, and whether it
// slides along.

import QtQuick
import QtQuick3D
import QtQuick3D.Physics
import Clayground.Canvas3D

Node {
    id: scene
    property var rig
    readonly property string mode: Probe.param("mode", "rays")
    readonly property real walkSeconds: Number(Probe.param("seconds", "6"))
    property bool pushing: false
    property real t0: 0
    readonly property vector3d where: mode === "rays"
        ? (rig ? rig.origin.position : Qt.vector3d(0, 0, 0))
        : character.position
    property string status: "walls mode=" + mode + " at " + where.x.toFixed(1) + " " + where.z.toFixed(1)

    Timer { interval: 1000; running: true; onTriggered: { scene.pushing = true; scene.t0 = Date.now(); } }
    Timer {
        interval: 250; repeat: true; running: scene.pushing
        onTriggered: {
            const t = (Date.now() - scene.t0) / 1000;
            Probe.log("walk mode=" + scene.mode + " t=" + t.toFixed(2) + " x=" + scene.where.x.toFixed(1)
                      + " z=" + scene.where.z.toFixed(1) + " gap=" + (150 - 10 - scene.where.x).toFixed(1));
            if (t > scene.walkSeconds) scene.pushing = false;
        }
    }
    readonly property vector2d stick: pushing ? Qt.vector2d(0.7071, 0.7071) : Qt.vector2d(0, 0)

    // ---- rays: Locomotion3D moving the viewer's origin
    Locomotion3D {
        id: walker
        origin: scene.mode === "rays" && scene.rig ? scene.rig.origin : null
        view: scene.rig ? scene.rig.view : null
        // the head held still at 1.6 m looking down -Z, the hand pointing -Z
        headPosition: Qt.vector3d(0, 160, 0)
        handRotation: Qt.quaternion(1, 0, 0, 0)
        moveStick: scene.mode === "rays" ? scene.stick : Qt.vector2d(0, 0)
    }

    // ---- character: CharacterController in a physics world
    PhysicsWorld {
        scene: scene
        running: scene.mode === "character"
        gravity: Qt.vector3d(0, -981, 0)
        typicalLength: 100
        typicalSpeed: 500
    }
    CharacterController {
        id: character
        position: Qt.vector3d(0, 100, 0)
        gravity: Qt.vector3d(0, -981, 0)
        collisionShapes: CapsuleShape { diameter: 50; height: 120 }
        movement: Qt.vector3d(scene.stick.x * 140, 0, -scene.stick.y * 140)
    }

    // ---- the room: Box3D walls (pickable, for the rays), each in a static body (for the capsule)
    component Wall: StaticRigidBody {
        id: w
        property real bw; property real bh; property real bd; property color c
        collisionShapes: BoxShape { extents: Qt.vector3d(w.bw, w.bh, w.bd); position: Qt.vector3d(0, w.bh / 2, 0) }
        Box3D { width: w.bw; height: w.bh; depth: w.bd; color: w.c; pickable: true; showEdges: true; useToonShading: true }
    }
    Wall { y: -2; bw: 800; bh: 2; bd: 800; c: "#3a4a63" }
    Wall { x: 150; bw: 20; bh: 250; bd: 800; c: "#c9b79c" }          // the wall walked into
    Wall { x: 100; z: -250; bw: 40; bh: 250; bd: 40; c: "#8c7fd0" }  // a pillar on the slide path
    Wall { z: -400; bw: 800; bh: 250; bd: 20; c: "#b8a68b" }
}
