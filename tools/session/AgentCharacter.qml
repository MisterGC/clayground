// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The character that stands in the scene for the agent (#763). What it does is
// told by where it looks, by its hands and by the sign over its head, so it is
// told from far off as well:
//
//   listening   it looks at who asks and nods, and green bars move
//   thinking    it looks up and away, and three blue dots rise one by one
//   searching   it looks from side to side, and a violet magnifying glass goes
//               to and fro
//   speaking    its mouth moves, and its hands; or it points, with a beam
//   changing    it turns to the thing and works, and an amber wheel turns
//
// It is in the scene and no part of it: it stands beside what the sandbox made,
// changes none of its lights, and neither a pointer nor somebody who walks meets
// it.

import QtQuick
import QtQuick3D
import Clayground.Character3D

Node {
    id: root

    // An AgentFigure
    required property var figure

    // For whoever points at it at a window
    objectName: "agent"
    position: figure.at

    // AgentPose::Doing
    readonly property int listening: 1
    readonly property int thinking: 2
    readonly property int speaking: 3
    readonly property int changing: 4
    readonly property int searching: 5
    readonly property int doing: figure.doing
    readonly property bool points: pointer.visible
    readonly property alias body: body

    FrameAnimation { running: true; onTriggered: root.figure.look() }

    // Everything is as high as the character is, whatever the scene's units are:
    // in here it is `body.height` high
    Node {
        id: all
        readonly property real grown: root.figure.size / body.height
        property real arrival: root.figure.arrives ? 0 : 1
        scale: Qt.vector3d(grown * arrival, grown * arrival, grown * arrival)
        NumberAnimation on arrival {
            running: all.arrival < 1
            to: 1; duration: 350; easing.type: Easing.OutBack
        }

        ParametricCharacter {
            id: body
            name: "agent"
            bodyHeight: 10
            realism: 0.2; maturity: 0.6; femininity: 0.5; mass: 0.4; muscle: 0.4
            topClothing: "#2f7f8f"; bottomClothing: "#2b3448"; hairTone: "#5a4632"
            roundness: 0.15
            // In a scene without lights, or with one behind it, it would be
            // black. A light for it alone is no way: with one that casts shadows
            // beside it, Qt 6.11.3 crashes in its renderer.
            glow: 0.35
            // Its fingers are 22 of 50 draw calls, which a headset has better use
            // for: it points with a beam. The face is the same in both.
            detail: root.figure.inHeadset ? Character.Detail.Low : Character.Detail.High
            eulerRotation.y: root.figure.yaw
            // Its own voice is not used
            Component.onCompleted: { head.speechSource = mouth; head.detail = Head.Detail.High; root._letThrough(body); }
            onDetailedHandsChanged: root._letThrough(body)
        }
    }
    function _letThrough(node) {
        for (const part of node.children) {
            if (part.pickable !== undefined) part.pickable = false;
            _letThrough(part);
        }
    }
    QtObject {
        id: mouth
        readonly property bool speaking: root.figure.speaks
        readonly property real mouthOpen: root.figure.mouthOpen
        readonly property real mouthWide: root.figure.mouthWide
        readonly property real mouthRound: root.figure.mouthRound
    }

    // ------------------------------------------------------------ what it does

    onDoingChanged: _act()
    Connections {
        target: root.figure
        function onChanged() { root._follow(); }
    }
    Component.onCompleted: { _act(); _follow(); }

    property var _shown: null       // what it points at now
    property bool _reaches: false   // and its arm is there
    function _same(a, b) { return a === b || (!!a && !!b && a.minus(b).length() < root.figure.size * 0.001); }

    function _act() {
        // First: no gesture is taken while it works
        body.activity = doing === changing ? Character.Activity.Using : Character.Activity.Idle;
        body.thinking = doing === thinking;
        body.setEmotion(doing === listening ? "happy" : "");
        body.head.offsetEuler = doing === thinking ? Qt.vector3d(-14, 12, 5)
                              : doing === listening ? Qt.vector3d(0, 0, 7) : Qt.vector3d(0, 0, 0);
        _shown = null;
        _aim();
    }
    function _follow() {
        const wanted = doing === listening || doing === thinking ? null : figure.pointsTo;
        if (!_same(wanted, _shown)) _aim();
    }
    function _aim() {
        const place = doing === listening || doing === thinking ? null : figure.pointsTo;
        _shown = place;
        if (doing === changing) {
            if (place) _turn(place);
            return;
        }
        if (place) {
            // It looks there first, and then at who listens again
            body.lookAt(null);
            body.pointAt(place);
            _reaches = false;
            arrives.restart();
            backToThem.restart();
            return;
        }
        backToThem.stop();
        body.stopGesture();
        if (figure.sees && doing !== 0) body.turnTo(figure.sees);
        // It is aimed by where the body is going, which is known a moment later
        if (doing !== 0) settle.restart();
    }
    function _turn(place) {
        const to = place.minus(figure.at);
        if (Math.hypot(to.x, to.z) > figure.size * 0.05)
            body.eulerRotation.y = Math.atan2(to.x, to.z) * 180 / Math.PI;
    }
    Timer {
        id: settle
        interval: 150
        onTriggered: {
            if (root._shown) return;
            if (root.figure.sees && root.doing !== root.thinking) body.lookAt(root.figure.sees);
            if (root.doing === root.speaking) body.gesticulate();
        }
    }
    Timer { id: arrives; interval: body.gestureSettleMs; onTriggered: root._reaches = root._shown !== null }
    Timer {
        id: backToThem
        interval: 1600
        onTriggered: if (root._shown && root.figure.sees) body.lookAt(root.figure.sees)
    }
    // Who asks may walk meanwhile
    Timer {
        interval: 500; repeat: true
        running: (root.doing === root.listening || root.doing === root.speaking) && !root._shown && !settle.running
        onTriggered: if (root.figure.sees) body.lookAt(root.figure.sees)
    }
    Timer {
        interval: 2200; repeat: true
        running: root.doing === root.listening
        onTriggered: body.nod(8, 1)
    }

    // As over a page
    SequentialAnimation {
        running: root.doing === root.searching
        loops: Animation.Infinite
        NumberAnimation { target: root; property: "_scan"; to: 1; duration: 900; easing.type: Easing.InOutSine }
        NumberAnimation { target: root; property: "_scan"; to: -1; duration: 1800; easing.type: Easing.InOutSine }
        NumberAnimation { target: root; property: "_scan"; to: 0; duration: 900; easing.type: Easing.InOutSine }
    }
    property real _scan: 0
    on_ScanChanged: if (doing === searching) body.head.offsetEuler = Qt.vector3d(8, 20 * _scan, 0)

    // -------------------------------------------------------- the sign over it

    component Part: Model {
        property color tint: "white"
        castsShadows: false
        receivesShadows: false
        materials: PrincipledMaterial { baseColor: tint; lighting: PrincipledMaterial.NoLighting }
    }

    // How far a picture is, for all that moves by itself
    property real _time: 0
    FrameAnimation {
        running: sign.visible
        onTriggered: root._time += frameTime
    }
    Node {
        id: sign
        readonly property vector3d _to: root.figure.eyes.minus(root.figure.at)
        readonly property real unit: root.figure.size / 65
        visible: root.doing === root.listening || root.doing === root.thinking || root.doing === root.changing
                 || root.doing === root.searching
        y: root.figure.size * 1.17
        eulerRotation.y: Math.atan2(_to.x, _to.z) * 180 / Math.PI
        scale: Qt.vector3d(unit, unit, unit)

        Repeater3D {
            model: root.doing === root.listening ? 5 : 0
            Part {
                required property int index
                source: "#Cube"
                tint: "#4fd483"
                x: (index - 2) * 4.2
                scale: Qt.vector3d(0.022, 0.03 + 0.1 * Math.abs(Math.sin(root._time * 5 + index * 1.1)), 0.022)
            }
        }
        Repeater3D {
            model: root.doing === root.thinking ? 3 : 0
            Part {
                required property int index
                readonly property real rise: Math.max(0, Math.sin(root._time * 4 - index * 0.9))
                source: "#Sphere"
                tint: "#58b4ff"
                x: (index - 1) * 8
                y: rise * 5
                scale: Qt.vector3d(0.04 + 0.02 * rise, 0.04 + 0.02 * rise, 0.04 + 0.02 * rise)
            }
        }
        // A magnifying glass
        Node {
            visible: root.doing === root.searching
            x: 9 * root._scan
            y: 2 * Math.cos(root._scan * Math.PI)
            Repeater3D {
                model: root.doing === root.searching ? 10 : 0
                Node {
                    required property int index
                    eulerRotation.z: index * 36
                    Part { source: "#Cube"; tint: "#c58bff"; y: 5; scale: Qt.vector3d(0.036, 0.014, 0.014) }
                }
            }
            Part {
                source: "#Cube"; tint: "#c58bff"
                x: 6.4; y: -6.4
                eulerRotation.z: 45
                scale: Qt.vector3d(0.02, 0.07, 0.02)
            }
        }
        Node {
            visible: root.doing === root.changing
            eulerRotation.z: -root._time * 90
            Repeater3D {
                model: root.doing === root.changing ? 8 : 0
                Node {
                    required property int index
                    eulerRotation.z: index * 45
                    Part {
                        source: "#Cube"; tint: "#ffa726"
                        y: 6
                        scale: Qt.vector3d(0.03, 0.045, 0.025)
                    }
                }
            }
        }
    }

    // ------------------------------------------------------- what it points at

    // From its finger to the thing: from some metres away a finger alone could
    // mean anything in a hall
    Node {
        id: pointer
        parent: root.parent
        visible: root._shown !== null && root._reaches && body.gesture === "point" && _long > 0
        property vector3d _from: Qt.vector3d(0, 0, 0)
        readonly property vector3d _way: root._shown ? root._shown.minus(_from) : Qt.vector3d(0, 0, 0)
        readonly property real _long: _way.length()
        readonly property real _thick: Math.max(root.figure.size * 0.006, _long * 0.003)
        function follow() {
            const arm = body.gestureHand === "left" ? body.leftArm : body.rightArm;
            _from = arm.hand.mapPositionToScene(arm.indexTip);
        }
        position: _from
        rotation: Quaternion.lookAt(_from, root._shown || _from)
        Part {
            source: "#Cylinder"
            tint: "#58b4ff"
            eulerRotation.x: -90
            z: -pointer._long / 2
            scale: Qt.vector3d(pointer._thick / 100, pointer._long / 100, pointer._thick / 100)
        }
        Part {
            source: "#Sphere"
            tint: "#58b4ff"
            z: -pointer._long
            scale: Qt.vector3d(pointer._thick / 25, pointer._thick / 25, pointer._thick / 25)
        }
    }
    FrameAnimation { running: root._shown !== null; onTriggered: pointer.follow() }

    // ---------------------------------------------------------------- its text

    // In a headset; at a window a widget has it. As large as in front of the
    // person, wherever they stand.
    Node {
        readonly property vector3d _to: root.figure.eyes.minus(root.figure.at)
        readonly property real _far: Math.max(100, Math.hypot(_to.x, _to.z)) / 130
        visible: Object.keys(root.figure.words).length > 0
        y: root.figure.size * (sign.visible ? 1.36 : 1.12)
        eulerRotation.y: Math.atan2(_to.x, _to.z) * 180 / Math.PI
        scale: Qt.vector3d(_far, _far, _far)
        Loader3D {
            active: parent.visible
            sourceComponent: AgentBoard { above: true; words: root.figure.words }
        }
    }
}
