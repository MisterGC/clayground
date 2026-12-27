// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The page of a note (#735) used as XrScene's ray uses it: by mouse events.

import QtQuick
import QtTest
import Clayground.Xr

Item {
    id: top
    width: 920; height: 780

    NoteFile { id: files }
    Component { id: notesComponent; SceneNotes { scene: "page"; on: true } }
    Component { id: page; NotePanel { german: false } }
    Component { id: ownPage; NotePanel {} }

    TestCase {
        name: "NotePanel"
        when: windowShown

        SignalSpy { id: done; signalName: "done" }

        property int runs: 0
        property var notes: null
        function init() {
            const temp = files.folder();
            // After the page that shows them: a temporary one would go before it
            if (notes) notes.destroy();
            notes = notesComponent.createObject(top,
                { folder: temp + "/clay-notepanel-suite-" + Date.now() + "-" + (++runs) });
        }
        function open(id, props) {
            if (id) notes._open(id);
            else notes._begin(Qt.vector3d(1, 2, 3), Qt.vector3d(0, 1, 0), "crane");
            const p = createTemporaryObject(page, top, Object.assign({ notes: notes }, props || {}));
            waitForRendering(p, 200);
            done.target = p;
            done.clear();
            return p;
        }
        function leave(text) { return notes.add(Qt.vector3d(0, 0, 0), text); }
        function texts() { return notes.ids().map(id => notes.note(id).text).join("|"); }

        function button(item, name) {
            if (!item.visible) return null;
            if (item.objectName === name) return item;
            for (const child of item.children) {
                const found = button(child, name);
                if (found) return found;
            }
            return null;
        }
        function press(p, name) {
            const b = button(p, name);
            verify(b, name + " is on the page");
            const at = b.mapToItem(p, 0, 0);
            verify(at.x >= 0 && at.x + b.width <= p.width, name + " fits: x " + at.x);
            verify(at.y >= 0 && at.y + b.height <= p.height, name + " fits: y " + at.y);
            mouseClick(b);
        }
        function type(p, letters) { for (const l of letters) press(p, "key:" + l); }

        function test_type_a_note() {
            const p = open();
            verify(!button(p, "remove"), "nothing to delete yet");
            press(p, "keep");
            compare(done.count, 0, "not without a text");
            press(p, "shift");
            press(p, "key:h");
            type(p, "alle zu tief");
            press(p, "signs");
            type(p, "3!");
            press(p, "keep");
            compare(done.count, 1);
            compare(texts(), "Halle zu tief3!");
            compare(notes.note(notes.ids()[0]).position, Qt.vector3d(1, 2, 3));
            compare(notes.note(notes.ids()[0]).object, "crane");
        }

        function test_umlauts_data() { return [{ tag: "english", german: false }, { tag: "german", german: true }]; }
        function test_umlauts(d) {
            const p = open(0, { german: d.german });
            type(p, "\u00e4\u00f6\u00fc\u00df");
            for (const l of "\u00e4\u00f6\u00fc\u00df") { press(p, "shift"); press(p, "key:" + l); }
            compare(notes._draftText, "\u00e4\u00f6\u00fc\u00df\u00c4\u00d6\u00dc\u00df");
            const z = button(p, "key:z").mapToItem(p, 0, 0).y, y = button(p, "key:y").mapToItem(p, 0, 0).y;
            verify(d.german ? z < y : y < z, "y and z where the hand expects them");
        }

        function test_the_keyboard_follows_the_apps_language() {
            const system = Qt.uiLanguage;
            Qt.uiLanguage = "de_AT";
            const p = createTemporaryObject(ownPage, top, { notes: notes });
            const german = p.german;
            Qt.uiLanguage = "en_US";
            const english = p.german;
            Qt.uiLanguage = "";
            const unset = p.german;
            Qt.uiLanguage = system;
            verify(german, "German, and at once");
            verify(!english, "and back");
            compare(unset, Qt.locale().name.startsWith("de"));
        }

        // One pull on the place, one here
        function test_a_phrase_is_a_note() {
            const p = open();
            press(p, "phrase:too low");
            compare(done.count, 1);
            compare(texts(), "too low");
        }
        // and a wrong one is mended with as many
        function test_a_wrong_phrase_is_changed_at_once() {
            const p = open(leave("too low"));
            press(p, "phrase:too high");
            compare(done.count, 1);
            compare(texts(), "too high");
        }
        function test_a_note_is_deleted_at_once() {
            const a = leave("one"), b = leave("two");
            const p = open(b);
            press(p, "remove");
            compare(done.count, 1);
            compare(texts(), "one", "this one only");
        }
        function test_a_phrase_in_a_longer_text_is_typed() {
            const p = open(leave("the crane is"));
            press(p, "phrase:too low");
            compare(done.count, 0);
            compare(notes._draftText, "the crane is too low");
            compare(texts(), "the crane is", "until it is saved");
            press(p, "keep");
            compare(texts(), "the crane is too low");
        }
        function test_an_app_sets_the_phrases() {
            notes.phrases = ["rostig", "locker"];
            const p = open();
            verify(!button(p, "phrase:ask"));
            press(p, "phrase:locker");
            compare(texts(), "locker");
        }

        function test_change_a_text() {
            const p = open(leave("abcd"));
            const field = button(p, "text");
            press(p, "erase");
            compare(notes._draftText, "abc");
            // Pointing into the text says where to go on
            const between = field.positionToRectangle(1);
            mousePress(field, between.x, between.y + between.height / 2);
            mouseRelease(field, between.x, between.y + between.height / 2);
            press(p, "key:x");
            press(p, "key:y");
            compare(notes._draftText, "axybc");
            press(p, "erase");
            compare(notes._draftText, "axbc");
            press(p, "cancel");
            compare(done.count, 1);
            compare(texts(), "abcd", "given up");
        }
        function test_a_key_held_down_erases_on() {
            const p = open(leave("a long text to take away"));
            const b = button(p, "erase");
            mousePress(b);
            tryVerify(() => notes._draftText === "", 5000);
            mouseRelease(b);
        }
        // A hand moves between pull and letting go
        function test_a_letter_comes_with_the_pull() {
            const p = open();
            const g = button(p, "key:g"), h = button(p, "key:h");
            mousePress(g);
            compare(notes._draftText, "g");
            mouseMove(g, g.width + 20, 10);
            mouseRelease(h);
            compare(notes._draftText, "g");
        }
        function test_a_text_has_an_end() {
            const full = "x".repeat(199);
            const p = open(leave(full));
            type(p, "ab");
            compare(notes._draftText.length, 200);
            press(p, "phrase:ask");
            compare(notes._draftText.length, 200);
            // The line that is written is in the field
            const field = button(p, "text"), c = button(p, "caret");
            const at = c.mapToItem(field.parent, 0, 0).y;
            verify(at >= 0 && at + c.height <= field.parent.height, "caret at " + at);
            mousePress(field, 2, 2); mouseRelease(field, 2, 2);
        }
        function test_letters_of_two_go_together() {
            const p = open(leave("a\ud83d\ude42"));
            press(p, "erase");
            compare(notes._draftText, "a");
        }

        function test_all_go_after_a_question() {
            for (const t of ["one", "two", "three"]) leave(t);
            const p = open(notes.ids()[0]);
            const small = button(p, "askAll"), spot = small.mapToItem(p, small.width / 2, small.height / 2);
            press(p, "askAll");
            compare(notes.count, 3, "asked first");
            verify(button(p, "question").text.includes("3"), "it says how many");
            verify(!button(p, "keep") && !button(p, "key:a"), "and nothing else can be pulled at");
            mouseClick(p, spot.x, spot.y);
            compare(notes.count, 3, "a second pull at the same spot does nothing");
            press(p, "keepAll");
            compare(notes.count, 3);
            compare(done.count, 0);
            verify(button(p, "keep"), "back at the note");
            press(p, "askAll");
            press(p, "removeAll");
            compare(notes.count, 0);
            compare(done.count, 1);
        }
        function test_nothing_to_delete_nothing_asked() {
            verify(!button(open(), "askAll"));
        }
        // Not as wide or as near to the others as they are
        function test_deleting_all_is_hard_to_hit() {
            leave("one");
            const p = open(notes.ids()[0]);
            const all = button(p, "askAll");
            for (const name of ["keep", "cancel", "remove"])
                verify(all.width * all.height < 0.5 * button(p, name).width * button(p, name).height, name);
        }

        function test_it_says_what_it_is_about() {
            const p = open();
            verify(button(p, "about").text.includes("crane"));
        }
        // The headset shows no log: the page stays and says it
        function test_what_was_not_stored_is_said_at_once_data() {
            return [
                { tag: "a phrase", pull: ["phrase:too low"], left: "one|too low", fresh: true },
                { tag: "a typed text", pull: ["key:x", "keep"], left: "onex" },
                { tag: "deleted", pull: ["remove"], left: "" },
                { tag: "all deleted", pull: ["askAll", "removeAll"], left: "" }
            ];
        }
        function test_what_was_not_stored_is_said_at_once(d) {
            // A file where the folder should be
            const blocked = notes.folder + "-file";
            verify(files.write(blocked, "x"));
            notes.folder = blocked;
            for (let i = 0; i < 2; ++i) ignoreWarning(new RegExp("SceneNotes: cannot write "));
            const id = leave("one");
            const p = open(d.fresh ? 0 : id);
            for (const name of d.pull) press(p, name);
            compare(done.count, 0, "it does not close as if all were well");
            compare(button(p, "failed").text, notes.error);
            verify(notes.error !== "");
            compare(texts(), d.left, "done as far as it goes");
            verify(!button(p, "keep") && !button(p, "key:a"));
            press(p, "close");
            compare(done.count, 1);
        }
        function test_it_says_when_nothing_is_stored() {
            notes._error = "The notes cannot be stored.";
            compare(button(open(), "state").text, notes.error);
        }

        // ------------------------------------------------ in a session (#747)

        Component {
            id: keeperComponent
            QtObject {
                property bool ready: true
                property string away: "The connection is lost."
                property int asked: 0
                function ask() { ++asked; }
            }
        }
        function share(texts) {
            notes._keeper = createTemporaryObject(keeperComponent, top);
            notes._take("hall", texts.map((t, i) => ({ id: i + 1, text: t, position: [0, 0, 0], by: "Anna" })));
        }

        function test_the_page_waits_for_the_answer() {
            share(["one"]);
            const p = open();
            press(p, "phrase:too low");
            compare(done.count, 0);
            press(p, "keep");
            compare(notes._keeper.asked, 1, "not twice");
            notes._answer("That was too much at once.", "");
            compare(done.count, 0, "refused, so the text is still here");
            compare(button(p, "state").text, "That was too much at once.");
            press(p, "keep");
            notes._answer("", "");
            compare(done.count, 1);
        }
        function test_a_note_of_somebody_else() {
            share(["one"]);
            const p = open(1);
            compare(button(p, "about").text, "Anna");
            press(p, "remove");
            notes._lose(1, "me");
            compare(done.count, 0);
            notes._answer("", "");
            compare(done.count, 1);
        }
        function test_what_the_other_side_cannot_store_is_said() {
            share(["one"]);
            const p = open(1);
            press(p, "key:x");
            press(p, "keep");
            notes._answer("", "It cannot be stored there.");
            compare(done.count, 0);
            compare(button(p, "failed").text, "It cannot be stored there.");
        }
        function test_all_go_for_everybody() {
            share(["one", "two"]);
            const p = open(1);
            press(p, "askAll");
            const asked = button(p, "question").text;
            verify(asked.includes("2") && asked.includes("for everybody"), asked);
            compare(notes._keeper.asked, 0);
            press(p, "removeAll");
            compare(notes._keeper.asked, 1);
        }
        function test_without_a_connection_nothing_can_be_left() {
            share(["one"]);
            const p = open(1);
            press(p, "key:x");
            notes._keeper.ready = false;
            compare(button(p, "state").text, "The connection is lost.");
            verify(!button(p, "askAll"));
            press(p, "keep");
            press(p, "remove");
            compare(notes._keeper.asked, 0);
            compare(notes._draftText, "onex");
            notes._keeper.ready = true;
            press(p, "keep");
            compare(notes._keeper.asked, 1);
        }
    }
}
