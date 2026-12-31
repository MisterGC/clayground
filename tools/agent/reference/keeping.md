# keeping

What stays when the scene is loaded again after a change, and what stays until the next start: points, places, settings.

After each change of a file the scene begins anew. A `SceneState` brings back what is to go on. A `KeyValueStore` keeps text
on the disk, also until tomorrow.

| `SceneState` | |
|---|---|
| `name` | its own name, a different one for each |
| `target`, `properties` | an object, and the names of its properties that are kept. Not those with a binding: it would be lost |
| `save`, `load` | functions instead, for what has to be built again: `save` returns plain data, and `load` gets it |

| `KeyValueStore` | |
|---|---|
| `name` | the name of the store |
| `set(key, value)`, `get(key, otherwise)`, `has(key)`, `remove(key)` | take `JSON.stringify` and `JSON.parse` for more than a text |

```qml
import QtQuick
import Clayground.Common
import Clayground.Storage

Rectangle {
    id: game
    property int points: 0
    property int best: 0
    anchors.fill: parent
    color: "#22303a"

    SceneState { name: "game"; target: game; properties: ["points"] }
    KeyValueStore { id: store; name: "clicking-game" }
    Component.onCompleted: best = Number(store.get("best", 0))

    Text {
        anchors.centerIn: parent
        color: "white"
        font.pixelSize: 40
        text: game.points + " of " + game.best
    }
    MouseArea {
        anchors.fill: parent
        onClicked: {
            ++game.points;
            if (game.points > game.best) {
                game.best = game.points;
                store.set("best", String(game.best));
            }
        }
    }
}
```
