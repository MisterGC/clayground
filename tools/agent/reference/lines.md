# lines

Lines in 3D: curves, axes, wires and arrows, also dashed, glowing or flowing, and thousands of them at once.

- `Line3D` is one line. Its `width` is in the scene's units.
- `LineBatch3D` draws many at once, each with a colour, a width and a style of its own. Take it for more than ten.

| `Line3D` | |
|---|---|
| `coords` | its points, `[Qt.vector3d(...), ...]` |
| `color`, `width` | |

| `LineBatch3D` | |
|---|---|
| `lines` | a list of `{ points, color, width, styleId }` |
| `widthUnits` | `LineBatch3D.World`, or `LineBatch3D.Pixel` for the same width from everywhere |
| `viewportSize` | needed for `Pixel`: `Qt.vector2d(view.width, view.height)` of the `View3D` |
| `orientation` | `LineBatch3D.Billboard` faces who looks, `LineBatch3D.Flat` lies on the ground |
| `styles` | what `styleId` counts in: `dash: [length, gap]`, `pattern` `"dash"`, `"dot"`, `"chevron"` or `"triangle"`, `flow` for how far it runs in a second, from the first point to the last, `glow` 0 to 1, `head: [length, width]` for an arrow |
| `flowAutoPlay` | lets `flow` run |

`dash`, and `width` with `LineBatch3D.World`, are in the scene's units. A flowing arrow line is the pattern `"chevron"` with a
`flow`; `head` is for a line that stands still.

Lines cannot be pointed at: put a small ball where people should.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    objectName: "Lines"

    Line3D {
        coords: Array.from({ length: 101 }, (_, i) => Qt.vector3d(i * 2 - 100, 80 + Math.sin(i / 8) * 25, 0))
        color: "#3d7bd9"
        width: 2
    }
    LineBatch3D {
        widthUnits: LineBatch3D.World
        flowAutoPlay: true
        styles: [
            { dash: [0, 0] },
            { dash: [6, 14], pattern: "chevron", flow: 30 },
            { dash: [0, 0], head: [3, 3] }
        ]
        lines: [
            { points: [Qt.vector3d(-100, 30, 0), Qt.vector3d(0, 30, 40), Qt.vector3d(100, 30, 0)], color: "#e0483d", width: 6, styleId: 1 },
            { points: [Qt.vector3d(-100, 10, 0), Qt.vector3d(100, 10, 0)], color: "#303a48", width: 3, styleId: 2 }
        ]
    }
}
```
