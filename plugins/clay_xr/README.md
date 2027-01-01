# Clay XR Plugin

The Clay XR plugin shows a 3D scene in a VR headset and moves the viewer
through it with the headset's controllers. The first headset it is made for is
the Meta Quest 3.

It is built only when Qt has its VR module, Qt Quick 3D Xr, which Qt still
calls a preview. Nothing else in Clayground depends on it, so a build without
that module is the same as before. An app that uses it needs Qt Quick 3D,
which is under the GPL.

> **Status.** The scene, the start position, the movement and the comfort
> settings were tried on a Quest 3. Where the settings stand in front of the
> person and the choice of the height have changed since then, and nobody has
> seen those changes in a headset yet.

## Getting Started

```qml
import Clayground.Xr
```

## Core Components

- **XrScene** - Shows the scene inside it in the headset, one unit a
  centimetre, and brings the movement with it: real walking, stick walking
  with the edge of the view covered, step turns and teleport.
- **ComfortSettings** - How the person wants to be moved, with three presets,
  kept across a restart. `XrScene` has one as `comfort`.
- **ComfortPanel** - The page that shows and changes them. `XrScene` brings it
  up on the first start and with the menu button.
- **XrStage** - An `XrScene` for tools that exchange the scene while the person
  stays where they are; the Dojo with `--xr` uses it. An app needs `XrScene`.
- **LaserPointer** - The beam a person points with and what it meets. `XrScene`
  has one as `laser`, switched with the grip.
- **SceneNotes** - The notes a person leaves at places in the scene, kept in a
  file. `XrScene` has one as `notes`, which does nothing until the scene has a
  name.
- **The sign for speech** - While a `SpeechRecorder` of `Clayground.Sound`
  records, `XrScene` shows a red dot and "Recording" at the lower edge of the
  view, by itself. When a `SpeechPlayer` plays with the headset's volume at 0, a
  line there says that nothing is heard; `tellsVolume: true` says it without a
  voice, too.
- **XrSticks** - Turns the two sticks into walking, turning and aiming, so
  that one push of the right stick means one thing. `XrScene` has one.

## Usage Examples

### A scene for headset and window

The scene is one file with a plain `Node` as its root. It names no view and no
camera:

```qml
// Room.qml
import QtQuick3D
import Clayground.Canvas3D

Node {
    DirectionalLight {
        eulerRotation: Qt.vector3d(-60, -30, 0)
        castsShadow: true
        shadowMapQuality: Light.ShadowMapQualityHigh
        shadowMapFar: 1200              // no larger than the scene
        lockShadowmapTexels: true       // edges stay still while the head moves
    }
    Box3D { y: -20; width: 800; height: 20; depth: 800; pickable: true }
}
```

The headset shows it like this:

```qml
import Clayground.Xr

XrScene {
    startPosition: Qt.vector3d(0, 0, 250)
    Room {}
}
```

and a `View3D { Room {} }` shows the same file in a window.
`examples/xr-room` does both.

### The default movement

| Input | What it does |
|---|---|
| walking in the real room | moves you one to one |
| left stick | walks at 1 m/s where the right controller points |
| right stick sideways | turns by 45 degrees |
| right stick forward | aims a teleport; letting go jumps |
| menu button, left controller | opens and closes the comfort settings |
| grip, either controller | switches that hand's laser pointer on and off |

While the stick walks, the edge of the view is covered by a grid that stands
still, as far in as `ComfortVignette3D` goes. What `Locomotion3D` and
`ComfortVignette3D` offer beyond that is on the manual page
[VR Movement](/docs/manual/vr-movement/); `XrScene` has them as `locomotion`
and `vignette`.

### Comfort settings

People differ in what makes them sick, so how they are moved is theirs to
choose. On the first start `XrScene` asks, once, and the menu button on the
left controller brings up every setting later. Point with either controller -
its ray shows where - and pull the trigger half way to click. The sticks do nothing while
the panel is open. The choices are stored and hold on the next start.

| Preset | Moving | Turning | Speed | Edge of the view |
|---|---|---|---|---|
| Comfortable | teleport only | steps | - | nothing to cover |
| Default | stick and teleport | steps | fixed | covered, `high` |
| Advanced | stick and teleport | smooth | by stick | covered, may be off |

Besides the preset there are the angle of one step (30, 45 or 90 degrees),
black or a still grid for the covered edge or a still screen in its place,
walking where the hand points or where the head looks, the main hand, and the
height. *As I am*, the default, has the scene's ground where the real floor is,
standing or sitting. *Raised* lets a person look from higher up; picking it
while sitting measures how far to a standing height, and minus and plus change
it.

An app sets what a person starts with; what the person chose wins over it:

