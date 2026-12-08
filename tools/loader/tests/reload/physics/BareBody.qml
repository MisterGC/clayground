// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A qml-box2d Body without a world, beside a World (#646). Box2D's QML
// binding gives such a Body the process-wide default world in its
// constructor: the first World made while none existed. During a reload the
// outgoing scene's World is still alive, so on every other reload the new
// Body is made in the old world, loses its Box2D body when the old scene is
// destroyed, and never moves. run_physics_reload_test.py reports it; every
// Clayground body type (PhysicsItem) binds its world and is not affected.

import QtQuick
import Box2D

Item {
    width: 400; height: 300

    World { id: w; running: false; gravity: Qt.point(0, -10) }

    Item {
        id: t
        width: 10; height: 10
        Body {
            id: b
            target: t
            bodyType: Body.Dynamic
            fixtures: Box { width: 10; height: 10 }
        }
    }

    // Body never emits worldChanged, so this keeps the world the Body got in
    // its constructor. Compared as text: the old world is gone by the time
    // anyone reads it.
    readonly property bool madeInOwnWorld: String(b.world) === String(w)

    // How far the box falls in 30 steps of its own world.
    function fall() {
        var y0 = t.y;
        for (var i = 0; i < 30; ++i) w.step();
        return t.y - y0;
    }
}
