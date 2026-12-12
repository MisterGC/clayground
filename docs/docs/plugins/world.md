---
layout: docs
title: World Plugin
permalink: /docs/plugins/world/
---


The Clay World plugin provides comprehensive game world management for both 2D
and 3D games. It integrates canvas rendering, physics simulation, and SVG-based
level loading into cohesive world components. The plugin offers separate
implementations for 2D and 3D worlds while sharing common functionality like
scene loading and entity management.

## Getting Started

To use the Clay World plugin in your QML files:

```qml
import Clayground.World
```

## Core Components

- **ClayWorld2d** - Complete 2D game world with Box2D physics, ClayCanvas rendering, and camera following
- **ClayWorld3d** - Complete 3D game world with Qt Quick 3D physics and WASD/orbit camera controls (desktop only: `QtQuick3D.Physics` is not in the Web Runtime)
- **ClayWorldBase** - Shared base functionality for scene loading and entity management
- **SceneLoader2d** - Loads entities from SVG files into 2D worlds
- **SceneLoader3d** - Loads entities from SVG files into 3D worlds
- **Minimap2d** - Miniature map view of a 2D world
- **Box3DBody** - 3D physics-enabled box shape (desktop only, like ClayWorld3d)

## Usage Examples

### Basic 2D World

```qml
import QtQuick
import Clayground.World
import Clayground.Physics

ClayWorld2d {
    id: gameWorld
    anchors.fill: parent

    // World setup
    xWuMin: 0
    xWuMax: 100
    yWuMin: 0
    yWuMax: 50

    // Physics
    gravity: Qt.point(0, 10)

    // Camera follows player
    observedItem: player

    RectBoxBody {
        id: player
        xWu: 10
        yWu: 10
        widthWu: 2
        heightWu: 2
        color: "blue"
        bodyType: Body.Dynamic
    }
}
```

### Level Loading from SVG

```qml
ClayWorld2d {
    id: world
    scene: "levels/level1.svg"
    loadMapAsync: true

    // Register components for SVG loading
    components: new Map([
        ["Wall", wallComponent],
        ["Enemy", enemyComponent],
        ["Collectible", coinComponent]
    ])

    Component {
        id: wallComponent
        RectBoxBody {
            color: "#333333"
            bodyType: Body.Static
        }
    }

    Component {
        id: enemyComponent
        RectBoxBody {
            color: "red"
            bodyType: Body.Dynamic
        }
    }

    onMapLoaded: {
        console.log("Level loaded!")
    }
}
```

An entity made from a map element is named after the element's SVG id: its
`objectName` is `"enemy-3"` for `<rect id="enemy-3" ...>`, unless its
component or the element's `properties` give it another name.

### State Across Reloads