```qml
XrScene {
    comfort.turnAngle: 30
    locomotion.walkSpeed: 1.4
    Room {}
}
```

Setting such a value on `locomotion` or `vignette` instead - `turnStep`, say -
takes the choice away from the person. `askAtFirstStart: false` leaves the
question out, and `openSettings()` shows the panel from an app's own menu.

### Walking on a still screen

The third choice for *Cover with* is *Monitor*. While the stick walks, you stay
where you are: a monitor a metre ahead shows the walk, and the room around it
stands still and goes darker. When you let the stick go, you stand where the
walk ended.

- Teleport, turns and walking for real work as before. A turn made during the
  walk turns the picture, and you afterwards. A smooth turn while you stand
  still has the still grid.
- A real step during the walk counts, but ends at a wall: you cannot see the
  walls of the place you are walking through.
- Things fixed to the controllers are not on the picture.
- *Cover the edge* set to *Off* switches the screen off, too.
- It needs Qt 6.11. With Qt 6.10 the panel does not offer it, and a stored
  *Monitor* is the still grid.

`monitorWidth` and `monitorDistance` set the screen's size and place, 120 and
100 scene units. While `monitorShown` is true, `locomotion.headScenePosition()`
is where the person is in the scene; `head` is still where the walk began. An
app that puts something on the screen finds it with `monitorScreen` and
`monitorCamera`; `examples/xr-room/CourseArrow.qml` does.

The scene is drawn a third time for the screen, its shadows included. In a
window with as many pixels as two eyes, on a Mac with an M5 Max, the room of
`examples/xr-room` took 1.64 ms of GPU time a frame with the screen and 1.18 ms
with the grid. It has not been measured on a Quest yet. With another look
nothing is drawn for it.

### A laser pointer

A press of the grip gives that hand a beam that ends in a dot on what it meets.
What it meets is there to read, and `moved()` says when it has changed:

```qml
XrScene {
    id: scene
    laser.onMoved: {
        const l = scene.laser;
        if (l.hit) console.log(l.hand, "points at", l.object, "at", l.position, "facing", l.normal);
    }
    Room {}
}
```

| Property of `laser` | What it is |
|---|---|
| `on`, `hand` | whether it is switched on, and for `"left"` or `"right"`; both can be set |
| `button` | `"grip"`, `"stick"` for pressing a stick in, or `"none"` |
| `color` | of the beam and the dot |
| `shown` | there is a beam: not while the settings are open or the controller is not tracked |
| `hit` | it meets something |
| `position`, `normal` | the place in the scene, and the way the surface faces there |
| `object`, `item` | the model or the Qt Quick item it meets |
| `part` | The part of a CAD file it meets, with its `name`, `layer` and `attributes`, or null |
| `showsNames` | Whether that name is written beside the dot, `true` by default |

- It starts switched off and is not stored. `laser.on: true` starts with it.
- An app that uses the grip itself sets `laser.button: "none"` and calls
  `laser.toggle("right")` from a button of its choice.
- The trigger is not used, so an app can act on it with an `XrInputAction` of its
  own. While `pointing` is true, the trigger clicks as always. Create such an
  action once and keep it: in Qt 6.11.1 one that is destroyed switches off every
  other one on the same button, `XrScene`'s included.
- While the still screen shows a walk and the beam is on it, `position` is the
  place the picture shows under the dot, not a place on the screen.
- It costs one `rayPick` a frame while it is on. That took 0.11 ms with 2000
  pickable models and 0.29 ms with 5000, in a window on a Mac with an M5 Max. It
  has not been measured on a Quest yet.

### Notes in the scene

One line gives the person a note mode:

```qml
XrScene {
    notes.scene: "hall"
    Hall {}
}
```

