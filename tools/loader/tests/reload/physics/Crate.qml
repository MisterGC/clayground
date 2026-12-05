// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A dynamic box of the physics reload sandbox (#646). It keeps its state
// across a reload when it has an objectName; the sandbox reads and writes it
// from outside, the way a world part would. The counters below are only
// there to see whether a restore causes feedback between item and body.

import QtQuick
import Box2D
import Clayground.Physics

RectBoxBody {
    id: crate

    // The sandbox root: a crate created after the state arrived asks it for
    // its own part of the state when it completes.
    property var keeper: null

    // Set when the game spawned this crate (Sandbox.spawn): what it takes to
    // create it again in a new scene.
    property var spawnRecord: null

    // Where and how often Box2D made the body. During a reload the old
    // scene's world is still alive, and qml-box2d hands every new Body the
    // process-wide default world in its constructor; PhysicsItem binds the
    // world to null instead, so the body is made once, in the world the
    // ClayWorld2d gives it (BareBody.qml shows a Body without that guard).
    property string createdInWorld: ""
    property int bodiesCreated: 0
    Connections {
        target: crate.body
        function onBodyCreated() {
            if (crate.bodiesCreated++ === 0)
                crate.createdInWorld = String(crate.body.world);
        }
    }

    // How often each coordinate changed - read before and after a restore.
    property int xChanges: 0
    property int yChanges: 0
    property int rotationChanges: 0
    property int xWuChanges: 0
    property int yWuChanges: 0
    onXChanged: ++xChanges
    onYChanged: ++yChanges
    onRotationChanged: ++rotationChanges
    onXWuChanged: ++xWuChanges
    onYWuChanged: ++yWuChanges

    bodyType: Body.Dynamic
    density: 1
    friction: 0
    restitution: 1
    linearDamping: 0
    angularDamping: 0
    color: "#c58b3c"

    Component.onCompleted: if (keeper) keeper.pickUp(crate, "creation")
}
