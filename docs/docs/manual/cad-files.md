---
layout: docs
title: CAD Files
permalink: /docs/manual/cad-files/
---

A CAD file - a machine part, a building, a site plan - can be read into a
Clayground scene and shown in 3D. This page says how a file is read, what of
it comes in, and how it is shown.

Clayground reads DXF, the text format every CAD program writes. A DWG, the
format AutoCAD saves, is turned into DXF by a converter program first;
Clayground links no DWG library, because the one open reader for current DWG
files is under the GPL and would put every app built with it under the GPL
too.

## Try the example

`examples/cad` shows a small garden pavilion, a drawing written for the
example, in a 3D scene:

```bash
./build/bin/claydojo --sbx examples/cad/Sandbox.qml
```

The panel beside the scene lists the drawing's layers: a check box shows or
hides each, and a layer the file switches off - the construction grid -
starts unchecked. The slider draws the drawing from an eighth to eight times
its real size beside a figure 1.8 m tall, and "Not read" names what the file
holds that the reader leaves out: here two texts. `pavilion.dxf` is written by
`make_pavilion.py` beside it; change the script and run it again to change
the drawing, or point `CadFile.source` in `Sandbox.qml` at a file of your
own.

For a large model, [`examples/cad-plant`](#walk-through-a-plant-and-point-at-its-parts)
shows a made-up plant of 6,000 parts that you walk through.

To write a CAD file, see [Saving a Scene as a CAD File](../save-as-cad/).

To walk around a file in a VR headset, see
[A CAD file in the headset](#a-cad-file-in-the-headset).

## What is shown, and what is not

Shown:

- meshes - `MESH`, `3DFACE`, polyface and polygon meshes - as solid, lit
  shapes in the colour of their layer or their own;
- solid bodies - `3DSOLID` and its relatives `BODY`, `REGION` and the
  surfaces - with their flat, round, conical, ring-shaped and spherical
  faces, holes and cut-outs included;
- blocks wherever they are placed: inside each other, turned, scaled,
  mirrored and in rows, with the colours they take from their place;
- line work - `LINE`, `LWPOLYLINE` and `POLYLINE` with their arc segments,
  `ARC`, `CIRCLE` - as lines of one width, broken into straight pieces;
- every layer, which QML can switch on and off.

Not shown, and counted by name instead (see [What comes in](#what-comes-in)):

- texts, dimensions, hatches, splines, ellipses and points;
- freeform faces of solid bodies, whose other faces show without them;
- objects that only one CAD product understands (`ACAD_PROXY_ENTITY`). In a file
  that LibreDWG's `dwg2dxf` has converted, ordinary surfaces can be among them: see
  [A DWG file in the Dojo](#a-dwg-file-in-the-dojo);
- blocks whose content is in another file (external references);
- everything in paper space, the file's layouts.

Not taken from the file: line types (dashes) and line weights - every line
is drawn the same width -, materials and textures, and the colours of single
faces of a solid body, which takes the colour of the whole. A DWG file is shown
only in the Dojo, through a converter you install (see
[A DWG file in the Dojo](#a-dwg-file-in-the-dojo)).

## A detailed model from a CAD program

A plant, a machine or a building from a CAD program is mostly made of two
things: parts that are drawn once and placed many times (blocks), and exact
solid bodies, such as a pipe or a flange. Both show, when the file is saved
like this:

- **As DXF, version 2013 or later.** In *Save as*, choose a DXF type with
  2013 or 2018 in its name. An older DXF holds solid bodies in another form,
  which is not read; the log then says to save it as 2013 or later.
- **As text, not binary.** That is what CAD programs do unless you ask for a
  binary DXF.
- **With everything in the one file.** Content that lies in another file is
  not read. Bind external references into the drawing first.
- **From the CAD program itself, not from a converter,** when the model has
  solid bodies. LibreDWG's `dwg2dxf` writes them without their shape: see
  [A DWG file in the Dojo](#a-dwg-file-in-the-dojo).

There is no need to explode blocks or to turn bodies into meshes before.

Solid bodies were tried with files that scripts write. Nobody has reported on
one saved by a CAD program yet.

### The right size

A file says in its header which unit its numbers are in, and the view draws it
at real size from that. Some files name no unit: `unit` is then
`"unitless"`, and the view takes one unit for a metre, so a building drawn in
millimetres is a thousand times too large. Say what a unit is:

```qml
CadView3D {
    file: CadFile { source: "plant.dxf" }
    fileUnitsPerWorldUnit: 1000     // the file is in millimetres
}
```

A door is an easy check: it is about 2 m high, so beside a figure of 1.8 m it
has to be a little taller.

### Parts

Every block where it is placed is a part, and so is a solid body or a mesh that
stands by itself. `parts(name)` gives those with a name, `part(index)` one of
them, from 0 to `partCount - 1`:

```qml
CadFile {
    source: "plant.dxf"
    onStatusChanged: {
        if (status !== CadFile.Ready)
            return
        for (const p of parts("Valve"))
            console.log(p.attributes.TAG, "on", p.layer, "at", p.position)
    }
}
```

| A part has | |
|---|---|
| `name` | the name of its block. A solid body or a mesh has none in a DXF and is called by its type, such as `3DSOLID` |
| `layer`, `color` | what it is placed on and with |
| `attributes` | what the block was filled in with, by tag: `{"TAG": "P-101"}` |
| `position`, `center`, `size` | where its zero point stands, and the box around it, relative to `origin` like the shapes |
| `parent` | the number of the part it lies in, or -1 |
| `complete`, `missing` | whether all of it was read, and what was not: `{"freeform faces": 2}` |
| `type`, `handle`, `index` | the entity type, its number in the file, and its number among the parts |

A block that was changed where it is placed - a longer door of the same door
block - goes by the name of the original. A file of thousands of parts makes a
long list: ask `parts()` for a name rather than for all.

### What is missing

Nothing is left out silently. `unknownEntities` and `warnings` count what was
not read, and `incompletePartCount` says how many parts lack something. A mesh
or a line that is damaged marks its part too, as `{"damaged MESH": 1}`. A
point is counted and does not make a part incomplete, as it has no shape one
could miss. A body that is damaged costs that body, and a block that contains
itself is placed once and not again inside itself.

To find out why faces of a solid body are missing, start the program with
`QT_LOGGING_RULES="clay.cad.faces.debug=true"`. Each missing face then gives a
line with its kind of surface, the number of its edges and the check that
failed, and nothing of the file's names or places.

### Large files

A file of up to a megabyte is there at once. A larger one is read in the
background: `status` is `CadFile.Loading`, `progress` rises from 0 to 1, and
the scene goes on meanwhile.

```qml
Text {
    visible: plant.status === CadFile.Loading
    text: "Reading the plant: " + Math.round(plant.progress * 100) + " %"
}
```

A file that asks for more than a computer can hold ends with
`CadFile.Error` and an `errorString` that says which limit it met: more than a
gigabyte or 100 million values, 20 million triangles, 20 million corners of
meshes and points of lines, a million parts, or blocks more than 64 deep
inside each other. A few lines can ask for that, as blocks within blocks
multiply.

To try a large model without having one, `plugins/clay_cad/tests/data/make_plant.py`
writes a made-up plant of tanks, pumps, valves and pipes:

```bash
python3 plugins/clay_cad/tests/data/make_plant.py full plant.dxf    # 1.2 million triangles, 6,000 parts
```

### The second start

The Dojo keeps what it has read of a CAD file in the sandbox's `.clay/cad/`, as
a file that is *ready to draw* and ends with `.claycad`. The next start shows the
model from there and does not read the CAD file again. It is read anew when it was
saved since, when you set another `tolerance`, and after an update of Clayground.
You can delete the folder at any time.

This file holds each shape once, and where it stands; the parts with their names,
layers, attributes and places; the layers; and the blocks, so that
[saving the scene](../save-as-cad/) works as well. It is no CAD format, and another
version of Clayground may not read it, so keep the CAD file. Small models make small
files: the plant of 1.26 million triangles above takes 0.3 MB, as its parts repeat.
1.5 million triangles of which no shape is like another took 8.5 MB.

An app you build reads its CAD file at every start. To spare it that, ship the file
that is ready to draw and name it as the source:

```qml
CadFile { source: "plant.claycad" }
```

A file that is damaged, or that asks for more than
[a CAD file may](#large-files), ends with `CadFile.Error` and an `errorString`, and
the scene goes on.

### A CAD file in a shared session

In a [session](../session/#cad-files) the CAD file stays with you. Your friend gets
what is ready to draw and converts nothing. The attributes of the parts stay with you as
well: `attributes` of a part is empty for them, and a scene that looks for a tag finds none.
A scene that names a `.claycad` file works for them too.

## Walk through a plant and point at its parts

`examples/cad-plant` shows the made-up plant in its full size, 6,372 parts and 1.26
million triangles, 54 by 42 m:

```bash
./build/bin/claydojo --sbx examples/cad-plant/Sandbox.qml
```

- **Walk** with W, A, S, D, turn with Q and E, and hold Space to aim a teleport.
- **Point** the mouse at a part to read its name, its tag and where it belongs.
- **Start it again**: the plant is there without reading the CAD file.
- **Share it** with `--share`, or `--share --internet`, and your friend walks through
  the same plant and reads the same names.
- **In a headset**, `--xr` or a friend who joins with *Clayground Live Preview*
  shows it at real size. A press of the grip gives that hand a laser pointer, which
  writes the name of the part beside its dot. To install the example as an app of its own on a
  Quest 3: `tools/quest-run/quest-run cad_plant`.

`measure.py` beside it measures how fast a Quest draws the plant. The plant drives
past along a fixed way, for two sizes, three ways of drawing and the empty hall, and the
numbers go to a file. The headset must not fall asleep meanwhile: wear it, or cover the
sensor between its lenses.

## Reading a file

`CadFile` from `Clayground.Cad` reads a file and reports what it holds:

```qml
import QtQuick
import Clayground.Cad

Item {
    CadFile {
        id: model
        source: "housing.dxf"
        onStatusChanged: {
            if (status === CadFile.Ready)
                console.log(triangleCount, "triangles,",
                            segmentCount, "line pieces, in", unit)
            else if (status === CadFile.Error)
                console.warn(errorString)
        }
    }
}
```

- `unit` is the unit the file names, such as `"millimetres"`, and
  `metersPerUnit` its length in metres; a file that names no unit says
  `"unitless"` and 0.
- `extentsMin`, `extentsMax` and `size` are the box around everything that
  was read, measured rather than taken from the file's header, which a
  writer may leave stale.
- `layers` lists each layer with its name, its colour, whether the file
  switches it on, and how many triangles and lines were read on it.

The file is read when the component is complete and again when `source` or
`tolerance` changes, or when `reload()` is called. For a file of up to a
megabyte `status` is `CadFile.Ready` or `CadFile.Error` right after; a larger
one is `CadFile.Loading` first (see [Large files](#large-files)).

## A DWG file in the Dojo

In the Dojo a `CadFile` reads a `.dwg` too. The Dojo converts it to DXF with
a converter program you install and name, shows the result, and converts and
reloads again whenever the `.dwg` is saved - also when it lies outside the
sandbox's folder:

```qml
CadFile { source: "../drawings/housing.dwg" }
```

The converter the manual assumes is `dwg2dxf` from LibreDWG, which Homebrew
installs as `libredwg`. Name it in the environment variable
`CLAY_DWG_CONVERTER` before you start the Dojo:

```bash
brew install libredwg
export CLAY_DWG_CONVERTER=dwg2dxf
./build/bin/claydojo --sbx src/Sandbox.qml
```

- **The setting** names a program by its name alone, looked up in the
  absolute folders of the `PATH` - a relative entry such as `.` is skipped -
  or by its full path, optionally with arguments, split like a shell command
  line; double quotes keep a path with spaces together. An argument that is
  `{in}` or `{out}` and nothing else stands for the `.dwg` and the DXF to
  write. Without `{in}` the Dojo passes `dwg2dxf`'s own `-o {out} {in}`. A
  converter with another command line is named like this:
  `CLAY_DWG_CONVERTER='my-converter --to dxf {in} {out}'`.
- **`{in}` and `{out}` are never replaced inside a longer argument**, and a
  setting that has them there is refused: in a shell's `-c` string, the
  file name a sandbox chose would become part of a command. A converter
  that writes to its output instead of a file gets a small script of its
  own that takes the two paths as arguments.
- **The converted file** lands in the sandbox's `.clay/cad/`, named after the
  `.dwg` and a hash of its full path, such as `housing-1a2b3c4d.dxf`, so two
  drawings of the same name from two folders do not overwrite each other. It
  is converted again when the `.dwg`'s modification time changes - saved
  again, or an older copy put back - and not on a reload that changed
  nothing.
- **Solid bodies get lost.** LibreDWG 0.15 writes a solid body into the DXF
  without its shape, so there is nothing to show. The Dojo says how many were
  lost and what to do, where QML errors show: save the drawing as DXF 2013 or
  later in a CAD program and name that file instead. Blocks and meshes come
  through.
- **Thin surfaces get lost as well.** LibreDWG 0.15 does not know the kind `SURFACE`
  and writes each one as an `ACAD_PROXY_ENTITY`, which has no shape to read. They are
  counted under that name in `unknownEntities`, and the Dojo's message about lost
  bodies does not name them yet. The way out is the same: a DXF saved by the CAD
  program.
- **A large `.dwg`**, over a megabyte, is converted in the background, and
  `status` is `CadFile.Loading` until the DXF is read.
- **A save** reloads the sandbox in the same loader process. A `.dwg` saved
  the way CAD programs do, as a new file moved over the old one, is followed
  as well as one written in place. A `.dwg` that is not there yet when the
  sandbox loads - and folders on the way to it that are not either - is
  waited for: the sandbox reloads when it arrives.
- **When it fails** - no setting, a program that is not found, a converter
  that exits with an error or writes nothing - `status` is `CadFile.Error`
  and `errorString` says why, with the converter's last message. The same
  line shows where QML errors show: in the Dojo's output and in the
  inspector's `errors` response. The last good conversion stays in
  `.clay/cad/`.
- **A sandbox cannot name the program.** Only the environment the Dojo was
  started in does, read once when its loader starts; a program in the
  sandbox's folder is not run, even under the name the setting gives.
  Otherwise opening someone else's sandbox could start a program of their
  choosing. The drawing is the sandbox's choice, though: open someone
  else's sandbox and your converter reads the `.dwg` it names, at once and
  without asking - as safe as your converter is with a file from a
  stranger.

Outside the Dojo nothing converts a `.dwg`: a built app, the browser and
`clayrender` read DXF only, and a `.dwg` there is an error that says so.
Give them the DXF - the one in `.clay/cad/` will do.

### The converter is a program of its own

The converter is a separate program under its own licence, which you install
and accept yourself. LibreDWG, the converter the manual assumes, is under the
GPL 3 or later. Clayground only starts the converter as a program of its own
and reads the DXF it writes: it never links, bundles or downloads a
converter, and an app built with Clayground contains none. Starting a
separate program does not join the two under one licence; this is a note,
not legal advice. Another converter that writes DXF from a `.dwg` is named
the same way and comes with its own licence.

What comes through is the converter's business. Measured with LibreDWG
0.15: a `.dwg` that `dxf2dwg` makes of `plugins/clay_cad/tests/data/dwg-source.dxf`
comes back from `dwg2dxf` with its mesh and its 3D face unchanged. That DXF
carries what a CAD program writes around its entities - a class entry for
`MESH`, the block records and blocks of model and paper space, an owner on
every entity. Without the class entry `dxf2dwg` drops the `MESH` and keeps
the 3D face; of `meshes.dxf`, which has none of it, it keeps no entity at
all.

## What comes in

Meshes come in as triangles: `MESH` entities, `3DFACE`s, and polyface and
polygon meshes. A face with more than three corners is cut into triangles in
the plane it lies in, also when it is not convex. A face with more than 64
corners is cut as a fan from its first corner instead, which keeps reading
fast but is right only for a convex face; the file's warnings count such
faces. A `MESH` with a subdivision level above 0 is read at level 0, and the
file's warnings say so.

The round faces of a solid body are cut into flat pieces that follow
`tolerance` too. Each edge is cut once for both faces beside it, so a body
whose faces are all read has no gaps. At 0 a pipe gets 23 sides, which makes it
about 1 % thinner than it is; set a tolerance, 0.1 for a file in millimetres
say, where you look closely or measure. A body that would get more than two
million triangles that way is read at 1 % of each radius instead, and the
warnings count it.

Line work comes in broken into straight pieces: `LINE`, `LWPOLYLINE` and
`POLYLINE` with their arc segments, `ARC` and `CIRCLE`. `tolerance` is the
largest distance, in file units, between a curve and its pieces; at 0, the
default, it is 1 % of each curve's radius, so a circle becomes 23 pieces
whatever its size.

Every shape carries its layer and its colour. A shape coloured "by layer"
gets its layer's colour; a true colour wins over a colour number. In a block,
what is drawn on layer 0 is on the layer the block is placed on, and what is
coloured "by block" takes the colour of the place. What is placed on a frozen
layer belongs to that layer, so the layer hides all of it.

Nothing is left out without being counted. Entity types the reader does not
read are counted by name in `unknownEntities`, such as
`{"TEXT": 12, "HATCH": 3}`; texts, dimensions, hatches, splines and ellipses
are among them today. An `INSERT` is counted when the file does not hold its
block. What a block holds counts once, however often it is placed, and not at
all when it is never placed. Entities in paper space (the
file's layouts) are not read either, and `warnings` counts them. Both go to
the log as one line when the file is read:

```
clay.cad: CadFile: plan.dxf - not read: HATCH 3, TEXT 12; entities in paper space, not read: 4
```

## Coordinates

Positions keep the file's units and its axes: most CAD files have Z up, some
3D models Y. They are relative to `origin`, the centre of the file's extents.
A site plan in survey coordinates lies millions of units from zero, where a
32-bit number - what a graphics card draws with - is half a unit apart; made
relative to the centre first, the small details survive.

## Handing the shapes to a scene

`lines(layer)` and `triangles(layer)` hand a layer's shapes over as packed
buffers, or the whole file's with no layer named. `lines()` returns the
first three buffers `LineBatch3D.setBulk()` takes, so a layer of line work
is one call:

```qml
const l = model.lines("Walls")
batch.setBulk(l.positions, l.starts, l.colors, new ArrayBuffer(0))
```

`triangles()` returns positions, indices (three per triangle, in the file's
winding) and a colour per position; normals are the view's to compute.

## Showing a file in a 3D scene

`CadView3D` from `Clayground.Cad3d` shows what a `CadFile` read: the meshes as
solid, lit shapes and the line work as one batch of lines.

```qml
import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d
import Clayground.Canvas3D

View3D {
    id: view
    anchors.fill: parent
    camera: orbit.camera
    DirectionalLight { eulerRotation: Qt.vector3d(-50, 30, 0) }

    CadView3D {
        id: housing
        file: CadFile { source: "housing.dxf" }
        viewportSize: Qt.vector2d(view.width, view.height)
        onReady: frame(orbit)
    }

    OrbitCamera3D { id: orbit; view: view }
}
```

`Clayground.Cad3d` is a module of its own because it needs Qt Quick 3D, which
is under the GPL. An app that only reads a file imports `Clayground.Cad`
alone and links no Qt Quick 3D.

### Size and up axis

One world unit is a metre. `fileUnitsPerWorldUnit` says how many file units
make one world unit and follows the file's unit: 1000 for a file in
millimetres, about 3.28 for one in feet, 1 for one in metres, and 1 for a
file that names no unit. Set it to draw a file at another size.

`upAxis` says which axis of the file points up: `CadView3D.ZUp`, the
convention of CAD files and the default, or `CadView3D.YUp`, which some 3D
modellers write. With Z up, the file's Y axis points away from the viewer.

The file stands on the view's own origin: the centre of its extents above it
and its lowest point at y = 0. `CadView3D` is a Node, so moving, turning or
scaling it moves the file. `worldSize` is the file's size in the scene, with
Y up.

### Layers

`layers` lists each layer with its name, its colour, how many triangles and
lines it holds, and whether it is shown. `setLayerVisible(name, visible)`
switches a layer on or off. Until a layer has been switched that way, the
file decides: a layer the file switches off or freezes is hidden, and shown
again when the file read next switches it on. A choice wins over the file
and holds when the file is read again or another file is given.

```qml
for (const layer of housing.layers)
    console.log(layer.name, layer.triangles, layer.visible)
housing.setLayerVisible("Hatching", false)
```

### Framing the camera

`frame(camera)` brings the whole file into the picture. An `OrbitCamera3D`
keeps its angles and composes the shot with its `fit()`; its distance limits
and minimum height are widened where they would keep a small or a large file
out of the picture. Any other camera keeps the direction it looks in and
backs off from the file's centre. The camera's near and far planes are
widened when the file would not fit between them. `ready()` is the signal to
frame on: it comes when the view has been built from a file that was read,
the first time and after every new read.

With more than 20,000 triangles the surfaces are put together in the background.
Until they are there nothing of the file shows; then surfaces and lines appear together
and `ready()` comes. Whoever takes a picture of the scene waits for `onReady`: the next
picture drawn after it has everything.

### Pointing at a part

`partAt(view, x, y)` says which part is at a pixel of a `View3D`, such as under
the mouse, and `castRay(from, direction, length)` what a ray meets first:

```qml
MouseArea {
    anchors.fill: parent
    hoverEnabled: true
    onPositionChanged: (mouse) => {
        const part = housing.partAt(view, mouse.x, mouse.y)
        label.text = part ? part.name + ", on " + part.layer : ""
    }
}
```

The part is what [`part()`](#parts) returns, with `within`, the names of the parts
it lies in, the nearest first: a handwheel is in `["Valve DN100", "Bay 3"]`. Faces
are met from both sides, line work is not, and a hidden layer is gone through.

Whoever points in a scene asks the view by itself, without a line of code:

- the [laser pointer](../vr/#showing-what-you-mean) of a headset names the part, and
  `laser.part` has it;
- a note is about the part, and carries its name;
- in a question to the [agent](../agent/#what-they-point-at), "this" is the part.
  **The name of the part then goes to the service of your agent**, with the place you
  point at. Nothing else of the part goes along, neither its attributes nor the names
  of other parts. Think of that before you ask about somebody else's model.

The models the view draws with are not `pickable`, as Qt would answer with a mesh of
many parts. A thing of your own can answer for its parts in the same way: see
`SceneHub` in `Clayground.Canvas3D`.

### How it is drawn

- A mesh gets a normal at every corner. Where two faces that share a corner
  in the file meet at less than `creaseAngle` degrees (30 by default), the
  edge is shaded smooth; a sharper edge stays sharp. At 0 every triangle is
  flat. Corners at exactly the same place count as shared, also when the
  file writes them again for every face, as converters and `3DFACE`s do.
  Where more than 64 faces meet at one corner, the faces that point the same
  way (within about 0.06°) count as one direction, so the time to build
  stays in step with the number of triangles. Up to 64 directions the rule
  above holds unchanged: a fan in one plane or in two is shaded as it would
  be with fewer faces. Past 64 directions - the tip of a finely divided cone,
  say - each is compared with their mean instead of with every other: the
  faces within `creaseAngle` of the mean share one normal there, the others
  keep their own. At such a corner an edge between faces up to twice
  `creaseAngle` apart can come out smooth.
- A mesh shows the colour the file gives it, the same as the layer's lines:
  the file's colours are sRGB and are handed to Qt Quick 3D as the linear
  values it works in.
- A mesh is lit by the lights of the scene - the view brings none - and is
  shaded from both sides, because CAD files do not agree on which way round
  a face is wound.
- Lines are `lineWidth` pixels wide, 1.5 by default. Bind `viewportSize` to
  the View3D's size so the width comes out right.
- All line work is one draw call, and the meshes of a small file are one. A
  large model is cut into cells of what stands near each other, about
  `cellTriangles` each (20,000) and `mostCells` (64) at most, whatever the number of
  parts and layers.
- What is not in the picture need not be drawn. At a window set
  `frustumCullingEnabled: true` on the camera. In an `XrScene` the view leaves
  the cells out by itself that nobody sees, with a margin for a head that turns
  fast: Qt would draw also what is behind you.
- `copiesFrom: 50` draws a shape that stands at 50 places or more as copies of
  one mesh. That saves memory with very large models. It is off by default: copies
  are all drawn or none, and it was not faster.
- The made-up plant of 1.26 million triangles takes 1.3 to 1.6 ms of GPU time a
  picture at a window, with 22 draw calls on average and 53 at most, and shows
  0.15 s after its source is set. Measured on an Apple M5 Max at 1600 x 1000.

`CadMeshGeometry` is the mesh of one layer on its own, for a view of your
own: it takes the buffers of `triangles()` with `setTriangles()`.

## A CAD file in the headset

`examples/xr-cad` puts a CAD file into a scene for the Quest 3, on a table
while it is small and on the floor once it is larger, and you walk and
teleport around it. The movement is that of
[`XrScene`](../../plugins/xr/): walk for real, left stick walks, right stick
turns and teleports. The buttons choose the scale:

| Button | What it does |
|---|---|
| Y, X (left controller) | one step larger, one step smaller |
| A (right controller) | real size, or the nearest scale offered |
| B (right controller) | back to the start |

Point at the file with the [laser pointer](../vr/#showing-what-you-mean) to read the
name of a part.

The steps are the scales of drawings, 1 : 2, 1 : 5, 1 : 10 and so on up to
1 : 1000, and the same the other way up to 1000 : 1. Offered are those that
leave the file between 5 cm and 60 m. The scale and the size it gives are
written above the left controller. A file starts at real size when that is
between 20 cm and 10 m, and else at the largest scale that keeps it within
2 m. Its front edge stays where it is, so it grows away from the start. The
file itself is no obstacle: you can walk into it.

The committed file is `pulley.dxf`, a pulley in its bracket, written for the
example by `make_pulley.py`. `show.sh` shows one of your own, without copying
it into the repository:

```bash
examples/xr-cad/show.sh window ~/drawings/housing.dxf         # in a window
examples/xr-cad/show.sh sim ~/drawings/housing.dwg --y-up     # in Meta's simulator
examples/xr-cad/show.sh quest ~/drawings/housing.dwg --y-up   # on the Quest 3
examples/xr-cad/show.sh forget                                # takes it off the Quest
```

A headset has no DWG converter, so the script converts on the Mac: a file that
is not a `.dxf` goes through LibreDWG's `dwg2dxf`, into a temporary folder.
`--y-up` is for a file whose Y axis points up. For `quest` the app has to be
installed; [VR Setup on a Mac](../vr-quest-setup/#a-cad-file-in-the-headset)
says how. The example's pulley was looked at on a Quest 3; a file of your own
has not been tried there yet.

In a window, Up and Down change the scale, R is real size, B goes back to the
start, and W A S D, Q, E and Space move as in the locomotion example.
