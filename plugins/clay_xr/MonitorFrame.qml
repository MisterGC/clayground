// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D
import QtQuick3D.Helpers

/*!
    \internal
    What makes the still screen of XrScene look like a monitor (#706): a
    bezel around the picture and a power button with its light. Decoration
    only. It had a stand, which was better without.

    The picture lies in the plane z = 0 around this node's origin; the frame
    goes around it and leaves its size alone. All of it is one mesh drawn once,
    without the scene's lights: it is lit from above in its own shader.

    It is drawn after the cover that dims the room, so it stays as bright as
    the picture, and in front of everything, as the picture is. Depth cannot
    sort its parts then, so the mesh lists them from the back to the front.
*/
Model {
    id: frame

    // The picture's size
    property real width: 120
    property real height: 67.5
    // How far the frame goes beyond it: at the sides and the top, and below
    readonly property real rim: 1.8
    readonly property real chin: 4
    // The colour a teleport fades to, and how far it has
    property color coverColor: "black"
    property real fade: 0

    castsShadows: false
    receivesShadows: false
    pickable: false
    // The cover lies around the eye itself, so by distance it comes last
    depthBias: -1e6

    geometry: ProceduralMesh {
        readonly property var parts: frame._build(frame.width, frame.height)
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

    function _build(width, height) {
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
        const hw = width / 2, hh = height / 2, rim = frame.rim, chin = frame.chin;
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
