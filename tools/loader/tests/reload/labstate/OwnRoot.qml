// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A root that carries its own view state without the scene's parts (#656):
// viewState() and applyViewState() keep only "mode", so the root decides
// alone and its "player" part starts fresh after a reload. The loader names
// the part in its log once, not on every reload.

import QtQuick
import Clayground.Common

Item {
    id: root
    width: 320; height: 120

    property string mode: "walk"

    Item {
        id: player
        property int health: 100
    }

    SceneState {
        name: "player"
        target: player
        properties: ["health"]
    }

    function viewState() { return { mode: root.mode } }
    function applyViewState(s) { if (s && s.mode) root.mode = s.mode }

    function probe() { return { health: player.health, mode: root.mode } }

    Text { anchors.centerIn: parent; text: root.mode + " " + player.health }
}
