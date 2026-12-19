---
layout: docs
title: Keeping State Across Reloads
permalink: /docs/manual/scene-state/
---

When the Dojo reloads a sandbox after you saved a file, it builds the scene
again from scratch in a new QML engine. Every object starts from the values
its code declares, so whatever you did in the running scene - the health you
lost, the enemies you spawned, the door you opened - is gone, unless the
scene says which of its state should come back. This page is about saying
that.

> **Preview.** `SceneState` and the two functions `Clayground.captureState()`
> and `Clayground.applyState()` are a preview: their shape may still change
> until the providers built on them - the Lab, a 2D world and a game - have
> settled it.

## Declaring a part

A `SceneState` (from `Clayground.Common`) names one part of the state. Put
one beside each object that has something to keep, as many as the scene
needs; the sandbox root needs no code for it.

For an object whose state is a few of its own properties, give a `target`
and the names of those `properties`:

```qml
import QtQuick
import Clayground.Common

Item {
    Item {
        id: player
        property int health: 100
        property var inventory: []
        property int shownHealth: health * 2   // bound: not listed
    }

    SceneState {
        name: "player"
        target: player
        properties: ["health", "inventory"]
    }
}
```

For a part that has to rebuild something when its state comes back, give
`save` and `load` instead. `save` returns the state, `load` gets it back:

```qml
SceneState {
    name: "spawned"
    save: () => game.spawned.map(e => ({ name: e.objectName, kind: e.kind }))
    load: (list) => {
        for (const rec of list)
            if (!game.find(rec.name)) game.spawn(rec.name, rec.kind)
    }
}
```

The state must be plain data: numbers, strings, booleans, null, and arrays
and objects of them - what can be written to a file.

## What to list, and what not

**List only properties the scene assigns.** Writing a value back replaces
whatever binding the property had, so a bound property that is listed
stops following its binding after a reload. In the example above
`shownHealth` is not listed: after the reload it is computed from the
restored `health` by the new code. Leaving bound and derived values out is
also what you want from a reload - they come from the code you just
changed.

**Name what the state is of**, and keep names unique: the state comes back
to the part with the same `name` in the new scene. When two parts share a
name, only the first one gets the state back, and the console says so.

## Objects created at run time

An object the game made with `createObject` is not in the new scene. The
part that knows about such objects creates them again in its `load`, as
`spawned` does above, skipping a name that already exists. If each object
declares a part of its own, it gets its own state back as soon as it
exists:

```qml
component Enemy: Rectangle {
    id: enemy
    property int hp: 10
    SceneState { name: enemy.objectName; target: enemy; properties: ["hp", "x"] }
}

function spawn(name, kind) {
    // the name as an initial property: the part has it when it registers
    return enemyComponent.createObject(arena, { objectName: name, kind: kind })
}
```

This works for objects made inside another part's `load` and for objects
made later, for example on the next turn of the event loop: a part that
registers after the state came back takes its share at that moment. Each
share is handed out once, and the next restore replaces whatever no part
took.

**Order.** Parts get their state in the order they registered, which is the
order they completed. QML does not promise in which order the objects of one
file complete, so a part must not rely on another part of the same file
having loaded first. When one part creates the objects of others, the late
pickup above already takes care of it.

## A 2D world keeps its entities

A `ClayWorld2d` declares a part of its own, named `world`: every entity in
its room that has an `objectName` and a moving body - dynamic or kinematic -
comes back after a reload with its place (`xWu`, `yWu`), its rotation and its
linear and angular velocity. The game writes no code for it:

```qml
ClayWorld2d {
    components: new Map()
    gravity: Qt.point(0, 0)

    RectBoxBody { objectName: "crate-1"; xWu: 3; yWu: 27; bodyType: Body.Dynamic }
    RectBoxBody { objectName: "crate-2"; xWu: 8; yWu: 25; bodyType: Body.Dynamic }
    RectBoxBody { xWu: 0; yWu: 1; widthWu: 40; bodyType: Body.Static }  // the floor
}
```

**Names.** The state is filed under the entity's `objectName`, so an entity
without one starts where its code puts it. An entity made from an SVG map is
named after its element's id (`<rect id="crate-1" ...>`) when neither its
component nor the element's `properties` give it another name, so map
entities keep their state without any work. Two entities of one name: only
the first keeps its state, and the console says so once.

**Another key.** A game that uses `objectName` as a type tag - every enemy
named `"enemy"` - tells the world to file the state under another property,
one whose value differs per entity:

