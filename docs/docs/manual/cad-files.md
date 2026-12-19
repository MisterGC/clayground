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
`tolerance` changes, or when `reload()` is called. Reading takes place at
once: `status` is `CadFile.Ready` or `CadFile.Error` right after.

## What comes in

Meshes come in as triangles: `MESH` entities, `3DFACE`s, and polyface and
polygon meshes. A face with more than three corners is cut into triangles in
the plane it lies in, also when it is not convex. A face with more than 64
corners is cut as a fan from its first corner instead, which keeps reading
fast but is right only for a convex face; the file's warnings count such
faces. A `MESH` with a subdivision level above 0 is read at level 0, and the
file's warnings say so.

Line work comes in broken into straight pieces: `LINE`, `LWPOLYLINE` and
`POLYLINE` with their arc segments, `ARC` and `CIRCLE`. `tolerance` is the
largest distance, in file units, between a curve and its pieces; at 0, the
default, it is 1 % of each curve's radius, so a circle becomes 23 pieces
whatever its size.

Every shape carries its layer and its colour. A shape coloured "by layer"
gets its layer's colour; a true colour wins over a colour number.

Nothing is left out without being counted. Entity types the reader does not
read are counted by name in `unknownEntities`, such as
`{"TEXT": 12, "INSERT": 3}`; texts, blocks, dimensions, hatches, splines,
ellipses and 3D solids are among them today. Entities in paper space (the
file's layouts) are not read either, and `warnings` counts them. Both go to
the log as one line when the file is read:

```
clay.cad: CadFile: plan.dxf - not read: INSERT 3, TEXT 12; entities in paper space, not read: 4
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

`CadView3D` from `Clayground.Cad3d` shows what a `CadFile` read: the meshes
of each layer as one solid, lit shape and the line work of each layer as one
batch of lines.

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
- A layer costs at most two draw calls, one for its meshes and one for its
  line work, however many shapes it holds. A file of 200,000 triangles in
  four layers and 1,000 circles shows its first picture 0.1 to 0.15 s after
  its source is set, and draws in about 1.2 ms of GPU time a frame, measured
  on an Apple M5 Max.

`CadMeshGeometry` is the mesh of one layer on its own, for a view of your
own: it takes the buffers of `triangles()` with `setTriangles()`.
