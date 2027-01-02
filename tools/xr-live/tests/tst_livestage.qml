// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The stage of the app itself (#676), not a stand-in: what it adds to XrStage
// must leave alone what XrStage does. There is no headset here: where the head
// is is made up.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import QtTest
import ".."

Item {
    id: top
    width: 200; height: 200

    Node { id: holder }

    Component {
        id: stageComponent
        LiveStage { comfort.storeName: ""; askAtFirstStart: false }
    }
    Component {
        id: sandbox
        Item {
            property alias view: view
            property alias sky: sky
            property alias thing: thing
            View3D {
                id: view
                environment: SceneEnvironment { id: sky; clearColor: "#3060a0" }
                PerspectiveCamera { y: 200 }
                Model { id: thing; source: "#Cube" }
            }
        }
    }

    TestCase {
        name: "LiveStage"
        when: windowShown

        function makeStage() {
            const s = createTemporaryObject(stageComponent, holder);
            verify(s, "the stage is made");
            s.locomotion.headPosition = Qt.vector3d(0, 160, 0);
            return s;
        }
        function test_a_sandbox_shows_with_its_own_sky_data() {
            return [ { tag: "nothing to say", message: "" },
                     { tag: "with the board up", message: "Sandbox.qml:3 wrong" } ];
        }
        function test_a_sandbox_shows_with_its_own_sky(data) {
            const s = makeStage();
            s._tracking = true;
            s.message = data.message;
            const own = s._sky;
            const first = createTemporaryObject(sandbox, top);
            s.takeOver(first.view, true);
            verify(first.thing.parent === s.content, "the scene is on the stage");
            verify(s._sky === first.sky, "and its sky is what the headset shows");
            const second = createTemporaryObject(sandbox, top);
            s.takeOver(second.view, false);
            verify(s._sky === second.sky, "the next one's after a save");
            s.letGo();
            verify(s._sky === own, "an empty stage has its own again");
        }

        // A sandbox may play what the headset's own sign does not hear of (#760)
        function test_the_volume_of_the_headset_is_told() {
            const s = makeStage();
            s._speechSign.silenced = true;
            verify(!s._speechSign.visible, "nobody is there yet");
            s._tracking = true;
            verify(s._speechSign.visible);
        }

        // What somebody joins a session with (#743)
        function click(board, name) {
            const button = findChild(board, name);
            verify(button && button.visible, name + " is there");
            verify(button.enabled, name + " can be picked");
            button.picked();
        }
        function test_a_code_is_typed_on_the_board() {
            const s = makeStage();
            const codes = [];
            s.codeEntered.connect(code => codes.push(code));
            s.page = "code";
            verify(!s.joinBoard.visible && !s.pointing, "nobody is there yet");
            s._tracking = true;
            verify(s.joinBoard.visible && s.pointing, "with a ray to hit it with");
            tryVerify(() => s.joinBoard.scenePosition.minus(s.locomotion.headScenePosition()).length() > 50);
            const board = s.joinPage.board;
            for (const digit of "48291370615") click(board, "key:" + digit);
            verify(!findChild(board, "find").enabled, "eleven digits are no code");
            click(board, "key:9");
            click(board, "key:\u2190");
            click(board, "key:5");
            compare(findChild(board, "typed").text, "482 913 706 155");
            click(board, "find");
            tryCompare(codes, "length", 1);
            compare(codes[0], "482913706155");

            // With the number of the host's address, up to three more; then
            // none that is a code, up to the eighteen of one over the internet
            const find = findChild(board, "find"), shown = findChild(board, "typed");
            for (let length = 13; length <= 18; ++length) {
                click(board, "key:4");
                compare(find.enabled, length <= 15 || length === 18, length + " digits");
            }
            click(board, "key:4");
            compare(shown.text, "482 913 706 155 444 444");
            verify(shown.y + shown.contentHeight <= find.y && shown.contentWidth <= shown.width, "all of it is seen");
            click(board, "find");
            tryCompare(codes, "length", 2);
            compare(codes[1], "482913706155444444");
        }
        // To compare with the Dojo of who gave the code (#788)
        function test_the_app_says_what_it_was_built_from() {
            const s = makeStage();
            s._tracking = true;
            s.page = "code";
            s.build = "Clayground 2026.16, commit a74a3c68 with changes";
            const board = s.joinPage.board, line = findChild(board, "build");
            const find = findChild(board, "find"), lastKey = findChild(board, "key:0");
            compare(line.text, s.build);
            verify(line.visible);
            verify(line.y >= find.y + find.height && line.y >= board.mapFromItem(lastKey, 0, lastKey.height).y
                   && line.y + line.height <= board.height, "below the keys and the button");
            s.page = "ask";
            verify(!line.visible);
        }
        function test_the_question_has_two_answers_apart() {
            const s = makeStage();
            let yes = 0, no = 0;
            s.agreed.connect(() => ++yes);
            s.leaveAsked.connect(() => ++no);
            s._tracking = true;
            s.page = "code";
            s.pageText = "This is <b>Anna</b>'s session.";
            const find = findChild(s.joinPage.board, "find");
            const at = Qt.rect(find.x, find.y, find.width, find.height);
            s.page = "ask";
            const board = s.joinPage.board;
            compare(findChild(board, "text").textFormat, Text.PlainText);
            const agree = findChild(board, "yes"), refuse = findChild(board, "no");
            verify(agree.visible && refuse.visible);
            // The trigger pulled once more after the code agrees to nothing
            verify(agree.y + agree.height <= at.y || agree.x >= at.x + at.width);
            verify(refuse.x + refuse.width <= at.x || refuse.y >= at.y + at.height);
            verify(board.height >= agree.y + agree.height && board.height >= refuse.y + refuse.height);
            click(board, "yes");
            tryVerify(() => yes === 1 && no === 0);
            click(board, "no");
            tryVerify(() => yes === 1 && no === 1);
        }
        // While it is tried (#870)
        function test_it_can_be_stopped_and_the_code_stays() {
            const s = makeStage();
            let stopped = 0;
            s.leaveAsked.connect(() => ++stopped);
            s._tracking = true;
            s.page = "code";
            const board = s.joinPage.board;
            for (const digit of "482913706155") click(board, "key:" + digit);
            const area = name => {
                const item = findChild(board, name);
                return item.mapToItem(board, 0, 0, item.width, item.height);
            };
            const apart = (a, b) => a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top;
            s.page = "busy";
            const stop = area("stop");
            click(board, "stop");
            tryVerify(() => stopped === 1);
            // The trigger pulled once more hits nothing on any other page
            for (const name of ["find", "no", "yes", "close", "key:3", "key:6", "key:9", "key:Clear"])
                verify(apart(stop, area(name)), "apart from " + name);
            s.page = "code";
            verify(!findChild(board, "stop").visible);
            compare(findChild(board, "typed").text, "482 913 706 155");
            // Also after the headset was off for a while
            s.page = "busy";
            s._tracking = false;
            s.page = "code";
            s._tracking = true;
            const again = s.joinPage.board;
            compare(findChild(again, "typed").text, "482 913 706 155");
            click(again, "key:Clear");
            compare(findChild(again, "typed").text, "_");
            click(again, "key:7");
            // Used once somebody is in the scene
            s.page = "inside";
            s.page = "code";
            compare(findChild(s.joinPage.board, "typed").text, "_");
        }
        // The longest there is, above the button and above the keys
        function test_what_it_says_fits() {
            const s = makeStage();
            s._tracking = true;
            s.pageTitle = "Looking for the session";
            s.pageText = "Waiting a moment before the next try.\n29 of at most 30 seconds";
            const long = ["The session is there, and no direct connection comes about: one of the two networks does not let it "
                + "through. Another network can help, such as a phone's hotspot for one of you.",
                "No session was found on this Wi-Fi. Both computers have to be in the same one. Some Wi-Fis hide devices "
                + "from each other: then type the longer code, with the number at its end.",
                "The session has another code: check the last twelve digits. If they are right, something answered in its "
                + "place. Nothing was taken from it."];
            for (const why of long) {
                s.page = "busy";
                s.pageNotice = why + " Trying again.";
                const board = s.joinPage.board, notice = findChild(board, "notice");
                // Nothing is drawn here, so the column is told to
                const end = () => { notice.parent.forceLayout(); return notice.mapToItem(board, 0, notice.height).y; };
                verify(end() <= findChild(board, "stop").y, "ends at " + end());
                s.page = "code";
                s.pageText = "";
                s.pageNotice = why + " Tried for 30 seconds.";
                const key = findChild(board, "key:1");
                verify(end() <= key.mapToItem(board, 0, 0).y, "ends at " + end());
                s.pageText = "Waiting a moment before the next try.\n29 of at most 30 seconds";
            }
        }
        function test_inside_the_board_comes_with_a_button() {
            const s = makeStage();
            let left = 0;
            s.leaveAsked.connect(() => ++left);
            s._tracking = true;
            s.page = "inside";
            verify(!s.joinBoard.visible && !s.pointing, "the scene is free of it");
            s._aPressed();
            verify(s.joinBoard.visible && s.pointing);
            click(s.joinPage.board, "close");
            tryVerify(() => !s.joinBoard.visible);
            s._aPressed();
            click(s.joinPage.board, "no");
            tryVerify(() => left === 1);
        }
        // The longest question fits above its answers
        function test_the_question_fits() {
            const s = makeStage();
            s._tracking = true;
            s.page = "ask";
            s.pageTitle = "Join " + "W".repeat(30) + "?";
            s.pageText = ("This is another session than before, %1's: %2, 500 files, 50.0 MB.\n\nThe scene is a program and "
                + "runs with your rights. It could read your files, and use the microphone without asking again if this app was "
                + "ever allowed to. So could every later change, also an agent's. Join only somebody you trust.")
                .arg("Anna Lena Beispielname").arg("examples/xr-hall/Sandbox.qml");
            const board = s.joinPage.board;
            const text = findChild(board, "text");
            verify(text.mapToItem(board, 0, text.height).y <= findChild(board, "yes").y,
                   "ends at " + text.mapToItem(board, 0, text.height).y);
        }

        // The button that switches the language of a scene (#771)
        function test_held_for_a_second_it_switches_the_language() {
            const s = makeStage();
            let asked = 0;
            s.languageAsked.connect(() => ++asked);
            compare(s._languageActions.length, 0, "a scene without languages keeps the button");
            s.listenForLanguage();
            s.listenForLanguage();
            compare(s._languageActions.length, 2);
            for (const action of s._languageActions) {
                compare(action.controller, XrInputAction.LeftController);
                compare(action.actionId.length, 1);
                compare(action.actionId[0], XrInputAction.Button2Pressed);
            }
            s.leftHand.visible = true;
            s._tracking = true;
            const press = down => { s._languagePressed(down); s._languagePressed(down); };
            press(true);
            wait(300);
            press(false);
            wait(s.languageMs);
            compare(asked, 0, "a touch is nothing");
            press(true);
            tryVerify(() => asked === 1, s.languageMs + 500);
            press(true);
            wait(s.languageMs + 200);
            compare(asked, 1, "once, however long it is held");
            press(false);
            press(true);
            wait(300);
            s.leftHand.visible = false;
            wait(s.languageMs);
            compare(asked, 1, "a controller that falls asleep has let go");
        }

        // The button that asks the host's agent (#762)
        function test_held_and_let_go_is_said_once() {
            const s = makeStage();
            const said = [];
            s.askTurned.connect(held => said.push(held));
            compare(s._askActions.length, 0, "without an agent nobody listens to the button");
            s.listenForAsk();
            s.listenForAsk();
            compare(s._askActions.length, 2, "one more after each scene");
            for (const action of s._askActions) {
                compare(action.controller, XrInputAction.RightController);
                compare(action.actionId.length, 1);
                compare(action.actionId[0], XrInputAction.Button2Pressed);
            }
            s.rightHand.visible = true;
            s._askPressed(true);
            compare(said.length, 0, "nobody is there yet");
            s._tracking = true;
            // Each of them says it
            s._askPressed(true);
            s._askPressed(true);
            s._askPressed(false);
            s._askPressed(false);
            compare(said, [true, false]);
            s._askPressed(true);
            s.rightHand.visible = false;
            compare(said, [true, false, true, false], "a controller that falls asleep has let go");
        }

        function test_the_board_waits_for_a_head_and_then_shows() {
            const s = makeStage();
            s.message = "Sandbox.qml:3 wrong";
            const board = s.board;
            verify(!board.visible, "nobody is there yet");
            s._tracking = true;
            verify(board.visible, "it shows once there is a head");
            verify(board.scenePosition.minus(s.locomotion.headScenePosition()).length() > 50,
                   "in front of the person, not in their face");
            s.message = "";
            verify(!board.visible, "and goes with the reason");
        }
    }
}
