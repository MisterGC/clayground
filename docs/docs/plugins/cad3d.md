---
layout: docs
title: CAD 3D Plugin
permalink: /docs/plugins/cad3d/
---


The Clay CAD 3D plugin shows a CAD file in a 3D scene: its meshes as solid,
lit shapes and its line work as lines, layer by layer. It draws what a
`CadFile` from the CAD plugin has read.

It is a module of its own because it needs Qt Quick 3D, the module of Qt that
is under the GPL: an app that only reads a file imports `Clayground.Cad` and
links none of it.

## Getting Started

```qml
import Clayground.Cad
import Clayground.Cad3d
```

## Core Components

- **CadView3D** - Shows a CadFile: one lit mesh and one line batch per
  layer, a scale that follows the file's unit, Y or Z up, layers switched on
  and off, and a camera framed to the whole file.
- **CadMeshGeometry** - The mesh of one layer, with a normal and a colour at
  every corner; for a view of your own.
- **CadWriter** - Saves a View3D, or one Node with all in it, as a DXF file:
  each object as a part with its name, place and colour.
- **CadPart** - Attached to an object of a scene, names the layer it is
  written on.

## Usage Examples

### A file in a scene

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
        file: CadFile { source: "parts/housing.dxf" }
        upAxis: CadView3D.YUp       // the file was written with Y up
        viewportSize: Qt.vector2d(view.width, view.height)
        onReady: frame(orbit)
    }

    OrbitCamera3D { id: orbit; view: view }
}
```

### Layers

```qml
// Every layer with what is on it and whether it is shown
for (const layer of housing.layers)
    console.log(layer.name, layer.triangles, layer.polylines, layer.visible)

housing.setLayerVisible("Hatching", false)
```

A layer the file switches off or freezes is hidden until `setLayerVisible()`
says otherwise; a choice made that way holds when the file is read again.

### Saving a scene

```qml
Box3D {
    objectName: "North wall"
    CadPart.layer: "Walls"
}

// view is the View3D
const saved = CadWriter.save(view, "/Users/me/house.dxf", { replace: true })
if (!saved.ok)
    console.warn(saved.error)
for (const left of saved.notWritten)
    console.log(left.name, "-", left.why)
```

The manual page "Saving a Scene as a CAD File" says what is written and how.

## Size, orientation and light

- One world unit is a metre. `fileUnitsPerWorldUnit` follows the file's
  unit - 1000 for millimetres - and can be set to draw the file at any size.
  A file that names no unit is drawn one to one.
- `upAxis` is `CadView3D.ZUp`, the convention of CAD files, by default, or
  `CadView3D.YUp`.
- The file stands on the view's origin: the centre of its extents above it,
  its lowest point at y = 0. The view is a Node, so move or turn it to put
  the file elsewhere.
- The meshes are lit by the scene's lights and shaded from both sides.
  Edges where faces meet at more than `creaseAngle` degrees (30) stay sharp;
  the rest is shaded smooth, also when the file writes each face with
  corners of its own.
- Lines are drawn `lineWidth` pixels wide (1.5); bind `viewportSize` to the
  View3D's size so the width comes out right.

## Draw calls

A layer costs at most two draw calls, one for its meshes and one for its line
work, however many shapes it holds. A file of 200,000 triangles in four
layers and 1,000 circles shows its first picture 0.1 to 0.15 s after its
source is set and draws in about 1.2 ms of GPU time a frame on an Apple M5 Max
(`tst_clay_cad3d_render` with `CLAY_CAD3D_BENCH=1`).

## API Reference

{% include api/cad3d.html %}
