// (c) Clayground Contributors - MIT License, see "LICENSE" file

// A session's network, its search on the Wi-Fi, the others as shapes, what each
// of them points at, and the notes in the scene. It decides nothing: who is let
// in, what is fetched, when somebody is shown and whose notes are taken is said
// by `session`, a Session of session.h.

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
    // The beam of somebody at a window, for themselves. In a headset the stage
    // draws their own.
    readonly property Node own: Node {
        Beam {
            body: room._ownBeam
            eye: room._eye
            tint: room.session.noting ? room.notes.color : "#ff3020"
        }
        Loader3D {
            id: windowMarks
            active: room.inWindow && room.notes._drawn
            sourceComponent: NoteMarks {
                notes: room.notes
                eye: room._eyes
                pointed: room._pointedNote
                enlarge: room.session.enlarge
                // Who sits at a screen looks on from farther away
                near: 600
            }
        }
    }
    readonly property alias net: network
    // The session has gone from it, and hears nothing of it any more
    property bool closed: false
    readonly property alias rooms: lanRooms

    property var _shapes: ({})
    property var _sent: null

    // ------------------------------------------------------------- the network

    property Network _network: Network {
        id: network
        // Over the internet only where the session is one (#796). Somebody who
        // joins on the Wi-Fi never gets another code than a LAN's from LanRooms.
        signalingMode: room.session.overInternet ? Network.SignalingMode.Cloud : Network.SignalingMode.Local
        signalingUrl: room.session.meetingServer
        // Says the same in every version, or two of them would never find
        // out that they do not fit together
        appId: "org.clayground.session"
        maxNodes: 8
        password: room.session.door
        iceServers: room.session.iceServers
        holdTime: room.session.holdMs

        onNodeJoined: (node) => {
            if (!isHost) return;
            // It has the door and has proven nothing yet
            _holdNode(node);
            room.session.nodeCame(node, connectionFingerprints(node));
            delete room._routes[node];
            room._route(node);
        }
        onNodeLeft: (node) => {
            room._takeOut(node);
            delete room._pongs[node];
            delete room._routes[node];
            if (isHost) room.session.nodeWent(node);
        }
        // Whoever is away stays where they are (#325), see Person.away
        onNodeAway: (node) => room.session.nodeAway(node)
        onNodeBack: (node) => {
            room.session.nodeBack(node);
            // It is another connection, and may go another way
            delete room._pongs[node];
            delete room._routes[node];
            room._route(node);
        }
        onConnectedChanged: {
            if (connected && !isHost && !room.closed) {
                room.session.nodeCame(hostId, connectionFingerprints(hostId));
                room._route(hostId);
            }
            if (!connected) room._takeAllOut();
        }
        onMessageReceived: (from, data) => { if (!room.closed) room.session.heard(from, data); }
        on_AttemptFailed: (reason, message) => {
            if (connected) return;
            room._failed(reason, message);
            // What is left of this try would be in the way of the next one
            if (room.session.overInternet) leave();
        }
        on_JoinerFailed: room.session.missed()
        on_RelayAnswered: (answers) => room.session.relayAnswered(answers)
        onAcceptingJoinsChanged: if (room.session.overInternet && room.session.hosting) room.session.reachable(acceptingJoins)
        onPeerStatsChanged: room._measure()
        // What refused and what broke off are said here, too, a moment later
        onJoinRefused: (reason, message) => room._failed(reason, message)
        onHostLost: (reason, message) => room._failed(reason, message)
        onErrorOccurred: (message) => { if (!connected) room._failed("", message); }
        onConnectionPhaseChanged: if (!room.closed) room.session.reaching(connectionPhase)
        onStateReceived: (from, data, sentAt) => room._show(from, data, sentAt)
    }

    property LanRooms _lanRooms: LanRooms {
        id: lanRooms
        appId: network.appId
        open: room.session.hosting && !room.session.overInternet && network.isHost && network.connected
        code: network.networkId
        // Read by whoever is on the Wi-Fi: no name of a person or a file
        name: room.session.tag
        // Not before the port is set below: the first question would go to
        // somebody else's session (#787)
        searching: room._portSet && room.session.searching
        onFoundChanged: if (!room.closed) room.session.roomsFound(found)
        onOwnNumberChanged: room.session.ownNumberIs(ownNumber)
        onTroubleChanged: room.session.troubled(trouble)
    }

    function _failed(reason, message) { if (!closed) session.failed(reason, message); }

    property Connections _asked: Connections {
        target: room.session
        function onLetIn(node) { network._releaseNode(node); }
        function onPutOut(node) { network._removeNode(node); }
        function onSay(node, message) { network.sendTo(node, message); }
        function onKnock(code) { network.join(code); }
        function onAskNumber(number) { lanRooms.ask(String(number)); }
        function onHostAgain() { network.leave(); room._host(); }
        function onHangUp() { network.leave(); }
        function onSceneChanged() { room._openBook(); }
        function onNotesTaken(scene, notes) { room._takeNotes(scene, notes); }
        function onNoteNews(news) { room._hearNote(news); }
        function onNoteAnswered(ref, why) { room._answered(ref, why); }
    }

    property bool _portSet: false
    Component.onCompleted: {
        // Before anything is asked or answered
        if (session.port > 0) lanRooms.port = session.port;
        _portSet = true;
        session.ownNumberIs(lanRooms.ownNumber);
        if (session.hosting) _host();
    }
    function _host() {
        if (session.overInternet) network._hostAs(session.meetingName);
        else network.host();
    }

    // How each connection goes, once: at the third answer to a ping, as the
    // first ones are held up by all there is to do then
    property var _pongs: ({})
    function _measure() {
        const stats = network.peerStats;
        for (const node of Object.keys(stats)) {
            _route(node);
            if (stats[node].latency < 0) continue;
            _pongs[node] = (_pongs[node] || 0) + 1;
            if (_pongs[node] === 3) session.measured(node, network._routeTo(node), stats[node].latency);
        }
    }

    // Which way each goes. In the first seconds it can still change, from
    // through a relay server to direct (#797).
    property var _routes: ({})
    function _route(node) {
        const route = network._routeTo(node);
        if (!route || route === _routes[node]) return;
        _routes[node] = route;
        session.routed(node, route);
    }

    // --------------------------------------------------------------- the notes

    // The host's own, with their file (#735): what is in here is what there is.
    // A guest's never gets a scene, so it reads and writes nothing.
    readonly property SceneNotes _book: SceneNotes {}
    // Pictures of it: for somebody at a window, and on the stage of somebody in
    // a headset. The host's own are pictures as well, so there is one order.
    readonly property SceneNotes notes: SceneNotes {
        scene: "session"
        on: room.session.noting
        _keeper: room._keeper
    }
    // Set by the session for as long as it is in it, also while a save exchanges
    // what is on it
    property QtObject noteStage: null
    // Whether the scene in the window is there
    property bool inWindow: false
    property int _pointedNote: 0

    readonly property QtObject _keeper: QtObject {
        readonly property bool ready: room.session.notesReady
        readonly property string away: room.session.notesAway
        function ask(view, request) {
            const ref = ++room._asks;
            room._askers[ref] = view;
            room.session.askNote(ref, Object.assign({ scene: view._key }, request));
        }
    }
    property int _asks: 0
    property var _askers: ({})

    property QtObject _stageNotes: null
    onNoteStageChanged: {
        const before = _stageNotes, now = noteStage ? noteStage.notes : null;
        if (now === before) return;
        // It has its own back, and a guest's is empty
        if (before) {
            if (!session.hosting) before.on = false;
            before._keeper = null;
        }
        _stageNotes = null;
        // Not that of a stand-in
        if (!now || now._keeper === undefined) return;
        _stageNotes = now;
        now._keeper = _keeper;
        now._take(notes._key, notes._list.map(notes._plain));
    }
    function _views() { return _stageNotes ? [notes, _stageNotes] : [notes]; }

    function _takeNotes(scene, list) { for (const view of _views()) view._take(scene, list); }
    function _hearNote(news) {
        for (const view of _views()) {
            if (news.note === "set") {
                // As many as in a whole list
                if (view.count < session.mostNotes || view.note(news.one.id)) view._put(news.one);
            }
            else if (news.note === "gone") view._lose(news.id, news.by);
            else if (news.note === "none") view._clear(news.by);
        }
    }
    function _answered(ref, why) {
        const view = _askers[ref];
        delete _askers[ref];
        if (!view) return;
        const refused = {
            "": "", "unstored": "",
            "full": qsTr("This scene has %1 notes, and that is the most. Delete one first.").arg(session.mostNotes),
            "fast": qsTr("That was too much at once. Try again in a moment."),
            "gone": qsTr("The note was deleted meanwhile. You can leave it here again."),
            "other": qsTr("Another scene is shown now."),
            "nocopy": qsTr("Nothing was deleted: no copy of the notes could be stored first.")
        }[why];
        const unstored = qsTr("The host cannot store the notes. They are gone when the session ends.");
        view._answer(refused === undefined ? qsTr("That cannot be done.") : refused, why === "unstored" ? unstored : "");
    }

    // What only a host's does, called by the session
    function _openBook() {
        _book.scene = session.scene;
        _takeNotes(session.scene, allNotes());
        session.keepsNotes(_book.count, _book.file);
    }
    function allNotes() { return _book._list.slice(0, session.mostNotes).map(_book._plain); }
    function doNote(request, by) {
        const place = (a) => Qt.vector3d(a[0], a[1], a[2]);
        const set = (id) => ({ note: "set", one: _book._plain(_book.note(id)) });
        let news = null;
        if (request.note === "add") {
            if (_book.count >= session.mostNotes) return "full";
            const id = _book._add(place(request.position), request.text, place(request.normal), request.object, by);
            if (!id) return "bad";
            news = set(id);
        } else if (request.note === "change") {
            if (!_book._change(request.id, request.text, by)) return "gone";
            news = set(request.id);
        } else if (request.note === "remove") {
            if (!_book.remove(request.id)) return "gone";
            news = { note: "gone", id: request.id, by: by };
        } else {
            // Somebody else may have asked for it, and it is the host's file: a
            // copy of it is the way back, each time one of its own
            if (_book.count > 0 && _book.error === ""
                && _book._files.setAside(_book.file, ".before-delete-all") === "") return "nocopy";
            _book.removeAll();
            news = { note: "none", by: by };
        }
        session.tellNote(news);
        session.keepsNotes(_book.count, _book.file);
        return _book.error === "" ? "" : "unstored";
    }

    // The page of somebody at a window is made of widgets, and looks here
    property Connections _page: Connections {
        target: room.notes
        function onChanged() { room.session.draftChanged(); }
        function onWritingChanged() { room.session.draftChanged(); }
        function on_DraftIdChanged() { room.session.draftChanged(); }
        function on_DraftTextChanged() { room.session.draftChanged(); }
        function on_WaitsChanged() { room.session.draftChanged(); }
        function on_RefusedChanged() { room.session.draftChanged(); }
        function on_MeanwhileChanged() { room.session.draftChanged(); }
        function on_ReadyChanged() { room.session.draftChanged(); }
    }

    // The note under the mouse, or null
    function _noteUnder() {
        if (!session.points || !windowMarks.item) return null;
        const reach = session.meets ? session.end.minus(session.lineFrom).length() : 1e5;
        return windowMarks.item.meets(session.lineFrom, session.lineWay, reach);
    }
    // A click there, for the session: whether it was for a note
    function noteClicked() {
        if (!notes.active || notes.writing || !session.points) return false;
        const found = _noteUnder();
        if (found) notes._open(found.id);
        else if (session.meets) notes._begin(session.end, session.normal, session.thing);
        return notes.writing;
    }
    // As in a headset, the beam notes are taken with is nobody else's
    function _whileNoting(body) {
        const found = notes.writing ? null : _noteUnder();
        const own = Object.assign({}, body);
        if (notes.writing) own.pointer = null;
        else if (found) own.pointer = { from: "window", meets: true,
                                        end: session.lineFrom.plus(session.lineWay.times(found.distance)) };
        _ownBeam = own;
        body.pointer = null;
        return found ? found.id : 0;
    }

    // ------------------------------------------------------ talking to the agent

    // For somebody in a headset (#762): what was asked and what is answered. The
    // session puts it onto the stage, and it stays there while a save exchanges
    // the scene. At a window a widget shows it.
    readonly property Node agentBoard: Node {
        visible: room._wordsShow && room._boardStands
        Loader3D {
            active: room._wordsShow
            sourceComponent: AgentBoard {
                words: room.session.agentWords
                stage: room.stage
                shown: room._boardStands
                onClosed: room.session.closeWords()
                // Clear of what the app itself has to say
                lower: !!room.stage && !!room.stage.message
            }
        }
    }
    readonly property bool _wordsShow: !!stage && stage.tracking === true && !session.wordsAtFigure
                                       && Object.keys(session.agentWords).length > 0
    property bool _boardStands: false
    on_WordsShowChanged: { _boardStands = false; if (_wordsShow) Qt.callLater(_placeBoard); }
    function _placeBoard() {
        // A walk on the still screen would end with it
        if (!_wordsShow || stage.monitorShown) return;
        stage.placeInFront(agentBoard, 130);
        _boardStands = true;
    }
    // It stands still to be read, and comes along once it is out of sight
    function _boardIsAway() {
        if (!_boardStands) return true;
        const flat = (v) => Qt.vector3d(v.x, 0, v.z);
        const to = flat(agentBoard.scenePosition.minus(stage.locomotion.headScenePosition()));
        const ahead = flat(stage.locomotion.origin.sceneRotation.times(stage.head.rotation)
                                                                .times(Qt.vector3d(0, 0, -1)));
        const far = to.length();
        return far < 20 || far > 250
            || to.normalized().dotProduct(ahead.normalized()) < 0.6;    // 53 degrees
    }
    property Timer _boardFollows: Timer {
        interval: 700; repeat: true
        running: room._wordsShow
        onTriggered: if (room._boardIsAway()) room._placeBoard()
    }

    // -------------------------------------------------------------- the others

    property Component _shape: Component {
        Person {
            id: one
            nearest: 40
            Beam {
                // Nobody is shown to point who has not been heard of for a
                // second: they may be gone
                body: one.quiet || one.away ? null : one.body
                tint: one.color
                encodes: room.stage !== null && room.stage.encodesColors === true
                eye: room._eye
            }
        }
    }

    function _show(node, data, sentAt) {
        if (!Poses.complete(data)) return;
        let one = _shapes[node];
        if (!one) {
            one = _shape.createObject(people, {
                nodeId: node, network: network, eyes: Qt.binding(() => room._eyes),
                color: _freeColor(), away: Qt.binding(() => room._isAway(node)) });
            _shapes[node] = one;
        }
        one.atWindow = data.window === 1;
        one.take(data, sentAt);
    }
    // A guest hears of everybody through the host, so without it all are away
    function _isAway(node) {
        const away = network.awayNodes;
        return away.includes(node) || (!network.isHost && away.includes(network.hostId));
    }
    // One for each of the seven others there can be. The two that are near the
    // red of one's own beam come last.
    readonly property var _colors: ["#4a90d9", "#5cb270", "#c169c9", "#d9b23a", "#4fb7b3", "#e07a3f", "#d9596a"]
    function eyesOf(node) {
        const one = _shapes[node];
        return one && one.body ? one.body.head.p : null;
    }
    function gazeOf(node) {
        const one = _shapes[node];
        return one && one.body ? one.body.head.q : null;
    }
    // By who is there now: after somebody left, their number is another's
    function _freeColor() {
        const taken = Object.values(_shapes).map(one => String(one.color));
        return _colors.find(color => !taken.includes(color)) || _colors[0];
    }
    function _takeOut(node) {
        const one = _shapes[node];
        if (!one) return;
        delete _shapes[node];
        one.destroy();
    }
    function _takeAllOut() {
        _pongs = {};
        _routes = {};
        for (const node of Object.keys(_shapes)) _takeOut(node);
        _sent = null;
    }

    // ------------------------------------------------------------- this person

    property vector3d _eyes: Qt.vector3d(0, 0, 0)
    readonly property Node _eye: Node { position: room._eyes }
    property var _ownBeam: null

    // A guest points at nothing when they come in, and after the connection
    // was lost: the beam is seen by others only once it was switched on there
    readonly property bool _takesPart: session.showsItself
    on_TakesPartChanged: if (!session.hosting && stage && stage.laser) stage.laser.on = false

    // By the room the movement moves and not by where the headset is: while the
    // comfort settings' still screen shows a walk, the person is on the way
    // and the headset still where they left
    function _inHeadset() {
        if (!stage.tracking) return null;
        const place = stage.locomotion.origin;
        const at = (tracked) => ({ p: place.mapPositionToScene(tracked.position),
                                   q: place.sceneRotation.times(tracked.rotation) });
        const body = { head: { p: stage.locomotion.headScenePosition(),
                               q: place.sceneRotation.times(stage.head.rotation) },
                       left: at(stage.leftHand), right: at(stage.rightHand),
                       leftSeen: stage.leftHand.visible, rightSeen: stage.rightHand.visible };
        const laser = stage.laser;
        // The beam that notes are taken with is not for the others, also while
        // the pointer was on before: it is on underneath then
        if (laser.on && laser.shown && !stage.notes.active) {
            const hand = body[laser.hand];
            // Where it meets nothing it ends after 10 m, as the stage's own does
            body.pointer = { from: laser.hand, meets: laser.hit, end: laser.hit ? laser.position
                : hand.p.plus(hand.q.times(Qt.vector3d(0, 0, -1000))) };
        }
        return body;
    }
    function _atWindow() {
        session.look();
        if (!session.looking) return null;
        const at = { p: session.eyes, q: session.gaze };
        return { head: at, left: at, right: at, leftSeen: false, rightSeen: false,
                 pointer: session.points ? { from: "window", meets: session.meets, end: session.end } : null };
    }

    property FrameAnimation _everyPicture: FrameAnimation {
        // Somebody at a window sees their own beam also while nobody is there
        readonly property bool seen: network.connected && room.session.showsItself
        running: seen || room.session.pointing || room.session.noting || windowMarks.active
        onRunningChanged: if (!running) room._ownBeam = null
        onTriggered: {
            const body = room.stage ? room._inHeadset() : room._atWindow();
            room._ownBeam = room.stage ? null : body;
            if (!body) return;
            room._eyes = body.head.p;
            // Set once: its text comes and goes with it
            room._pointedNote = !room.stage && room.session.noting ? room._whileNoting(body) : 0;
            if (!seen) return;
            room._sent = Poses.pack(body, room._sent);
            network.broadcastState(Object.assign({ window: room.stage ? 0 : 1 }, room._sent));
        }
    }
}
