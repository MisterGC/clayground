# scene

A whole sandbox in 3D: the view, light with shadows, a ground, and a camera that people turn with the mouse.

Take this when a sandbox has no 3D scene yet. The camera is an `OrbitCamera3D`; it looks at its `pivot` from
`distance` away. `OrbitInput3D` turns it: the right button drags around, the middle one moves, the wheel zooms. The
left button stays free for the scene. All other pages with a `Node` as root go into such a `View3D`.

| `OrbitCamera3D` | |
|---|---|
| `pivot`, `distance` | what it looks at, and from how far away |
| `yaw`, `pitch` | from which side, and how steeply from above, in degrees |
| `minDistance`, `maxDistance` | how near and how far the wheel goes |
| `focusOn(node)`, `orbitBy(yaw, pitch)` | glides to a thing, turns by so many degrees |

| `OrbitInput3D` | |
|---|---|
| `rig`, `view` | the `OrbitCamera3D` and the `View3D` |
| `begin(x, y, button, modifiers)`, `move(x, y)`, `end()`, `wheel(delta, x, y)` | what a `MouseArea` over the scene hands on to it, as below |

`pickable: true` on a `Model` lets people point at it, and `objectName` is the name it is called by.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Item {
    anchors.fill: parent

    View3D {
        id: view
        anchors.fill: parent
        camera: rig.camera
        environment: SceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: "#cfe3f1"
            antialiasingMode: SceneEnvironment.MSAA
        }
        OrbitCamera3D { id: rig; pivot: Qt.vector3d(0, 40, 0); distance: 400; pitch: 25; minDistance: 50; maxDistance: 2000 }
        DirectionalLight {
            eulerRotation: Qt.vector3d(-45, -35, 0)
            ambientColor: "#707070"
            castsShadow: true
            shadowMapQuality: Light.ShadowMapQualityHigh
            shadowMapFar: 2000
        }
        Box3D {
            objectName: "Ground"
            y: -10
            width: 600; height: 10; depth: 600
            color: "#8fb56a"
            useToonShading: true
            pickable: true
        }
        Box3D {
            objectName: "House"
            width: 100; height: 80; depth: 80
            color: "#d98a4a"
            useToonShading: true
            pickable: true
        }
    }
    OrbitInput3D { id: nav; rig: rig; view: view }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.RightButton | Qt.MiddleButton
        onPressed: mouse => nav.begin(mouse.x, mouse.y, mouse.button, mouse.modifiers)
        onPositionChanged: mouse => nav.move(mouse.x, mouse.y)
        onReleased: nav.end()
        onWheel: wheel => nav.wheel(wheel.angleDelta.y, wheel.x, wheel.y)
    }
}
```
