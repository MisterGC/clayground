// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D
import QtQuick3D.Helpers

/*!
    \internal
    What XrScene draws of its notes (#735): a mark at the place of each, and the
    text of those that are near or pointed at. All texts at once would hide the
    scene.

    A part of the scene, so the still screen shows it, too. Nothing in it answers
    a ray of Qt's: a note is no ground, no wall and nothing the laser pointer
    meets. meets() says which note is on a line.

    It knows nothing about VR, so a test runs it in a window.
*/
Node {
    id: marks

    required property SceneNotes notes
    // Where the person looks from, in the scene
    property vector3d eye: Qt.vector3d(0, 0, 0)
    // The note the beam is on, 0 for none
    property int pointed: 0
    // Not while a page stands in front of the person
    property bool texts: true

    // Up to here, in scene units, a text shows by itself; no more than so many
    property real near: 250
    readonly property int most: 12
    // The mark is 6 high at its place, and from here on as large as it looks
    // there: a degree, some 25 pixels of a Quest 3
    readonly property real _apart: 350
    readonly property real _height: 6 * enlarge
    // A text is 2 cm high up to a metre and a half, and then stays as large as
    // it looks there, a bit less than a degree
    readonly property real _textApart: 150
    readonly property real _textScale: 0.07 * enlarge
    // How much larger all of it is where a degree has fewer pixels, as in a window
    property real enlarge: 1

    // The notes whose text shows, by id
    property var _shown: []
    function _size(distance, apart) { return Math.max(1, distance / apart); }

    // The notes as plain numbers, for what looks at all of them, some of it on
    // every frame: a vector's parts take longer to read
    readonly property var _flat: notes ? notes._list.map(n =>
        [n.position.x, n.position.y, n.position.z, n.normal.x, n.normal.y, n.normal.z, n.id]) : []

    // Once in a while and not for every frame
    function _choose() {
        if (!notes) return;         // still being made
        const found = [];
        if (texts) {
            const ex = eye.x, ey = eye.y, ez = eye.z, far = near, on = pointed;
            for (const n of _flat) {
                const x = n[0] - ex, y = n[1] - ey, z = n[2] - ez;
                const d = Math.sqrt(x * x + y * y + z * z);
                if (n[6] === on) found.push({ id: n[6], d: -1 });
                else if (d <= far) found.push({ id: n[6], d: d });
            }
            found.sort((a, b) => a.d - b.d);
        }
        const ids = found.slice(0, most).map(f => f.id).sort((a, b) => a - b);
        if (ids.join() !== _shown.join()) _shown = ids;
    }
    onPointedChanged: _choose()
    onTextsChanged: _choose()
    property bool _made: false
    Component.onCompleted: { _made = true; _arrange(); _choose(); }
    Connections {
        target: marks.notes
        function onChanged() { marks._choose(); }
    }
    Timer { interval: 150; repeat: true; running: marks.texts; onTriggered: marks._choose() }

    // The first note along a line of length 1, no further than reach: its mark,
    // or its text where one shows. {id, distance}, null for none. A mark is met
    // a little beside it, too: from far away a hand is not that steady.
    function meets(from, direction, reach) {
        const fx = from.x, fy = from.y, fz = from.z;
        const dx = direction.x, dy = direction.y, dz = direction.z;
        const ex = eye.x, ey = eye.y, ez = eye.z, apart = _apart, height = _height;
        let id = 0, best = reach;
        for (const n of _flat) {
            const wx = n[0] - ex, wy = n[1] - ey, wz = n[2] - ez;
            const s = Math.max(1, Math.sqrt(wx * wx + wy * wy + wz * wz) / apart);
            const out = height / 2 * s, r = height * 0.75 * s;
            const x = n[0] + n[3] * out - fx, y = n[1] + n[4] * out - fy, z = n[2] + n[5] * out - fz;
            const along = x * dx + y * dy + z * dz;
            const off = x * x + y * y + z * z - along * along;
            if (along <= 0 || off > r * r) continue;
            const t = Math.max(0, along - Math.sqrt(r * r - off));
            if (t < best) { best = t; id = n[6]; }
        }
        for (let i = 0; i < labels.count; ++i) {
            const label = labels.objectAt(i);
            const t = label ? label.meets(from, direction) : -1;
            if (t >= 0 && t < best) { best = t; id = label.noteId; }
        }
        return id ? { id: id, distance: best } : null;
    }

    // Turns +Y to the way a surface faces
    function _upright(normal) {
        const up = Qt.vector3d(0, 1, 0), cos = up.dotProduct(normal);
        if (cos > 0.9999) return Qt.quaternion(1, 0, 0, 0);
        if (cos < -0.9999) return Qt.quaternion(0, 1, 0, 0);
        return Quaternion.fromAxisAndAngle(up.crossProduct(normal).normalized(),
                                           Math.acos(cos) * 180 / Math.PI);
    }

    // Eight sides, each in a shade of its own, the lower tip at the place: three
    // corners a side, [x, y, z, shade]. Around them the same once more, larger, dark
    // and inside out: of that only the rim is seen, and it is what shows a mark
    // on a light wall.
    readonly property var _corners: {
        const h = _height, w = h / 2, m = h * 0.62;
        const ring = [[w, m, 0], [0, m, -w], [-w, m, 0], [0, m, w]];
        const corners = [];
        for (let i = 0; i < 4; ++i) {
            const a = ring[i], b = ring[(i + 1) % 4], side = i % 2 ? 0.78 : 1;
            for (const p of [a, b, [0, h, 0]]) corners.push([...p, side]);
            for (const p of [b, a, [0, 0, 0]]) corners.push([...p, side * 0.62]);
        }
        for (let i = 0; i < 24; i += 3)
            for (const k of [i, i + 2, i + 1]) {
                const [x, y, z] = corners[k];
                corners.push([x * 1.35, h / 2 + (y - h / 2) * 1.2, z * 1.35, 0]);
            }
        return corners;
    }
    // The marks of these places in one mesh, see note_mark.vert
    function _build(places) {
        const offsets = [], origins = [], ids = [], shades = [], indexes = [];
        for (const [x, y, z, nx, ny, nz, id] of places) {
            const origin = Qt.vector3d(x, y, z), who = Qt.vector2d(id, 0);
            const turned = _upright(Qt.vector3d(nx, ny, nz));
            for (const [cx, cy, cz, shade] of _corners) {
                indexes.push(offsets.length);
                offsets.push(turned.times(Qt.vector3d(cx, cy, cz)));
                origins.push(origin);
                ids.push(who);
                shades.push(Qt.vector4d(shade, shade, shade, 1));
            }
        }
        return { offsets: offsets, origins: origins, ids: ids, shades: shades, indexes: indexes };
    }
    component Marks: Model {
        property var places: []
        readonly property ProceduralMesh mesh: ProceduralMesh {
            readonly property var parts: marks._build(places)
            positions: parts.offsets
            normals: parts.origins
            uv0s: parts.ids
            colors: parts.shades
            indexes: parts.indexes
        }
        visible: places.length > 0
        castsShadows: false
        receivesShadows: false
        pickable: false
        geometry: mesh
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unshaded
            property color tint: marks.notes.color
            property vector3d eye: marks.eye
            property real apart: marks._apart
            property real pointed: marks.pointed
            vertexShader: "note_mark.vert"
            fragmentShader: "note_mark.frag"
        }
    }

    // In groups: to build a mark takes some 0.1 ms, and one more note is to cost
    // those of its group and not those of all. A note stays in its group for as
    // long as it is there. Many at once, as for somebody who joins a session
    // (#747), are built a group a picture.
    readonly property int _perGroup: 25
    property var _members: []           // the ids in each group
    property var _due: []               // the groups that are still to be built
    on_FlatChanged: _arrange()
    function _arrange() {
        if (!_made) return;
        const byId = {}, placed = {};
        for (const n of _flat) byId[n[6]] = n;
        const members = _members.map(ids => ids.filter(id => {
            if (byId[id]) placed[id] = true;
            return byId[id] !== undefined;
        }));
        let free = 0;
        for (const n of _flat) {
            if (placed[n[6]]) continue;
            while (free < members.length && members[free].length >= _perGroup) ++free;
            if (free === members.length) members.push([]);
            members[free].push(n[6]);
        }
        while (members.length > 0 && members[members.length - 1].length === 0) members.pop();
        _members = members;
        while (groupList.count < members.length) groupList.append({});
        while (groupList.count > members.length) groupList.remove(groupList.count - 1);
        const same = (a, b) => a.length === b.length && a.every((n, i) => n.every((v, k) => v === b[i][k]));
        _due = members.map((ids, i) => i).filter(i => {
            const group = groups.objectAt(i);
            group.wanted = members[i].map(id => byId[id]);
            return !same(group.places, group.wanted);
        });
        _buildNext();
    }
    function _buildNext() {
        if (_due.length === 0) return;
        const group = groups.objectAt(_due[0]);
        group.places = group.wanted;
        _due = _due.slice(1);
    }
    Repeater3D {
        id: groups
        // A list, as another number would make all of them anew
        model: ListModel { id: groupList; dynamicRoles: true }
        Marks { property var wanted: [] }
    }
    FrameAnimation { running: marks._due.length > 0; onTriggered: marks._buildNext() }

    // The place of a note that is being written
    Marks {
        places: {
            if (!marks.notes || !marks.notes.writing || marks.notes._draftId !== 0) return [];
            const p = marks.notes._draftPosition, n = marks.notes._draftNormal;
            return [[p.x, p.y, p.z, n.x, n.y, n.z, -1]];
        }
    }

    Repeater3D {
        id: labels
        model: marks._shown
        Node {
            id: label
            required property var modelData
            readonly property int noteId: modelData
            readonly property var note: marks.notes._list.find(n => n.id === noteId) || null
            readonly property vector3d at: note ? note.position : Qt.vector3d(0, 0, 0)
            readonly property vector3d normal: note ? note.normal : Qt.vector3d(0, 1, 0)

            // Turned to the eye, over the mark, or under one that hangs from a
            // ceiling. And towards the eye by more than half its width: seen
            // from the side it would else be half in the wall.
            readonly property vector3d way: marks.eye.minus(at)
            readonly property real away: Math.max(1, way.length())
            readonly property vector3d back: way.times(1 / away)
            readonly property real size: marks._size(away, marks._textApart) * marks._textScale
            readonly property real side: normal.y < -0.5 ? -1 : 1
            readonly property real markSize: marks._size(away, marks._apart) * marks._height
            rotation: {
                const flat = Math.hypot(back.x, back.z);
                const yaw = flat > 1e-3 ? Math.atan2(back.x, back.z) : 0;
                return Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0), yaw * 180 / Math.PI)
                    .times(Quaternion.fromAxisAndAngle(Qt.vector3d(1, 0, 0),
                                                       -Math.atan2(back.y, flat) * 180 / Math.PI));
            }
            position: at.plus(normal.times(markSize / 2))
                        .plus(rotation.times(Qt.vector3d(0, side * (markSize * 0.7 + page.height / 2 * size), 0)))
                        .plus(back.times(Math.min(away / 2, page.width * 0.8 * size)))

            // Where a line of length 1 meets it, -1 where it does not
            function meets(from, direction) {
                const turned = rotation.inverted();
                const o = turned.times(from.minus(position)), d = turned.times(direction);
                if (o.z <= 0 || d.z >= -1e-6) return -1;
                const t = -o.z / d.z;
                return Math.abs(o.x + d.x * t) <= page.width / 2 * size
                    && Math.abs(o.y + d.y * t) <= page.height / 2 * size ? t : -1;
            }

            Node {
                scale: Qt.vector3d(label.size, label.size, label.size)
                Rectangle {
                    id: page
                    // Qt's rays pass an item that is not enabled. One would else
                    // hide the wall behind it from the walk (#735).
                    enabled: false
                    x: -width / 2; y: -height / 2
                    width: Math.max(words.width, who.width) + 28
                    height: words.height + (who.visible ? who.height : 0) + 18
                    radius: 8
                    color: "#1c2333"
                    border { color: label.noteId === marks.pointed ? "white" : marks.notes.color; width: 3 }
                    Text {
                        id: words
                        x: 14; y: 9
                        width: Math.min(measure.implicitWidth, 380)
                        text: label.note ? label.note.text : ""
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: "white"
                        font.pixelSize: 30
                        // What it would take on one line
                        Text { id: measure; visible: false; text: words.text; textFormat: Text.PlainText; font: words.font }
                    }
                    // Whose it is, in a session (#747)
                    Text {
                        id: who
                        x: 14; y: 9 + words.height
                        visible: text !== ""
                        width: Math.min(implicitWidth, 380)
                        text: marks.notes ? marks.notes._who(label.note) : ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: "#aebbd3"
                        font.pixelSize: 21
                    }
                }
            }
        }
    }

    // for the tests
    readonly property Repeater3D _labels: labels
    // Where the mark of the nth note is drawn, and the way it stands off; and how
    // many there are, once all are built
    function _drawnAt(n) {
        while (_due.length > 0) _buildNext();
        const id = _flat[n][6], g = _members.findIndex(ids => ids.indexOf(id) >= 0);
        const mesh = groups.objectAt(g).mesh, at = _members[g].indexOf(id) * _corners.length;
        let count = 0;
        for (let i = 0; i < groups.count; ++i) count += groups.objectAt(i).mesh.normals.length;
        return { count: count / _corners.length, place: mesh.normals[at],
                 way: mesh.positions[at + 2].normalized() };
    }
}
