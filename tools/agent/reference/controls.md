# controls

Keys, a gamepad, or buttons on a touchscreen that steer something.

A `GameController` is one controller, whatever drives it: keys, a gamepad that is plugged in, or a touchscreen. An
`InputAction` is one action of a key or button, such as a jump, and tells a short press from a long one. Keys arrive only at
what has the focus: `focus: true` on the root, and `Keys.forwardTo` with the controller and every action.

| `GameController` | |
|---|---|
| `layout` | `"nes"`: a stick, A and B. `"full"`: two sticks and all buttons |
| `axisX`, `axisY` | -1 to 1, right and up are above 0 |
| `buttonAPressed`, `buttonBPressed` | |
| `selectKeyboard({ ... })` | which keys it takes: two for a stick, below 0 and above, and one for a button |
| `selectGamepad(number, stick)` | the first one is 0, and `true` takes its stick |

| `InputAction` | |
|---|---|
| `key`, `controller`, `controllerButton` | what starts it, a key and a button such as `"buttonA"` |
| `pressed`, `heldMs` | |
| `onTapped`, `onHoldStarted`, `onReleased` | a short press, a long one, the end of any |

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.GameController

Item {
    anchors.fill: parent
    focus: true
    Keys.forwardTo: [jump, pad]

    GameController {
        id: pad
        Component.onCompleted: selectKeyboard({
            axisX: [Qt.Key_Left, Qt.Key_Right], axisY: [Qt.Key_Down, Qt.Key_Up], buttonA: Qt.Key_J, buttonB: Qt.Key_K
        })
    }
    InputAction {
        id: jump
        key: Qt.Key_Space
        controller: pad
        controllerButton: "buttonA"
        onTapped: hop.restart()
    }
    FrameAnimation {
        running: true
        onTriggered: {
            car.x += pad.axisX * 200 * frameTime;
            car.z -= pad.axisY * 200 * frameTime;
        }
    }
    View3D {
        anchors.fill: parent
        environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#cfe3f1" }
        PerspectiveCamera { position: Qt.vector3d(0, 200, 400); eulerRotation.x: -25 }
        DirectionalLight { eulerRotation.x: -40; ambientColor: "#606060" }
        Box3D {
            id: car
            objectName: "Car"
            width: 60; height: 25; depth: 40
            color: "#e0483d"
            useToonShading: true
            pickable: true
            SequentialAnimation on y {
                id: hop
                running: false
                NumberAnimation { to: 60; duration: 200; easing.type: Easing.OutQuad }
                NumberAnimation { to: 0; duration: 200; easing.type: Easing.InQuad }
            }
        }
    }
}
```
