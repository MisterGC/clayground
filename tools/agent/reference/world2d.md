# world2d

A flat game world with physics: a player, walls, things that fall and are pushed, and a view that follows.

A `ClayWorld2d` has units of its own. `y` goes up, and `xWu` and `yWu` of a body are its upper left corner. The bodies stand
in it as its children. **A speed is counted downwards**, as Box2D has it: `linearVelocity.y = -10` jumps, and `gravity`
is `Qt.point(0, 10)`.

| `ClayWorld2d` | |
|---|---|
| `xWuMin`, `xWuMax`, `yWuMin`, `yWuMax` | how large it is |
| `pixelPerUnit` | how large one unit is |
| `gravity` | `Qt.point(0, 10)`, or `Qt.point(0, 0)` when it is seen from above |
| `observedItem` | whom the view follows |
| `components` | `new Map()`, unless a map is loaded with `scene` |
| `physics` | the clock of the world, for a `PhysicsTimer` |

| `RectBoxBody` | |
|---|---|
| `xWu`, `yWu`, `widthWu`, `heightWu`, `color` | |
| `bodyType` | `Body.Dynamic` falls, `Body.Static` holds, `Body.Kinematic` moves by your code |
| `linearVelocity`, `fixedRotation` | its speed, and `true` for somebody who does not tip over |
| `density`, `friction`, `restitution` | how heavy, how rough, and how it bounces |
| `sensor` | `true`: it notices others and stops nobody |

`CircleBody` has `radiusWu` instead of width and height, `ImageBoxBody` a picture as `source`. A `CollisionTracker` with
`fixture: player.fixture` says `onBeginContact: entity => ...` and `onEndContact`.

In a world seen from above, with `gravity: Qt.point(0, 0)`, `Clayground.Behavior` has `MoveTo` with `destXWu` and `destYWu`,
and `FollowPath` with `wpsWu: [Qt.point(...), ...]` and `repeat`. They stand in the body they move, and need `world`,
`running: true` and `desiredSpeed`. With gravity their goals fall down, so move a body by its `linearVelocity` there.

```qml
import QtQuick
import Box2D
import Clayground.World
import Clayground.Physics

Rectangle {
    anchors.fill: parent
    color: "#cfe3f1"

    ClayWorld2d {
        id: world
        anchors.fill: parent
        xWuMax: 30; yWuMax: 16
        pixelPerUnit: width / 30
        gravity: Qt.point(0, 10)
        components: new Map()

        RectBoxBody { objectName: "Ground"; xWu: 0; yWu: 2; widthWu: 30; heightWu: 2; color: "#8fb56a"; bodyType: Body.Static }
        RectBoxBody {
            id: player
            objectName: "Player"
            xWu: 4; yWu: 6; widthWu: 1; heightWu: 2
            color: "#e0483d"
            bodyType: Body.Dynamic
            fixedRotation: true
            density: 1
            property bool onGround: false
            CollisionTracker {
                fixture: player.fixture
                onBeginContact: entity => { if (entity.objectName === "Ground") player.onGround = true; }
                onEndContact: entity => { if (entity.objectName === "Ground") player.onGround = false; }
            }
            // It jumps by itself now and then
            Timer { interval: 1500; running: true; repeat: true; onTriggered: if (player.onGround) player.linearVelocity.y = -7 }
        }
        CircleBody { objectName: "Ball"; xWu: 10; yWu: 12; radiusWu: 0.7; color: "#4a90d9"; bodyType: Body.Dynamic; density: 1; restitution: 0.7 }
        RectBoxBody {
            id: lift
            objectName: "Lift"
            xWu: 18; yWu: 5; widthWu: 5; heightWu: 0.5
            color: "#ffaa22"
            bodyType: Body.Kinematic
            linearVelocity.y: -1.5
            Timer { interval: 3000; running: true; repeat: true; onTriggered: lift.linearVelocity.y *= -1 }
        }
    }
}
```
