// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The other person: a head that shows which way it looks, and two hands. They
// are shown a few hundredths of a second late, so that there are always two
// messages to blend between; how late follows what the Wi-Fi does.
//
// A message that is lost or late is not seen: the next one is there before its
// turn. When several in a row are missing, a hand goes on for a moment, stands
// still, and glides to where it is once messages come again. After a second
// without any the person turns pale, and the network takes them out when they
// are gone for good.

import QtQuick
import QtQuick3D
import Clayground.Network
import "poses.js" as Poses

Node {
    id: person

    required property string nodeId
    required property var network
    property color color: "#e07a3f"
    // Somebody at a window has no hands to show, and a screen in place of the
    // headset
    property bool atWindow: false
    // Whoever looks from nearer than this to the head does not see it, or they
    // would look at it from the inside; 0 always shows it
    property real nearest: 0
    property vector3d eyes: Qt.vector3d(0, 0, 0)
    // Their connection is gone and may come back: they stay where they were
    property bool away: false

    // The body as it is shown; null before the first message
    readonly property var body: _body
    readonly property bool quiet: _quiet
    // How far behind their movement is what is shown, in milliseconds
    readonly property real behindMs: sync.effectiveDelayMs
        + (isNaN(sync.clockOffsetMs) ? 0 : sync.clockOffsetMs)
    // Messages taken, times the stream ran dry, and the longest wait
    property int taken: 0
    property int gaps: 0
    property real longestWait: 0
    // Where their head is by the newest message; null before the first
    readonly property var heardAt: _last ? Qt.vector3d(_last.headX, _last.headY, _last.headZ) : null

    function take(message, sentAt) {
        if (!Poses.complete(message)) return;
        const now = network.sessionTime;
        if (_last) {
            const ms = sentAt - _lastSentAt;
            if (ms <= 0) return;
            // Out of messages at the moment shown now: what comes is a gap
            // away from what is seen
            const dry = _dry(now);
            if (Poses.jumped(_last, message, ms)) {
                sync.reset();
                _bridge = null;
            } else if (dry && _body) {
                gaps++;
                _afterGap = true;
            }
            longestWait = Math.max(longestWait, now - _lastAt);
        }
        taken++;
        _last = message;
        _lastSentAt = sentAt;
        _lastAt = now;
        _quiet = false;
        silence.restart();
        sync.push(message, sentAt);
    }

    function resetCounts() { taken = 0; gaps = 0; longestWait = 0; }

    property var _body: null
    property var _last: null
    property real _lastSentAt: 0
    property real _lastAt: 0
    property bool _quiet: false
    property bool _afterGap: false
    property var _bridge: null

    function _dry(now) {
        return now - sync.effectiveDelayMs > _lastSentAt + sync.clockOffsetMs;
    }

    function _show(value) {
        const now = network.sessionTime;
        let next = Poses.unpack(value);
        // The place pointed at is not guessed: from a table to the wall behind
        // it is metres in one message
        if (next.pointer && _last.beam && _dry(now)) next.pointer.end = Poses.endOf(_last);
        if (_afterGap) {
            _afterGap = false;
            _bridge = { gap: Poses.gapTo(_body, next), since: now };
        }
        if (_bridge) {
            const left = Poses.shareLeft(_bridge.gap, now - _bridge.since);
            if (left > 0) next = Poses.bridged(next, _bridge.gap, left);
            else _bridge = null;
        }
        _body = next;
    }

    // A property and not a child: a 2D item in a 3D node would be drawn
    property StateInterpolator _sync: StateInterpolator {
        id: sync
        network: person.network
        nodeId: person.nodeId
        autoDelay: true
        maxDelayMs: 200
        // Beyond this a guess is worse than standing still
        maxExtrapolationMs: 50
        stepKeys: Poses.stepped
        onUpdated: person._show(value)
    }
    property Timer _silence: Timer {
        id: silence
        interval: 1000
        onTriggered: person._quiet = true
    }

    // ---------------------------------------------------------------- the shapes

    visible: _body !== null
    opacity: _quiet || away ? 0.3 : 1
    Behavior on opacity { NumberAnimation { duration: 200 } }

    component Part: Model {
        property color tint: person.color
        materials: PrincipledMaterial { baseColor: tint; roughness: 0.6 }
    }

    Node {
        id: head
        position: person._body ? person._body.head.p : Qt.vector3d(0, 0, 0)
        rotation: person._body ? person._body.head.q : Qt.quaternion(1, 0, 0, 0)
        visible: person.nearest <= 0
                 || head.position.minus(person.eyes).length() > person.nearest
        Part { source: "#Sphere"; z: 8; scale: Qt.vector3d(0.19, 0.24, 0.21) }
        // The headset, on the side they look to
        Part {
            source: "#Cube"; z: -4; scale: Qt.vector3d(0.17, 0.09, 0.07); tint: "#20242e"
            visible: !person.atWindow
        }
        Part {
            source: "#Cube"; z: -22; scale: Qt.vector3d(0.36, 0.22, 0.015); tint: "#20242e"
            visible: person.atWindow
        }
    }
    component Hand: Node {
        id: hand
        property var pose: null
        property int side: 1
        position: pose ? pose.p : Qt.vector3d(0, 0, 0)
        rotation: pose ? pose.q : Qt.quaternion(1, 0, 0, 0)
        Part { source: "#Cube"; z: 3; scale: Qt.vector3d(0.08, 0.035, 0.11) }
        Part { source: "#Cube"; z: -7; scale: Qt.vector3d(0.07, 0.025, 0.08) }
        // The thumb, on the inside, tells left from right
        Part {
            source: "#Cube"
            x: -hand.side * 5; y: 1; z: -1
            eulerRotation.y: hand.side * 30
            scale: Qt.vector3d(0.025, 0.025, 0.07)
        }
    }
    Hand {
        side: -1
        visible: person._body !== null && person._body.leftSeen
        pose: person._body ? person._body.left : null
    }
    Hand {
        side: 1
        visible: person._body !== null && person._body.rightSeen
        pose: person._body ? person._body.right : null
    }
}
