// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A 3D world stops while the dojo pauses (#660).
//
// ClayWorld2d binds its physics world's running to Clayground.paused; the 3D
// world kept simulating, so a paused sandbox went on dropping its bodies. A
// falling box tells whether the world stepped: paused, it stays at its
// height; resumed, it falls again. A world the user stopped by hand stays
// stopped when the pause is lifted.

import QtQuick
import QtTest
import QtQuick3D
import QtQuick3D.Physics
import Clayground.Common
import Clayground.World

Item {
    id: root
    width: 200; height: 200

    ClayWorld3d {
        id: world
        components: new Map()
        anchors.fill: parent
    }

    Component {
        id: boxComp
        DynamicRigidBody {
            position: Qt.vector3d(0, 500, 0)
            collisionShapes: BoxShape { extents: Qt.vector3d(1, 1, 1) }
        }
    }

    TestCase {
        name: "ClayWorld3dPause"
        when: windowShown

        property var box: null

        function init() {
            Clayground.paused = false;
            world.physics.running = true;
            box = boxComp.createObject(world.root);
            verify(box, "the falling box was created");
        }

        function cleanup() {
            Clayground.paused = false;
            world.physics.running = true;
            if (box) box.destroy();
            box = null;
        }

        function falls(ms) {
            const y0 = box.position.y;
            tryVerify(function() { return box.position.y < y0 - 0.01; }, ms,
                      "the box falls from " + y0 + ", is at " + box.position.y);
        }

        function test_a_paused_world_keeps_a_falling_body_where_it_is() {
            falls(4000);
            Clayground.paused = true;
            // A step already under way may still land after the pause.
            wait(100);
            const y = box.position.y;
            wait(1000);
            compare(box.position.y, y, "the box stays at its height while paused");
            verify(!world.physics.running, "the pause stops the physics world");
            Clayground.paused = false;
            verify(world.physics.running, "lifting the pause starts the world again");
            falls(2000);
        }

        function test_lifting_the_pause_keeps_the_users_running() {
            world.physics.running = false;
            Clayground.paused = true;
            verify(!world.physics.running);
            Clayground.paused = false;
            verify(!world.physics.running,
                   "the user stopped the world, the pause must not start it");
            world.physics.running = true;
            falls(4000);
        }
    }
}
