# instruments

What shows a measured value: a dial with a needle, a bar, a thermometer, digits.

They come from `Clayground.Lab` and are flat. In a 3D scene they stand on a small screen: a `Node` with
`scale: Qt.vector3d(0.2, 0.2, 0.2)`, in which five pixels are one unit, and in it an item with `x: -width / 2; y: -height`.

| `Gauge` | |
|---|---|
| `value`, `unit`, `symbol` | what it shows, and the letters on its face |
| `ranges` | what the end of its scale can be, `[1, 10, 100]`: it takes the one that fits |
| `showValue` | the number as well |

All the others take what they show from an `InstrumentScale`, which several can share:

| `InstrumentScale` | |
|---|---|
| `value` or `probe`, `unit`, `min`, `max` | the value itself or the name of a `Probe`, and from where to where it goes |
| `okUntil`, `warnUntil` | up to where it is green, and up to where yellow |
| `damping` | how slowly it follows, in seconds |

| `BarFace` | |
|---|---|
| `scale`, `label`, `showValue` | `ColumnFace` is the same upright, and `DigitFace` shows digits |

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.Lab

Node {
    id: panel
    objectName: "Panel"
    property real pressure: 2
    SequentialAnimation on pressure {
        loops: Animation.Infinite
        NumberAnimation { to: 9; duration: 3000 }
        NumberAnimation { to: 1; duration: 3000 }
    }
    InstrumentScale { id: bar; value: panel.pressure; unit: "bar"; min: 0; max: 10; okUntil: 6; warnUntil: 8 }

    Box3D { objectName: "Board"; z: -2.5; width: 84; height: 48; depth: 4; color: "#e8edf2"; useToonShading: true; pickable: true }
    Node {
        position: Qt.vector3d(0, 4, 0)
        scale: Qt.vector3d(0.2, 0.2, 0.2)
        Row {
            x: -width / 2
            y: -height
            spacing: 15
            Gauge { width: 200; height: 170; value: panel.pressure; unit: "bar"; symbol: "bar"; ranges: [10]; showValue: true }
            Column {
                spacing: 15
                BarFace { width: 180; height: 60; scale: bar; label: "Pressure" }
                DigitFace { width: 180; height: 70; scale: bar; label: "Now" }
            }
        }
    }
}
```
