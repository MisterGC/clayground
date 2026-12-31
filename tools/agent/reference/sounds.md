# sounds

Sounds made from a description, with no sound file: a croak, a bang, a bell, an engine, rain.

An `SfxPlayer` plays a `recipe`: a stack of `layers` that sound together. In the empty room take its `Sound3D` with the same
kind of `recipe` instead, which is heard from where it stands.

| `SfxPlayer` | |
|---|---|
| `recipe` | `({ layers: [ ... ] })`, with the round brackets |
| `play()`, `stop()` | |
| `loop` | plays it on and on |
| `volume`, `pan` | 0 to 1, and -1 for left to 1 for right |
| `error` | what is wrong with the recipe, or empty |

| Field of a layer | Meaning |
|---|---|
| `source` | `"sine"`, `"triangle"`, `"square"`, `"sawtooth"` for a tone, `"noise"` for wind, water, fire |
| `length`, `offset` | how long it lasts and when it begins, in ms, up to 10000 |
| `freq`, `gain` | the tone in Hz, the loudness in dB: 0 or less |
| `envelope` | `attack`, `decay`, `release` in ms, `sustain` 0 to 1. A blow has `decay` and `sustain: 0` |
| `pitch` | a tone that slides: `start` and `end` in semitones, `time` in ms |
| `filter` | `type` `"lowpass"`, `"highpass"` or `"bandpass"`, `cutoff` in Hz |
| `lfo` | trembling: `target` `"pitch"`, `"volume"` or `"cutoff"`, `rate` in Hz, `depth` |
| `burst` | the layer many times: `count` within `duration` |
| `fm` | metal and bells: `ratio`, `index` |
| `drive` | rough, in dB, 10 to 20 |

To hear it from a place in a 3D scene, give the player `placed: true` and take side and loudness from a `SoundPlace`:

| `SoundPlace` | |
|---|---|
| `position`, `listenerPosition`, `listenerRotation` | where it sounds, and where the ears are: the camera's `scenePosition` and `sceneRotation` |
| `reach` | how far away it can still be heard |
| `pan`, `loudness` | what comes of it, for the player |

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.Sound

Item {
    anchors.fill: parent

    View3D {
        anchors.fill: parent
        environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#cfe3f1" }
        PerspectiveCamera { id: ears; position: Qt.vector3d(0, 60, 300) }
        DirectionalLight { eulerRotation.x: -40; ambientColor: "#606060" }
        Box3D { id: bell; objectName: "Bell"; x: 100; width: 40; height: 50; depth: 40; color: "#d8a93a"; pickable: true }
    }
    SoundPlace {
        id: place
        position: bell.scenePosition
        listenerPosition: ears.scenePosition
        listenerRotation: ears.sceneRotation
        reach: 1500
    }
    SfxPlayer {
        id: ring
        placed: true
        pan: place.pan
        volume: place.loudness
        recipe: ({ layers: [
            { source: "sine", freq: 660, length: 1800, gain: -8, envelope: { attack: 2, decay: 1700, sustain: 0 },
              fm: { ratio: 2.76, index: 4, decay: 900, sustain: 0 } },
            { source: "noise", length: 30, gain: -14, envelope: { decay: 30, sustain: 0 }, filter: { type: "bandpass", cutoff: 3000 } }
        ] })
    }
    Timer { interval: 3000; running: true; repeat: true; triggeredOnStart: true; onTriggered: ring.play() }
}
```
