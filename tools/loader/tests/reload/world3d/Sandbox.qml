// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// 3D world reload sandbox, declared in QML (#661): a ClayWorld3d keeps its
// entities across a reload without code in the game.
//
// Four named balls fly apart in a world without gravity, a named lift moves
// as a kinematic body, a named hero is a character controller, and a named
// wall is static. The root has neither viewState() nor applyViewState(): the
// world keeps the place, rotation and velocity of every named moving entity
// on its own. What the game adds is only what the world cannot know - which
// balls it spawned (the part "spawned" creates them again a turn after the
// restore, the world then puts them back).
//
// run_world3d_reload_test.py drives it through the loader's inspector. By
// hand: ./build/bin/claydojo --sbx tools/loader/tests/reload/world3d/Sandbox.qml,
// click to set everything going, save this file, and it carries on.

import QtQuick
import QtQuick3D
import QtQuick3D.Physics
import Clayground.Common
import Clayground.World

Item {
    id: root
    width: 800; height: 600

    ClayWorld3d {
        id: theWorld
        anchors.fill: parent
        components: new Map()
        physics.gravity: Qt.vector3d(0, 0, 0)

        Ball { parent: theWorld.root; objectName: "b0"; position: Qt.vector3d(-3, 5, -3) }
        Ball { parent: theWorld.root; objectName: "b1"; position: Qt.vector3d(3, 5, -3) }
        Ball { parent: theWorld.root; objectName: "b2"; position: Qt.vector3d(-3, 5, 3) }
        Ball { parent: theWorld.root; objectName: "b3"; position: Qt.vector3d(3, 5, 3) }
        DynamicRigidBody {
            id: lift
            parent: theWorld.root
            objectName: "lift"
            isKinematic: true
            kinematicPosition: Qt.vector3d(0, 2, -8)
            collisionShapes: BoxShape { extents: Qt.vector3d(3, 0.5, 3) }
            Model {
                source: "#Cube"
                scale: Qt.vector3d(0.03, 0.005, 0.03)
                materials: PrincipledMaterial { baseColor: "#6a6" }
            }
        }
        Hero { id: hero; parent: theWorld.root; objectName: "hero"; position: Qt.vector3d(0, 5, 8) }
        Wall { id: wall; parent: theWorld.root; objectName: "wall"; position: Qt.vector3d(-10, 5, -10) }

        Component.onCompleted: {
            camera.position = Qt.vector3d(0, 30, 30);
            camera.lookAt(Qt.vector3d(0, 0, 0));
        }
    }

    Motion { id: motion; world: theWorld }

    // ---- what the game adds ---------------------------------------------

    Component { id: ballComp; Ball { color: "#8b3cc5" } }

    // What the game spawned, as records: name, place, velocity.
    property var spawned: []

    function spawn(rec) {
        if (!spawned.some(r => r.name === rec.name))
            spawned = spawned.concat([rec]);
        const b = ballComp.createObject(theWorld.root, {
            objectName: rec.name, position: Qt.vector3d(rec.p[0], rec.p[1], rec.p[2]) });
        b.setLinearVelocity(Qt.vector3d(rec.v[0], rec.v[1], rec.v[2]));
        return b;
    }

    function find(name) {
        for (const c of theWorld.root.children)
            if (c && c.objectName === name) return c;
        return null;
    }

    // The game creates its balls again a turn after the restore; the world
    // then puts each back where it was.
    SceneState {
        name: "spawned"
        save: () => root.spawned
        load: (list) => {
            root.spawned = list;
            for (const rec of list)
                Qt.callLater(() => { if (!root.find(rec.name)) root.spawn(rec) });
        }
    }

    // Sets everything going: the balls fly apart and turn, the lift moves
    // and turns, the hero jumps and turns, the wall is moved in play, a ball
    // is spawned. Returns the number of named entities that move.
    function kick() {
        const v = [[-1.5, 0, -1], [1, 0.5, -1.5], [-1, -0.5, 1.5], [1.5, 0, 1]];
        for (let i = 0; i < 4; ++i) {
            const b = find("b" + i);
            b.setLinearVelocity(Qt.vector3d(v[i][0], v[i][1], v[i][2]));
            b.setAngularVelocity(Qt.vector3d(0.5 * i, 1, -0.3 * i));
        }
        lift.kinematicPosition = Qt.vector3d(2, 3, -8);
        lift.kinematicEulerRotation = Qt.vector3d(0, 40, 0);
        hero.teleport(Qt.vector3d(2, 6, 9));
        hero.eulerRotation = Qt.vector3d(0, 135, 0);
        wall.position = Qt.vector3d(-12, 5, -10);
        if (!find("s0")) spawn({ name: "s0", p: [0, 8, 0], v: [0.5, 0, -2] });
        return 7;
    }

    MouseArea { anchors.fill: parent; onClicked: root.kick() }

    // ---- what the test reads --------------------------------------------

    function probe() {
        return { entities: motion.probe(), frames: motion.frames,
                 restoring: Clayground.restoring,
                 // saved entity states no entity has taken yet: an entity
                 // the game creates after the restore takes its own a turn
                 // after it is created, so it is there before it is back
                 waiting: theWorld._clayInspectBase().entityStates.waiting,
                 hasViewState: typeof root.viewState === "function" };
    }
}
