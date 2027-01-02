// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Canvas3D

/*!
    \qmltype CadView3D
    \inqmlmodule Clayground.Cad3d
    \brief Shows a CAD file in a 3D scene: meshes as lit shapes, line work as lines.

    CadView3D draws what a CadFile has read, blocks and solid bodies among
    it. The meshes become solid, lit Models with a normal and the colour of
    the layer or the entity at every corner, and the line work becomes one
    LineBatch3D. A small file is one Model. A large one is cut into cells, each
    of what stands near each other: at most \l mostCells, however many parts
    there are.

    \qml
    import QtQuick3D
    import Clayground.Cad
    import Clayground.Cad3d
    import Clayground.Canvas3D

    View3D {
        id: view
        camera: orbit.camera
        DirectionalLight { eulerRotation: Qt.vector3d(-50, 30, 0) }

        CadView3D {
            id: housing
            file: CadFile { source: "housing.dxf" }
            upAxis: CadView3D.YUp
            viewportSize: Qt.vector2d(view.width, view.height)
            onReady: frame(orbit)
        }
        OrbitCamera3D { id: orbit; view: view }
    }
    \endqml

    \section2 Size and orientation

    One world unit is a metre: a file in millimetres is drawn at a
    thousandth of its numbers, because \l fileUnitsPerWorldUnit follows the
    unit the file names. A file that names no unit is drawn one to one.
    \l upAxis says which of the file's axes points up: Z, the convention of
    CAD files and the default, or Y, which some 3D modellers write.

    The file stands on the view's own origin: the centre of its extents
    above it and its lowest point at y = 0. Move, turn or scale the view
    like any Node to put the file elsewhere.

    \section2 Layers

    \l layers lists the file's layers, and \l setLayerVisible() switches one
    on or off. Until a layer has been switched that way, the file decides: a
    layer the file switches off or freezes is hidden, and shown again when
    the file read next switches it on.

    \section2 Pointing at a part

    \l castRay() says which part a ray meets, and \l partAt() which one is at a
    pixel of a View3D, such as under the mouse. The laser pointer of an
    \c XrScene, notes and questions to the agent ask it by themselves.

    \qml
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onPositionChanged: (mouse) => {
            const part = plant.partAt(view, mouse.x, mouse.y)
            label.text = part ? part.name : ""
        }
    }
    \endqml

    The models it draws are not \c pickable: Qt would answer with a cell of
    thousands of parts.

    \section2 In a headset

    Qt draws what is behind you as well. In an \c XrScene the view leaves those
    cells out. At a window, set \c frustumCullingEnabled of the camera.

    \section2 Light

    The meshes are lit by the lights of the scene; the view brings none. A
    mesh is shaded from both sides, because CAD files do not agree on which
    way round a face is wound.

    \sa CadFile, CadMeshGeometry, LineBatch3D
*/
Node {
    id: root

    /*!
        \qmlproperty enumeration CadView3D::upAxis
        \brief Which axis of the file points up.

        \value CadView3D.ZUp The file's Z axis points up and its Y axis away
               from the viewer: the convention of CAD files, and the default.
        \value CadView3D.YUp The file's axes are the scene's: Y up.
    */
    enum UpAxis { ZUp, YUp }

    /*!
        \qmlproperty CadFile CadView3D::file
        \brief The file to show.

        The view follows it: when the file is read again, the view is built
        again from what was read.
    */
    property CadFile file: null

    /*!
        \qmlproperty int CadView3D::upAxis
        \brief Which axis of the file points up, one of the UpAxis values.

        CadView3D.ZUp by default.
    */
    property int upAxis: CadView3D.ZUp

    /*!
        \qmlproperty real CadView3D::fileUnitsPerWorldUnit
        \brief How many file units make one world unit.

        Follows the file's unit, so that one world unit is a metre: 1000 for
        a file in millimetres, 1 for a file in metres, and 1 for a file that
        names no unit. Set it to draw the file at another size; 1 draws the
        file's numbers as they are.
    */
    property real fileUnitsPerWorldUnit: file && file.metersPerUnit > 0
                                         ? 1 / file.metersPerUnit : 1

    /*!
        \qmlproperty real CadView3D::creaseAngle
        \brief Where a mesh edge is shaded sharp, in degrees.

        See CadMeshGeometry::creaseAngle. 30 by default; 0 shades every
        triangle flat.
    */
    property real creaseAngle: 30

    /*!
        \qmlproperty real CadView3D::lineWidth
        \brief The width of every line, in pixels.

        1.5 by default.
    */
    property real lineWidth: 1.5

    /*!
        \qmlproperty vector2d CadView3D::viewportSize
        \brief The pixel size of the View3D the file is shown in.

        Lines are drawn in pixel widths, which needs it. Bind it to
        \c{Qt.vector2d(view.width, view.height)}.
    */
    property vector2d viewportSize: Qt.vector2d(1920, 1080)

    /*!
        \qmlproperty int CadView3D::cellTriangles
        \brief About how many triangles one cell has, 20,000 by default.

        Smaller cells leave out more of what is not in the picture, and take
        more draw calls. What is set before the file is read counts.
    */
    property alias cellTriangles: _pieces.cellTriangles

    /*!
        \qmlproperty int CadView3D::mostCells
        \brief How many cells there are at most, 64 by default. With more
        triangles than they hold the cells get larger.
    */
    property alias mostCells: _pieces.mostCells

    /*!
        \qmlproperty int CadView3D::copiesFrom
        \brief From how many places on a shape is drawn as copies of one mesh, in
        one draw call, and is no part of a cell. 0, the default, for never.

        Copies save memory with a model of many millions of triangles. They are
        all drawn or none: those behind you cost as much as the others.
    */
    property alias copiesFrom: _pieces.copiesFrom

    /*!
        \qmlproperty list CadView3D::layers
        \brief The file's layers, in the order of its layer table.

        Each is an object with \c name, \c color, \c triangles and
        \c polylines as CadFile::layers has them, and \c visible: whether the
        view shows the layer now. The list is a new one after every change,
        so a binding to it follows.
    */
    readonly property var layers: {
        const choices = _choices, off = _fileOff
        if (!file || file.status !== CadFile.Ready)
            return []
        return file.layers.map(l => ({
            name: l.name, color: l.color, triangles: l.triangles,
            polylines: l.polylines, visible: _shown(l.name, choices, off)
        }))
    }

    /*!
        \qmlproperty vector3d CadView3D::worldSize
        \brief The size of the file in the scene, in world units, with Y up.
    */
    readonly property vector3d worldSize: {
        if (!file || file.status !== CadFile.Ready)
            return Qt.vector3d(0, 0, 0)
        const s = file.size, k = 1 / fileUnitsPerWorldUnit
        return upAxis === CadView3D.ZUp ? Qt.vector3d(s.x * k, s.z * k, s.y * k)
                                        : Qt.vector3d(s.x * k, s.y * k, s.z * k)
    }

    /*!
        \qmlsignal CadView3D::ready()
        \brief Emitted when the view has been built from a file that was
        read, the first time and after every new read.

        The place to call \l frame(). A large file is read and its shapes
        are built in the background, so the signal comes some time after the
        file is named.
    */
    signal ready()

    /*!
        \qmlmethod void CadView3D::setLayerVisible(string name, bool visible)
        \brief Shows or hides the layer \a name.

        The choice wins over whether the file switches the layer on or off,
        and it holds when the file is read again or another file is given.
    */
    function setLayerVisible(name, visible) {
        const v = Object.assign({}, _choices)
        v[name] = !!visible
        _choices = v
        _show()
    }

    /*!
        \qmlmethod bool CadView3D::layerVisible(string name)
        \brief Whether the layer \a name is shown.
    */
    function layerVisible(name) {
        return _shown(name, _choices, _fileOff)
    }

    /*!
        \qmlmethod object CadView3D::castRay(vector3d from, vector3d direction, real length)
        \brief What the ray from \a from along \a direction, of length 1, meets
        first within \a length. All three are in scene space.

        Returns an object with
        \list
        \li \c hit - whether anything is met; without it there is nothing else
        \li \c distance, \c position and \c normal - where, in scene space, the
            normal towards where the ray comes from
        \li \c part - the part as CadFile::part() has it, with \c within, the
            names of the parts it lies in, the nearest first; null for a face
            that belongs to none
        \li \c layer - the name of the layer
        \li \c object - the Model it is drawn with
        \endlist

        Faces are met from both sides, line work is not. A layer that is not
        shown is gone through. Until \l ready() nothing is met.
    */
    function castRay(from, direction, length) {
        if (!file || file.status !== CadFile.Ready)
            return { hit: false }
        const a = _placed.mapPositionFromScene(from)
        const met = _pieces.cast(a, _placed.mapPositionFromScene(from.plus(direction)).minus(a), length)
        if (met.distance === undefined)
            return { hit: false }
        return { hit: true, distance: met.distance,
                 position: from.plus(direction.times(met.distance)),
                 normal: _normalToScene(met.normal), layer: met.layer,
                 part: _partOf(met.part), object: _models.objectAt(met.piece) }
    }

    /*!
        \qmlmethod object CadView3D::partAt(View3D view, real x, real y)
        \brief The part at a pixel of \a view, as the \c part of \l castRay(), or
        null.

        It sees this file alone, and not what else of the scene may stand before
        it.
    */
    function partAt(view, x, y) {
        const from = view.mapTo3DScene(Qt.vector3d(x, y, 0))
        const way = view.mapTo3DScene(Qt.vector3d(x, y, 1000)).minus(from)
        if (!(way.length() > 0))
            return null
        const met = castRay(from, way.normalized(), 1e30)
        return met.hit ? met.part : null
    }

    /*!
        \qmlmethod object CadView3D::findNamed(string name, vector3d to)
        \brief The part called \a name that is nearest to \a to, in scene space.

        Returns \c hit, \c distance, \c position, the nearest place on the box
        around it, \c middle, and \c part as \l castRay() does.
    */
    function findNamed(name, to) {
        if (!file || file.status !== CadFile.Ready)
            return { hit: false }
        const found = _pieces.named(name, _placed.mapPositionFromScene(to))
        if (found.part === undefined)
            return { hit: false }
        const position = _placed.mapPositionToScene(found.nearest)
        return { hit: true, distance: position.minus(to).length(), position: position,
                 middle: _placed.mapPositionToScene(found.middle), part: _partOf(found.part) }
    }

    // Asked for in every picture while somebody points at one, so the last one
    // is kept
    property var _lastPart: null
    function _partOf(index) {
        if (index < 0)
            return null
        if (_lastPart && _lastPart.index === index)
            return _lastPart
        const part = file.part(index), within = []
        for (let up = part.parent; up >= 0 && within.length < 64;) {
            const outer = file.part(up)
            within.push(outer.name)
            up = outer.parent
        }
        part.within = within
        _lastPart = part
        return part
    }

    // As a plane turns, also when the view is scaled another way in each
    // direction: by two ways along it
    function _normalToScene(n) {
        const one = Math.abs(n.x) < 0.6 ? Qt.vector3d(1, 0, 0) : Qt.vector3d(0, 1, 0)
        const u = n.crossProduct(one), v = n.crossProduct(u)
        const o = _placed.mapPositionToScene(Qt.vector3d(0, 0, 0))
        const a = _placed.mapPositionToScene(u).minus(o).normalized()
        const b = _placed.mapPositionToScene(v).minus(o).normalized()
        const out = a.crossProduct(b).normalized()
        const ahead = _placed.mapPositionToScene(n).minus(o)
        return out.dotProduct(ahead) < 0 ? out.times(-1) : out
    }

    /*!
        \qmlmethod list CadView3D::corners()
        \brief The eight corners of the box around the file, in scene
        coordinates.

        Empty while no file is read. What frame() fits the camera to.
    */
    function corners() {
        if (!file || file.status !== CadFile.Ready)
            return []
        const lo = file.extentsMin.minus(file.origin)
        const hi = file.extentsMax.minus(file.origin)
        const out = []
        for (const x of [lo.x, hi.x])
            for (const y of [lo.y, hi.y])
                for (const z of [lo.z, hi.z])
                    out.push(_placed.mapPositionToScene(Qt.vector3d(x, y, z)))
        return out
    }

    /*!
        \qmlmethod bool CadView3D::frame(var camera, var options)
        \brief Moves \a camera so that the whole file is in the picture.

        \a camera is an OrbitCamera3D or any Camera node. An OrbitCamera3D
        keeps its angles and composes the shot with its \c fit(), which takes
        \a options (\c pad, \c yaw, \c pitch, \c safe, ...); its distance
        limits and minimum height are widened when they would keep the file
        out of the picture. Any other camera keeps the direction it looks in
        and backs off from the file's centre until the file fits;
        \c {options.pad} (1.1 by default) is the headroom.

        The camera's clipping planes are widened when the file would not
        fit between them. Returns false when there is no file to frame.
    */
    function frame(camera, options) {
        const points = corners()
        if (!camera || points.length === 0)
            return false
        options = options || {}

        let lo = Qt.vector3d(Infinity, Infinity, Infinity)
        let hi = Qt.vector3d(-Infinity, -Infinity, -Infinity)
        for (const p of points) {
            lo = Qt.vector3d(Math.min(lo.x, p.x), Math.min(lo.y, p.y), Math.min(lo.z, p.z))
            hi = Qt.vector3d(Math.max(hi.x, p.x), Math.max(hi.y, p.y), Math.max(hi.z, p.z))
        }
        const centre = lo.plus(hi).times(0.5)
        // A file thinner than a hair still gets a picture.
        const radius = Math.max(hi.minus(lo).length() / 2, 1e-3)

        if (typeof camera.fit === "function") {
            const tanHalf = Math.tan(camera.fieldOfView * Math.PI / 360)
            const far = radius / Math.max(0.05, tanHalf) * 2
            if (camera.maxDistance < far)
                camera.maxDistance = far
            if (camera.minDistance > radius / 4)
                camera.minDistance = radius / 4
            if (camera.minHeight > radius / 4)
                camera.minHeight = radius / 4
            const fitted = camera.fit(points, options)
            // The planes go by where fit() is taking the rig, which it may
            // centre beside the file's centre.
            const aside = camera.goalPivot.minus(centre).length()
            _fitClip(camera.camera, camera.goalDistance, radius + aside)
            return fitted
        }

        const fov = camera.fieldOfView !== undefined ? camera.fieldOfView : 60
        const distance = radius / Math.sin(fov * Math.PI / 360) * (options.pad || 1.1)
        const forward = camera.forward
        const place = centre.minus(forward.times(distance))
        camera.position = camera.parent && camera.parent.mapPositionFromScene
                          ? camera.parent.mapPositionFromScene(place) : place
        _fitClip(camera, distance, radius)
        return true
    }

    // Lets the near and far planes hold a file seen from distance: the near
    // plane only nearer and the far plane only further, so a scene that set
    // them for itself keeps them. A file of a few millimetres, seen from a
    // few centimetres, is in front of Qt's default near plane of 10 units.
    // A far plane more than a million times the near one would leave the
    // depth buffer no precision, so that far plane is pulled in to what the
    // file needs.
    function _fitClip(cam, distance, radius) {
        if (!cam || cam.clipFar === undefined)
            return
        if (cam.clipFar < distance + radius)
            cam.clipFar = (distance + radius) * 1.5
        // Half the way to the nearest point the file can have; never closer
        // than a hundredth of the distance, where that estimate is too
        // cautious to leave any room.
        const near = Math.max((distance - radius) * 0.5, distance * 0.01)
        if (cam.clipNear > near) {
            cam.clipNear = near
            if (cam.clipFar > near * 1e6)
                cam.clipFar = Math.max(near * 1e6, (distance + radius) * 1.5)
        }
    }

    // Two things decide whether a layer is shown, kept apart: what
    // setLayerVisible() chose (name -> bool), and which layers the file read
    // last switches off (name -> true). A choice wins; without one the file's
    // flag counts, so a file that switches a layer on again shows it.
    property var _choices: ({})
    property var _fileOff: ({})

    function _shown(name, choices, off) {
        return choices[name] !== undefined ? choices[name] : !off[name]
    }

    function _readFileFlags() {
        const off = {}
        if (file && file.status === CadFile.Ready)
            for (const l of file.layers)
                if (!l.on)
                    off[l.name] = true
        _fileOff = off
    }

    // ready() comes once per read, and not before the meshes are there: many
    // triangles are built in the background.
    property bool _announced: true

    function _announce() {
        if (_announced || !file || file.status !== CadFile.Ready || _pieces.building)
            return
        _announced = true
        ready()
    }

    // By the numbers the layers have in the file. Worked out when it is needed: what
    // is bound to the file is still that of the one before when this one is read.
    function _hidden() {
        const out = []
        if (file && file.status === CadFile.Ready)
            file.layers.forEach((l, i) => { if (!_shown(l.name, _choices, _fileOff)) out.push(i) })
        return out
    }
    function _show() {
        _pieces.hide(_hidden())
        _fillLines()
    }

    onLineWidthChanged: _fillLines()
    // With the surfaces and not before them: while those are put together there is
    // nothing of the file to see
    function _fillLines() {
        const l = _pieces.building ? { positions: new ArrayBuffer(0), starts: new ArrayBuffer(4),
                                       colors: new ArrayBuffer(0), count: 0 } : _pieces.lines()
        if (l.count > 0 || _lines.count > 0)
            _lines.setBulk(l.positions, l.starts, l.colors, new Float32Array(l.count).fill(lineWidth).buffer)
    }

    function _rebuild() {
        _readFileFlags()
        _lastPart = null
        const there = file && file.status === CadFile.Ready
        _pieces.build(there ? file : null, creaseAngle)
        _show()
        if (!there)
            return
        _announced = false
        Qt.callLater(_announce)
    }
    onCreaseAngleChanged: {
        if (!_made) return
        _pieces.build(file && file.status === CadFile.Ready ? file : null, creaseAngle)
        _show()
    }
    property bool _made: false

    Connections {
        target: root.file
        function onDrawingChanged() { root._rebuild() }
    }
    onFileChanged: if (_made) _rebuild()
    Component.onCompleted: {
        _made = true
        _rebuild()
        SceneHub.add(root)
    }

    CadPieces {
        id: _pieces
        onPiecesChanged: hide(root._hidden())
        onBuildingChanged: {
            if (building) return
            root._fillLines()
            Qt.callLater(root._announce)
        }
    }

    // Through a headset Qt draws also what is behind the person (#856)
    FrameAnimation {
        running: SceneHub.headset !== null && _pieces.pieces.length > 1 && root.visible
        onTriggered: root._lookFromHeadset()
        onRunningChanged: if (!running) _pieces.lookFromAnywhere()
    }
    function _lookFromHeadset() {
        const s = _placed.sceneScale
        const even = Math.abs(s.x - s.y) + Math.abs(s.y - s.z) < 0.02 * Math.abs(s.x)
        if (!even || !SceneHub.seenByHeadsetAlone(root)) {
            _pieces.lookFromAnywhere()
            return
        }
        // A unit of a scene in a headset is a centimetre
        const head = SceneHub.headset
        const way = d => _placed.mapDirectionFromScene(d).normalized()
        _pieces.lookFromHead(_placed.mapPositionFromScene(head.scenePosition), way(head.forward),
                             way(head.up), 1 / Math.abs(s.x))
    }

    Node {
        id: _placed
        position: {
            const f = root.file
            if (!f || f.status !== CadFile.Ready)
                return Qt.vector3d(0, 0, 0)
            const up = root.upAxis === CadView3D.ZUp ? f.size.z : f.size.y
            return Qt.vector3d(0, up / 2 / root.fileUnitsPerWorldUnit, 0)
        }
        eulerRotation.x: root.upAxis === CadView3D.ZUp ? -90 : 0
        scale: Qt.vector3d(1, 1, 1).times(1 / root.fileUnitsPerWorldUnit)

        // castRay() answers for these
        readonly property bool drawnByHub: true

        Repeater3D {
            id: _models
            model: _pieces.pieces
            delegate: Model {
                required property CadPiece modelData
                geometry: modelData.geometry
                instancing: modelData.instancing
                visible: modelData.visible
                materials: root._material
            }
        }

        LineBatch3D {
            id: _lines
            visible: count > 0
            viewportSize: root.viewportSize
        }
    }

    // One for all of them
    readonly property PrincipledMaterial _material: PrincipledMaterial {
        vertexColorsEnabled: true
        metalness: 0
        roughness: 0.65
        cullMode: Material.NoCulling
    }
    readonly property alias _drawn: _pieces
    readonly property alias _lineBatch: _lines
}
