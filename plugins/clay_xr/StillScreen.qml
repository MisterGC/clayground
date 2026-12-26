// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

/*!
    \internal
    The still screen of XrScene (#706): while the stick walks, the viewer
    stands still and watches the walk on a flat screen.

    A stand-in for the viewer's room walks in place of the real one. A second
    view draws the scene from it, and a screen fixed in the real room shows
    that picture. When the walk ends, the real room takes the stand-in's place.

    It knows nothing about VR, so a test runs it in a window.
*/
Node {
    id: still

    // The scene both views draw. All of it: a part of a scene in a second
    // view takes that part out of the first one.
    property Node scene: null
    // Where the person really is: the room that stands still, the head in it.
    // Any node with clip planes: Qt's XrCamera is no Camera.
    property Node room: null
    property Node head: null
    // The Locomotion3D. Its origin has to follow: shown ? standIn : room
    property var walker: null
    // What the picture must not show, with everything inside
    property var viewerNodes: []
    // The item the second view lies in; null as long as nothing is drawn.
    // Qt gives a shared scene to the first view that comes, and a main view
    // that comes second stays empty: set it once the main one draws.
    property Item canvas: null
    property SceneEnvironment environment: null

    // The screen is picked and may show
    property bool wanted: false
    // In scene units, 16 to 9
    property real width: 120
    property real distance: 100
    // A teleport during the walk fades the picture as it fades the room
    property color coverColor: "black"
    property real fade: 0

    readonly property bool shown: _shown
    readonly property Node standIn: walkingRoom
    // The picture's middle, and what it is taken with
    readonly property Node place: screen
    readonly property Camera camera: eye
    // How far the room around the screen is darkened now, 0 to 1
    readonly property real dim: _dim

    // Hiding things from one of two views needs Node.layers, which Qt has from
    // 6.11 on. Only named as text: QML that uses the property does not load on
    // 6.10.
    readonly property bool possible: "layers" in still

    function show() {
        if (_shown || !wanted) return;
        const at = _copy(room.position);
        _follow();
        _shown = true;
        // A room that is no longer the origin is put on its ground, which
        // would lower someone who sits. This one has to stand still.
        room.position = at;
    }

    function putAway() {
        lastStep.stop();
        if (!_shown) return;
        room.rotation = walkingRoom.rotation;
        room.position = walker.groundPosition();
        _shown = false;
    }

    // What somebody finds who looks or points along a line of the scene: null
    // when the monitor is not on it, else how far away it is and, on the
    // picture, the line to look along for what the picture shows there. On the
    // frame there is none.
    function along(from, direction) {
        if (!_shown) return null;
        const back = screen.sceneRotation.inverted();
        const o = back.times(from.minus(screen.scenePosition)), d = back.times(direction);
        if (o.z <= 0 || d.z >= -1e-6) return null;
        const t = -o.z / d.z, x = o.x + d.x * t, y = o.y + d.y * t;
        const hw = width / 2, hh = width * 9 / 32;
        const frame = monitor.item;
        const rim = frame ? frame.rim : 0, chin = frame ? frame.chin : 0;
        if (Math.abs(x) > hw + rim || y > hh + rim || y < -hh - chin) return null;
        const onPicture = Math.abs(x) <= hw && Math.abs(y) <= hh;
        return { distance: t * direction.length(), onPicture: onPicture, from: eye.scenePosition,
                 direction: eye.sceneRotation.times(Qt.vector3d(x, y, -distance)).normalized() };
    }

    // ---------------------------------------------------------------- private

    property bool _shown: false
    property bool _warming: false
    readonly property bool _drawing: _shown || _warming
    readonly property int _hiddenLayer: 1 << 23     // the last one Qt leaves to apps
    property var _hidden: []
    property quaternion _facing: Qt.quaternion(1, 0, 0, 0)

    property real _dim: _shown ? 0.6 : 0
    Behavior on _dim { NumberAnimation { duration: still._shown ? 100 : 250 } }

    function _copy(v) { return Qt.vector3d(v.x, v.y, v.z); }

    // The stand-in to where the person is, the screen ahead of them
    function _follow() {
        walkingRoom.position = walker.groundPosition();
        walkingRoom.rotation = room.rotation;
        let ahead = head.rotation.times(Qt.vector3d(0, 0, -1));
        // Looking straight down, ahead is where the top of the head points
        if (Math.hypot(ahead.x, ahead.z) < 0.1)
            ahead = head.rotation.times(Qt.vector3d(0, ahead.y < 0 ? 1 : -1, 0));
        const yaw = Math.atan2(-ahead.x, -ahead.z) * 180 / Math.PI;
        _facing = Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0), yaw);
        const at = head.position.plus(_facing.times(Qt.vector3d(0, 0, -distance)));
        screen.position = room.position.plus(room.rotation.times(at));
        screen.rotation = room.rotation.times(_facing);
    }

    function _hide(node) {
        // A camera's layers are what it sees, not where it is seen
        if (!(node instanceof Camera) && node.layers !== undefined
                && node.layers !== _hiddenLayer) {
            _hidden.push({ node: node, layers: node.layers });
            node.layers = _hiddenLayer;
        }
        for (const child of node.children) _hide(child);
    }
    on_DrawingChanged: {
        if (!possible) return;
        if (_drawing) {
            for (const node of viewerNodes) _hide(node);
            return;
        }
        for (const hidden of _hidden)
            if (hidden.node) hidden.node.layers = hidden.layers;
        _hidden = [];
    }

    onWantedChanged: if (!wanted) putAway()

    // From the first step on: this runs inside the step, before it moves
    // anything. A stick that wobbles through its rest does not end the walk.
    Connections {
        target: still.walker
        function onWalkingChanged() {
            if (still.walker.walking) {
                lastStep.stop();
                still.show();
            } else if (still._shown) {
                lastStep.restart();
            }
        }
    }
    Timer { id: lastStep; interval: 150; onTriggered: still.putAway() }

    Node {
        id: walkingRoom
        // Moves with the head, so real steps show, and looks where the person
        // faced when the walk began, as a monitor would.
        PerspectiveCamera {
            id: eye
            position: still.head ? still.head.position : Qt.vector3d(0, 0, 0)
            rotation: still._facing
            // The screen is a window of the size it looks: things on it are
            // as large as they are around it.
            fieldOfViewOrientation: PerspectiveCamera.Horizontal
            fieldOfView: 2 * Math.atan(still.width / 2 / still.distance) * 180 / Math.PI
            clipNear: still.head ? still.head.clipNear : 10
            clipFar: still.head ? still.head.clipFar : 10000
            Component.onCompleted: if (still.possible) layers = 0xffffff & ~still._hiddenLayer
        }
    }

    // Beside the eyes' picture and not in it: a view that is hidden is not
    // drawn at all. Its shaders and its picture are made when the look is
    // picked and not on the first step, where the pause would show.
    property Loader _picture: Loader {
        parent: still.canvas
        active: still.wanted && still.canvas !== null
        width: 1280; height: 720
        x: -width - 16
        sourceComponent: View3D {
            visible: still._drawing
            importScene: still.scene
            camera: eye
            environment: still.environment
        }
        onLoaded: {
            if (!still._shown) still._follow();
            still._warming = true;
            warm.restart();
        }
    }
    Timer { id: warm; interval: 300; onTriggered: still._warming = false }

    Model {
        id: screen
        source: "#Rectangle"
        visible: still._drawing
        // While it warms up it is a speck too small to see
        scale: still._shown ? Qt.vector3d(still.width / 100, still.width / 100 * 9 / 16, 1)
                            : Qt.vector3d(1e-5, 1e-5, 1)
        castsShadows: false
        receivesShadows: false
        pickable: false
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unshaded
            property TextureInput picture: TextureInput {
                texture: Texture { sourceItem: still._drawing ? still._picture.item : null }
            }
            property color coverColor: still.coverColor
            property real fade: Math.max(0, Math.min(1, still.fade))
            vertexShader: "monitor_screen.vert"
            fragmentShader: "monitor_screen.frag"
        }
    }

    // The frame says what it is: a monitor, not a hole in the room
    Loader3D {
        id: monitor
        active: still.wanted
        position: screen.position
        rotation: screen.rotation
        sourceComponent: MonitorFrame {
            visible: still._drawing
            scale: still._shown ? Qt.vector3d(1, 1, 1) : Qt.vector3d(1e-5, 1e-5, 1e-5)
            width: still.width
            height: still.width * 9 / 16
            coverColor: still.coverColor
            fade: still.fade
        }
    }
}
