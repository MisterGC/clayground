// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// 3D world reload sandbox, loaded from an SVG map (#661). The balls, the hero
// and a pillar come from map.svg; each is named after its SVG element id
// ("ball-1" ...), except the ball whose map entry gives it the name "runner".
// The world keeps them across a reload by those names; the state comes back
// before the map is loaded, and each entity takes its own when the map makes
// it.
//
// Nothing moves until kick() gives every ball a velocity and moves the hero:
// run by the test, or by a click. By hand: ./build/bin/claydojo --sbx
// tools/loader/tests/reload/world3d/map/Sandbox.qml, click, save this file.

import QtQuick
import QtQuick3D
import Clayground.Common
import Clayground.World
import ".."

Item {
    id: root
    width: 800; height: 600

    Component { id: ballComp; Ball {} }
    Component { id: heroComp; Hero {} }
    Component { id: wallComp; Wall {} }

    ClayWorld3d {
        id: theWorld
        anchors.fill: parent
        scene: "map.svg"
        components: new Map([["Ball", ballComp], ["Hero", heroComp], ["Wall", wallComp]])
        physics.gravity: Qt.vector3d(0, 0, 0)
        // every entity floats above the floor
        onMapEntityCreated: (obj) => { obj.position.y = 5 }

        Component.onCompleted: {
            camera.position = Qt.vector3d(20, 40, 45);
            camera.lookAt(Qt.vector3d(20, 0, 15));
        }
    }

    Motion { id: motion; world: theWorld }

    function find(name) {
        for (const c of theWorld.root.children)
            if (c && c.objectName === name) return c;
        return null;
    }

    function kick() {
        const names = ["ball-1", "ball-2", "ball-3", "runner"];
        for (let i = 0; i < names.length; ++i) {
            const b = find(names[i]);
            if (!b) return -1;
            b.setLinearVelocity(Qt.vector3d(((i * 7) % 5) - 2, 0.5, ((i * 5) % 3) - 1.5));
            b.setAngularVelocity(Qt.vector3d(0, 1 + i, 0));
        }
        const hero = find("hero");
        hero.teleport(Qt.vector3d(hero.position.x - 3, 6, hero.position.z + 1));
        hero.eulerRotation = Qt.vector3d(0, -60, 0);
        find("pillar").position.x += 2;
        return names.length + 1;
    }

    MouseArea { anchors.fill: parent; onClicked: root.kick() }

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