```qml
ClayWorld2d {
    components: new Map()
    entityKey: "stateKey"

    component Enemy: RectBoxBody {
        objectName: "enemy"             // the type tag the game looks for
        property string stateKey: ""    // the key the world keeps it by
        bodyType: Body.Dynamic
    }

    Enemy { stateKey: "e1"; xWu: 3; yWu: 27 }
    Enemy { stateKey: "e2"; xWu: 8; yWu: 25 }
}
```

An entity without that property, or with an empty value, is not kept. With
a key other than `objectName`, map entities are not keyed by their SVG id:
give them the key in the element's `properties`.

**Opting out.** An entity that should start where its code puts it after
every reload, although it has a key and moves, sets `keepState: false`. The
bodies of `Clayground.Physics` have the property; an entity of your own
declares `property bool keepState: false`.

**Static bodies are left out.** Their place is the code's: a wall you moved
in the code or in the map stands where the new code puts it.

**Entities the game creates.** An entity the game made with `createObject`
is not in the new scene. Create it again in a part of your own, as `spawned`
does above, with its name as an initial property - the world then puts it
back where it was as soon as its body is made, also when the game creates
it only a moment after the restore. Map entities, which the world loads a
moment after the scene is up, take their state the same way.

**How long a state waits.** A state no entity has taken waits one second
(`stateWaitMs`, in milliseconds) after it came back, or after the map
finished loading if that is later; while a map loads, it waits on. Then it
is dropped: an entity created afterwards under its key starts at its own
place and does not raise `Clayground.restoring`, and the world stops
listening for the entities that enter it. The second is real time and runs
while the clock is paused. A game creates its entities again within the
first frames after a reload, so it needs no more; an entity spawned during
play under a name from before the reload is a new one.

**Two worlds** in one scene need a name each: set `stateName` on one of them,
the default is `world`.

### Contacts begin again: `Clayground.restoring`

A restored body is put in its place in a new physics world, so the contacts
it had begin again in the world's next step: a sensor hears `beginContact`
from every body that was inside it. `Clayground.restoring` is true from the
moment the state comes back until that step has run, so a contact handler
can tell those contacts from new ones. Only a world that put an entity back
holds it that long: a second world that restored nothing - a minimap that
never steps - leaves it alone.

```qml
Connections {
    target: sensor.fixture
    function onBeginContact(other) {
        ++sensor.inside                 // bookkeeping: these contacts are real
        if (Clayground.restoring) return
        player.health -= 10             // the effect: not a second time
    }
}
```

Skip the effect - damage, a score, a sound - and keep the bookkeeping of
what touches what: a count of the bodies inside a sensor has to be right in
the new scene too. While the clock is paused, `restoring` stays true until
the first step. An entity the game creates only after the restore - within
`stateWaitMs` - raises it again until the next step.

### What a world does not keep

- **Sleep.** Every restored body is awake, and falls asleep again on its own.
- **Contacts in progress.** They begin again, as above. Box2D's contact
  cache does not survive either, so a restored run is not exactly the run
  that was never interrupted: the test `loader_physics_reload` measured
  0.002 px after 120 frames. Restoring the same state twice and stepping it
  gives the same positions both times.
- **A joint's motor state.** A joint is made again from its code, between
  the restored bodies: its motor starts from its declared values, and what
  it had built up is lost.
- **The camera** and the viewport, unless your own part keeps them.
- **A state nobody took** after `stateWaitMs`, as above.

## A 3D world keeps its entities

A `ClayWorld3d` declares the same part, `world`, for the entities in its
`root`. Every one that has a key and moves comes back after a reload, with
no code in the game:

- a `DynamicRigidBody` with its `position`, `eulerRotation` and its linear
  and angular velocity,
- a kinematic `DynamicRigidBody` (`isKinematic: true`) with its
  `kinematicPosition` and `kinematicEulerRotation`,
- a `CharacterController` with its `position` and `eulerRotation`.

**A kinematic pose bound in the code keeps its binding.** A lift written as
`kinematicPosition: Qt.vector3d(0, 2 + Math.sin(game.clock), -8)` follows
its binding after the reload: it stands where the binding puts it, not where
it was, and goes on moving with `game.clock`. Keep the clock in a part of
your own and the lift comes back where it was. Only a pose the game writes -
`lift.kinematicPosition = ...` - is put back by the world.

