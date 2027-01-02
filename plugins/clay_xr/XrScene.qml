// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Canvas3D
import Clayground.Sound

/*!
    \qmltype XrScene
    \inqmlmodule Clayground.Xr
    \inherits XrView
    \brief Shows a 3D scene in a VR headset and moves the viewer with its
    controllers.

    Put the scene inside and it shows in the headset, one unit a centimetre:

    \qml
    import Clayground.Xr

    XrScene {
        startPosition: Qt.vector3d(0, 0, 300)
        Room {}          // any Node: models, bodies, lights
    }
    \endqml

    The scene is a plain \c Node that names no view and no camera, so the same
    file also shows in a \c View3D on the desktop.

    \section2 Moving

    \table
    \header \li input \li what it does
    \row \li walking in the real room \li moves the viewer one to one
    \row \li left stick \li walks where the right controller points, 1 m/s
    \row \li right stick sideways \li turns by 45 degrees
    \row \li right stick forward \li aims a teleport, letting go jumps
    \row \li menu button, on the left controller \li opens and closes the
         comfort settings
    \row \li grip, on either controller \li switches that hand's laser
         pointer on and off
    \endtable

    While the stick walks, the edge of the view is covered by a grid that
    stands still. All of it is a \l Locomotion3D and a \l ComfortVignette3D,
    reachable as \l locomotion and \l vignette.

    \section2 Walking on a still screen

    With the look \c "monitor" in the comfort settings the person does not
    move while the stick walks: a flat screen a metre ahead shows the walk, and
    the room around it stands still and is darkened. When the stick is let go,
    they stand where the walk ended. Teleport, turns and walking for real are
    as they were. It needs Qt 6.11; before, the look falls back to the grid.

    While \l monitorShown is true the person is where
    \c {locomotion.headScenePosition()} says and not where \l head is: the
    head is still in the room they left.

    \section2 Comfort settings

    The table is what a person starts with. How they are moved is theirs to
    change: \l comfort holds the choices and keeps them for the next start,
    and a \l ComfortPanel in front of the viewer shows them. On the first
    start it asks how the person wants to move, once. While it is open the
    sticks do nothing, and either controller points at it: a ray, and the
    trigger to click.

    An app sets its own starting values on \l comfort:

    \qml
    XrScene {
        comfort.turnAngle: 30
        locomotion.walkSpeed: 1.4
    }
    \endqml

    A value set on \l locomotion or \l vignette that a comfort setting covers,
    such as \c {locomotion.turnStep}, takes that choice away from the person.

    Floors and walls must be \c {pickable: true}: they answer the rays that
    keep the viewer on the ground and out of walls.

    \section2 Showing what you mean

    A press of the grip gives that hand a laser pointer: a beam that ends in a
    dot on what it meets. \l laser says which place and which object that is,
    and lets an app switch it, or keep the button to itself.

    \section2 Notes in the scene

    An app that names its scene in \l notes gives the person a note mode, which a
    button on the comfort settings switches. While it is on, a beam comes from
    the hand, and the trigger leaves a note where it points, or opens the note
    it points at. The notes are there again after a restart:

    \qml
    XrScene {
        notes.scene: "hall"
        Hall {}
    }
    \endqml

    \section2 Speech

    While a \l SpeechRecorder records, a red dot and the word "Recording" are
    at the lower edge of the view. There is no switch for that. When a
    \l SpeechPlayer plays and the headset's volume is at 0, a line there says
    that nothing is heard; see \l tellsVolume.

    \section2 The real room

    The scene stands on the real floor. A virtual wall stops the stick, never
    the person: the headset's own boundary guards the edge of the real room,
    and nothing here switches it off or draws over it.

    \section2 Shadows

    With Qt's defaults a sun's shadow map is fitted to the view again each
    frame, so its edges crawl with a head that never stands still. Give the
    light in the scene \c {lockShadowmapTexels: true}, a \c shadowMapFar no
    larger than the scene, and \c {shadowMapQuality: Light.ShadowMapQualityHigh}.

    \section2 Without a headset

    When there is no VR runtime or no headset, nothing is shown, \l error says
    why and \c initializeFailed is emitted; the app runs on.

    \sa ComfortSettings, ComfortPanel, LaserPointer, SceneNotes, XrSticks, Locomotion3D,
        ComfortVignette3D
*/
XrView {
    id: xr

    /*!
        \qmlproperty Locomotion3D XrScene::locomotion
        \brief The movement; its inputs are bound to the headset.
    */
    property alias locomotion: walker

    /*!
        \qmlproperty ComfortVignette3D XrScene::vignette
        \brief The cover of the view's edge: \c "high" and a grid by default,
        fully closed at the walking speed.
    */
    property alias vignette: cover

    /*!
        \qmlproperty ComfortSettings XrScene::comfort
        \brief How the person wants to be moved, stored across restarts.
    */
    property alias comfort: comfortSettings

    /*!
        \qmlproperty bool XrScene::monitorShown
        \readonly
        \brief True while a stick walk shows on the still screen.
    */
    readonly property bool monitorShown: still.shown

    /*!
        \qmlproperty real XrScene::monitorWidth
        \brief The width of the still screen in scene units, 16 to 9. Default
        120.
    */
    property alias monitorWidth: still.width

    /*!
        \qmlproperty real XrScene::monitorDistance
        \brief How far ahead the still screen stands, in scene units. Default
        100.
    */
    property alias monitorDistance: still.distance

    /*!
        \qmlproperty Node XrScene::monitorScreen
        \readonly
        \brief The node in the middle of the still screen, turned to the
        viewer. For what an app puts on the screen; its position and rotation
        count while \l monitorShown.

        The screen is drawn in front of the scene. What is put on it has to be
        in front of that, and under the \c xrOrigin, which the picture leaves
        out; \c {examples/xr-room/CourseArrow.qml} does both.
    */
    readonly property Node monitorScreen: still.place

    /*!
        \qmlproperty Camera XrScene::monitorCamera
        \readonly
        \brief The camera the picture on the still screen is taken with. Tells
        whether something is on the picture.
    */
    readonly property Camera monitorCamera: still.camera

    /*!
        \qmlproperty bool XrScene::askAtFirstStart
        \brief Whether the person is asked how they want to move when they
        have not been yet. Default true.
    */
    property bool askAtFirstStart: true

    /*!
        \qmlproperty bool XrScene::settingsOpen
        \readonly
        \brief True while the comfort settings are shown and the sticks are
        off. See \l openSettings().
    */
    readonly property bool settingsOpen: _settingsOpen

    /*!
        \qmlproperty bool XrScene::pointing
        \brief Whether a controller's ray and trigger use the Qt Quick items
        in the scene, as a mouse would. Default false; it is always so while
        the settings are open.

        For an app's own panel, see \l placeInFront(). Both hands point,
        each with a ray, and half a trigger's way is a click. The sticks keep
        working.
    */
    property bool pointing: false

    /*!
        \qmlproperty LaserPointer XrScene::laser
        \brief The beam the person points with: whether it is on, its hand, its
        button, and what it meets. Off until it is switched on.

        Unlike \l pointing it leaves the trigger alone. With both, the
        trigger clicks.
    */
    property alias laser: laserPointer

    /*!
        \qmlsignal XrScene::triggerPressed(string hand)
        \brief The trigger of \a hand, \c "left" or \c "right", was pulled, and
        nothing of \c XrScene itself has a use for it: no page is open, no notes
        are taken, and \l pointing is off. In the Dojo and in Clayground Live
        Preview the text of the agent takes a pull that is aimed at it.

        For what a hand does in the scene, such as pressing a button of the
        scene or carrying something: a ray from \l leftHand or \l rightHand says
        what it reaches. An \c XrInputAction of the scene's own would do in an
        app, but not in a scene that a tool exchanges: when one goes, Qt 6.11
        switches off every other one on the same button.

        \sa triggerReleased()
    */
    signal triggerPressed(string hand)

    /*!
        \qmlsignal XrScene::triggerReleased(string hand)
        \brief The trigger of \a hand was let go, or its controller fell
        asleep. Comes once for each \l triggerPressed(), also when a page was
        opened in between.
    */
    signal triggerReleased(string hand)

    /*!
        \qmlproperty SceneNotes XrScene::notes
        \brief The notes the person leaves in the scene. There is no note mode
        until the app gives its scene a name there.

        While the mode is on, the trigger belongs to it, except for what
        \l pointing uses, and \l laser reports what the beam meets, also when it
        is not switched on itself.
    */
    property alias notes: sceneNotes

    /*!
        \qmlproperty bool XrScene::tellsVolume
        \brief Whether the person is told that the headset's volume is at 0 also
        while no \l SpeechPlayer plays: for some seconds when the scene comes
        up, and when the volume is turned down to 0. Default false.

        For an app that is not much use without its sound.
    */
    property alias tellsVolume: speechSign.tellsVolume

    /*!
        \qmlproperty XrCamera XrScene::head
        \brief The camera both eyes see through, where the head is.
    */
    property alias head: headCamera

    /*!
        \qmlproperty XrController XrScene::leftHand
        \brief The left controller, for things held in it.
    */
    property alias leftHand: leftController

    /*!
        \qmlproperty XrController XrScene::rightHand
        \brief The right controller. It aims the teleport and steers the walk
        unless the person's main hand is the left one.
    */
    property alias rightHand: rightController

    /*!
        \qmlproperty vector3d XrScene::startPosition
        \brief The ground the viewer starts on, in scene space.

        Wherever the person stands in the real room when the headset begins to
        follow the head, the head is then over this point.
    */
    property vector3d startPosition: Qt.vector3d(0, 0, 0)

    /*!
        \qmlproperty real XrScene::startYaw
        \brief The direction the viewer starts in, in degrees to the left of -Z.
    */
    property real startYaw: 0

    /*!
        \qmlproperty bool XrScene::tracking
        \readonly
        \brief True once the headset has said where the head is.
    */
    readonly property bool tracking: _tracking

    /*!
        \qmlproperty bool XrScene::showControllers
        \brief Whether a plain grip is drawn where each controller is.
    */
    property bool showControllers: true

    /*!
        \qmlproperty size XrScene::eyePixelSize
        \readonly
        \brief The picture of one eye in pixels; 0 x 0 before the first frame.

        What a type that draws in pixels needs as its viewport, such as
        \l LineBatch3D and \l LabelBatch3D.
    */
    readonly property size eyePixelSize: Qt.size(eyeProbe.Window.width, eyeProbe.Window.height)

    /*!
        \qmlproperty bool XrScene::encodesColors
        \readonly
        \brief Whether the graphics hardware makes sRGB of the colours a shader
        writes. False on a Quest, as in a window; true with Metal, so in Meta's
        simulator on a Mac.

        Only for an unshaded \c CustomMaterial of your own: what it writes should
        be linear where this is true and sRGB where it is false. Qt's own
        materials always write sRGB, which makes them paler in the simulator
        than on a Quest. An app that wants them the same there sets the
        environment's \c tonemapMode to \c SceneEnvironment.TonemapModeNone where
        this is true.
    */
    readonly property bool encodesColors: eyeProbe.encodes

    /*!
        \qmlproperty string XrScene::error
        \readonly
        \brief Why the scene is not shown in a headset; empty while it is.
    */
    readonly property string error: _error

    /*!
        \qmlmethod void XrScene::recenter()
        \brief Puts the viewer back at \l startPosition, looking along
        \l startYaw.
    */
    function recenter() {
        _endWalk();
        walker.placeHead(startPosition, startYaw);
        if (_pageOpen) _placePage();
    }

    /*!
        \qmlmethod void XrScene::openSettings()
        \brief Shows the comfort settings in front of the viewer, as the menu
        button does.
    */
    function openSettings() { _open(false); }

    /*!
        \qmlmethod void XrScene::closeSettings()
        \brief Puts the comfort settings away.
    */
    function closeSettings() {
        if (!_settingsOpen) return;
        // Whoever has seen the settings needs no question about them
        comfortSettings.asked = true;
        _settingsOpen = false;
        if (_pageOpen) _placePage();        // the note they came before
    }

    /*!
        \qmlmethod void XrScene::placeInFront(Node node, real distance)
        \brief Puts \a node \a distance units ahead of the viewer, a little
        below the eyes and turned to them.

        Where something stands in the way - a wall, or a table lower than the
        eyes - it comes nearer and is scaled down by as much, so it looks as
        large as it would have; where that would be too near, it goes higher
        or to the side. Room is kept for 90 x 90 units. The scale of \a node is
        set to 1 otherwise. For a panel: a \c Node with a Qt Quick item in it.

        An instanced model is in the way only when it is \c {pickable: true}. A
        wall made of instances that is not, such as a \l DynamicVoxelMap as it
        comes, needs a pickable model in its place, which need not have a material.

        While the comfort settings or a note are open, a node placed here is not shown.
        One that is placed meanwhile gets its place when they are closed.
    */
    function placeInFront(node, distance) {
        _endWalk();
        if (_boards.indexOf(node) < 0)
            _boards = _boards.filter(b => b).concat(node);
        if (_pageOpen) {
            _waiting = _waiting.filter(w => w.node && w.node !== node)
                               .concat({ node: node, distance: distance });
            node.scale = _gone;
            return;
        }
        _place(node, distance, Qt.size(90, 90), false);
    }

    // ---------------------------------------------------------------- set up

    // The headset's own floor. Qt's other floor space is made from this one
    // once, at the start, and ends at eye height when a runtime moves its
    // spaces as the headset connects (#698).
    referenceSpace: XrView.ReferenceSpaceStage

    environment: SceneEnvironment {
        clearColor: "#1b2030"
        backgroundMode: SceneEnvironment.Color
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
    }

    onInitializeFailed: (errorString) => {
        _error = errorString;
        console.warn("XrScene: not shown in a headset - " + errorString);
    }

    property string _error: ""
    // Whether there is a picture to cast rays into. Without a VR session Qt
    // 6.10 crashes on one; from 6.11 on it answers that nothing was hit.
    readonly property bool _drawing: _error === "" && eyePixelSize.width > 0
    property bool _tracking: false
    property bool _settingsOpen: false
    property bool _asking: false
    // A page of this scene's own stands in front of the person: the settings, or
    // a note, which waits while the settings are open. Then only the page is
    // pointed at, and the sticks are off.
    readonly property bool _noteOpen: sceneNotes.writing
    readonly property bool _pageOpen: _settingsOpen || _noteOpen

    // A walk on the still screen ends here and now, and a stick still held
    // does nothing until it was let go: the walk would go on in the full view.
    property bool _awaitRest: false
    function _endWalk() {
        if (!still.shown) return;
        still.putAway();
        _awaitRest = true;
    }

    function _open(asking) {
        if (_settingsOpen) return;
        _makeWay();
        _asking = asking;
        _settingsOpen = true;
        _placePage();
    }
    function _makeWay() {
        if (_pageOpen) return;
        // A teleport being aimed is not a jump, and a stick held is let go
        walker.cancelTeleport();
        sticks.release();
        _endWalk();
        _hideBoards();
    }
    // However it ends: a note goes with its button, with the mode, and with the
    // scene it belongs to
    on_PageOpenChanged: if (!_pageOpen) _showBoards()

    // ---------------------------------------------------------------- where a panel stands

    // The page's own size at a millimetre a pixel; there is one while it is open
    readonly property size _pageSize: settingsLoader.item
        ? Qt.size(settingsLoader.item.panel.width / 10, settingsLoader.item.panel.height / 10)
        : Qt.size(68, 90)
    function _placePage() { _place(settingsPlace, 110, _pageSize, true); }

    // An app's boards wait while a page is open. By their scale, which
    // placeInFront() owns: whether they are visible is the app's to say, and
    // it may say so meanwhile. 0 would have no way back to a place in them.
    readonly property vector3d _gone: Qt.vector3d(1e-5, 1e-5, 1e-5)
    property var _boards: []        // what placeInFront() was given
    property var _hidden: []        // of them, those hidden now, with their scale
    property var _waiting: []       // those placed while a page is open
    function _hideBoards() {
        _hidden = _boards.filter(b => b).map(b => ({ node: b, scale: Qt.vector3d(b.scale.x, b.scale.y, b.scale.z) }));
        for (const h of _hidden) h.node.scale = _gone;
    }
    function _showBoards() {
        const waiting = _waiting;
        for (const h of _hidden)
            if (h.node) h.node.scale = h.scale;
        _hidden = [];
        _waiting = [];
        for (const w of waiting)
            if (w.node) placeInFront(w.node, w.distance);
    }

    // Tried in this order: degrees to the left, and how much higher than
    // usual, as a part of the distance
    readonly property var _directions: [[0, 0], [0, 0.25], [0, 0.5], [40, 0], [-40, 0], [40, 0.25],
        [-40, 0.25], [80, 0], [-80, 0], [80, 0.25], [-80, 0.25], [130, 0], [-130, 0], [180, 0]]
    readonly property real _nearEnough: 60      // nearer than this is not looked at for long

    function _place(node, distance, size, overItems) {
        const eye = walker.headScenePosition();
        const look = room.sceneRotation.times(headCamera.rotation);
        let ahead = look.times(Qt.vector3d(0, 0, -1));
        // Looking straight down, ahead is where the top of the head points
        if (Math.hypot(ahead.x, ahead.z) < 0.1)
            ahead = look.times(Qt.vector3d(0, ahead.y < 0 ? 1 : -1, 0));
        ahead = Qt.vector3d(ahead.x, 0, ahead.z).normalized();
        const solids = _unpickable();
        let best = null;
        for (const [degrees, higher] of _directions) {
            const q = Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0), degrees);
            const to = q.times(ahead), up = (higher - 0.1) * distance;
            const free = _freeDepth(eye, to, up, distance, size, overItems, solids);
            const depth = free >= distance ? distance : free * 0.85;
            if (!best || depth > best.depth + 1) best = { to: to, up: up, depth: depth };
            if (depth >= Math.min(_nearEnough, distance)) break;
        }
        const nearer = Math.max(30, best.depth) / distance;
        const place = eye.plus(best.to.times(distance * nearer))
                         .plus(Qt.vector3d(0, best.up * nearer, 0));
        const facing = Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0),
                                                   Math.atan2(-best.to.x, -best.to.z) * 180 / Math.PI);
        const parent = node.parent;
        node.position = parent ? parent.mapPositionFromScene(place) : place;
        node.rotation = parent ? parent.sceneRotation.inverted().times(facing) : facing;
        node.scale = Qt.vector3d(nearer, nearer, nearer);
    }

    // How deep ahead the first thing stands that would cover a part of a panel
    // of that size, distance if there is none. A panel that comes nearer is
    // scaled by as much, so it lies on the same lines of sight at every depth:
    // one look along them, a hand's width apart, answers for all.
    function _freeDepth(eye, ahead, up, distance, size, overItems, solids) {
        const right = ahead.crossProduct(Qt.vector3d(0, 1, 0));
        const near = solids.map(solid => _seenFrom(solid, eye, ahead, right, distance, size));
        let free = distance;
        const columns = Math.ceil(size.width / 14), rows = Math.ceil(size.height / 14);
        for (let c = 0; c <= columns; ++c) {
            for (let r = 0; r <= rows; ++r) {
                const x = (c / columns - 0.5) * size.width / distance;
                const y = ((r / rows - 0.5) * size.height + up) / distance;
                const line = ahead.plus(right.times(x)).plus(Qt.vector3d(0, y, 0));
                const length = line.length();
                const hit = _firstHit(eye, line.times(1 / length), free * length, overItems);
                if (hit >= 0) free = Math.min(free, hit / length);
                for (const solid of near)
                    if (solid) free = Math.min(free, _boxDepth(solid, x, y, free));
            }
        }
        return free;
    }

    // Along a ray to the first model, and with overItems to the first Qt Quick
    // item that is not the settings; -1 for nothing
    function _firstHit(from, direction, length, overItems) {
        if (walker.castRay) {
            const hit = walker.castRay(from, direction, length);
            return hit.hit ? hit.distance : -1;
        }
        if (!_drawing) return -1;
        for (const hit of xr.rayPickAll(from, direction)) {
            if (hit.distance > length) break;
            if (hit.objectHit || (overItems && hit.itemHit && !_isSettings(hit.itemHit)))
                return hit.distance;
        }
        return -1;
    }
    function _isSettings(item) {
        const panel = settingsLoader.item ? settingsLoader.item.panel : null;
        for (let i = panel; i; i = i.parent) if (i === item) return true;
        for (let i = item; i; i = i.parent) if (i === panel) return true;
        return false;
    }

    // Qt knows a model's bounds once it draws; a test has no picture
    property var _boundsOf: (model) => model.bounds
    // Rays do not find what is not pickable, and it covers a panel as well:
    // those models by the box around them. What belongs to the viewer is not
    // in the way.
    function _unpickable() {
        const found = [];
        const walk = (node) => {
            if (!node || !node.visible || _viewerNodes.indexOf(node) >= 0 || node === noteMarks
                    || _boards.indexOf(node) >= 0) return;
            // Not an instanced one: its bounds are those of one piece, or of a box
            // around them all, and not where they stand (#736)
            if (node instanceof Model && !node.pickable && !node.instancing && node.opacity > 0) {
                const around = _boundsOf(node), a = around.minimum, b = around.maximum;
                if (a.x < b.x || a.y < b.y || a.z < b.z)
                    found.push({ a: a, b: b, back: node.sceneTransform.inverted() });
            }
            for (let i = 0; i < node.children.length; ++i) walk(node.children[i]);
        };
        for (let i = 0; i < xr.children.length; ++i) walk(xr.children[i]);
        return found;
    }
    // The box as the lines of sight see it: in its own space they all start at
    // one point and are sums of three directions. Null for a box around the
    // eye, a sky for one, which tells nothing about where its sides are.
    function _seenFrom(solid, eye, ahead, right, distance, size) {
        const o = solid.back.times(eye), a = solid.a, b = solid.b;
        if (o.x > a.x && o.x < b.x && o.y > a.y && o.y < b.y && o.z > a.z && o.z < b.z) return null;
        const way = (d) => solid.back.times(eye.plus(d)).minus(o);
        const f = way(ahead), r = way(right), u = way(Qt.vector3d(0, 1, 0));
        return { a: [a.x, a.y, a.z], b: [b.x, b.y, b.z], o: [o.x, o.y, o.z],
                 f: [f.x, f.y, f.z], r: [r.x, r.y, r.z], u: [u.x, u.y, u.z] };
    }
    function _boxDepth(solid, x, y, most) {
        let enter = 0, leave = most;
        for (let k = 0; k < 3; ++k) {
            const d = solid.f[k] + solid.r[k] * x + solid.u[k] * y;
            if (Math.abs(d) < 1e-9) {
                if (solid.o[k] < solid.a[k] || solid.o[k] > solid.b[k]) return most;
                continue;
            }
            const one = (solid.a[k] - solid.o[k]) / d, two = (solid.b[k] - solid.o[k]) / d;
            enter = Math.max(enter, Math.min(one, two));
            leave = Math.min(leave, Math.max(one, two));
            if (enter > leave) return most;
        }
        return enter;
    }

    // What stands in front of the open page now: something that came, or a
    // person whom the app has put elsewhere. Not while a button is down.
    function _pageCovered() {
        const eye = walker.headScenePosition();
        const to = settingsPlace.scenePosition.minus(eye);
        const ahead = Qt.vector3d(to.x, 0, to.z);
        const depth = ahead.length();
        if (depth < 1) return true;
        const size = Qt.size(_pageSize.width * settingsPlace.scale.x,
                             _pageSize.height * settingsPlace.scale.x);
        return _freeDepth(eye, ahead.times(1 / depth), to.y, depth, size, true, _unpickable())
               < depth * 0.95;
    }
    Timer {
        interval: 400
        repeat: true
        running: xr._pageOpen
        onTriggered: if (!mouse.leftMouseButton && xr._pageCovered()) xr._placePage()
    }

    // Until the first pose the camera is at the origin's own place, which no
    // head ever is: that would be an eye on the floor. Looked at once a frame
    // and not when the camera's position changes: the headset sets where the
    // head is and which way it looks one after the other.
    function _awaitHead() {
        if (headCamera.position.length() < 1) return;
        _tracking = true;
        recenter();
        if (askAtFirstStart && !comfortSettings.asked) _open(true);
    }

    // Rendering for a headset while no window of the app is in front is what
    // macOS puts to sleep: a scene fell from 72 to 10 pictures a second after
    // half a minute (#698).
    KeepAwake { active: xr._error === "" }

    xrOrigin: room
    XrOrigin {
        id: room
        camera: headCamera

        XrCamera {
            id: headCamera
            clipNear: 5
            clipFar: 10000

            ComfortVignette3D {
                id: cover
                locomotion: walker
                // The screen takes the cover's place, and smooth turns, or a
                // Qt without the screen, keep the grid
                strength: still.shown ? "off" : comfortSettings.narrowing
                look: comfortSettings.narrowingLook === "black" ? "black" : "grid"
                fullSpeed: walker.walkSpeed
                fade: Math.max(walker.fade, still.dim)
            }

            SpeechSign {
                id: speechSign
                recording: SpeechState.recording
                playing: SpeechState.playing
                silenced: SpeechState.silenced
                seen: xr._tracking
            }
        }

        // In the room and not in the scene: it stays with someone who is
        // raised to sit, or walks a step for real.
        Node {
            id: settingsPlace
            Node { id: touch }
            Loader3D {
                id: settingsLoader
                sourceComponent: xr._settingsOpen ? settingsPage : xr._noteOpen ? notePage : null
            }
        }
        Component {
            id: settingsPage
            Page {
                property alias panel: comfortPanel
                ComfortPanel {
                    id: comfortPanel
                    x: -width / 2; y: -height / 2
                    settings: comfortSettings
                    locomotion: walker
                    asking: xr._asking
                    offersMonitor: xr._monitorWorks
                    notes: sceneNotes.scene !== "" ? sceneNotes : null
                    hint: xr._asking
                          ? qsTr("The menu button on the left controller opens all settings.")
                          : qsTr("The menu button on the left controller opens and closes this.")
                    // Later: this one is still handling its click
                    onDone: Qt.callLater(xr.closeSettings)
                }
            }
        }
        Component {
            id: notePage
            Page {
                property alias panel: notePanel
                NotePanel {
                    id: notePanel
                    x: -width / 2; y: -height / 2
                    notes: sceneNotes
                    onDone: Qt.callLater(sceneNotes._drop)
                }
            }
        }

        XrController {
            id: leftController
            controller: XrController.LeftController
            poseSpace: XrController.AimPose
            Grip { visible: xr.showControllers }
        }
        XrController {
            id: rightController
            controller: XrController.RightController
            poseSpace: XrController.AimPose
            Grip { visible: xr.showControllers }
        }
    }

    // A pixel is a millimetre: the settings are 68 cm wide at 110 cm, with text
    // of more than a degree
    component Page: Node { scale: Qt.vector3d(0.1, 0.1, 0.1) }

    // Points where the controller points, so an aim can be read off it. Qt
    // hides a controller that is not tracked, and with it what is inside; its
    // isActive is of no use for that, in Qt 6.11.1 it is false all the time.
    component Grip: Model {
        source: "#Cube"
        z: 4
        scale: Qt.vector3d(0.03, 0.03, 0.12)
        castsShadows: false
        receivesShadows: false
        materials: PrincipledMaterial { baseColor: "#8fa3bf"; roughness: 0.6 }
    }

    // ---------------------------------------------------------------- pointing

    readonly property bool _pointerOn: pointing || _pageOpen
    property XrController _pointer: _mainController
    readonly property XrController _mainController:
        comfortSettings.mainHand === "left" ? leftController : rightController
    // A choice of the other hand, on the panel too, moves the ray over
    on_MainControllerChanged: _pointer = _mainController
    // Off first, then the button: a panel put away with the trigger held is
    // not clicked, and the button is up when the next one comes.
    property bool _mouseOn: false
    on_PointerOnChanged: {
        if (_pointerOn) _pointer = _mainController;
        _mouseOn = _pointerOn;
        if (!_pointerOn) mouse.leftMouseButton = false;
    }

    // Either hand clicks, each has its ray: with one ray on the main hand, the
    // other one's first pull only fetched it, and was lost on every opening.
    // The ray moves over first, so that the press lands where that hand aims.
    //
    // While a page is open only it can be reached, whatever stands
    // between it and the hand - the table a panel hangs over, a board of the
    // app. So the mouse does not start at the hand then, but right in front of
    // the panel, where the ray meets it.
    function _trigger(controller, pressed) {
        _tellPull(controller === leftController ? "left" : "right", pressed);
        if (!_pointerOn) {
            if (pressed) _pullForNote(controller);
            return;
        }
        if (_pointer !== controller) {
            if (!pressed || mouse.leftMouseButton) return;
            _pointer = controller;
        }
        if (pressed && _pageOpen) _touch();
        mouse.leftMouseButton = pressed;
    }

    // The hands whose pull the scene was told of
    property var _pulls: []
    function _tellPull(hand, pressed) {
        const told = _pulls.indexOf(hand) >= 0;
        if (pressed && !told && !_taken[hand] && !_pointerOn && !sceneNotes.active && _tracking) {
            const taker = _takerAt(hand);
            if (taker) {
                _taken[hand] = taker;
                taker.pulled(hand);
                return;
            }
            _pulls.push(hand);
            triggerPressed(hand);
        } else if (!pressed && told) {
            _pulls.splice(_pulls.indexOf(hand), 1);
            triggerReleased(hand);
        } else if (!pressed && hand in _taken) {
            const taker = _taken[hand];
            delete _taken[hand];
            taker.letGo(hand);
        }
    }

    // What a tool puts beside the scene and a hand can use, such as the agent's
    // text (#811). It is asked before the scene hears of a pull, and has:
    //   meets(from, direction)   how far along a ray it is met, or -1. The
    //                            direction is 1 long, and both are in the scene
    //   pulled(hand)             this pull was for it
    //   letGo(hand)              and is over
    // Before it is destroyed it says _askNoMore(): one that is gone is still true
    // in here, and it may be gone before the hand lets go.
    property var _takers: []
    property var _taken: ({})       // by hand, those that have its pull now
    function _askFirst(taker) { _takers = _takers.filter(t => t && t !== taker).concat(taker); }
    function _askNoMore(taker) {
        _takers = _takers.filter(t => t && t !== taker);
        for (const hand of Object.keys(_taken))
            if (_taken[hand] === taker) delete _taken[hand];
    }
    // Where a hand is aimed, as meets() is asked it, also for one that has a pull
    // and follows the hand. As with the laser, on the still screen it is what the
    // picture shows there, and null on its frame. Copies: what a controller answers
    // goes on with it, also when it was kept from before.
    function _aimOf(hand) {
        const controller = hand === "left" ? leftController : rightController;
        const copy = v => Qt.vector3d(v.x, v.y, v.z);
        const from = copy(controller.scenePosition), ahead = copy(controller.forward);
        const monitor = still.along(from, ahead);
        if (monitor) return monitor.onPicture ? monitor : null;
        return { from: from, direction: ahead };
    }
    // The one that a hand is aimed at, unless something of the scene is nearer
    function _takerAt(hand) {
        const line = _takers.length > 0 ? _aimOf(hand) : null;
        if (!line) return null;
        let nearest = null, reach = Infinity;
        for (const taker of _takers) {
            const far = taker ? taker.meets(line.from, line.direction) : -1;
            if (far >= 0 && far < reach) {
                nearest = taker;
                reach = far;
            }
        }
        if (!nearest) return null;
        const hit = _meets(line.from, line.direction);
        return hit && hit.hitType !== PickResult.Null && hit.distance < reach ? null : nearest;
    }

    // Where the ray of a hand meets the open page, in its own space, and how
    // far that is; null beside them or behind
    function _onPage(controller) {
        const from = settingsPlace.mapPositionFromScene(controller.scenePosition);
        const d = settingsPlace.mapPositionFromScene(controller.scenePosition.plus(controller.forward))
                               .minus(from);
        if (from.z <= 0 || d.z >= -1e-6) return null;
        const t = -from.z / d.z, x = from.x + d.x * t, y = from.y + d.y * t;
        if (Math.abs(x) > _pageSize.width / 2 || Math.abs(y) > _pageSize.height / 2) return null;
        return { x: x, y: y, distance: t };
    }
    function _touch() {
        const at = _onPage(_pointer);
        // Beside the panel it touches nothing: there is nothing down there
        touch.position = at ? Qt.vector3d(at.x, at.y, 1) : Qt.vector3d(0, -1e6, 1);
    }
    FrameAnimation {
        running: xr._pageOpen
        onTriggered: xr._touch()
    }

    // Read by its way and not by Qt's pressed, which wants more than 0.9 of
    // it: a light pull was no click. Down at half, up well below that, so a
    // finger that trembles in between clicks once.
    component Pull: XrInputAction {
        id: pull
        required property XrController aimer
        property real downAt: 0.5
        property real upAt: 0.3
        property bool _down: false
        signal turned(bool down)
        function read(way) {
            const down = way >= (_down ? upAt : downAt);
            if (down === _down) return;
            _down = down;
            turned(down);
        }
        onValueChanged: read(value)
        // A controller that went to sleep, or a headset taken off, in mid-pull
        // never says that it was let go
        readonly property Connections _asleep: Connections {
            target: pull.aimer
            function onVisibleChanged() { if (!pull.aimer.visible) pull.read(0); }
        }
    }
    component Trigger: Pull {
        id: trigger
        actionId: [XrInputAction.TriggerPressed, XrInputAction.TriggerValue]
        onTurned: (down) => xr._trigger(trigger.aimer, down)
    }
    Trigger {
        id: leftTrigger
        controller: XrInputAction.LeftController
        aimer: leftController
    }
    Trigger {
        id: rightTrigger
        controller: XrInputAction.RightController
        aimer: rightController
    }
    XrVirtualMouse {
        id: mouse
        view: xr
        source: xr._pageOpen ? touch : xr._pointer
        enabled: xr._mouseOn && xr._drawing
    }

    XrInputAction {
        controller: XrInputAction.LeftController
        actionId: [XrInputAction.ButtonMenuPressed]
        onPressedChanged: {
            if (!pressed || !xr._tracking) return;
            if (xr._settingsOpen) xr.closeSettings();
            else xr.openSettings();
        }
    }

    // The ray of a hand, and a dot where it meets something
    component Ray: HandRay {
        id: ray
        laser: xr._laserShown && xr._laserHand === from
        on: xr._pointerOn || laser
        color: sceneNotes.active ? sceneNotes.color : laserPointer.color
        eye: headCamera
        coverColor: cover.color
        fade: walker.fade
        FrameAnimation {
            running: ray.visible
            onTriggered: {
                if (xr._pageOpen) {
                    const at = xr._onPage(ray.from);
                    ray.meets = at !== null;
                    ray.reach = at ? at.distance : 300;
                    return;
                }
                if (ray.laser) {
                    xr._aimLaser();
                    return;
                }
                const hit = xr._meets(ray.from.scenePosition, ray.from.forward);
                ray.meets = hit !== null && hit.hitType !== PickResult.Null;
                ray.reach = ray.meets ? hit.distance : 300;
            }
        }
    }
    Ray { id: leftRay; from: leftController }
    Ray { id: rightRay; from: rightController }

    // ---------------------------------------------------------------- the laser pointer

    LaserPointer {
        id: laserPointer
        hand: comfortSettings.mainHand
    }
    readonly property XrController _laserHand:
        laserPointer.hand === "left" ? leftController : rightController
    // An open page alone is pointed at
    readonly property bool _laserShown: (laserPointer.on || sceneNotes.active) && !_pageOpen
                                        && _laserHand.visible
    on_LaserShownChanged: _aimLaser()
    on_LaserHandChanged: _aimLaser()

    // What a ray meets first. For the tests, too: they have no picture
    property var _pick: (from, direction) => _drawing ? xr.rayPick(from, direction) : null

    // And what of the scene answers for itself (#856), a CadView3D with its parts
    // for one: as Qt's own answer looks, and with the part
    function _meets(from, direction) {
        const hit = _pick(from, direction);
        const some = hit && hit.hitType !== PickResult.Null;
        const own = SceneHub.castRay(xr, from, direction, some ? hit.distance : headCamera.clipFar);
        if (!own.hit) return hit;
        return { hitType: PickResult.Model, distance: own.distance, scenePosition: own.position,
                 sceneNormal: own.normal, objectHit: own.object || null, itemHit: null,
                 part: own.part || null };
    }

    // One ray a frame, and none while the pointer is off
    function _aimLaser() {
        const left = _laserHand === leftController;
        const ray = left ? leftRay : rightRay;
        (left ? rightRay : leftRay).over = "";
        const from = _laserHand.scenePosition, ahead = _laserHand.forward;
        if (!_laserShown) {
            ray.over = "";
            _pointedNote = 0;
            laserPointer._report(false, null, ahead);
            return;
        }
        const monitor = still.along(from, ahead);
        // On the picture it is what the picture shows there: the dot is on the
        // screen, and the place is where the walk has come to
        const line = monitor ? monitor : { from: from, direction: ahead, onPicture: true };
        let found = line.onPicture ? _meets(line.from, line.direction) : null;
        if (found && (found.hitType === PickResult.Null || found.distance > headCamera.clipFar))
            found = null;
        ray.reach = monitor ? monitor.distance : found ? found.distance : _laserNowhere;
        // A note is nearer than what it is on
        const note = sceneNotes.active && line.onPicture && noteMarks.item
            ? noteMarks.item.meets(line.from, line.direction, found ? found.distance : headCamera.clipFar) : null;
        // Beside the screen the beam may still end behind it, for the eye
        const isBehind = (place) => {
            if (monitor || !still.shown) return false;
            const eye = headCamera.scenePosition, way = place.minus(eye);
            const between = still.along(eye, way);
            return between !== null && between.distance < way.length();
        };
        if (found && isBehind(found.scenePosition)) found = null;
        const onNote = note !== null && !isBehind(line.from.plus(line.direction.times(note.distance)));
        if (onNote && !monitor) ray.reach = note.distance;
        // Set once: its text comes and goes with it
        _pointedNote = onNote ? note.id : 0;
        ray.over = !still.shown ? "" : monitor ? "screen" : "room";
        ray.meets = found !== null || _pointedNote > 0;
        laserPointer._report(true, found, line.direction);
    }
    PartSign {
        id: partSign
        part: laserPointer.part
        at: laserPointer.position
        // On the still screen the walk is shown, and this would stand in the
        // dark room behind it
        eye: still.shown || !laserPointer.showsNames ? null : headCamera
    }

    // What is behind the person need not be drawn (#856). Not while the still
    // screen shows the scene from another place.
    Binding {
        target: SceneHub
        property: "headset"
        value: xr._tracking && !still._drawing ? headCamera : null
    }

    // Where it ends when it meets nothing: 10 m, long enough to give a direction
    readonly property real _laserNowhere: 1000

    // The way of the grip a hand has to mean: it lies under a finger that holds
    // on to the controller. All four stay as they are whatever the button is:
    // in Qt 6.11.1 an action that changes its ids, or goes, takes the app's
    // actions on the same input with it.
    component LaserButton: Pull {
        id: laserButton
        required property string input
        downAt: 0.7
        upAt: 0.4
        onTurned: (down) => {
            if (!down || laserPointer.button !== input || !xr._tracking || xr._pageOpen) return;
            const hand = laserButton.aimer === leftController ? "left" : "right";
            // The beam stays for as long as notes are taken; it only moves over
            if (sceneNotes.active) laserPointer.hand = hand;
            else laserPointer.toggle(hand);
        }
    }
    component LaserGrip: LaserButton {
        input: "grip"
        actionId: [XrInputAction.SqueezePressed, XrInputAction.SqueezeValue]
    }
    component LaserStick: LaserButton {
        input: "stick"
        actionId: [XrInputAction.ThumbstickPressed]
    }
    LaserGrip { id: leftGrip; controller: XrInputAction.LeftController; aimer: leftController }
    LaserGrip { id: rightGrip; controller: XrInputAction.RightController; aimer: rightController }
    LaserStick { id: leftPress; controller: XrInputAction.LeftController; aimer: leftController }
    LaserStick { id: rightPress; controller: XrInputAction.RightController; aimer: rightController }

    // ---------------------------------------------------------------- notes

    SceneNotes {
        id: sceneNotes
        // Where to find them. What is in them stays out of the log.
        onActiveChanged: if (active && file !== "") console.log("XrScene: the notes are in " + file)
    }
    property int _pointedNote: 0        // the one the beam is on

    // Nothing of it exists while the mode is off, but in a session (#747): there
    // the notes of the others show all the time
    Loader3D {
        id: noteMarks
        active: sceneNotes._drawn
        sourceComponent: NoteMarks {
            id: drawnNotes
            notes: sceneNotes
            pointed: xr._pointedNote
            texts: !xr._pageOpen
            // Where the person is, on the still screen's walk, too
            function look() { eye = walker.headScenePosition(); }
            Component.onCompleted: look()
            FrameAnimation { running: true; onTriggered: drawnNotes.look() }
        }
    }

    // A pull on a note opens it, and on any other place begins one there. The
    // hand without the beam only fetches it: nobody saw where it points.
    function _pullForNote(controller) {
        if (!sceneNotes.active || !_tracking || !controller.visible) return;
        if (_laserHand !== controller) {
            laserPointer.hand = controller === leftController ? "left" : "right";
            return;
        }
        _aimLaser();
        const id = _pointedNote, on = laserPointer;
        if (!id && !on.hit) return;
        const place = on.position, normal = on.normal, thing = (on.part && on.part.name) || _nameOf(on.object || on.item);
        _makeWay();
        if (id) sceneNotes._open(id);
        else sceneNotes._begin(place, normal, thing);
        _placePage();
    }
    // What an app calls the thing, or the nearest one it is a part of
    function _nameOf(thing) {
        for (let t = thing; t && t !== xr; t = t.parent)
            if (t.objectName) return t.objectName;
        return "";
    }

    // ---------------------------------------------------------------- the still screen

    // for the tests, too: they have no headset and may have Qt 6.10
    property bool _monitorWorks: still.possible
    readonly property StillScreen _still: still
    readonly property var _viewerNodes: [room, leftRay, rightRay, still]

    StillScreen {
        id: still
        scene: xr
        room: room
        head: headCamera
        walker: walker
        viewerNodes: xr._viewerNodes
        environment: xr.environment
        wanted: xr._monitorWorks && comfortSettings.narrowingLook === "monitor"
                && comfortSettings.narrowing !== "off"
        canvas: xr._drawing && settled.done ? eyeProbe.Window.contentItem : null
        coverColor: cover.color
        fade: walker.fade
    }
    // The headset's own view has drawn by then
    Timer {
        id: settled
        property bool done: false
        interval: 500
        running: xr._tracking && !done
        onTriggered: done = true
    }

    // ---------------------------------------------------------------- moving

    ComfortSettings { id: comfortSettings }

    component Axis: XrInputAction {}
    Axis { id: leftX; controller: XrInputAction.LeftController; actionId: [XrInputAction.ThumbstickX] }
    Axis { id: leftY; controller: XrInputAction.LeftController; actionId: [XrInputAction.ThumbstickY] }
    Axis { id: rightX; controller: XrInputAction.RightController; actionId: [XrInputAction.ThumbstickX] }
    Axis { id: rightY; controller: XrInputAction.RightController; actionId: [XrInputAction.ThumbstickY] }

    FrameAnimation {
        running: !xr._tracking && xr._error === ""
        onTriggered: xr._awaitHead()
    }

    function _readSticks(leftX, leftY, rightX, rightY) {
        sticks.read(leftX, leftY, rightX, rightY);
        if (_awaitRest && Math.hypot(sticks.moveStick.x, sticks.moveStick.y) <= walker.deadZone)
            _awaitRest = false;
    }

    // for the tests
    readonly property SpeechSign _speechSign: speechSign
    readonly property XrSticks _stickLogic: sticks
    readonly property Loader3D _settingsLoader: settingsLoader
    readonly property Loader3D _noteMarks: noteMarks
    readonly property Node _settingsPlace: settingsPlace
    readonly property Node _touched: touch
    readonly property XrVirtualMouse _mouse: mouse
    readonly property Trigger _leftTrigger: leftTrigger
    readonly property Trigger _rightTrigger: rightTrigger
    readonly property HandRay _leftRay: leftRay
    readonly property HandRay _rightRay: rightRay
    readonly property alias _partSign: partSign
    readonly property var _laserButtons: ({ leftGrip: leftGrip, rightGrip: rightGrip,
                                            leftStick: leftPress, rightStick: rightPress })
    XrSticks {
        id: sticks
        mainHand: comfortSettings.mainHand
        movement: comfortSettings.movement
    }
    FrameAnimation {
        running: walker.running && !xr._pageOpen
        onTriggered: xr._readSticks(leftX.value, leftY.value, rightX.value, rightY.value)
    }

    Locomotion3D {
        id: walker
        origin: still.shown ? still.standIn : room
        view: xr
        // Nobody sees the walls of where they walk around them then
        wallsHoldSteps: still.shown
        walkSpeed: 1.0
        headPosition: headCamera.position
        headRotation: headCamera.rotation
        handPosition: xr._mainController.position
        handRotation: xr._mainController.rotation
        steering: comfortSettings.steering
        turnMode: comfortSettings.turning
        turnStep: comfortSettings.turnAngle
        speedByStick: comfortSettings.speedByStick
        seated: comfortSettings.raised
        seatedLift: comfortSettings.raisedBy
        moveStick: xr._awaitRest ? Qt.vector2d(0, 0) : sticks.moveStick
        turnStick: sticks.turnStick
        teleportAiming: sticks.teleportAiming
    }

    // An empty item lands in the window Qt renders the eyes with, and that
    // window is as large as one eye's picture.
    Node { EyeProbe { id: eyeProbe } }
}