In the Dojo a `ClayWorld2d` keeps its entities across a reload: every entity
with an `objectName` and a dynamic or kinematic body comes back with its
place, rotation and velocity, map entities under their SVG id. `entityKey`
names another property to keep entities by, for a game that uses
`objectName` as a type tag; `keepState: false` leaves an entity out; a saved
state no entity takes is dropped after `stateWaitMs` (one second).
`Clayground.restoring` is true until the first step of a world that put an
entity back, so a contact handler can skip the effect of the contacts that begin
again. See [Keeping State Across
Reloads](https://clayground.mistergc.dev/docs/manual/scene-state/#a-2d-world-keeps-its-entities)
for what is kept and what is not.

A `ClayWorld3d` does the same for the entities in its `root`: a dynamic body
comes back with its place, rotation and velocity - measured from the last two
frames of its physics world, since Qt Quick 3D has no way to read it - a
kinematic body with its kinematic pose, a character controller with its place
and rotation. Static bodies stand where the code puts them. See [A 3D world
keeps its
entities](https://clayground.mistergc.dev/docs/manual/scene-state/#a-3d-world-keeps-its-entities).
Its free camera comes back with its place and direction in the same part,
unless `keepCameraState` is false; a camera that follows an object is not
kept. See [A 3D scene keeps its
camera](https://clayground.mistergc.dev/docs/manual/scene-state/#a-3d-scene-keeps-its-camera).

### 3D World Setup

```qml
ClayWorld3d {
    id: world3d
    anchors.fill: parent

    // World size
    xWuMax: 200
    zWuMax: 200

    // Camera setup
    observedObject: player3d

    Box3DBody {
        id: player3d
        position: Qt.vector3d(50, 10, 50)
        width: 20
        height: 20
        depth: 20
        color: "orange"
    }

    // Load 3D scene
    scene: "levels/3d_level.svg"
    components: new Map([
        ["Platform", platform3dComponent]
    ])
}
```

### Areas in a 3D World

A polygon in the map - a lake, a plaza, a building footprint - becomes a 3D
entity the same way a rectangle does: its description names a registered
component, and the loader hands over the ring in world coordinates plus the
SVG fill as `color`. A `Poly3D` needs nothing else.

```qml
ClayWorld3d {
    id: world
    scene: "levels/town.svg"
    components: new Map([["Area", areaComponent]])

    Component {
        id: areaComponent
        Poly3D { useToonShading: true }
    }
}
```

Height is not a mechanism of its own: it rides the `properties` section every
loaded entity has, so a footprint that should stand up says so in its SVG
description.

```json
{"component":"Area","properties":{"extrude":12}}
```

The scene coordinates a loader works in are Y-up with the origin at the map's
bottom left, while a 3D world spans `x: [0, xWuMax]` and `z: [0, zWuMax]`. So
the map's Y becomes `zWuMax - y` - the conversion `SceneLoader3d::toWorldRing()`
does, and the same one the rectangle handler applies to a rectangle's center.
Seen from above, the world is the SVG as it was drawn.

A polygon whose description names no registered component is not dropped: it
reaches `polygonLoaded` with its scene points untouched, so a sandbox can build
something the loader would not have guessed - an area with holes, for instance,
which an SVG polygon cannot express on its own.

```qml
ClayWorld3d {
    id: world

    onPolygonLoaded: (id, groupId, points, fillColor, strokeColor, description) => {
        let ring = points.map(p => Qt.vector2d(p.x, world.zWuMax - p.y));
        pondComponent.createObject(world.root, {vertices: ring, color: fillColor});
    }
}
```

See `demo/Sandbox3dScene.qml` and `demo/areas.svg` for both routes side by side.

### Minimap Implementation

```qml
ClayWorld2d {
    id: mainWorld
    // ... world setup
}

Minimap2d {
    world: mainWorld
    width: 200
    height: 150

    anchors.right: parent.right
    anchors.top: parent.top
    anchors.margins: 20

    // Map entity types to minimap representations
    typeMapping: new Map([
        ["Player", playerDotComponent],
        ["Enemy", enemyDotComponent],
        ["Wall", wallRectComponent]
    ])

    Component {
        id: playerDotComponent
        Rectangle {
            color: "green"
            radius: width * 0.5
        }
    }

    Component {
        id: enemyDotComponent
        Rectangle { color: "red" }
    }
}
```

### Dynamic Entity Creation

```qml
ClayWorld2d {
    id: world

    function spawnEnemy(x, y) {
        let enemy = enemyComponent.createObject(room, {
            xWu: x,
            yWu: y
        })
        return enemy
    }

    Component {
        id: enemyComponent
        RectBoxBody {
            widthWu: 2
            heightWu: 2
            color: "red"
            bodyType: Body.Dynamic
        }
    }

    Timer {
        interval: 5000
        repeat: true
        running: true
        onTriggered: {
            world.spawnEnemy(
                Math.random() * world.xWuMax,
                Math.random() * world.yWuMax
            )
        }
    }
}
```

### Custom Scene Loading

```qml
ClayWorld2d {
    id: world

    onPolylineLoaded: (id, groupId, points, fillColor, strokeColor, description) => {
        // Handle patrol paths
        if (description.includes("patrol_path")) {
            createPatrolPath(id, points)
        }
    }

    onGroupAboutToBeLoaded: (id, description) => {
        console.log("Loading group:", id)
    }

    onMapEntityCreated: (obj, groupId, compName) => {
        // Post-process loaded entities
        if (compName === "Enemy") {
            obj.target = player
        }
    }
}
```

### Physics Configuration

```qml
ClayWorld2d {
    // Platformer physics
    gravity: Qt.point(0, 20)
    timeStep: 1/60

    // Top-down physics
    // gravity: Qt.point(0, 0)

    // Debug rendering
    debugPhysics: true
    debugRendering: true

    // Pause physics
    MouseArea {
        anchors.fill: parent
        onClicked: parent.physicsEnabled = !parent.physicsEnabled
    }
}
```

## Best Practices

1. **Scene Organization**: Use SVG groups to organize level elements logically.

2. **Component Registration**: Register all components before loading scenes.

3. **Async Loading**: Use `loadMapAsync: true` for large levels to prevent UI freezing.

4. **World Units**: Always work in world units for consistency across different screen sizes.

5. **Entity Management**: Use the `room` container for proper entity lifecycle management.

6. **Performance**: Limit physics bodies and use static bodies where possible.

## Technical Implementation

The Clay World plugin provides:

- **Unified World Management**: Common base for 2D and 3D worlds
- **SVG Scene Loading**: Parse SVG files with JSON metadata for game entities
- **Physics Integration**: Seamless Box2D (2D) and Qt Quick 3D Physics integration
- **Camera Systems**: Automatic following for 2D, orbit/WASD controls for 3D
- **Async Loading**: Non-blocking entity creation for smooth gameplay
- **Component Factory**: Map SVG descriptions to QML components

The plugin handles coordinate transformations, physics body creation, and proper parent-child relationships automatically, making it easy to create complex game worlds from simple SVG layouts.

## API Reference

{% include api/world.html %}
