// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The meeting itself: one opens a room, the other finds it on the same Wi-Fi
// and joins, both send where their head and hands are, and each sees the other
// as shapes. It knows no headset: whoever uses it says with `ownBody` where
// this person is, and puts them where `placed` says.

import QtQuick
import QtQuick3D
import Clayground.Network
import "poses.js" as Poses

Node {
    id: meeting

    // Only meetings of the same id find and let in each other
    property string appId: "org.clayground.xr_meet"
    // A function returning this person's body, see poses.js; null while there
    // is none
    property var ownBody: () => null
    // This person's place, chosen when the meeting starts for them
    signal placed(vector3d point, real yaw)

    // "alone", "opening", "waiting" for somebody to come, "joining", "together"
    readonly property string stage:
        network.connected ? (_together ? "together" : network.isHost ? "waiting" : "joining")
                          : _going
    // Why the last try, or the last meeting, ended; empty when all is well
    property string notice: ""
    readonly property alias net: network
    readonly property alias rooms: lanRooms
    readonly property var people: Object.values(_people)
    // This room's number: the last one of the device's address, so that it can
    // also be asked for where the search finds nothing
    readonly property int number: lanRooms.ownNumber
    // Why others may not find the open room. Not readonly for the test, which
    // cannot take the port away
    property int trouble: lanRooms.trouble

    function openRoom() {
        notice = "";
        _going = "opening";
        placed(Poses.spots[0].p, Poses.spots[0].yaw);
        network.host();
    }
    function join(code) {
        notice = "";
        _going = "joining";
        _askedFor = 0;
        network.join(code);
    }
    // For when the search finds nothing: asks that one device
    function joinNumber(number) {
        notice = "";
        if (!lanRooms.ask(String(number))) {
            notice = qsTr("%1 is no room number.").arg(number);
            return;
        }
        _askedFor = number;
        _going = "joining";
        patience.restart();
        // The search may have it already
        _joinAsked();
    }
    function _joinAsked() {
        if (_askedFor === 0) return;
        const room = lanRooms.found.find(r => r.address.endsWith("." + _askedFor));
        if (room) join(room.code);
    }
    function leave() {
        notice = "";
        _askedFor = 0;
        _going = "alone";
        network.leave();
        _forget();
    }

    property string _going: "alone"
    property bool _together: false
    property int _askedFor: 0
    property bool _hasPlace: false
    property var _people: ({})
    property var _sent: null

    function _meet(nodeId) {
        if (_people[nodeId]) return;
        const all = Object.assign({}, _people);
        all[nodeId] = personComponent.createObject(meeting, {
            nodeId: nodeId, network: network, color: network.isHost ? "#4a90d9" : "#e07a3f" });
        _people = all;
        _together = true;
    }
    function _part(nodeId) {
        const who = _people[nodeId];
        if (!who) return;
        const all = Object.assign({}, _people);
        delete all[nodeId];
        _people = all;
        _together = Object.keys(all).length > 0;
        who.destroy();
    }
    function _forget() {
        for (const nodeId of Object.keys(_people)) _part(nodeId);
        _hasPlace = false;
        _sent = null;
    }

    Component { id: personComponent; Person {} }

    property Network _network: Network {
        id: network
        signalingMode: Network.SignalingMode.Local
        // No more than two
        appId: meeting.appId
        maxNodes: 2
        onNodeJoined: (nodeId) => {
            meeting._meet(nodeId);
            meeting.notice = "";
        }
        onNodeLeft: (nodeId) => {
            const was = meeting._people[nodeId] !== undefined;
            meeting._part(nodeId);
            if (was) meeting.notice = qsTr("The other one has left.");
        }
        onConnectedChanged: {
            if (connected) {
                meeting._hasPlace = isHost;
                if (!isHost) alone.restart();
            } else {
                meeting._forget();
                meeting._going = "alone";
            }
        }
        onErrorOccurred: (message) => {
            console.warn("xr-meet: " + message);
            if (connected) return;
            meeting._going = "alone";
            meeting.notice = hostLostReason === "host-left" ? qsTr("The other one has left.")
                           : hostLostReason !== "" ? qsTr("The connection was lost.")
                           : message === "Network full" ? qsTr("There are two in that room already.")
                           : qsTr("That did not work. Try again.");
        }
        onConnectionTimedOut: {
            meeting._going = "alone";
            meeting.notice = qsTr("The other headset does not answer.");
        }
        onStateReceived: (from, data, sentAt) => {
            const who = meeting._people[from];
            if (!who) return;
            who.take(data, sentAt);
            if (!meeting._hasPlace) meeting._takePlace();
        }
    }

    // Whoever joins stands where the other one is not, and sends nothing
    // before: they would appear inside each other for a moment
    function _takePlace() {
        const heads = people.filter(p => p.heardAt).map(p => p.heardAt);
        const spot = Poses.freeSpot(heads.length > 0 ? heads : [Poses.spots[0].p]);
        _hasPlace = true;
        placed(spot.p, spot.yaw);
    }
    // The other one is there but says nothing: the spot across the first one
    property Timer _alone: Timer {
        id: alone
        interval: 1500
        onTriggered: if (network.connected && !meeting._hasPlace) meeting._takePlace()
    }

    // Once a frame of this device, 72 times a second in a headset: a pose is
    // 200 bytes, and the more often, the less late it has to be shown
    property FrameAnimation _send: FrameAnimation {
        running: meeting._together && meeting._hasPlace
        onTriggered: {
            const body = meeting.ownBody();
            if (!body) return;
            meeting._sent = Poses.pack(body, meeting._sent);
            network.broadcastState(meeting._sent);
        }
    }

    property LanRooms _lanRooms: LanRooms {
        id: lanRooms
        appId: network.appId
        // A room with two in it is not offered
        open: network.isHost && network.connected && !meeting._together
        code: network.networkId
        name: qsTr("Room %1").arg(ownNumber)
        searching: !network.connected
        onFoundChanged: meeting._joinAsked()
    }
    property Timer _patience: Timer {
        id: patience
        interval: 5000
        onTriggered: {
            if (meeting._askedFor === 0) return;
            meeting.notice = qsTr("No open room at number %1.").arg(meeting._askedFor);
            meeting._askedFor = 0;
            meeting._going = "alone";
        }
    }
}