The comfort settings then have a button *Take notes*. While the mode is on, a
beam comes from the hand, and a pull of the trigger leaves a note where it points
or opens the note it points at. How that goes for the person is on the manual page
[VR](/docs/manual/vr/#leaving-notes-in-a-scene).

| Property of `notes` | What it is |
|---|---|
| `scene` | the name of the scene; empty, the default, for an app without notes |
| `on` | whether the mode is on; not stored, and an app may set it |
| `phrases` | the short texts to pick instead of typing |
| `color` | of the marks, and of the beam while the mode is on |
| `count`, `file` | how many notes there are, and where they are kept |
| `error` | why they cannot be kept, empty while they can |

`add()`, `change()`, `remove()`, `removeAll()`, `note()` and `ids()` do from code
what the person does, and `changed()` tells when something did.

- **The name is all that tells two scenes apart.** An app with several scenes
  gives each its own; a scene keeps its notes while it keeps its name. Two
  names that differ in capitals only can be one file.
- **A note belongs to a place, not to a thing.** When the thing moves or goes, the
  note stays where it was left. It keeps the thing's `objectName`, or that of the
  nearest node around it that has one, and shows it when it is opened.
- **While the mode is off** nothing of it is drawn, and the controllers do what
  they do without it.
- **While it is on** the trigger belongs to it, except when `pointing` is true.
  An app that uses the trigger itself looks at `notes.active` first.
- **Only what is `pickable` can be noted**, as with the laser pointer. Marks and
  texts are met by no other ray: nobody stands on a note, and no note hides a wall.

**The file** is JSON, one for each scene, written after every change. A write that
fails or is cut off leaves the last one whole.

```json
{
  "format": 1,
  "scene": "hall",
  "notes": [
    {
      "id": 1,
      "text": "too low",
      "position": [120, 185.5, -300],
      "normal": [0, 0, 1],
      "object": "crane",
      "written": "2026-12-26T14:03:00.000Z"
    }
  ]
}
```

A note left in a [session](/docs/manual/session/#leaving-notes-for-each-other) of the
Dojo also has the name of who left it in `by`, and in `changedBy` who changed it last.

On a Quest it is in `Android/data/<app id>/files/notes` on the shared storage,
from where `quest-run <app> --notes` fetches it, from a release build too. Removing
the app removes it. Elsewhere it is in the folder `notes` of the app's data, and
`notes.folder` names another one.

**What it costs.** The marks are drawn in groups of 25, a draw call each. With 200
notes, on a Mac with an M5 Max, finding the note on the beam took 0.06 ms a frame, and
drawing the marks with 12 texts 0.05 ms of the processor and 0.04 ms of the GPU, in a
window of 3024 x 1680 pixels, when all of them were still one call. With 500 notes, one
more took 4 to 5 ms, once, and opening and closing the page for a new one 0.2 ms. It has
not been measured on a Quest yet.

### A panel of your own

Any Qt Quick item in the scene can be used with the controller's ray and
trigger while `pointing` is true, and `placeInFront()` puts a node ahead of
the viewer, where all of a panel of 90 x 90 units can be seen: in front of a
wall or a table, or higher or to the side. An instanced model, such as a
`DynamicVoxelMap`, keeps a panel away only when it is `pickable: true`; otherwise put
a pickable model in its place, which is met without being drawn when it has no material. The
same holds for the comfort settings and the notes. While the comfort settings are
open such a node waits, and only the settings can be used:

```qml
XrScene {
    id: scene
    pointing: board.visible
    Node {
        id: board
        visible: false
        function show() { scene.placeInFront(board, 110); visible = true; }
        Node {
            scale: Qt.vector3d(0.1, 0.1, 0.1)     // a pixel is a millimetre
            Rectangle {
                x: -width / 2; y: -height / 2
                width: 600; height: 300
                MouseArea { anchors.fill: parent; onClicked: board.visible = false }
            }
        }
    }
}
```

### Lines and labels

`LineBatch3D` and `LabelBatch3D` need the size of the picture in pixels:

```qml
XrScene {
    id: scene
    LineBatch3D {
        viewportSize: Qt.vector2d(scene.eyePixelSize.width, scene.eyePixelSize.height)
    }
}
```

### Colours of a shader of your own

An unshaded `CustomMaterial` writes its colour as it is shown on a Quest, as in a
window: as sRGB. Meta's simulator on a Mac makes it lighter once more, as Qt draws
into its picture in another way there. `scene.encodesColors` is true where that
happens, and your shader should write linear colours then. Qt's own materials do
not ask: they look right on a Quest and pale in the simulator.

## Good to know

- **Ground and walls** answer the viewer's rays only with `pickable: true`.
- **The start.** Wherever you stand in the real room, the scene is placed so
  that you begin over `startPosition`, looking along `startYaw`.
  `recenter()` puts you back there.
- **The real room's edge** is the headset's business: nothing here switches
  its boundary off, and a virtual wall never holds you back when you walk for
  real.
- **Shadows** need the three settings above. With Qt's defaults their edges
  crawl whenever the head moves.
- **Physics.** One unit is a centimetre, so a physics world needs a gravity of
  981. `ClayWorld3d` sets 9.81 and has a window of its own; it cannot be shown
  in a headset yet.
- **No headset.** `error` says why nothing is shown and `initializeFailed` is
  emitted; the app runs on.
- **On a Mac** the app keeps macOS from slowing it down while no window of its
  own is in front.

## Building for the Quest

An app that adds `QUEST` to its `clay_app()` call builds as a Quest app, and
`tools/quest-run/quest-run <app>` builds it, installs it on the headset, starts
it and shows its log. The manual page
[VR Setup on a Mac](/docs/manual/vr-quest-setup/) has both.
