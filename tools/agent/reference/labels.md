# labels

Words in a 3D scene that always face whoever looks: names, numbers, notes with a line to the thing they are about.

- `LabelBatch3D` is for many short ones, and works in a headset as well.
- `Label3D` is a note on one thing: it follows that thing and can have a line to it. It has to be told the `View3D`, and
  belongs right into it and not into a `Node` that is moved.

| `LabelBatch3D` | |
|---|---|
| `labels` | a list of `{ position, text, color, size }` |
| `sizeMode` | `LabelBatch3D.World`: `size` is in the scene's units. `LabelBatch3D.Screen`: in pixels, and then it needs `viewportSize: Qt.vector2d(view.width, view.height)` |
| `pill`, `pillColor` | a rounded plate behind the words |
| `halo`, `haloColor` | an outline around the letters |

| `Label3D` | |
|---|---|
| `view` | the `View3D`, which has to have its `camera` set, as below |
| `text`, `anchorNode` or `anchorPosition` | what it says, and what it belongs to |
| `labelOffset`, `showLeader` | how far away it stands, and whether a line goes to the thing |

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    objectName: "Labels"

    Repeater3D {
        id: columns
        readonly property var data3: [{ name: "Mon", value: 40 }, { name: "Tue", value: 75 }, { name: "Wed", value: 55 }]
        model: data3
        Box3D {
            required property int index
            required property var modelData
            objectName: modelData.name
            x: index * 60 - 60
            width: 30; height: modelData.value; depth: 30
            color: "#4a90d9"
            useToonShading: true
            pickable: true
        }
    }
    LabelBatch3D {
        sizeMode: LabelBatch3D.World
        pill: true
        halo: false
        pillColor: "#d9303a48"
        labels: columns.data3.map((d, i) => ({
            position: Qt.vector3d(i * 60 - 60, d.value + 14, 0), text: d.name + " " + d.value, color: "white", size: 10
        }))
    }
}
```

A whole scene with a note on a thing:

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

View3D {
    id: view
    anchors.fill: parent
    environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#cfe3f1" }
    camera: PerspectiveCamera { position: Qt.vector3d(0, 80, 300); eulerRotation.x: -10 }
    DirectionalLight { eulerRotation.x: -40 }

    Box3D { id: engine; objectName: "Engine"; width: 80; height: 50; depth: 50; color: "#d98a4a"; pickable: true }
    Label3D {
        view: view
        anchorNode: engine
        text: "The engine"
        labelOffset: Qt.vector3d(60, 90, 0)
        showLeader: true
    }
}
```
