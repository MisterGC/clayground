// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The booth without a microphone and without a sound: a file is heard in its
// place, CMakeLists.txt names it.

import QtQuick
import QtTest
import Clayground.Sound
import ".."

Item {
    id: top
    width: 800; height: 600

    Component { id: sandboxComponent; Sandbox {} }
    Component { id: headsetComponent; Headset { comfort.storeName: ""; askAtFirstStart: false } }
    Component {
        id: boardComponent
        Board {
            property alias made: made
            recorder: QtObject {
                id: made
                property bool recording: false
                property string permission: "granted"
                property string error: ""
                property real level: 0
                property real peak: -100
                property int duration: 0
                property var wav: new ArrayBuffer(0)
            }
            how: "Hold it."
        }
    }
    SignalSpy { id: finished; signalName: "finished" }

    TestCase {
        name: "XrVoice"
        when: windowShown

        function holdAndHear(booth) {
            finished.clear();
            finished.target = booth.player;
            booth.held = true;
            verify(booth.recorder.recording && SpeechState.recording);
            compare(booth.board.phase, "recording");
            tryVerify(() => booth.recorder.duration > 200);
            verify(!booth.player.playing, "nothing plays while it listens");
            booth.held = false;
            verify(!SpeechState.recording);
            verify(booth.player.playing, "what was said is played at once");
            compare(booth.board.phase, "playing");
            tryCompare(finished, "count", 1);
            compare(finished.signalArguments[0][0], true, "to its end");
            compare(booth.board.phase, "ready");
            verify(/^The last recording: 0\.\d s, loud enough/.test(booth.board.last), booth.board.last);
        }
        function test_in_a_window() {
            const s = createTemporaryObject(sandboxComponent, top);
            holdAndHear(s.booth);
        }
        function test_in_a_headset() {
            const s = createTemporaryObject(headsetComponent, top);
            const booth = findBooth(s);
            verify(booth);
            holdAndHear(booth);
        }
        function findBooth(node) {
            for (const child of node.children) {
                if (child.recorder && child.player) return child;
                const found = child.children ? findBooth(child) : null;
                if (found) return found;
            }
            return null;
        }
        function test_the_space_bar_is_held() {
            const s = createTemporaryObject(sandboxComponent, top);
            s.forceActiveFocus();
            keyPress(Qt.Key_Space);
            verify(s.booth.recorder.recording);
            keyRelease(Qt.Key_Space);
            verify(!s.booth.recorder.recording);
        }
        function test_the_file_plays_and_stops_for_a_recording() {
            const s = createTemporaryObject(sandboxComponent, top);
            finished.clear();
            finished.target = s.booth.player;
            s.booth.chime();
            tryCompare(finished, "count", 1);
            compare(finished.signalArguments[0][0], true);
            s.booth.chime();
            s.booth.held = true;
            verify(!s.booth.player.playing);
            s.booth.chime();
            verify(!s.booth.player.playing);
            s.booth.recorder.cancel();
        }
        function test_the_board_says_what_is_wrong() {
            const b = createTemporaryObject(boardComponent, top);
            compare(b.text, "Hold it.");
            compare(b.volumeText, "", "a volume nobody knows is not made up");
            b.volume = 0.4;
            verify(b.volumeText.indexOf("40 %") > 0);
            b.volume = 0;
            verify(b.volumeText.indexOf("at 0") > 0, b.volumeText);
            b.made.error = "there is no microphone";
            verify(b.text.indexOf("there is no microphone") > 0);
            b.made.permission = "denied";
            compare(b.phase, "denied");
            verify(b.title.indexOf("not allowed") > 0);
            b.made.wav = new ArrayBuffer(44 + 32000);
            b.made.peak = -50;
            compare(b.last, "The last recording: 1.0 s, very quiet (-50 dB at its loudest)");
        }
    }
}
