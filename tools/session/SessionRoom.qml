// (c) Clayground Contributors - MIT License, see "LICENSE" file

// A session's network, its search on the Wi-Fi, and the others as shapes. It
// decides nothing: who is let in, what is fetched and when somebody is shown
// is said by `session`, a Session of session.h.

import QtQuick
import QtQuick3D
import Clayground.Network
import "poses.js" as Poses

QtObject {
    id: room

    required property var session
    // The XrStage, for somebody who is in a headset
    property var stage: null
    // Holds the others; the session puts it into the scene that is shown
    readonly property Node people: Node {}
    readonly property alias net: network
    readonly property alias rooms: lanRooms

    property var _shapes: ({})
    property var _sent: null

    // ------------------------------------------------------------- the network

    property Network _network: Network {
        id: network
        signalingMode: Network.SignalingMode.Local
        // Says the same in every version, or two of them would never find
        // out that they do not fit together
        appId: "org.clayground.session"
        maxNodes: 8
        password: room.session.door
        // Nobody outside the Wi-Fi is asked for the way: empty would be the
        // default servers, and one without an address is none
        iceServers: [{ urls: "" }]

        onNodeJoined: (node) => {
            if (!isHost) return;
            // It has the door and has proven nothing yet
            _holdNode(node);
            room.session.nodeCame(node, connectionFingerprints(node));
        }
        onNodeLeft: (node) => {
            room._takeOut(node);
            if (isHost) room.session.nodeWent(node);
        }
        onConnectedChanged: {
            if (connected && !isHost)
                room.session.nodeCame(hostId, connectionFingerprints(hostId));
            if (!connected) room._takeAllOut();
        }
        onMessageReceived: (from, data) => room.session.heard(from, data)
        // What refused and what broke off are said here, too, a moment later
        onJoinRefused: (reason, message) => room.session.failed(reason, message)
        onHostLost: (reason, message) => room.session.failed(reason, message)
        onErrorOccurred: (message) => { if (!connected) room.session.failed("", message); }
        onStateReceived: (from, data, sentAt) => room._show(from, data, sentAt)
    }

    property LanRooms _lanRooms: LanRooms {
        id: lanRooms
        appId: network.appId
        open: room.session.hosting && network.isHost && network.connected
        code: network.networkId
        // Read by whoever is on the Wi-Fi: no name of a person or a file
        name: room.session.tag
        searching: room.session.searching
        onFoundChanged: room.session.roomsFound(found)
        onOwnNumberChanged: room.session.ownNumberIs(ownNumber)
        onTroubleChanged: room.session.troubled(trouble)
    }

    property Connections _asked: Connections {
        target: room.session
        function onLetIn(node) { network._releaseNode(node); }
        function onPutOut(node) { network._removeNode(node); }
        function onSay(node, message) { network.sendTo(node, message); }
        function onKnock(code) { network.join(code); }
        function onAskNumber(number) { lanRooms.ask(String(number)); }
        function onHangUp() { network.leave(); }
    }

    Component.onCompleted: {
        // Before anything is asked or answered
        if (session.port > 0) lanRooms.port = session.port;
        session.ownNumberIs(lanRooms.ownNumber);
        if (session.hosting) network.host();
    }

    // -------------------------------------------------------------- the others

    property Component _shape: Component { Person { nearest: 40 } }

    function _show(node, data, sentAt) {
        if (!Poses.complete(data)) return;
        let one = _shapes[node];
        if (!one) {
            one = _shape.createObject(people, {
                nodeId: node, network: network, eyes: Qt.binding(() => room._eyes),
                color: _colors[Object.keys(_shapes).length % _colors.length] });
            _shapes[node] = one;
        }
        one.atWindow = data.window === 1;
        one.take(data, sentAt);
    }
    readonly property var _colors: ["#e07a3f", "#4a90d9", "#5cb270", "#c169c9", "#d9b23a", "#4fb7b3", "#d9596a"]
    function _takeOut(node) {
        const one = _shapes[node];
        if (!one) return;
        delete _shapes[node];
        one.destroy();
    }
    function _takeAllOut() {
        for (const node of Object.keys(_shapes)) _takeOut(node);
        _sent = null;
    }

    // ------------------------------------------------------------- this person

    property vector3d _eyes: Qt.vector3d(0, 0, 0)

    // By the room the movement moves and not by where the headset is: while the
    // comfort settings' still screen shows a walk, the person is on the way
    // and the headset still where they left
    function _inHeadset() {
        if (!stage.tracking) return null;
        const place = stage.locomotion.origin;
        const at = (tracked) => ({ p: place.mapPositionToScene(tracked.position),
                                   q: place.sceneRotation.times(tracked.rotation) });
        return { head: { p: stage.locomotion.headScenePosition(),
                         q: place.sceneRotation.times(stage.head.rotation) },
                 left: at(stage.leftHand), right: at(stage.rightHand),
                 leftSeen: stage.leftHand.visible, rightSeen: stage.rightHand.visible };
    }
    function _atWindow() {
        session.look();
        if (!session.looking) return null;
        const at = { p: session.eyes, q: session.gaze };
        return { head: at, left: at, right: at, leftSeen: false, rightSeen: false };
    }

    property FrameAnimation _everyPicture: FrameAnimation {
        running: network.connected && room.session.showsItself
        onTriggered: {
            const body = room.stage ? room._inHeadset() : room._atWindow();
            if (!body) return;
            room._eyes = body.head.p;
            room._sent = Poses.pack(body, room._sent);
            network.broadcastState(Object.assign({ window: room.stage ? 0 : 1 }, room._sent));
        }
    }
}
