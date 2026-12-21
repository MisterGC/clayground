// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671), question 6: a voxel world around the viewer. One
// StaticVoxelMap of n x n/4 x n voxels of 10 cm (default n = 96: 9.6 m
// square, 2.4 m high): a ground layer, hills, a wall and some pillars.
// Parameters: n (voxels along x and z), size (cm per voxel), edges (1/0).

import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    id: world
    property var rig
    readonly property int n: Number(Probe.param("n", "96"))
    readonly property real size: Number(Probe.param("size", "10"))
    property string status: "voxel n=" + n + " voxels=" + (n * Math.floor(n / 4) * n)
                            + " size=" + size + " ready=" + ready
    property bool ready: false

    StaticVoxelMap {
        id: map
        // centred under the viewer (a voxel map is centred in x and z on its position)
        position: Qt.vector3d(0, -world.size, 0)
        voxelCountX: world.n
        voxelCountY: Math.floor(world.n / 4)
        voxelCountZ: world.n
        voxelSize: world.size
        showEdges: Probe.param("edges", "1") === "1"
        useToonShading: true
        Component.onCompleted: {
            const n = world.n, h = Math.floor(n / 4);
            const t0 = Date.now();
            const shapes = [["box", [0, 0, 0, n, 1, n, "#4a6a3a"]]];
            // hills: a ring of spheres sunk into the ground, kept away from the centre
            for (let i = 0; i < 10; ++i) {
                const a = i * 2 * Math.PI / 10;
                const r = n * 0.35;
                shapes.push({ sphere: { pos: Qt.vector3d(n / 2 + Math.cos(a) * r, 0, n / 2 + Math.sin(a) * r),
                                        radius: n / 10 + (i % 3) * 2, colors: ["#5f8a4a", "#7a9f55", ["#8a7a5a", 0.3]] } });
            }
            shapes.push(["box", [2, 1, 2, n - 4, Math.floor(h * 0.6), 3, ["#b8a68b", "#c9b79c"]]]);   // back wall
            for (let p = 0; p < 6; ++p)   // pillars
                shapes.push(["box", [n / 2 - 18 + p * 7, 1, n / 2 - 12, 2, h - 2, 2, "#8c7fd0"]]);
            map.fill(shapes);
            world.ready = true;
            Probe.log("voxel fill ms " + (Date.now() - t0));
        }
    }
}
