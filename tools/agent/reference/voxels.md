# voxels

Things and landscapes built of small cubes, as in Minecraft: a hill, a castle, a tree, a creature.

- `StaticVoxelMap` is for what seldom changes, also when it is large. It can be pointed at.
- `DynamicVoxelMap` is for what changes all the time. It has the same properties and functions, but cannot be pointed at.

The place of a map is the middle of its foot. Voxels are counted from a corner: `x`, `y` and `z` from 0 to one less than
the count, and `y` is up. A voxel that was never set is empty.

| `StaticVoxelMap` | |
|---|---|
| `voxelCountX`, `voxelCountY`, `voxelCountZ` | how many voxels it has room for |
| `voxelSize`, `spacing` | how large one is, and the gap between two, 0 at first |
| `set(x, y, z, color)`, `get(x, y, z)` | one voxel. The colour `"transparent"` takes it away |
| `fill(shapes)` | whole bodies, see below |
| `width`, `height`, `depth` | how large the map is, to read only |
| `useToonShading`, `showEdges`, `edgeColor` | how it looks |

`fill` takes a list. Each body has `pos`, its place in voxels, and `colors`: one colour, a list, or a list with shares such
as `[["green", 0.8], ["yellow", 0.2]]`. `noise` from 0 to 1 makes its surface rough.
A later body goes over an earlier one, and one with `colors: "transparent"` cuts a hole: a gate, a window.

- `{ box: { pos, width, height, depth, colors } }`: `pos` is its lowest corner, at the smallest `x`, `y` and `z`
- `{ sphere: { pos, radius, colors } }`: `pos` is its middle
- `{ cylinder: { pos, radius, height, colors } }`: `pos` is the middle of its foot, and it is one voxel higher than
  `height`

Do all of it in `Component.onCompleted`. The map is worked out anew after each `set`, so make what is large by `fill`,
which does that once for its whole list.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    objectName: "Voxel island"

    StaticVoxelMap {
        objectName: "Island"
        voxelCountX: 24; voxelCountY: 24; voxelCountZ: 24
        voxelSize: 5
        useToonShading: true
        pickable: true
        Component.onCompleted: {
            fill([
                { cylinder: { pos: Qt.vector3d(12, 0, 12), radius: 11, height: 3, colors: ["#5f9e4c", "#6fae5a"] } },
                { cylinder: { pos: Qt.vector3d(12, 3, 12), radius: 1, height: 8, colors: "#7a5230" } },
                { sphere: { pos: Qt.vector3d(12, 14, 12), radius: 5, colors: [["#3f8f3a", 0.8], ["#e0483d", 0.2]], noise: 0.2 } }
            ]);
            // A path to the tree, voxel by voxel
            for (let z = 14; z < 23; ++z) set(12, 3, z, "#d8c08a");
        }
    }
}
```
