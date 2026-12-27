// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Two meetings in one process, over a real connection (#702): they find each
// other, stand at two places, see each other move - over a clean link, over a
// bad one and across an outage - and are gone when they leave. The host is the
// made-up person, whose place depends on the shared clock alone, so what the
// joiner shows can be held against the truth.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Network
import ".."
import "../poses.js" as Poses

Item {
    width: 100; height: 100

    Component {
        id: meetingComponent
        Meeting {
            id: one
            property var place: null
            property real yaw: 0
            property bool madeUp: false
            // An id of its own for each run: with the app's, the first question
            // goes out before the port below is set, a room that is open on
            // this Wi-Fi answers it, and the guest joined that one
            appId: "org.clayground.xr_meet.test" + test.port
            onPlaced: (point, turn) => { place = point; yaw = turn; }
            ownBody: () => {
                if (madeUp) return Poses.madeUp(net.sessionTime);
                const at = (x, y, z) => ({ p: place.plus(Qt.vector3d(x, y, z)),
                                           q: Qt.quaternion(1, 0, 0, 0) });
                return { head: at(0, 170, 0), left: at(-20, 120, -30), right: at(20, 120, -30),
                         leftSeen: true, rightSeen: false };
            }
            // And a port of its own: of two hosts on one computer only one
            // hears what is sent to this computer alone
            Component.onCompleted: rooms.port = test.port
        }
    }
    Component { id: reportComponent; Report { againstMadeUp: true } }
    Component { id: boardComponent; MeetBoard {} }
    Node { id: scene }

    TestCase {
        id: test
        name: "XrMeet"
        when: windowShown

        readonly property int port: 20000 + Math.floor(Math.random() * 20000)

        // Before the meeting it looks at
        function put(viewer) { viewer.destroy(); wait(0); }

        function pair() {
            const host = createTemporaryObject(meetingComponent, scene, { madeUp: true });
            const guest = createTemporaryObject(meetingComponent, scene);
            compare(host.stage, "alone");
            host.openRoom();
            tryCompare(host, "stage", "waiting", 10000);
            tryVerify(() => guest.rooms.found.length === 1, 5000, "the room is found");
            compare(guest.rooms.found[0].name, "Room " + host.number);
            guest.join(guest.rooms.found[0].code);
            tryCompare(guest, "stage", "together", 20000);
            tryCompare(host, "stage", "together", 5000);
            return { host: host, guest: guest };
        }

        function test_two_meet_and_part() {
            const p = pair();
            tryVerify(() => p.guest.place !== null, 3000);
            tryVerify(() => p.host.people.length === 1 && p.host.people[0].body !== null, 3000);
            compare(p.guest.people.length, 1);
            const apart = p.guest.place.minus(p.host.people[0].heardAt);
            verify(Math.hypot(apart.x, apart.z) < 1, "the host sees them where they stand");

            // What the guest sends is what the host shows: at the spot they
            // were given, with the one hand their headset sees
            const seen = p.host.people[0];
            tryVerify(() => seen.body.head.p.minus(p.guest.place.plus(Qt.vector3d(0, 170, 0))).length() < 0.1);
            verify(seen.body.leftSeen);
            verify(!seen.body.rightSeen);

            // A third does not find the room, and is not let in with its code
            const third = createTemporaryObject(meetingComponent, scene);
            wait(1200);
            compare(third.rooms.found.length, 0);
            third.join(p.host.net.networkId);
            tryCompare(third, "stage", "alone", 10000);
            verify(third.notice !== "");
            compare(p.host.people.length, 1);

            p.guest.leave();
            tryCompare(p.host, "stage", "waiting", 3000);
            compare(p.host.people.length, 0, "their shapes are gone");
            compare(p.host.notice, "The other one has left.");
            compare(p.guest.people.length, 0);
            compare(p.guest.notice, "", "it was not the other one who left");

            // The room is open again, and the host's leaving ends it
            tryVerify(() => p.guest.rooms.found.length === 1, 5000);
            p.guest.join(p.guest.rooms.found[0].code);
            tryCompare(p.guest, "stage", "together", 20000);
            p.host.leave();
            tryCompare(p.guest, "stage", "alone", 3000);
            compare(p.guest.people.length, 0);
            compare(p.guest.notice, "The other one has left.");
        }

        function test_the_other_one_is_shown_true_data() {
            return [
                { tag: "clean link", link: {}, mostly: 1, stray: 1 },
                { tag: "bad link", link: { loss: 0.1, latencyMs: 15, jitterMs: 25 }, mostly: 4, stray: 4 }
            ];
        }
        function test_the_other_one_is_shown_true(data) {
            const p = pair();
            p.host.net.linkConditions = data.link;
            // The two clocks agree about two seconds after joining
            tryVerify(() => p.guest.net.sessionTimeSynced, 5000);
            wait(1000);
            const report = reportComponent.createObject(scene,
                                                 { meeting: p.guest, every: 3000 });
            tryVerify(() => report.last !== null, 6000);
            const n = report.last;
            verify(n.poses > 15, "poses a second: " + n.poses);
            verify(n.behindMs < 150, "behind by " + n.behindMs + " ms");
            verify(n.offMedian < 1, "off by " + n.offMedian + " cm");
            // Nine of ten pictures and not the worst one: on a busy machine a
            // single one is late, whatever the code does
            verify(n.offMostly < data.mostly, "nine of ten within " + n.offMostly + " cm");
            verify(n.stray < data.stray, "strays at " + n.stray + " m/s");
            put(report);
        }

        // Half a second without a word, twice: the hand stands still, the
        // person stays, and the hand glides to where it is
        function test_no_hand_jumps_after_an_outage() {
            const p = pair();
            tryVerify(() => p.guest.net.sessionTimeSynced, 5000);
            wait(500);
            const report = reportComponent.createObject(scene,
                                                 { meeting: p.guest, every: 3000 });
            const seen = p.guest.people[0];
            for (let i = 0; i < 2; ++i) {
                wait(400);
                p.host.net.linkConditions = { blackout: true };
                wait(500);
                p.host.net.linkConditions = {};
            }
            tryVerify(() => report.last !== null, 6000);
            compare(p.guest.people[0], seen, "still the same person");
            verify(report.last.gaps >= 2, "gaps: " + report.last.gaps);
            verify(report.last.offMost > 20, "the gap was one: " + report.last.offMost + " cm");
            // 4 m/s for the glide, some for the hand's own way meanwhile; a
            // jump over the gap in one picture is 40 m/s or more
            verify(report.last.stray < 15, "strays at " + report.last.stray + " m/s");
            put(report);
        }

        // The usual case: the search has the room already, under the very
        // address that is asked for
        function test_a_room_that_is_found_is_joined_by_its_number() {
            const host = createTemporaryObject(meetingComponent, scene);
            const guest = createTemporaryObject(meetingComponent, scene);
            if (host.number === 0) skip("this machine has no network");
            host.openRoom();
            tryCompare(host, "stage", "waiting", 10000);
            verify(guest.rooms.ask(String(host.number)));
            tryVerify(() => guest.rooms.found.length === 1
                            && guest.rooms.found[0].address.endsWith("." + host.number), 5000);
            guest.joinNumber(host.number);
            tryCompare(guest, "stage", "together", 3000);
        }

        // What another device calls its room is shown letter by letter
        function test_a_room_is_shown_by_the_name_it_has() {
            const host = createTemporaryObject(meetingComponent, scene);
            const guest = createTemporaryObject(meetingComponent, scene);
            const board = boardComponent.createObject(test.parent, { meeting: guest });
            const name = "<b>Blue</b> & <i>red</i>";
            host.rooms.name = name;
            host.openRoom();
            tryVerify(() => guest.rooms.found.length === 1, 10000);
            compare(guest.rooms.found[0].name, name);
            const caption = findChild(findChild(board, "found:0"), "caption");
            verify(caption, "the button has a caption");
            verify(caption.text.indexOf(name) >= 0, caption.text);
            compare(caption.textFormat, Text.PlainText);
            put(board);
        }

        // An open room nobody can find: the board says so, not only the log
        function test_the_board_says_when_a_room_is_not_found_data() {
            return [ { tag: "port taken", trouble: LanRooms.PortTaken, says: "Nobody can find it", number: false },
                     { tag: "no broadcasts", trouble: LanRooms.NoBroadcasts, says: "only join by the number", number: true } ];
        }
        function test_the_board_says_when_a_room_is_not_found(data) {
            const host = createTemporaryObject(meetingComponent, scene);
            const board = boardComponent.createObject(test.parent, { meeting: host });
            const text = findChild(board, "text");
            host.openRoom();
            tryCompare(host, "stage", "waiting", 10000);
            verify(text.text.indexOf("sees") >= 0, text.text);
            const calm = String(text.color);
            host.trouble = data.trouble;
            verify(text.text.indexOf(data.says) >= 0, text.text);
            compare(text.text.indexOf(String(host.number)) >= 0, data.number, text.text);
            verify(String(text.color) !== calm, "in another colour");
            put(board);
        }

        function test_the_board_does_it_all() {
            const host = createTemporaryObject(meetingComponent, scene, { madeUp: true });
            const guest = createTemporaryObject(meetingComponent, scene);
            const hostBoard = boardComponent.createObject(test.parent, { meeting: host });
            const board = boardComponent.createObject(test.parent, { meeting: guest });
            findChild(hostBoard, "open").picked();
            tryCompare(host, "stage", "waiting", 10000);
            verify(findChild(hostBoard, "text").text.indexOf(String(host.number)) > 0);

            // A number nobody has a room at says so and leads back
            findChild(board, "byNumber").picked();
            for (const key of ["9", "9", "9", "9"]) findChild(board, "key:" + key).picked();
            compare(board.typed, "999", "three digits at most");
            findChild(board, "joinNumber").picked();
            compare(guest.stage, "alone");
            verify(guest.notice !== "");
            for (let i = 0; i < 3; ++i) findChild(board, "key:\u2190").picked();
            compare(board.typed, "");

            if (host.number > 0) {
                for (const digit of String(host.number)) findChild(board, "key:" + digit).picked();
                findChild(board, "joinNumber").picked();
            } else {
                findChild(board, "back").picked();
                tryVerify(() => findChild(board, "found:0") !== null, 5000);
                findChild(board, "found:0").picked();
            }
            tryCompare(guest, "stage", "together", 20000);
            findChild(board, "leave").picked();
            compare(guest.stage, "alone");
            tryCompare(host, "stage", "waiting", 3000);
            const says = findChild(hostBoard, "text").text;
            verify(says.indexOf("has left") >= 0 && says.indexOf(String(host.number)) > 0, says);
            put(board);
            put(hostBoard);
        }
    }
}
