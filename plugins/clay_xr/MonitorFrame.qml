// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D
import QtQuick3D.Helpers

/*!
    \internal
    What makes the still screen of XrScene look like a monitor (#706): a
    bezel around the picture, a power button with its light, and a stand down
    to the ground. Decoration only.

    The picture lies in the plane z = 0 around this node's origin; the frame
    goes around it and leaves its size alone. All of it is one mesh drawn once,
    without the scene's lights: it is lit from above in its own shader.

    It is drawn after the cover that dims the room, so it stays as bright as
    the picture, and in front of everything, as the picture is. Depth cannot
    sort its parts then, so the mesh lists them from the back to the front.
*/
Model {
    id: frame

    // The picture's size, and how far below its middle the ground is
    property real width: 120
    property real height: 67.5
    property real standHeight: 160
    // The colour a teleport fades to, and how far it has
    property color coverColor: "black"
    property real fade: 0

    castsShadows: false
    receivesShadows: false
    pickable: false
    // The cover lies around the eye itself, so by distance it comes last
    depthBias: -1e6

    geometry: ProceduralMesh {
        readonly property var parts: frame._build(frame.width, frame.height, frame.standHeight)
        positions: parts.positions
        normals: parts.normals
        colors: parts.colors
        indexes: parts.indexes
    }
    materials: CustomMaterial {
        shadingMode: CustomMaterial.Unshaded
        depthDrawMode: Material.NeverDepthDraw
        sourceBlend: CustomMaterial.One
        destinationBlend: CustomMaterial.Zero
        property color coverColor: frame.coverColor
        property real fade: Math.max(0, Math.min(1, frame.fade))
        vertexShader: "monitor_frame.vert"
        fragmentShader: "monitor_frame.frag"
    }

    function _build(width, height, standHeight) {
        const positions = [], normals = [], colors = [], indexes = [];
        const v = (x, y, z) => Qt.vector3d(x, y, z);
        // Dark, since a headset shows them lighter than a window does. An
        // alpha of 0 marks what shines by itself.
        const body = Qt.vector4d(0.035, 0.037, 0.042, 1);
        const edge = Qt.vector4d(0.11, 0.115, 0.13, 1);
        const metal = Qt.vector4d(0.09, 0.095, 0.105, 1);
        const light = Qt.vector4d(0.45, 0.95, 0.72, 0);

        // Corners in a ring, turned so that the side the normal is on is seen
        function face(corners, normal, color) {
            const first = positions.length;
            for (const p of corners) {
                positions.push(p); normals.push(normal); colors.push(color);
            }
            for (let i = 1; i + 1 < corners.length; ++i) {
                const n = corners[i].minus(corners[0])
                          .crossProduct(corners[i + 1].minus(corners[0]));
                if (n.length() < 1e-6) continue;
                if (n.dotProduct(normal) > 0) indexes.push(first, first + i, first + i + 1);
                else indexes.push(first, first + i + 1, first + i);
            }
        }
        // The strip between two rings of as many points
        function band(from, to, normalAt, color) {
            for (let i = 0; i < from.length; ++i) {
                const j = (i + 1) % from.length;
                face([from[i], from[j], to[j], to[i]], normalAt(i, j), color);
            }
        }
        // The sides that can be seen from the front: a box without its back
        function box(x0, x1, y0, y1, z0, z1, color) {
            face([v(x0, y0, z0), v(x0, y1, z0), v(x0, y1, z1), v(x0, y0, z1)], v(-1, 0, 0), color);
            face([v(x1, y0, z0), v(x1, y1, z0), v(x1, y1, z1), v(x1, y0, z1)], v(1, 0, 0), color);
            face([v(x0, y1, z0), v(x1, y1, z0), v(x1, y1, z1), v(x0, y1, z1)], v(0, 1, 0), color);
            face([v(x0, y0, z1), v(x1, y0, z1), v(x1, y1, z1), v(x0, y1, z1)], v(0, 0, 1), color);
        }

        const hw = width / 2, hh = height / 2;
        const rim = 1.8, chin = 4;                  // sides and top, and below
        const back = -3.5, bevel = 0.9, front = 1.3;
        const steps = 5, round = 1.6;
        // Around the housing, pulled in by some
        function outline(inset, z) {
            const r = round - inset;
            const middles = [[hw + rim - round, hh + rim - round, 0],
                             [-(hw + rim - round), hh + rim - round, 90],
                             [-(hw + rim - round), -(hh + chin - round), 180],
                             [hw + rim - round, -(hh + chin - round), 270]];
            const ring = [];
            for (const [x, y, turn] of middles)
                for (let i = 0; i <= steps; ++i) {
                    const a = (turn + 90 * i / steps) * Math.PI / 180;
                    ring.push(v(x + r * Math.cos(a), y + r * Math.sin(a), z));
                }
            return ring;
        }
        // Around the picture, with as many points in each corner
        function opening(gap, z) {
            const ring = [];
            for (const [x, y] of [[1, 1], [-1, 1], [-1, -1], [1, -1]])
                for (let i = 0; i <= steps; ++i)
                    ring.push(v(x * (hw + gap), y * (hh + gap), z));
            return ring;
        }
        const outwards = (ring, z) => (i, j) => {
            const along = ring[j].minus(ring[i]);
            const n = along.length() < 1e-6 ? v(0, 0, 1) : v(along.y, -along.x, 0).normalized();
            return n.plus(v(0, 0, z)).normalized();
        };

        // The stand: a plate on the ground and a column that ends behind the
        // bar below the picture - the mesh is drawn over the picture, so
        // nothing behind may reach as high as it. With the eyes that near to
        // the ground there is no room for one.
        if (standHeight > hh + chin + 15) {
            box(-22, 22, -standHeight, -standHeight + 1.5, -18, 12, body);
            box(-2.5, 2.5, -standHeight + 1.5, -hh - chin + 0.5, -5, -2, metal);
        }

        const rear = outline(0, back), side = outline(0, bevel);
        band(rear, side, outwards(side, 0), body);
        const face0 = outline(0.4, front);
        band(side, face0, outwards(side, 1), edge);
        band(face0, opening(0.35, front), () => v(0, 0, 1), body);
        const inside = opening(0, 0);
        band(opening(0.35, front), inside, (i, j) => outwards(inside, 0.3)(j, i), body);

        // The button at the lower right, and its light beside it
        const bx = hw - 7, by = -hh - chin / 2 - 0.1;
        const disc = (x, y, z, r) => Array.from({ length: 16 }, (_, i) => {
            const a = i / 16 * 2 * Math.PI;
            return v(x + r * Math.cos(a), y + r * Math.sin(a), z);
        });
        const foot = disc(bx, by, front, 1.0), cap = disc(bx, by, front + 0.4, 0.85);
        band(foot, cap, outwards(foot, 0.3), edge);
        face(cap, v(0, 0, 1), Qt.vector4d(0.2, 0.21, 0.23, 1));
        face(disc(bx - 3, by, front, 0.4), v(0, 0, 1), light);

        return { positions: positions, normals: normals, colors: colors, indexes: indexes };
    }
}
