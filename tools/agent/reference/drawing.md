# drawing

Flat drawings in units of their own instead of pixels: shapes, words, arrows and diagrams, also as if drawn with chalk.

A `ClayCanvas` shows a piece of a flat world. In it `y` goes up, and `xWu` and `yWu` of a thing are its upper left corner.
Everything in it needs `canvas:` and stands in the `ClayCanvas`. Import it by a name, as here: some of its types are
called like Qt's own. What is to lie over something else needs a higher `z`: the order in the file does not decide it.

| `Canv.ClayCanvas` | |
|---|---|
| `worldXMin`, `worldXMax`, `worldYMin`, `worldYMax` | how large its world is |
| `pixelPerUnit` | how large one unit is |
| `fit(xMin, yMin, xMax, yMax)` | shows this part whole |
| `observedItem` | what the view follows |

| `Canv.Poly` | |
|---|---|
| `vertices` | its points, `[{ x: 0, y: 0 }, ...]`. With a `fillColor` it is closed |
| `strokeColor`, `strokeWidth`, `fillColor` | |
| `sketch` | `"chalk"` or `"marker"`, also for the others |
| `progress` | 0 to 1: how much of it is drawn already |

Beside it there are `Canv.Rectangle` with `widthWu` and `heightWu`, `Canv.Text` with `fontSizeWu`, `Canv.Image`, `Canv.Connector` with
`from`, `to`, `attach: "edge"` and `arrow` `"to"`, `"from"` or `"both"`, and `Canv.Axes` for a chart.

```qml
import QtQuick
import Clayground.Canvas as Canv

Rectangle {
    anchors.fill: parent
    color: "#f4f1ea"

    Canv.ClayCanvas {
        id: board
        anchors.fill: parent
        worldXMin: 0; worldXMax: 20
        worldYMin: 0; worldYMax: 12
        pixelPerUnit: Math.min(width / 20, height / 12)

        Canv.Rectangle { id: sun; canvas: board; xWu: 2; yWu: 9; widthWu: 4; heightWu: 2.5; color: "#ffcc33"; radius: 8 }
        Canv.Rectangle { id: plant; canvas: board; xWu: 13; yWu: 9; widthWu: 4; heightWu: 2.5; color: "#6fae5a"; radius: 8 }
        Canv.Connector { canvas: board; from: sun; to: plant; attach: "edge"; arrow: "to"; color: "#303a48"; strokeWidth: 3 }
        Canv.Text { canvas: board; z: 1; xWu: 2.4; yWu: 8.3; text: "Sun"; fontSizeWu: 1 }
        Canv.Text { canvas: board; z: 1; xWu: 13.4; yWu: 8.3; text: "Plant"; fontSizeWu: 1 }
        Canv.Poly {
            canvas: board
            vertices: Array.from({ length: 41 }, (_, i) => ({ x: 2 + i * 0.4, y: 3 + Math.sin(i / 4) }))
            strokeColor: "#3d7bd9"
            strokeWidth: 4
            sketch: "chalk"
            NumberAnimation on progress { from: 0; to: 1; duration: 2000 }
        }
    }
}
```
