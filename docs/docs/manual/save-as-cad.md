---
layout: docs
title: Saving a Scene as a CAD File
permalink: /docs/manual/save-as-cad/
---

What you built in a 3D scene can be saved as a CAD file, for somebody who works
with a CAD program. They open it there and find the same parts, with the same
names, sizes and colours. This page says how to save a scene, what becomes of
it, and what is left out. For the other direction, see
[CAD Files](../cad-files/).

Clayground writes DXF, which CAD programs open. The Dojo can write a DWG as
well, with [a converter you name](#a-dwg-from-the-dojo).

## In the Dojo

Press `Ctrl+E` (`Cmd+E` on a Mac), and say where the file goes. The Dojo says
how many parts are in it and how large it is, and the log (`Ctrl+L`) lists what is not. The sandbox
itself needs nothing for this, only a `View3D`.

A script or an agent does the same through the
[inspector](../inspector/#savecad--the-scene-as-a-cad-file):

```json
{"id": "1", "action": "saveCad", "file": "/Users/me/house.dxf", "part": "House", "layer": "Walls"}
```

A Dojo that has [joined somebody else's session](../session/) does not save
their scene, and neither does the scene itself there. Whoever shares it can.

## In an app

One call writes a `View3D`, or one Node with everything in it:

```qml
import QtCore
import QtQuick.Controls
import Clayground.Cad3d

Button {
    text: "Save as CAD file"
    onClicked: {
        const folder = StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        const saved = CadWriter.save(view, folder + "/house.dxf", { replace: true })
        if (!saved.ok)
            console.warn(saved.error)
    }
}
```

The file needs its whole path and ends in `.dxf`. The third argument is
optional:

| Option | |
|---|---|
| `replace` | `true` replaces a file that is there already. Without it such a file is kept, and `error` says so |
| `unit` | the unit of the file: `"metres"` by default, or `"millimetres"`, `"centimetres"`, `"inches"`, `"feet"` |
| `metersPerWorldUnit` | how long one unit of your scene is, when [the scene does not say so itself](#the-right-size) |
| `layer` | the layer of everything that names none, `"0"` by default |
| `textHeight` | how high a capital letter is, in units of the scene, of a label that has a size on the screen only. By default 1 % of the size of everything |

`saveCad` of the inspector takes the same options. An option with a typo in it
is refused, and nothing is written.

The call returns an object:

| | |
|---|---|
| `ok`, `error` | whether the file was written, and why not |
| `file` | its path |
| `parts`, `triangles` | how many a reader finds in it |
| `size` | how large all of it is, in metres and with z up |
| `notWritten` | what is in the scene and not in the file: a list of `name`, `type`, `why` and `count` |

## What becomes a part

- **Each object is a named part** (a block, in the words of CAD programs). It
  goes by its `objectName`. Without one it goes by its type, such as `Box3D` or
  your own `Tree`, and a plain `Model` by its mesh, such as `Cube`.
- **A Node with a name holds its children.** A `Node` called "House" is a part
  with the walls in it. A `Node` without a name only moves them.
- **The same thing many times is written once** and placed many times, also in
  other colours and scales. A hundred equal posts are one shape and a
  hundred places. Instances of a `Model` are parts inside its own.
- **You choose the layer** where the object is made. It holds for everything in
  it that names none of its own:

```qml
import Clayground.Canvas3D
import Clayground.Cad3d

Box3D {
    objectName: "North wall"
    CadPart.layer: "Walls"
}
```

A layer that a [`CadView3D`](../cad-files/#layers) has hidden is switched off in
the file. What you put on a layer of the same name stays visible: it gets one of
its own, `Pumps (2)`.

A CAD program allows each name once, and some characters not at all. The second
"Wall" of another shape is called `Wall (2)` there, and `Door A/B` becomes
`Door A_B`. Clayground reads the names as you gave them, up to 250 letters.

## The right size

A unit of the scene is a metre, unless the scene says something else. One that
you walk through with `Locomotion3D` or [`XrScene`](../vr/) does: its
`unitsPerMeter` is 100, so a unit is a centimetre. Any other scene says it with
a property of that name on one of its Nodes:

```qml
View3D {
    Node { property real unitsPerMeter: 100 }   // it counts in centimetres
}
```

The Dojo tells the size in metres when it has saved a scene, and `size` does
after a call, so a house of 800 m stands out.

## What is written

| In the scene | In the file |
|---|---|
| `Box3D`, `Poly3D`, `Limb3D`, voxel maps | meshes |
| Qt's own `Model`: its shapes such as `#Cylinder`, `.mesh` files, any geometry of triangles | meshes; each material in its colour |
| `Line3D`, `MultiLine3D`, `LineBatch3D`, `BoxLine3D`, connectors | lines, without their width |
| `Label3D`, `LabelBatch3D`, `PathLabel3D` | texts at their place, lying flat so that they can be read from above |
| [`CadView3D`](../cad-files/#showing-a-file-in-a-3d-scene) | the parts of the file it shows, with their names, layers, colours and attributes, and not the meshes the view has made of them. Without an `objectName` it adds no part of its own |

- **Surfaces only.** A round pipe arrives as many flat faces and not as an exact
  solid body. A CAD program shows, places and measures it, but it cannot
  change its radius.
- **Z is up** in the file, as CAD programs have it, and Y in the scene. Every
  thing stands where it stood: the scene's `(x, y, z)` is the file's
  `(x, -z, y)`.
- **Colours** are those of the materials. Of a `CustomMaterial` it is the first
  colour you declared in it, and where it has none the object is white and
  listed. Where each corner has its own colour, they are written in up to 250
  steps.

## What is left out

Nothing is left out without a word: `notWritten` and the Dojo's log name it.
These cannot be written:

- particles, and 2D items in the 3D scene;
- a mesh that cannot be read, and a geometry of points;
- labels whose letters follow a curve;
- anything scaled to 0 in one direction, or with a place that is no number;
- a `Model` with more than a million instances;
- what was not read from a CAD file in the first place, such as its texts;
- the pose of a mesh with bones or morph targets, which is written as it is
  stored.

These are no part of what you built, and not named either: hidden objects,
cameras and lights, what hangs on a camera or a controller, and the other people
of a session. Textures, transparency and animations are not written.

A scene that would be too much for one file is not written at all, and `error`
says what there is too much of: more than a million parts, 20 million triangles,
or things more than 64 deep in each other. These are the limits for
[reading a file](../cad-files/#large-files), too. When writing fails halfway,
as on a full disk, a file that was there before stays as it was.

Clayground reads such a file back with the same parts, names, places and sizes.
It does not read the texts yet and counts them as `MTEXT`.

The files were checked with two other programs, ezdxf and LibreDWG, which find
no error in them. Nobody has opened one in a CAD program yet.

## A DWG from the Dojo

Clayground links no library for DWG, as the open one is under the GPL. Name a
program that makes a DWG of a DXF before you start the Dojo, for example
LibreDWG's `dxf2dwg`:

```bash
brew install libredwg
export CLAY_DWG_WRITER=dxf2dwg
./build/bin/claydojo --sbx src/Sandbox.qml
```

`Ctrl+E` then offers DWG too, and `saveCad` takes a `.dwg`. The setting follows
the rules of [the one for reading](../cad-files/#a-dwg-file-in-the-dojo): a
program on the `PATH` or its full path, and `{in}` and `{out}` as arguments of
their own where its command line is another one. Without them the Dojo passes
`-y -o {out} {in}`.

- Only the environment the Dojo was started in names the program. A scene
  cannot, and `CadWriter` writes no DWG.
- When the converter fails, its last message is the `error`, and a DWG that was
  there before stays as it was.
- What the converter makes of the DXF is its own business. With LibreDWG 0.15
  every part of the scenes in Clayground's tests came through.
