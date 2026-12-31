# limbs

Living things of one smooth skin that bends: an animal, a plant, a tentacle, a hand.

A `Limb3D` is a body along a line that is thick here and thin there. An animal has one for the trunk of its body, one
for neck and head, one for each leg and one for the tail. Those that belong together have one colour and begin inside
each other, so that they look like one piece.

| `Limb3D` | |
|---|---|
| `points` | the line at rest, `[Qt.vector3d(...), ...]`, with one point wherever it bends |
| `radii` | how thick it is at each point: as many numbers as points |
| `bend` | what moves it: for each point how far all after it is turned there, in degrees, as `Qt.vector3d(x, y, z)`. The turns add up; not more than 90 at one point |
| `flatEnd`, `flatStart` | cut off at the point, for a sole. Without it an end is round and reaches beyond its point |
| `color` | its colour |
| `joints`, `turns` | where each point is now and how it is turned, for what sits there |

Move it by `bend` alone and never by other `points`: then nothing gets longer. No more than three animals should move
at a time.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    id: snake
    objectName: "Snake"
    property real phase: 0
    FrameAnimation { running: true; onTriggered: snake.phase += frameTime * 3 }

    Limb3D {
        id: body
        objectName: "Body"
        readonly property int links: 9
        points: Array.from({ length: links }, (_, i) => Qt.vector3d(0, 9, i * 18 - 80))
        radii: Array.from({ length: links }, (_, i) => 3 + 6 * Math.sin((i + 1) / links * 2.4))
        bend: Array.from({ length: links }, (_, i) => Qt.vector3d(0, 25 * Math.sin(snake.phase - i * 0.9), 0))
        color: "#5b9e4b"
        pickable: true

        Node {
            position: body.joints[body.links - 1]
            rotation: body.turns[body.links - 1]
            Repeater3D {
                model: [-4, 4]
                Model {
                    required property int modelData
                    objectName: "Eye"
                    source: "#Sphere"
                    position: Qt.vector3d(modelData, 4, 5)
                    scale: Qt.vector3d(0.03, 0.03, 0.03)
                    pickable: true
                    materials: PrincipledMaterial { baseColor: "#1c1c1c" }
                }
            }
        }
    }
}
```
