---
layout: docs
title: VR Movement
permalink: /docs/manual/vr-movement/
---

Qt's VR module puts a scene into a headset and reports where the head and the
controllers are, but it has no code that moves the person through the scene.
`Locomotion3D` (from `Clayground.Canvas3D`) is that code: teleport, turning
and walking by stick. It knows nothing about VR. It moves one node from plain
stick and head values, so the same code runs in a headset, on the desktop
with a keyboard or a gamepad, and in a test that feeds made-up values.

## The viewer is a room that moves

A VR viewer is two nodes: the *origin*, which stands for the person's room,
and the camera inside it, which the headset moves as the person walks around
the room. `Locomotion3D` moves and turns the origin and never touches the
camera. On the desktop the origin is a plain `Node` with a camera in it:

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.GameController

Item {
    GameController {
        id: pad
        layout: "full"
        focus: true
        Component.onCompleted: selectKeyboard({
            axisX: [Qt.Key_A, Qt.Key_D], axisY: [Qt.Key_S, Qt.Key_W],
            axisRightX: [Qt.Key_Q, Qt.Key_E], buttonA: Qt.Key_Space })
    }

    View3D {
        id: view
        anchors.fill: parent
        camera: head

        Node {
            id: room                         // the origin: this is what moves
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
            }
        }

        Locomotion3D {
            id: walker
            origin: room
            view: view                       // walls and ground via rayPick
            moveStick: Qt.vector2d(pad.axisX, pad.axisY)
            turnStick: pad.axisRightX
            teleportAiming: pad.buttonAPressed
        }

        Model {                              // the floor
            source: "#Rectangle"
            eulerRotation.x: -90
            scale: Qt.vector3d(10, 10, 1)
            pickable: true
            materials: PrincipledMaterial {}
        }
    }

    Rectangle {                              // the teleport fade
        anchors.fill: parent
        color: "black"
        opacity: walker.fade
    }
}
```

In a headset the origin is Qt's `XrOrigin`, `headPosition` and `headRotation`
are bound to the tracked camera's `position` and `rotation`, `handPosition`
and `handRotation` to the aiming controller's, and the sticks to the
controllers' thumbsticks.

The origin's parent and the `Locomotion3D` itself must not be rotated or
scaled against the scene: put both under the scene root. One unit is one
centimetre by default, as in Qt's VR module; `unitsPerMeter` changes that,
and every length the type takes in metres follows it.

## The inputs

| Property | What it is |
|---|---|
| `moveStick` | walking stick, `x` to the right and `y` forward, each in -1 to 1 |
| `turnStick` | turning stick, sideways only, positive turns right |
| `teleportAiming` | true while aiming; going false jumps to a valid target |
| `headPosition`, `headRotation` | the head inside the room (origin space); identity looks down -Z |
| `handPosition`, `handRotation` | the aiming hand inside the room; they default to the head's values |

## Stick walking

The viewer walks at `walkSpeed`, 1.4 m/s by default, in the direction the hand
points (`steering: "hand"`, the default) or the head looks
(`steering: "head"`), only ever along the ground. Walking starts at full
speed in the first frame and stops in the frame the stick is let go; it does
not speed up with the stick unless `speedByStick` is set. Looking up or down
does not tilt the walk, so the eyes stay at the same height. A stick value
whose length is at most `deadZone` (0.15) counts as released.

Walls stop the walk softly: the head stops `bodyRadius` (0.25 m) before a
wall, and a walk at a wall at an angle carries on along it rather than
sticking to it. The wall is found with one ray at head height in the walking
direction and two to the sides, so an obstacle lower than the head does not
stop the walk.

## Turning

By default the viewer turns in steps: pushing the turn stick past 0.6 turns
by `turnStep` degrees, 45 by default (30 and 90 are the other usual
choices), and the stick has to come back under 0.3 before it turns again.
With `turnMode: "smooth"` the viewer turns at `smoothTurnSpeed`, 90 degrees
per second, as long as the stick is held.

A turn pivots around the head, not around the room's centre: the person
stays where they stand and only the view turns.

## Teleport

While `teleportAiming` is true, an arc is cast from the aiming hand and a
landing marker shows where it meets the ground. The target is valid only on
ground facing up, at most `maxSlope` (25 degrees) from level, and within
`teleportRange` (10 m); the arc is green over valid ground and red where no
teleport is possible. When `teleportAiming` goes false over a valid target,
the view fades out over `fadeMs` (150 ms), the viewer jumps, and the view
fades back in over the same time. `fade` goes from 0 to 1 and back, for an
overlay to follow; with `fadeMs: 0` the jump happens without a fade.

The jump puts the *head* on the marker, not the room's centre, and keeps the
direction the viewer faces. `teleportTo(point)` does the same jump from code,
without checking the point.

## Real walking in the room

Where the head is inside the room is an input, so a person who walks around
the room is respected by every movement: walls are measured from the head,
turns pivot around the head, and a teleport puts the head on the marker. On
the desktop the head stays where `headPosition` puts it.

## Seated use

With `seated: true` the room is raised by `seatedLift` metres (0.4 by
default), so a person sitting down sees from a standing height.
`calibrateSeated()` sets `seatedLift` from where the head is now, so that it
comes to `standingEyeHeight` (1.6 m). The lift is kept through walking,
turning and teleporting, and removed again when `seated` goes false.

While seated, the origin's `position` holds the ground position plus the
lift. A write to it is taken as it is, so code that moves the viewer
relative to where it is - a moving platform, a knockback,
`room.position = room.position.plus(d)` - keeps the lift.

To place the viewer by an absolute position - a spawn point, a respawn, a
loaded save - call `placeRoom(position)` with `y` at the ground, or
`teleportTo(point)` to put the head there. For a save, read
`groundPosition()`: the origin's position with the lift taken out. Both
leave the lift to `Locomotion3D`, so that code never needs to know whether
the person sits:

```qml
// save
const saved = walker.groundPosition()
// restore, seated or not
walker.placeRoom(saved)
```

A room that stops being the `origin` is put back on its ground.

## Walls and ground

Every question about walls and ground is one ray. With `view` set, the rays
go to `View3D.rayPick`, so the floor, the walls and whatever can be landed on
must have `pickable: true`. For anything else - a physics world, a voxel map,
a test - give `castRay` a function `(from, direction, length)` that returns
`{hit, distance, position, normal}` in scene space. With neither, nothing
stops the walk and no teleport target is valid.

## Testing without a headset

Frames drive the type through a `FrameAnimation` while `running` is true. A
test sets `running: false`, sets stick, head and hand values, and calls
`step(seconds)` itself, so every result is exact:

```qml
Locomotion3D {
    id: walker
    origin: room
    running: false
    castRay: myRoom.cast
}

// in a TestCase
walker.moveStick = Qt.vector2d(0, 1)
for (let i = 0; i < 60; ++i) walker.step(1 / 60)
compare(room.position.z, -140)       // one second at 1.4 m/s
```

The type's own tests are `plugins/clay_canvas3d/tests/tst_locomotion.qml`;
`ctest --preset default -R canvas3d_qml` runs them.

## Trying it on the desktop

The locomotion example walks a small room with the keyboard or a gamepad:

```bash
./build/bin/claydojo --sbx examples/locomotion/Sandbox.qml
```

W A S D (left stick) walk, Q and E (right stick sideways) turn, Space (A, or
the right stick pushed forward) aims, and letting go teleports. T switches
between step and smooth turning, G changes the step, C sits down and V
switches seated use on and off. The room has a platform you can teleport
onto and a ramp too steep to land on.
