// (c) Clayground Contributors - MIT License, see "LICENSE" file

// A sound that comes from where this node is: from the left or the right, and
// louder the nearer somebody stands. What it sounds like is written in `recipe`,
// no file is needed. Once with play(), on and on while `on` is true.

import QtQuick
import QtQuick3D
import Clayground.Sound

Node {
    id: sound

    property var recipe: ({})
    property bool on: false
    property real volume: 1             // 0 to 1
    property real reach: 1000           // how far off it is heard, in centimetres
    readonly property bool sounding: player.playing
    // Why it is silent, or ""
    readonly property string error: player.recipe === undefined ? "it has no recipe" : player.error
    onErrorChanged: if (_ready) _tell()

    // Once. A sound that goes on and on does so anyway.
    function play() {
        if (on) return;
        _listen();
        player.loop = false;
        player.play();
    }

    // What is heard of it here and now
    readonly property alias pan: player.pan
    readonly property alias loudness: player.volume

    property bool _ready: false
    Component.onCompleted: {
        let node = parent;
        while (node && !node.ears) node = node.parent;
        _room = node || null;
        _ready = true;
        _tell();
    }

    readonly property bool _goesOn: on && _ready && player.loaded
    on_GoesOnChanged: {
        player.stop();
        if (!_goesOn) return;
        _listen();
        player.loop = true;
        player.play();
    }

    // Asked again and again and not bound: a head in a headset tells nobody
    // that it moved
    property var _room: null
    property bool _heard: false
    function _listen() {
        const ears = _room ? _room.ears() : null;
        if (!ears) return;
        place.position = scenePosition;
        place.listenerPosition = ears.at;
        place.listenerRotation = ears.turned;
        _heard = true;
    }
    Timer {
        interval: 30
        repeat: true
        running: player.playing
        onTriggered: sound._listen()
    }

    SoundPlace { id: place; reach: sound.reach }
    SfxPlayer {
        id: player
        placed: true
        recipe: sound.recipe
        pan: place.pan
        // Quiet while somebody speaks into this device: a volcano beside them
        // would be in their question to the agent
        volume: sound._heard && !SpeechState.recording ? sound.volume * place.loudness : 0
    }

    function _tell() {
        if (error !== "")
            console.warn("empty-room: a sound is silent - " + error);
        if (_room) _room.tellSound(sound, error);
    }
}