```qml
ClayWorld3d {
    id: world
    components: new Map()

    Box3DBody { parent: world.root; objectName: "crate-1"; position: Qt.vector3d(0, 5, 0) }
    CharacterController {
        parent: world.root; objectName: "hero"
        collisionShapes: CapsuleShape {}
    }
    StaticRigidBody {                    // a wall: stands where the code puts it
        parent: world.root; objectName: "wall"
        collisionShapes: BoxShape {}
    }
}
```

The rules of the 2D world hold as they are: the key is the `objectName`
unless `entityKey` names another property, an entity opts out with
`keepState: false` (a `Box3DBody` has the property, an entity of your own
declares it), static bodies are left out, map entities are named after
their SVG id, and a state waits `stateWaitMs` for an entity the map or the
game creates after the reload. A map entity takes its state as soon as the
map has made it. One the game creates with `createObject()` takes it a turn
of the event loop later, because `createObject()` puts it into `root` before
it sets its key. In between, the entity stands where its code put it. Only direct children of `root` are kept: a body
inside another node starts where its code puts it.

**The velocity is measured.** Qt Quick 3D can give a body a velocity but
has no way to read one. The world keeps the place and rotation of every
kept dynamic body at the end of the last two frames of its physics world
and divides the difference by the frame's time step. For a body in free
flight that is its velocity: the test `loader_world3d_reload` found every
ball within 0.01 % of its speed after a reload. A body that hit something
in the last frame comes back with the average of that frame.

**`Clayground.restoring`** is true from the moment the state comes back
until the physics world has simulated the frame after the restore - the
one in which the contacts of the restored bodies begin again. While the
clock is paused that is not before the pause is lifted.

### What a 3D world does not keep

- **The run to the frame.** The 3D physics world cannot be stepped frame by
  frame and runs in real time, so a run after a restore is not the same to
  the frame as the run that was never interrupted.
- **A character controller's fall speed.** It falls from rest after the
  reload; the `movement` it walks with is the game's, from its code.
- **Sleep and contacts in progress**, as in a 2D world.
- **Joints**, which are made again from their code.
- **Bodies nested in other nodes**, and anything outside `root`.
- **A camera that follows an object.** It comes back with the object it
  follows; the free camera is kept, as the next section says.

## A 3D scene keeps its camera

In a 3D scene the view is most of the situation, so these cameras look
where they looked after a reload, an edit of the file and a restart:

| Camera | Kept | Switched off by |
|---|---|---|
| The free camera of a `ClayWorld3d` - no `observedObject` | its `position` and `eulerRotation`, in the world's own part | `keepCameraState: false` on the world |
| An `OrbitCamera3D` with a `stateName` | its `pivot`, `yaw`, `pitch` and `distance` | leaving `stateName` empty, the default |
| A `ClayWorld3d` camera that follows an object | nothing: it comes back with the object | - |
| Any other camera | nothing, unless a part of your own keeps it | - |

**A world's free camera** is kept by the world's part (`stateName`, `world`
by default), also when the code places the camera when it is completed:
the state comes back after that. A world whose camera should start where
the code puts it after every reload says so:

```qml
ClayWorld3d {
    components: new Map()
    keepCameraState: false
}
```

**An orbit rig** keeps nothing unless it is given a name for its part; give
each rig of a scene its own:

```qml
View3D {
    camera: rig.camera
    OrbitCamera3D { id: rig; stateName: "orbit"; distance: 60 }
}
```

It keeps the pose it was going to, so a rig caught in a glide comes back
where the glide ends, and it is there at once, without gliding to it. A
Lab keeps its rigs through its own view state and needs no name.

**Any other camera** - a `PerspectiveCamera` of your own - is kept by a
part of your own. A `vector3d` is not plain data, so `save` turns the
camera's `position` and `eulerRotation` into numbers and `load` turns them
back; that way the camera also survives a restart:

```qml
View3D {
    camera: persp
    PerspectiveCamera { id: persp; position: Qt.vector3d(0, 0, 300) }
}

SceneState {
    name: "camera"
    save: () => {
        const p = persp.position, r = persp.eulerRotation;
        return { position: [p.x, p.y, p.z], eulerRotation: [r.x, r.y, r.z] };
    }
    load: (s) => {
        persp.position = Qt.vector3d(s.position[0], s.position[1], s.position[2]);
        persp.eulerRotation = Qt.vector3d(s.eulerRotation[0], s.eulerRotation[1],
                                          s.eulerRotation[2]);
    }
}
```

To switch such a camera off, leave its part out. The neoncity example keeps
its fly camera this way, and its display toggles in a second part with a
`target` and `properties`. A reload with `fresh` starts every camera where
its code puts it.

