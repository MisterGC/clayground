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
// To show a thing it turns there as a whole, then its arm goes out and stays for
// a moment, then the arm comes down, then it turns back as a whole and talks on
// with its hands (#771): one after the other, see `step`.
//
// It is in the scene and no part of it: it stands beside what the sandbox made,
// changes none of its lights, and neither a pointer nor somebody who walks meets
// it. A pull of the trigger does, for whoever may put it somewhere else (#810).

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
    readonly property int resting: 0
    readonly property int listening: 1
    readonly property int thinking: 2
    readonly property int speaking: 3
    readonly property int changing: 4
    readonly property int searching: 5
    readonly property int doing: figure.doing
    readonly property bool points: pointer.visible
    readonly property alias body: body

    FrameAnimation {
        running: true
        onTriggered: {
            root.figure.look();
            // A picture that took long is no reason to jump
            root._go(Math.min(frameTime, 0.1));
        }
    }

    // Everything is as high as the character is, whatever the scene's units are:
    // in here it is `body.height` high
    Node {
        id: all
        readonly property real grown: root.figure.size / body.height
        // Here and not by Character.turnTo(), so that turning and the arms are
        // two things and one can wait for the other
        eulerRotation.y: root.yaw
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

    // What its body is about while it speaks. Each of them is over before the
    // next one begins:
    //   ""        it is turned to who listens, and talks
    //   "turns"   to the thing, with its arms down
    //   "points"  its arm goes out and stays
    //   "lowers"  the arm comes down, and it is still turned to the thing
    // After that it turns back, or to the next thing when that comes soon.
    property string step: ""
    // Where its whole body is turned to, 0 along +z, and where its head is from
    // there
    property real yaw: figure.yaw
    readonly property real headYaw: body.head.eulerRotation.y
    // It shows something, or is about to
    property bool shows: false

    // How long the arm stays once it is there, and at least when the next thing
    // is due already
    property int holdMs: 1500
    property int shortestHoldMs: 700
    // How long it is turned to who listens before it turns away again. A thing
    // that is due sooner than that after the last one is turned to at once.
    property int listenerMs: 1500

    property var _shown: null       // the thing it turns or points to
    property var _was: null         // the last one: it is not shown a second time
    property real _since: 0         // ms in this step
    property real _faces: 1e6       // ms it has been turned to who listens
    property real _lowers: 0        // ms until its arms are down
    property real _turning: 0       // degrees a second
    property bool _turns: false
    property bool _talks: false     // with its hands
    readonly property bool _reaches: step === "points" && _since >= body.gestureSettleMs

    function _same(a, b) { return a === b || (!!a && !!b && a.minus(b).length() < root.figure.size * 0.001); }
    function _short(degrees) { return ((degrees % 360) + 540) % 360 - 180; }

    property int _did: -1
    onDoingChanged: _act()
    Component.onCompleted: { _act(); if (_asker) _asker._askFirst(root); }
    Component.onDestruction: { if (_asker) _asker._askNoMore(root); _putDown(); }

    function _act() {
        // The voice ends before the arm has shown what it spoke of
        const goesOn = (doing === resting && _did === speaking) || (doing === speaking && _did === resting);
        _did = doing;
        if (!goesOn) {
            // Whatever it was about is over
            step = "";
            _since = 0;
            _faces = 1e6;
            _was = null;
            _shown = null;
            _rest();
        }
        if (doing === changing) _lowers = 0;
        body.activity = doing === changing ? Character.Activity.Using : Character.Activity.Idle;
        body.thinking = doing === thinking;
        body.setEmotion(doing === listening ? "happy" : "");
        body.head.offsetEuler = doing === thinking ? Qt.vector3d(-14, 12, 5)
                              : doing === listening ? Qt.vector3d(0, 0, 7) : Qt.vector3d(0, 0, 0);
    }
    // Its arms come down, and nothing else begins before they are
    function _rest() {
        if (body.gesture !== "") _lowers = body.gestureSettleMs;
        _talks = false;
        _looksAt = null;
        body.stopGesture();
    }
    function _enter(next) {
        step = next;
        _since = 0;
    }

    // Once a picture
    function _go(seconds) {
        _since += seconds * 1000;
        _lowers = Math.max(0, _lowers - seconds * 1000);
        const thing = doing === speaking || doing === resting ? figure.pointsTo : null;
        if (!thing) _was = null;
        const due = thing && !_same(thing, _was) ? thing : null;
        const other = due && !_same(due, _shown);

        if (step === "") {
            // Not on its way: what it is aimed at would be elsewhere then
            if (due && _faces >= listenerMs && !figure.glides) {
                _shown = due;
                _rest();
                _enter("turns");
            }
        } else if (step === "turns") {
            if (!due) {
                _shown = null;
                _enter("");
            } else {
                _shown = due;
                if (_lowers <= 0 && !_turns && Math.abs(_off()) < 1) {
                    body.pointAt(_shown);
                    _enter("points");
                }
            }
        } else if (step === "points") {
            const held = _since - body.gestureSettleMs;
            // Nothing to point at: the answer was stopped
            if (!thing || held >= holdMs || (other && held >= shortestHoldMs)) {
                _was = _shown;
                _rest();
                _enter("lowers");
            }
        } else if (_lowers <= 0) {
            // When the next thing is due soon it does not turn back for a moment
            const next = figure.pointsAgainIn();
            if (other) {
                _shown = due;
                _enter("turns");
            } else if (next < 0 || next >= listenerMs + 1000) {
                _shown = null;
                _faces = 0;
                _enter("");
            }
        }
        shows = step !== "" || !!due;
        // In this order: hands that talk come down before it turns
        _address(seconds);
        _turn(seconds);
    }

    // The place its body is to be turned to; null for the way it stands in
    function _toward() {
        if (step !== "") return _shown;
        if (doing === changing && figure.pointsTo) return figure.pointsTo;
        return doing === resting ? null : figure.sees;
    }
    // How many degrees it still has to turn
    function _off() {
        const place = _toward();
        if (!place) return _short(figure.yaw - yaw);
        const way = place.minus(figure.at);
        // Right above it or below there is no way to turn
        return Math.hypot(way.x, way.z) > figure.size * 0.05
            ? _short(Math.atan2(way.x, way.z) * 180 / Math.PI - yaw) : 0;
    }
    // Who listens and takes a step to the side is followed by the head alone
    readonly property real _headAlone: 20
    function _isFacing() {
        return !_turns && !(figure.glides && step === "")
            && Math.abs(_off()) < (step === "" && _toward() ? _headAlone : 0.5);
    }
    // As a person turns: it gets going and slows down, however far it is, and
    // never the long way round
    function _turn(seconds) {
        if (_isFacing()) return;
        if (_lowers > 0) return;
        _turns = true;
        const off = _off();
        const smooth = 0.24, most = 220;
        const w = 2 / smooth, x = w * seconds, fade = 1 / (1 + x + 0.48 * x * x + 0.235 * x * x * x);
        const part = Math.max(-most * smooth, Math.min(most * smooth, off));
        const push = (_turning - w * part) * seconds;
        _turning = (_turning - w * push) * fade;
        const by = part - (part + push) * fade;
        yaw = _short(yaw + by);
        if (Math.abs(off - by) < 1 && Math.abs(_turning) < 20) {
            yaw = _short(yaw + off - by);
            _turning = 0;
            _turns = false;
        }
    }

    // To who listens, and only once it is turned to them: a head that is aimed
    // while the body turns ends up aimed past them
    property var _looksAt: null
    property real _looked: 0
    function _address(seconds) {
        if (step !== "") return;
        // Also when it says nothing any more: a last short word about another thing
        // is shown as well
        if (_isFacing() && _lowers <= 0) _faces += seconds * 1000;
        if (doing === resting || !figure.sees || !_isFacing()) {
            if (_talks || _looksAt) _rest();
            return;
        }
        if (_lowers > 0) return;
        _looked += seconds * 1000;
        if (doing !== listening && doing !== speaking) return;
        // Who asks may walk meanwhile
        if (!_looksAt || (_looked >= 500 && figure.sees.minus(_looksAt).length() > figure.size * 0.03)) {
            _looked = 0;
            _looksAt = figure.sees;
            body.lookAt(_looksAt);
        }
        if (doing === speaking && !_talks) {
            _talks = true;
            body.gesticulate();
        }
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

    // ------------------------------------------------------ in somebody's hand

    // How far a hand turns, in degrees, or goes, in parts of its height, before it
    // is moved: nobody pulls a trigger without a tremble
    property real tremble: 3
    property real slips: 0.06

    // The stage asks it before the scene, see XrScene._askFirst()
    readonly property var _asker: figure.stage && figure.stage._askFirst ? figure.stage : null
    property string _hand: ""       // that has hold of it
    property var _pulledAt: null    // where that was aimed, until it is moved
    function meets(from, direction) { return figure.movable && parent ? figure.meets(from, direction) : -1; }
    function pulled(hand) {
        // With the other hand on it nothing happens
        if (_hand !== "") return;
        _pulledAt = _asker._aimOf(hand);
        _hand = hand;
    }
    function letGo(hand) { if (hand === _hand) _putDown(); }
    function _putDown() {
        const moved = _hand !== "" && !_pulledAt;
        _hand = "";
        _pulledAt = null;
        if (moved) figure.putDown();
    }
    function _carry() {
        const aim = _asker ? _asker._aimOf(_hand) : null;
        if (!aim) return;
        if (_pulledAt) {
            const cosine = aim.direction.normalized().dotProduct(_pulledAt.direction.normalized());
            if (cosine > Math.cos(tremble * Math.PI / 180)
                && aim.from.minus(_pulledAt.from).length() < figure.size * slips) return;
            figure.carry(_pulledAt.from, _pulledAt.direction);
            _pulledAt = null;
        }
        figure.carry(aim.from, aim.direction);
    }
    FrameAnimation { running: root._hand !== ""; onTriggered: root._carry() }
    Connections {
        target: root.figure
        function onMovableChanged() { if (!root.figure.movable) root._putDown(); }
    }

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
        visible: root._shown !== null && root._reaches && _long > 0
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
    FrameAnimation { running: root.step === "points"; onTriggered: pointer.follow() }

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
            sourceComponent: AgentBoard {
                above: true
                words: root.figure.words
                stage: root.figure.stage
                onClosed: root.figure.closeWords()
            }
        }
    }
}
