# music

Music that is made while it plays, for a mood or note by note, with no sound file.

- `MoodPlayer` makes music for a place by itself. The same `seed` always gives the same piece.
- `SynthInstrument` plays the notes you tell it. A note is a number: 60 is the middle C, and one more is a semitone.

| `MoodPlayer` | |
|---|---|
| `presetName` | `"forest"`, `"dungeon"`, `"village"`, `"cave"`, `"mountain"`, `"ocean"`, `"desert"`, `"snow"` |
| `scale` | `"major"`, `"minor"`, `"dorian"`, `"pentatonic"`, `"blues"` and more |
| `tempo`, `intensity`, `volume`, `seed` | beats a minute, 0 to 1, 0 to 1, any number |
| `ready`, `play()`, `stop()` | it can be played once it is `ready` |

| `SynthInstrument` | |
|---|---|
| `waveform` | `"sine"`, `"triangle"`, `"square"`, `"sawtooth"`, `"noise"` |
| `attack`, `decay`, `sustain`, `release` | in seconds, `sustain` 0 to 1 |
| `triggerNote(note, loudness, seconds)` | |
| `volume` | 0 to 1 |

```qml
import QtQuick
import Clayground.Sound

Item {
    MoodPlayer {
        presetName: "village"
        seed: 7
        volume: 0.4
        onReadyChanged: if (ready) play()
    }
    SynthInstrument {
        id: flute
        waveform: "triangle"
        attack: 0.02; decay: 0.1; sustain: 0.6; release: 0.2
        volume: 0.6
    }
    Timer {
        property int at: 0
        readonly property var tune: [72, 74, 76, 79, 76, 74]
        interval: 400
        running: true
        repeat: true
        onTriggered: { flute.triggerNote(tune[at], 0.8, 0.35); at = (at + 1) % tune.length; }
    }
}
```
