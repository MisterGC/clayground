// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A root with only half of the pair (#647): viewState() but no
// applyViewState(), and a SceneState part named like a key of what
// viewState() returns. The loader decides capture and restore by one rule -
// the root carries its own view state only with both functions - so the part
// gets its own state back, not the root's { player: { health: 1 } }, and the
// loader warns that the root's view state is not carried.

import QtQuick
import Clayground.Common

Item {
    id: root
    width: 320; height: 120

    Item {
        id: player
        property int health: 100
    }

    SceneState {
        name: "player"
        target: player
        properties: ["health"]
    }

    function viewState() { return { player: { health: 1 } } }

    function probe() { return { health: player.health } }

    Text { anchors.centerIn: parent; text: "health " + player.health }
}
