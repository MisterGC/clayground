// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// SceneNotes (#735): adding, changing and deleting notes, and that a second
// object of the same scene - what a restarted app makes - has them again.

import QtQuick
import QtTest
import Clayground.Xr

Item {
    id: top
    readonly property string folder: files.folder()
        + "/clay-notes-suite-" + Date.now()

    NoteFile { id: files }
    Component { id: notesComponent; SceneNotes { folder: top.folder } }

    TestCase {
        id: suite
        name: "SceneNotes"

        SignalSpy { id: changed; signalName: "changed" }

        property int runs: 0
        property string scene: ""
        function init() { scene = "scene" + (++runs); }

        function make(props) {
            const n = createTemporaryObject(notesComponent, top, Object.assign({ scene: scene }, props || {}));
            verify(n);
            changed.target = n;
            changed.clear();
            return n;
        }
        // Destroyed for good, as when the app ends
        function restarted(n) {
            n.destroy();
            wait(0);
            return make();
        }
        function v(x, y, z) { return Qt.vector3d(x, y, z); }
        function texts(n) { return n.ids().map(id => n.note(id).text).join("|"); }
        function stored() { return JSON.parse(files.read(files.path(top.folder, scene)).text); }

        function test_add_change_delete() {
            const n = make();
            compare(n.count, 0);
            const a = n.add(v(1, 2, 3), "too low", v(0, 0, 2), "crane");
            const b = n.add(v(4, 5, 6), "  missing ");
            compare(n.count, 2);
            compare(changed.count, 2);
            compare(texts(n), "too low|missing");
            compare(n.note(a).position, v(1, 2, 3));
            compare(n.note(a).normal, v(0, 0, 1), "of length 1");
            compare(n.note(a).object, "crane");
            verify(Date.now() - Date.parse(n.note(a).written) < 60000);
            compare(n.note(b).normal, v(0, 1, 0));

            verify(n.change(a, "too high"));
            compare(texts(n), "too high|missing");
            compare(n.note(a).position, v(1, 2, 3), "the place stays");
            verify(n.remove(a));
            compare(texts(n), "missing");
            compare(n.note(a), null);
            verify(!n.remove(a) && !n.change(a, "x"));
            compare(changed.count, 4, "nothing happened, nothing said");
            const c = n.add(v(0, 0, 0), "ask");
            verify(c !== a && c !== b);
            n.removeAll();
            compare(n.count, 0);
        }

        function test_a_note_needs_letters() {
            const n = make();
            compare(n.add(v(0, 0, 0), "  \n "), 0);
            const a = n.add(v(0, 0, 0), "x");
            verify(!n.change(a, " "));
            compare(texts(n), "x");
        }

        function test_kept_after_a_restart() {
            let n = make();
            const all = ["Gr\u00f6\u00dfe \u20ac", "a \"quoted\" \\ one", "[ 1, 2, 3 ]\nnext line", "\ud83d\ude42"];
            const id = n.add(v(120.1234, -7.5, 1e-7), all[0], v(0, 0, 1), "crane");
            for (const text of all.slice(1)) n.add(v(0, 0, 0), text);
            n = restarted(n);
            compare(texts(n), all.join("|"));
            const note = n.note(id);
            fuzzyCompare(note.position.x, 120.1234, 1e-3);
            fuzzyCompare(note.position.y, -7.5, 1e-6);
            compare(note.normal, v(0, 0, 1));
            compare(note.object, "crane");
            n.change(id, "changed");
            n.remove(n.ids()[1]);
            n = restarted(n);
            compare(texts(n), ["changed", all[2], all[3]].join("|"));
            n.removeAll();
            n = restarted(n);
            compare(n.count, 0);
            verify(!n.on, "the mode is not stored");
        }

        // Somebody else may still mean the one that had it (#747)
        function test_a_number_is_not_given_twice() {
            let n = make();
            const id = n.add(v(0, 0, 0), "one");
            n = restarted(n);
            n.remove(id);
            verify(n.add(v(0, 0, 0), "two") > id);
        }

        // It is read on the Mac by people and by tools
        function test_the_file_is_plain_json() {
            const n = make();
            n.add(v(120, 185.5, -300), "too low", v(0, 0, 1), "crane");
            const file = stored();
            compare(file.format, 1);
            compare(file.scene, scene);
            compare(JSON.stringify(Object.keys(file.notes[0])),
                    JSON.stringify(["id", "text", "position", "normal", "object", "written"]));
            compare(JSON.stringify(file.notes[0].position), "[120,185.5,-300]");
            verify(files.read(n.file).text.includes("\"position\": [120, 185.5, -300],"), "on one line");
        }

        function test_scenes_do_not_share_notes() {
            const n = make();
            n.add(v(0, 0, 0), "of the first");
            const other = make({ scene: scene + "/b" });
            compare(other.count, 0);
            other.add(v(0, 0, 0), "of the second");
            compare(texts(n), "of the first");
            // One object that shows another scene, and the first one again
            changed.target = n;
            changed.clear();
            n.scene = scene + "/b";
            compare(texts(n), "of the second");
            compare(changed.count, 1);
            n.scene = scene;
            compare(texts(n), "of the first");
            n.scene = "";
            compare(n.count, 0);
        }

        function test_without_a_scene_there_are_no_notes() {
            const n = make({ scene: "" });
            n.on = true;
            verify(!n.active);
            compare(n.add(v(0, 0, 0), "x"), 0);
            compare(n.file, "");
            n._begin(v(0, 0, 0), v(0, 1, 0), "");
            verify(!n.writing);
        }

        function test_a_broken_file_is_set_aside_data() {
            const good = '{"id": 3, "text": "good", "position": [1, 2, 3]}';
            return [
                { tag: "cut off", text: '{"format": 1, "notes": [' + good, left: "" },
                { tag: "empty", text: "", left: "" },
                { tag: "another thing", text: "[1, 2]", left: "" },
                { tag: "a note without a place", text: '{"format": 1, "notes": [{"id": 1, "text": "x"}, ' + good + "]}", left: "good" },
                { tag: "null for a note", text: '{"format": 1, "notes": [null, ' + good + "]}", left: "good" },
                { tag: "twice the same id", text: '{"format": 1, "notes": [' + good + ", " + good + "]}", left: "good" },
                { tag: "of a later version", text: '{"format": 2, "notes": [' + good + "]}", left: "good" }
            ];
        }
        function test_a_broken_file_is_set_aside(d) {
            const path = files.path(top.folder, scene);
            verify(files.write(path, d.text));
            ignoreWarning(new RegExp("SceneNotes: cannot read all of .*, kept as .*unreadable$"));
            let n = make();
            compare(texts(n), d.left);
            compare(n.error, "", "it goes on");
            verify(n.add(v(0, 0, 0), "new") > 0);
            compare(files.read(path + ".unreadable").text, d.text, "nothing is lost");
            n = restarted(n);
            compare(texts(n), d.left ? "good|new" : "new");
        }

        function test_what_cannot_be_stored_is_said() {
            // A file where the folder should be
            verify(files.write(top.folder + "/in-the-way", "x"));
            const n = make({ folder: top.folder + "/in-the-way" });
            compare(n.error, "");
            // The whole line: the text of a note is not in it
            ignoreWarning(new RegExp("SceneNotes: cannot write .*/in-the-way/" + scene + "\\.json$"));
            n.add(v(0, 0, 0), "secret");
            verify(n.error !== "");
            compare(texts(n), "secret", "it is there until the app ends");
            n.folder = top.folder;
            compare(n.error, "");
        }

        function test_two_hundred_notes() {
            let n = make();
            for (let i = 0; i < 200; ++i) n.add(v(i, 0, -i), "note " + i);
            n = restarted(n);
            compare(n.count, 200);
            compare(n.note(n.ids()[199]).text, "note 199");
            const started = Date.now();
            n.change(n.ids()[100], "changed");
            console.log("one change of 200 notes, stored: " + (Date.now() - started) + " ms");
        }

        // ------------------------------------------------ the note being written

        function test_writing() {
            const n = make({ on: true });
            n._begin(v(1, 2, 3), v(0, 0, 1), "crane");
            verify(n.writing);
            compare(n.count, 0, "not there before it has a text");
            n._keep();
            compare(n.count, 0);
            n._draftText = "too low";
            n._keep();
            n._keep();
            compare(texts(n), "too low", "once");
            n._drop();
            verify(!n.writing);

            const id = n.ids()[0];
            n._open(id);
            compare(n._draftText, "too low");
            compare(n._draftObject, "crane");
            n._draftText = "something else";
            n._drop();
            compare(texts(n), "too low", "given up");
            n._open(99);
            verify(!n.writing);
            n._open(id);
            n.on = false;
            verify(!n.writing, "the mode takes it along");
            n._open(id);
            verify(!n.writing);
        }
        function test_another_scene_ends_the_writing() {
            const n = make({ on: true });
            n._begin(v(1, 2, 3), v(0, 0, 1), "");
            n.scene = scene + "b";
            verify(!n.writing && n.on);
        }

        // ------------------------------------------------ kept by somebody else (#747)

        // A keeper that writes down what it is asked and answers when it is told to
        Component {
            id: keeperComponent
            QtObject {
                property bool ready: true
                property string away: "not there"
                property var asked: []
                function ask(notes, request) { asked.push(request); }
            }
        }
        function one(id, text, more) {
            return Object.assign({ id: id, text: text, position: [id, 2, 3], normal: [0, 0, 1], object: "crane",
                                   written: "2026-12-27T10:00:0" + id + ".000Z", by: "Anna" }, more || {});
        }
        function shared(list) {
            const keeper = createTemporaryObject(keeperComponent, top);
            const n = make({ on: true });
            n._keeper = keeper;
            n._take("hall", list || []);
            return n;
        }

        function test_a_picture_of_somebody_elses_notes() {
            const n = shared([one(1, "too low"), { id: 2, text: 3, position: [0, 0, 0] }, one(3, "missing")]);
            compare(texts(n), "too low|missing", "and what is none is left out");
            compare(n.note(1).by, "Anna");
            compare(n.file, "");
            n._put(one(1, "too high", { changedBy: "Ben" }));
            n._put(one(4, "ask", { by: "Ben" }));
            compare(texts(n), "too high|missing|ask");
            compare(n._who(n.note(1)), "Anna, changed by Ben");
            compare(n._who(n.note(4)), "Ben");
            compare(n._who(one(1, "x", { by: "", changedBy: "" })), "");
            n._lose(3, "Ben");
            compare(texts(n), "too high|ask");
            n._clear("Ben");
            compare(n.count, 0);
            verify(!files.read(files.path(top.folder, scene)).exists, "nothing is written");
        }

        function test_what_is_done_is_asked() {
            const n = shared([one(1, "too low")]);
            const asked = n._keeper.asked;
            compare(n.add(v(1, 2, 3), " here ", v(0, 0, 2), "wall"), 0);
            compare(JSON.stringify(n._keeper.asked), JSON.stringify([{ note: "add", text: "here",
                position: [1, 2, 3], normal: [0, 0, 1], object: "wall" }]));
            compare(n.count, 1, "there once the keeper says so");
            verify(!n.remove(1), "one after the other");
            n._answer("", "");
            verify(n.remove(1));
            n._answer("", "");
            verify(n.change(1, "x"));
            n._answer("", "");
            n.removeAll();
            compare(n._keeper.asked.map(r => r.note).join(), "add,remove,change,none");
            compare(texts(n), "too low");
        }

        function test_the_file_is_back_without_the_keeper() {
            const n = make({ on: true });
            n.add(v(0, 0, 0), "my own");
            n._keeper = createTemporaryObject(keeperComponent, top);
            compare(n.count, 0);
            n._take("hall", [one(1, "of a session")]);
            n._keeper = null;
            compare(texts(n), "my own");
            verify(n.add(v(0, 0, 0), "another") > 0);
            compare(stored().notes.map(k => k.text).join(), "my own,another");
        }

        function test_names_are_kept_in_the_file() {
            let n = make();
            const id = n._add(v(1, 2, 3), "too low", v(0, 1, 0), "", "Anna");
            n._change(id, "too high", "Ben");
            compare(stored().notes[0].by + stored().notes[0].changedBy, "AnnaBen");
            n = restarted(n);
            compare(n._who(n.note(id)), "Anna, changed by Ben");
            n.change(id, "mine now");
            compare(n._who(n.note(id)), "", "not their words any more");
        }

        function test_what_others_do_to_the_open_note() {
            const n = shared([one(1, "too low"), one(2, "missing"), one(3, "ask")]);
            n._open(1);
            n._put(one(1, "too high", { changedBy: "Ben" }));
            compare(n._draftText, "too high", "nothing was typed yet");
            compare(n._meanwhile, "");
            n._draftText = "too high by a hand";
            n._put(one(1, "fine now", { changedBy: "Ben" }));
            compare(n._draftText, "too high by a hand");
            verify(n._meanwhile.includes("by Ben"));
            n._lose(2, "Ben");
            compare(n._draftId, 1);
            n._lose(1, "Ben");
            verify(n.writing && n._meanwhile.includes("Deleted meanwhile by Ben"));
            compare(n._draftId, 0);
            n._keep();
            compare(n._keeper.asked[0].note + n._keeper.asked[0].text, "addtoo high by a hand", "at its place again");
            compare(n._keeper.asked[0].position[0], 1);
            n._answer("", "");

            // Deleted at the same time as this person saves it
            n._open(3);
            n._draftText = "why?";
            n._keep();
            n._lose(3, "Ben");
            compare(n._draftId, 3, "it may be my own doing");
            n._answer("It was deleted.", "");
            compare(n._draftId, 0);
            compare(n._draftText, "why?");
        }

        function test_the_list_comes_again() {
            const n = shared([one(1, "too low"), one(2, "missing")]);
            n._open(2);
            n._draftText = "half a";
            n._take("hall", [one(1, "too low"), one(2, "missing")]);
            verify(n.writing && n._draftId === 2 && n._meanwhile === "", "as after a lost connection");
            // Another note has its number now
            n._take("hall", [one(2, "another", { written: "2026-12-27T11:00:00.000Z" })]);
            compare(n._draftId, 0);
            compare(n._draftText, "half a");
            n._take("pavilion", [one(2, "another")]);
            verify(!n.writing, "its place is gone");
        }

        function test_without_a_connection() {
            const n = shared([one(1, "too low")]);
            n._begin(v(1, 2, 3), v(0, 1, 0), "");
            n._draftText = "here";
            n._keep();
            verify(n._waits);
            n._keeper.ready = false;
            verify(!n._waits && n._refused !== "");
            n._keep();
            compare(n._refused, "not there");
            compare(n._keeper.asked.length, 1);
            verify(n.writing);
            compare(n.count, 1, "what was there stays to be read");
            n._keeper.ready = true;
            n._keep();
            compare(n._keeper.asked.length, 2);
        }
    }
}
