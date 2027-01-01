# characters

People who stand, walk, run, talk, point at things and show how they feel.

A `ParametricCharacter` is described by a few numbers. Its place is the ground between its feet, and it looks along `+z`.
Say where it stands by `position`: an `x` or `z` alone does nothing. It has gestures only while its `activity` is
`Character.Activity.Idle`. What goes along with it, a name for instance, is bound to its `position` and `height`, as below.

| `ParametricCharacter` | |
|---|---|
| `bodyHeight` | how large it is made. It gets about a quarter taller than that, by its large head: 135 for a grown-up of 170 |
| `height` | how tall it really is, to read only |
| `maturity`, `femininity`, `mass`, `muscle`, `realism` | 0 to 1: child to adult, manly to womanly, thin to thick, weak to strong, cartoon to lifelike |
| `skin`, `hairTone`, `eyeTone`, `topClothing`, `bottomClothing` | colours |
| `activity` | `Character.Activity.Idle`, `.Walking`, `.Running`, `.Using`, `.Fighting`. It moves its legs and does not go anywhere by that |
| `currentSpeed` | how far it has to go in a second for its steps to fit |
| `setEmotion(name)` | `"happy"`, `"sad"`, `"angry"`, `"surprised"`, `"disgust"`, `"neutral"` |
| `say(text, emotion)`, `stopSpeaking()` | speaks with a moving mouth, aloud where the computer has a voice |
| `pointAt(place)`, `presentAt(place)`, `lookAt(place)`, `nod()`, `thumbsUp()`, `stopGesture()` | a `place` is a `vector3d` of the whole scene |

What moves it:

| `PatrolController` | |
|---|---|
| `character` | whom it leads around: it changes their `position`, turns them and sets their `activity` |
| `minX`, `maxX`, `minZ`, `maxZ` | where it may go, counted as the `position` of the character |
| `minIdleTime`, `maxIdleTime` | how long it rests, in ms |

A `CharacterController` with `character`, `axisX` and `axisY` lets people steer it, see the page `controls`.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.Character3D

Node {
    objectName: "Two people"

    ParametricCharacter {
        id: guide
        objectName: "Guide"
        position: Qt.vector3d(-60, 0, 0)
        bodyHeight: 130
        maturity: 0.7; femininity: 0.8
        topClothing: "#2f9e62"
        Component.onCompleted: setEmotion("happy")
        Timer { interval: 1000; running: true; onTriggered: guide.pointAt(walker.scenePosition) }
    }
    ParametricCharacter {
        id: walker
        objectName: "Walker"
        position: Qt.vector3d(60, 0, 0)
        bodyHeight: 140
        mass: 0.7
        topClothing: "#d9603a"
    }
    PatrolController {
        character: walker
        minX: 20; maxX: 180
        minZ: -100; maxZ: 100
    }
    LabelBatch3D {
        position: walker.position.plus(Qt.vector3d(0, walker.height + 12, 0))
        sizeMode: LabelBatch3D.World
        pill: true
        halo: false
        labels: [{ position: Qt.vector3d(0, 0, 0), text: "Ben", color: "white", size: 12 }]
    }
}
```
