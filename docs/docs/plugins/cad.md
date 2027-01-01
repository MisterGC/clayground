---
layout: docs
title: CAD Plugin
permalink: /docs/plugins/cad/
---


The Clay CAD plugin reads CAD files into a model a scene can draw. It reads
DXF, the text format every CAD program writes and every DWG converter
produces: meshes and exact solid bodies as triangles, and lines, polylines,
arcs and circles broken into straight pieces, each with its layer and its
colour. Blocks show wherever they are placed, and each is a part with a name
and attributes a scene can ask for.

The plugin draws nothing itself and needs no Qt Quick: an app that only reads
a file links neither Qt Quick nor Qt Quick 3D, the module of Qt that is under
the GPL.

## Getting Started

```qml
import Clayground.Cad
```

## Core Components

- **CadFile** - Reads a DXF file, reports its unit, extents, layers and the
  entity types it does not read, and hands each layer's shapes over as packed
  buffers.

## Usage Examples

### What a file holds

```qml
import QtQuick
import Clayground.Cad

Item {
    CadFile {
        id: model
        source: "parts/housing.dxf"
        onStatusChanged: {
            if (status === CadFile.Error) {
                console.warn(errorString)
                return
            }
            console.log(triangleCount, "triangles,", segmentCount,
                        "line pieces, unit:", unit)
            for (const layer of layers)
                console.log(layer.name, layer.color, layer.triangles)
            console.log("not read:", JSON.stringify(unknownEntities))
        }
    }
}
```

### What its parts are called

```qml
CadFile {
    id: plant
    source: "plant.dxf"
    onStatusChanged: if (status === CadFile.Ready)
        for (const p of parts("Valve"))
            console.log(p.attributes.TAG, "on", p.layer, "at", p.position)
}
```

A file over a megabyte is read in the background: `status` is
`CadFile.Loading` meanwhile, and `progress` rises from 0 to 1.

### Line work into a LineBatch3D

`lines()` returns the first three buffers `LineBatch3D.setBulk()` takes, so a
layer's line work is drawn with one call:

```qml
const l = plan.lines("Walls")
batch.setBulk(l.positions, l.starts, l.colors, new ArrayBuffer(0))
```

## What is read

| DXF entity | Read as |
|---|---|
| `MESH` | triangles, at subdivision level 0 |
| `3DFACE` | one or two triangles |
| `POLYLINE` polyface or polygon mesh | triangles |
| `3DSOLID`, `BODY`, `REGION`, `SURFACE` and its kinds | triangles: flat, round, conical, ring-shaped and spherical faces, from a DXF 2013 or later |
| `INSERT` with its `ATTRIB`s | the block's shapes where it is placed, and a part |
| `LINE` | a line of two points |
| `LWPOLYLINE`, `POLYLINE` (2D and 3D) | a line; arc segments broken into straight pieces |
| `ARC`, `CIRCLE` | a line of straight pieces |

Faces with more than three corners are cut into triangles in the plane they
lie in, also when they are not convex. A face with more than 64 corners is
cut as a fan from its first corner, which is right only for a convex face;
`warnings` counts such faces. Every other entity type - texts,
dimensions, hatches, splines, ellipses, points - is counted by name in
`unknownEntities`, and a part that lacks something says what. Freeform faces
of solid bodies are left out and counted. What was read differently from the
file, such as a mesh with a higher subdivision level read at level 0, or
entities in paper space left out, is listed in `warnings`. Both go to the log
as one line when the file is read.

Positions are in file units and in the file's own axes, relative to `origin`,
the centre of the file's extents. That keeps the small details of a file in
survey coordinates, which a 32-bit number near four million would lose.

A binary DXF is not read; a DWG is converted to DXF first. In the dojo that
happens by itself: a `CadFile` whose source is a `.dwg` is converted by the
program named in the environment variable `CLAY_DWG_CONVERTER`, such as
LibreDWG's `dwg2dxf`, and reloads when the `.dwg` is saved again. That
converter writes solid bodies without their shape; a model with them is saved
as DXF in the CAD program. The manual page "CAD Files" says how.

## In C++

The reader and its model are a static library of Qt Core alone,
`Clayground::CadModel` (`plugins/clay_cad/src/dxfreader.h`), for a tool or a
view written in C++. `CadFile::drawing()` hands a view the model it read:
each shape once, and a list of where the shapes stand
(`plugins/clay_cad/src/drawing.h`).

The library writes DXF too (`plugins/clay_cad/src/dxfwriter.h`): blocks of
meshes, lines and texts, and a `Drawing` that was read. From QML a scene is
saved with `CadWriter` of `Clayground.Cad3d`.

## API Reference

{% include api/cad.html %}
