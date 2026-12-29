// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQml
import Clayground.Sound

// The microphone for a question to the agent and the voice of its answer
// (#761). It runs in an engine of its own, so a save of the sandbox, which
// replaces the sandbox's engine, does not touch it.
QtObject {
    readonly property SpeechRecorder recorder: SpeechRecorder {}
    // From where the character stands (#763). `placed: false` is from the middle.
    readonly property SpeechPlayer player: SpeechPlayer { placed: true }
}