## How it comes back

Before a reload, the loader asks the outgoing scene for its state, and once
the new scene is up it hands that state back:

- If the sandbox root defines `viewState()` and `applyViewState(s)`, those
  two decide alone, as before. Such a root carries the declared parts too
  by putting `Clayground.captureState()` into what `viewState()` returns
  and passing it to `Clayground.applyState()` in `applyViewState()`. A Lab
  is such a root, and `Lab.viewState()` does this for it (under
  `sceneState`), so a part declared in a lab scene comes back. A part such
  a root leaves out starts fresh after every reload, and the loader names
  it in its log once.
- Otherwise the loader takes the parts through `Clayground.captureState()`
  and hands them back through `Clayground.applyState()`. That includes a
  root with only one of the two functions: half of the pair carries
  nothing of its own, and the loader says so in its log on every reload.

The rest is the same for both, and the [Inspector
manual]({{ site.baseurl }}/docs/manual/inspector/#view-state-preservation)
has the details: the state is saved to `.clay/inspect/view-state.json`
every 2 s and before every reload, so a crash or a plugin rebuild of the
Dojo comes back to it too (`--restore-view`); `state.json` says
`"viewRestore": "restored"` once it is back; an agent reads it in a
`snapshot` response under `viewState`.

## Starting fresh

To get the sandbox exactly as its code declares it, ask the loader for a
fresh reload:

```json
{"action": "reload", "fresh": true}
```

It neither captures the outgoing state nor applies one it still holds, and
it deletes the saved file. The next plain reload keeps state again. In the
Dojo, restarting it without `--restore-view` starts fresh as well.

## What is not kept yet

- Running animations, timers, sound and a network session start over.
- Qt Quick 3D Physics bodies outside a `ClayWorld3d`, and what a 3D world
  does not keep, as listed under [A 3D world keeps its
  entities](#what-a-3d-world-does-not-keep).

## Try it

```bash
./build/bin/claydojo --sbx tools/loader/tests/reload/scenestate/Sandbox.qml
```

Click the arena a few times: each click spawns an enemy and costs the player
health. Save `Sandbox.qml` and everything is still there. The test
`loader_scene_state_reload` drives the same sandbox through a reload, an
edit of the file, a restart and a fresh reload.

```bash
./build/bin/claydojo --sbx tools/loader/tests/reload/world2d/Sandbox.qml
./build/bin/claydojo --sbx tools/loader/tests/reload/world2d/map/Sandbox.qml
```

The first is a world declared in QML: click to spawn a crate, save the file,
and every crate carries on from where it was, at its speed. The second loads
the same arena from an SVG map; click to set the crates moving. The test
`loader_world2d_reload` checks both after a reload and an edit of the file:
every crate within 1 pixel and at its velocity, `Clayground.restoring` true
until the first step.

```bash
./build/bin/claydojo --sbx tools/loader/tests/reload/world2dkeys/Sandbox.qml
```

A world whose enemies are all named `"enemy"`, kept by `stateKey`, and a
grey decoy with `keepState: false`: after a save every enemy carries on and
the decoy starts over. The test `loader_world2d_keys` checks that, and that
the state of a crate the game does not create again is dropped after a
second: one spawned later under its key starts at its own place.

```bash
./build/bin/claydojo --sbx tools/loader/tests/reload/world3d/Sandbox.qml
./build/bin/claydojo --sbx tools/loader/tests/reload/world3d/map/Sandbox.qml
```

Two 3D worlds without gravity, one declared in QML and one loaded from an
SVG map: click to set the balls flying, the lift and the hero moving and the
grey wall shifted, save the file, and every ball flies on from where it was
at its speed, while the wall stands where the code puts it. The test
`loader_world3d_reload` checks both after a reload and an edit of the file:
every named moving entity within 1 cm and 1 degree, every ball within 5 % of
its speed.

```bash
./build/bin/claydojo --sbx tools/loader/tests/reload/camera3d/Sandbox.qml
```

Five cameras side by side: a world's free camera, a world with
`keepCameraState: false`, an orbit rig with a `stateName`, one without, and
a `PerspectiveCamera` kept by the part above. Click to move them all, save
the file, and the three kept ones look where they looked while the other two
start over. The test `loader_camera3d_reload` checks that after a reload, an
edit of the file and a restart, every kept camera within 1 cm and 1 degree,
and that a fresh reload starts them all where their code puts them. The
test `loader_neoncity_reload` does the same for the neoncity example's
camera and toggles.
