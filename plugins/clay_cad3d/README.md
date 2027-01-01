# Clay CAD 3D Plugin

The Clay CAD 3D plugin shows a CAD file in a 3D scene: its meshes as solid,
lit shapes and its line work as lines, layer by layer. It draws what a
`CadFile` from the CAD plugin has read. It also writes a scene, or a part of it, as
a CAD file.

It is a module of its own because it needs Qt Quick 3D, the module of Qt that
is under the GPL: an app that only reads a file imports `Clayground.Cad` and
links none of it.

## Getting Started

```qml
import Clayground.Cad
import Clayground.Cad3d
```

## Core Components

- **CadView3D** - Shows a CadFile: lit meshes and lines, a scale that follows
  the file's unit, Y or Z up, layers switched on and off, a camera framed to
  the whole file, and which part is under the mouse or met by a ray.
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

### Which part is that?

```qml
MouseArea {
    anchors.fill: parent
    hoverEnabled: true
    onPositionChanged: (mouse) => {
        const part = housing.partAt(view, mouse.x, mouse.y)
        label.text = part ? part.name : ""
    }
}
```

The laser pointer of an `XrScene`, notes and the agent ask by themselves.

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

All line work is one draw call. The meshes of a small file are one too, and those
of a large one are cut into cells of what stands near each other, `mostCells` (64)
at most. In a headset the view leaves out the cells nobody sees; at a window set
`frustumCullingEnabled` on the camera. The manual page "CAD Files" has what was
measured, and `examples/cad-plant/measure.py` measures it on a Quest.
