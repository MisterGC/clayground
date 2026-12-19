---
layout: docs
title: CAD Files
permalink: /docs/manual/cad-files/
---

A CAD file - a machine part, a building, a site plan - can be read into a
Clayground scene. This page says how a file is read and what of it comes in.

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
