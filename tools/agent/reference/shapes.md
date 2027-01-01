# shapes

Boxes with drawn edges, balls, cylinders, cones, and flat or raised outlines of any form.

- `Box3D` is as large as you say, and its place is the middle of its foot.
- Qt's `Model` has `source: "#Cube"`, `"#Sphere"`, `"#Cylinder"`, `"#Cone"` and `"#Rectangle"`. They are 100 large, so
  `scale` 0.3 makes 30. Their place is their middle, that of the cone the middle of its foot.
- `Poly3D` is an outline. Its points are `x` and `z` on the ground; `extrude` raises it into a body.

| `Box3D` | |
|---|---|
| `width`, `height`, `depth`, `color` | its size and colour |
| `useToonShading` | drawn like a cartoon, with hard shadows |
| `showEdges`, `edgeColor`, `edgeThickness` | the lines along its edges, in pixels |
| `bevel` | 0 to 0.5, cuts its edges off |

| `Poly3D` | |
|---|---|
| `vertices`, `holes` | the outline, and a list of outlines that are cut out |
| `extrude` | how high it is raised, 0 for flat |
| `plane` | `Poly3D.XZ` lies on the ground, `Poly3D.XY` stands and faces `+z` |
| `surfaceOffset` | lifts a flat one a little, or it flickers with what it lies on |

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    objectName: "Shapes"

    Box3D {
        objectName: "Box"
        x: -100
        width: 60; height: 40; depth: 60
        color: "#d98a4a"
        useToonShading: true
        edgeThickness: 2
        pickable: true
    }
    Model {
        objectName: "Ball"
        source: "#Sphere"
        y: 25
        scale: Qt.vector3d(0.5, 0.5, 0.5)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#4a90d9"; roughness: 0.4 }
    }
    Poly3D {
        objectName: "Frame"
        x: 100
        vertices: [Qt.vector2d(-40, -40), Qt.vector2d(40, -40), Qt.vector2d(40, 40), Qt.vector2d(-40, 40)]
        holes: [[Qt.vector2d(-20, -20), Qt.vector2d(20, -20), Qt.vector2d(20, 20), Qt.vector2d(-20, 20)]]
        extrude: 15
        color: "#ffcc33"
        useToonShading: true
        pickable: true
    }
}
```
