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
with a keyboard or a gamepad, and in a test that feeds made-up values. [VR](../vr/)
is the page to start from if you are new to it.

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
controllers' thumbsticks. `XrScene` from [`Clayground.Xr`](../../plugins/xr/)
is that wiring, ready made: put the scene inside it.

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
sticking to it. Walls are looked for at head height and just above
`stepHeight`, so a table or a platform lower than the eyes stops the walk too.

## Up and down

The room stands on the ground under the head, so the eyes keep their height
above it on a ramp and on a platform. That holds for the stick and for real
walking: when you really walk onto the ramp, the scene lifts you.

- The stick walks up and down slopes of up to `maxSlope` (25 degrees) and
  steps of up to `stepHeight` (0.3 m).
- Anything steeper or higher stops it, as a wall does.
- An edge deeper than `stepHeight` stops it too, and the walk carries on
  beside it: the stick never lets you fall. To get down, teleport or take the
  ramp.
- Real walking is never stopped. Over a deep edge the room keeps its height
  until you come back or teleport.

A scene without pickable ground is walked at a constant height, and
`followGround: false` switches all of this off.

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

## Narrowing the view while moving

Being moved without walking - by stick, smoothly - is what makes people
sick in VR, and covering the edge of the view while it happens is the best
studied way to prevent it; most people do not notice it.
`ComfortVignette3D` does that. It is a dark shell around the eye with a hole
in the middle, fixed to the camera, so it goes inside the camera node:

```qml
Node {
    id: room
    PerspectiveCamera {
        id: head
        position: walker.headPosition
        rotation: walker.headRotation
        ComfortVignette3D { locomotion: walker }
    }
}
```

At rest the hole is wider than the view and nothing is covered. While a
stick walk or a smooth turn moves the viewer, the hole shrinks by how fast
it moves: at `fullSpeed` (1.4 m/s, the walking speed) or `fullTurnRate`
(90 degrees per second, the smooth turn) it is as narrow as `strength`
allows, below that it narrows in proportion, and the faster of walking and
turning counts. Real walking in the room, step turns and teleports are not
narrowed; a walk that a wall stops is not either, because nothing moves.
The hole closes within `closeMs` (100 ms) and, once the movement stops,
opens again within `openMs` (300 ms).

| `strength` | the hole at full speed |
|---|---|
| `"off"` | never narrowed |
| `"low"` | 55 degrees off the centre of the view |
| `"medium"` | 45 degrees (the default) |
| `"high"` | 35 degrees |

The angle is where the edge is half covered; the edge goes from clear to
covered over `feather` (10 degrees). The hole is measured as an angle, so
it covers the same part of what the eye sees on any screen: a desktop
window with a 70 degree view shows only its corners and sides at medium
strength, a headset's wider view shows more.

`look: "grid"` draws a faint grid in place of black. The grid stands still
in the room the person stands in - the `origin` of the `Locomotion3D` -
so walking and turning by stick do not move it, and the edge of the view
shows something that agrees with what the body feels. `restFrame` names
another node to hold it still in.

The vignette reads `speed` and `turnRate` from the `Locomotion3D`: how fast
the last step walked and turned the viewer, in metres and degrees per
second. Without a `Locomotion3D`, bind its `speed` and `turnRate` to your
own movement.

The cover is drawn in front of everything in the scene, also a wall nearer
to the eye than the shell - one the viewer slides along at `bodyRadius`, for
example - so the shell's `radius` only says where the sphere sits. The shell
may save some drawing work behind it, but nothing should rely on that.
Whether it looks right with two eyes in a headset is not checked yet.

`XrScene` offers a third way beside black and the grid: the person stands
still and watches the walk on a flat screen; see
["Walking on a still screen"](../../plugins/xr/#walking-on-a-still-screen).

`fade` covers the whole view, for the teleport: a window can lay a black
rectangle over the scene, a headset cannot. Bind it to the `Locomotion3D`'s
`fade` there and leave the rectangle out.

To test it, set `running: false` on both types and step them together:

```qml
walker.moveStick = Qt.vector2d(0, 1)
for (let i = 0; i < 30; ++i) { walker.step(1 / 60); vignette.step(1 / 60) }
fuzzyCompare(vignette.holeAngle, 45, 1e-3)   // medium, at walking speed
```

`plugins/clay_canvas3d/tests/tst_comfortvignette.qml` checks the timing and
the speeds; `tst_comfortvignette_render.cpp` renders a frame and measures the
hole in pixels at rest, at walking speed and during a smooth turn.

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

`placeHead(point, yaw)` puts the head over a point, looking in a direction,
wherever the person stands in the real room. A headset app starts with it:
the person rarely stands in the middle of the room, looking ahead.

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

A menu that opens while a teleport is aimed calls `cancelTeleport()`: the arc
goes and letting go does not jump. Setting `running` to false does the same.

## Letting the person choose

What makes one person sick another does not notice. `ComfortSettings` from
[`Clayground.Xr`](../../plugins/xr/) stores how a person wants to be moved and
has three presets for it; `ComfortPanel` shows and changes them. `XrScene`
has both and needs nothing more. A viewer of your own binds the settings:

```qml
ComfortSettings { id: comfort }

Locomotion3D {
    // ...
    moveStick: comfort.movement === "teleport" ? Qt.vector2d(0, 0) : leftStick
    teleportAiming: comfort.movement !== "stick" && aimButton.pressed
    steering: comfort.steering
    turnMode: comfort.turning
    turnStep: comfort.turnAngle
    speedByStick: comfort.speedByStick
    seated: comfort.seated
    seatedLift: comfort.seatedLift
}
ComfortVignette3D {
    // ...
    strength: comfort.narrowing
    // "monitor", the still screen, is XrScene's alone
    look: comfort.narrowingLook === "black" ? "black" : "grid"
}
```

`examples/xr-room/Sandbox.qml` does this in a window, with the panel on M.

## Trying it on the desktop

The locomotion example walks a small room with the keyboard or a gamepad:

```bash
./build/bin/claydojo --sbx examples/locomotion/Sandbox.qml
```

W A S D (left stick) walk, Q and E (right stick sideways) turn, Space (A, or
the right stick pushed forward) aims, and letting go teleports. T switches
between step and smooth turning, G changes the step, C sits down and V
switches seated use on and off. N changes how much the view is narrowed
while moving, and L switches between black and the grid. The room has a
platform too high to walk onto that you can teleport to, and a ramp too steep
to walk or land on.

`examples/xr-room` is the room to walk in a headset, with a ramp the stick
gets up and a few loose boxes. It opens in a window as well, and with `--xr`
in Meta's simulator; [VR Setup on a Mac](../vr-quest-setup/) says how to build
it for the Quest.
