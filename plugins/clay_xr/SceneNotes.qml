// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick

/*!
    \qmltype SceneNotes
    \inqmlmodule Clayground.Xr
    \brief Notes a person leaves at places in a scene, kept across restarts.

    \l XrScene has one as \c notes. An app switches the whole thing on by naming
    its scene, and that one line is all it needs:

    \qml
    XrScene {
        notes.scene: "hall"
        Hall {}
    }
    \endqml

    The comfort settings then have a button for the note mode. While the mode is
    on, a beam comes from the hand, and a pull of the trigger on a place leaves
    a note there; a pull on a note opens it, to change or to delete it. While
    the mode is off nothing of it is drawn, and the controllers do what
    they do without it.

    \section2 Where a note stays

    At its place in the scene, whatever happens around it: when the thing it is
    about moves or is taken out, the note stays where it was left. It
    carries the \c objectName of that thing, which is shown when it is opened.

    \section2 Where they are kept

    One file for each \l scene, \l file, written after each change. It is JSON to
    be read and copied:

    \badcode
    {
      "format": 1,
      "scene": "hall",
      "notes": [
        {
          "id": 1,
          "text": "too low",
          "position": [120, 185.5, -300],
          "normal": [0, 0, 1],
          "object": "crane",
          "written": "2026-12-26T14:03:00.000Z"
        }
      ]
    }
    \endcode

    \c position and \c normal, the way the surface faces, are in the units of
    the scene. A write that fails or is cut off leaves the file as it was. A file
    that cannot be understood is copied aside before the next write.

    A note that was left in a session of the Dojo also has \c by, the name of
    whoever left it, and \c changedBy once somebody else changed it.

    The type knows nothing about VR.

    \sa XrScene, LaserPointer
*/
QtObject {
    id: notes

    /*!
        \qmlproperty string SceneNotes::scene
        \brief The name of the scene the notes belong to. Empty, the default,
        for an app without notes.

        It is all that tells two scenes apart: an app that shows several gives
        each a name of its own, and a scene keeps its notes for as long as it
        keeps its name.
    */
    property string scene: ""

    /*!
        \qmlproperty bool SceneNotes::on
        \brief Whether the note mode is switched on. Default false, and not
        stored. An app may set it; without a \l scene it does nothing.
    */
    property bool on: false

    /*!
        \qmlproperty bool SceneNotes::active
        \readonly
        \brief Whether there is a note mode now: it is \l on, and the \l scene
        has a name.
    */
    readonly property bool active: on && scene !== ""

    /*!
        \qmlproperty list<string> SceneNotes::phrases
        \brief Short texts to pick instead of typing. Picked for an empty note,
        one is all of its text.
    */
    property var phrases: [qsTr("too low"), qsTr("too high"), qsTr("missing"),
                           qsTr("wrong label"), qsTr("ask")]

    /*!
        \qmlproperty color SceneNotes::color
        \brief The colour of the marks, and of the beam while the mode is on.
    */
    property color color: "#ffb020"

    /*!
        \qmlproperty int SceneNotes::count
        \readonly
        \brief How many notes the scene has.
    */
    readonly property int count: _list.length

    /*!
        \qmlproperty string SceneNotes::folder
        \brief Where the files are. Empty, the default, is the app's own place:
        on a Quest \c {Android/data/<app id>/files/notes}, elsewhere the folder
        \c notes in the app's data.
    */
    property string folder: ""

    /*!
        \qmlproperty string SceneNotes::file
        \readonly
        \brief The file of this scene's notes, there from the first note on.
    */
    readonly property string file: scene === "" || _keeper ? "" : _files.path(folder || _files.folder(), scene)

    /*!
        \qmlproperty string SceneNotes::error
        \readonly
        \brief Why the notes cannot be kept, for the person to read; empty while
        they can.
    */
    readonly property string error: _error

    /*!
        \qmlsignal SceneNotes::changed()
        \brief A note was added, changed or deleted, or other ones were loaded.
    */
    signal changed()

    /*!
        \qmlmethod int SceneNotes::add(vector3d position, string text, vector3d normal, string object)
        \brief Leaves a note and returns its id, 0 for a text without a letter
        or while there is no \l scene. \a normal, upwards, and \a object may be
        left out.
    */
    function add(position, text, normal, object) { return _add(position, text, normal, object, ""); }
    function _add(position, text, normal, object, by) {
        text = _tidy(text);
        if (scene === "" || text === "") return 0;
        const up = normal && normal.length() > 0 ? normal.normalized() : Qt.vector3d(0, 1, 0);
        if (_keeper) {
            _ask({ note: "add", text: text, position: [position.x, position.y, position.z],
                   normal: [up.x, up.y, up.z], object: object || "" });
            return 0;
        }
        const id = _list.reduce((most, n) => Math.max(most, n.id), _lastId) + 1;
        _lastId = id;
        _set(_list.concat({ id: id, text: text, position: _copy(position), normal: _copy(up),
                            object: object || "", written: new Date().toISOString(),
                            by: by, changedBy: "" }));
        return id;
    }

    /*!
        \qmlmethod var SceneNotes::note(int id)
        \brief The note as an object with \c id, \c text, \c position,
        \c normal, \c object and \c written, or null. \c by and \c changedBy are
        names in a note of a session, and empty in any other.
    */
    function note(id) {
        const found = _list.find(n => n.id === id);
        return found ? Object.assign({}, found) : null;
    }

    /*!
        \qmlmethod list<int> SceneNotes::ids()
        \brief The ids of all notes, the oldest first.
    */
    function ids() { return _list.map(n => n.id); }

    /*!
        \qmlmethod bool SceneNotes::change(int id, string text)
        \brief Gives a note another text. False when there is no such note, or
        no letter in the text.
    */
    function change(id, text) { return _change(id, text, ""); }
    function _change(id, text, by) {
        text = _tidy(text);
        if (text === "" || !note(id)) return false;
        if (_keeper) return _ask({ note: "change", id: id, text: text });
        // Changed outside a session, they are no longer the words of anybody who
        // was in one
        _set(_list.map(n => n.id !== id ? n : Object.assign({}, n, { text: text },
            by === "" ? { by: "", changedBy: "" } : { changedBy: by })));
        return true;
    }

    /*!
        \qmlmethod bool SceneNotes::remove(int id)
        \brief Deletes one note.
    */
    function remove(id) {
        if (!note(id)) return false;
        if (_keeper) return _ask({ note: "remove", id: id });
        _set(_list.filter(n => n.id !== id));
        return true;
    }

    /*!
        \qmlmethod void SceneNotes::removeAll()
        \brief Deletes all notes of this scene, without a question.
    */
    function removeAll() {
        if (count === 0) return;
        if (_keeper) _ask({ note: "none" });
        else _set([]);
    }

    // ---------------------------------------------------------------- the note being written

    // XrScene's page shows and changes these. Kept here and not in the page, so
    // that the comfort settings can take its place for a while. An id of 0 is a
    // note that is not left yet.
    readonly property bool writing: _writing
    property bool _writing: false
    property int _draftId: 0
    property string _draftText: ""
    property vector3d _draftPosition
    property vector3d _draftNormal
    property string _draftObject: ""

    readonly property int _mostLetters: 200

    function _begin(position, normal, object) {
        if (!active) return;
        _draftId = 0;
        _draftText = "";
        _draftPosition = _copy(position);
        _draftNormal = _copy(normal);
        _draftObject = object || "";
        _startWriting();
    }
    function _open(id) {
        const n = note(id);
        if (!active || !n) return;
        _draftId = n.id;
        _draftText = n.text;
        _draftPosition = n.position;
        _draftNormal = n.normal;
        _draftObject = n.object;
        _startWriting();
    }
    function _startWriting() {
        _refused = "";
        _meanwhile = "";
        _writing = true;
    }
    // The page stays until _drop(): it is still handling its click
    function _keep() {
        if (!_writing || _waits || _tidy(_draftText) === "") return;
        if (_draftId) change(_draftId, _draftText);
        else _draftId = add(_draftPosition, _draftText, _draftNormal, _draftObject);
    }
    function _drop() { _writing = false; }

    onActiveChanged: if (!active) _drop()

    // ---------------------------------------------------------------- kept by somebody else

    // In a session of the Dojo its host keeps the notes (#747). Then this is a
    // picture of them: no file is read or written, what the person does is asked
    // of the keeper, and what became of it comes back by _take(), _put(),
    // _lose() and _clear(). The keeper has
    //   ask(notes, request)   to be answered by _answer(), perhaps at once
    //   ready, away           whether it can be asked now, and why not
    property QtObject _keeper: null
    readonly property bool _ready: !_keeper || _keeper.ready
    // Whether there is something to draw: a note of somebody else's shows also
    // while this person takes none
    readonly property bool _drawn: active || (_keeper !== null && count > 0)
    property bool _waits: false         // for an answer
    property string _refused: ""        // why the last thing asked was not done
    property string _meanwhile: ""      // what others did to the note that is open
    property string _key: ""            // which list this is a picture of

    function _ask(request) {
        if (_waits) return false;
        if (!_ready) {
            _refused = _keeper.away;
            return false;
        }
        _refused = "";
        _waits = true;
        _keeper.ask(notes, request);
        return true;
    }
    // That it does not wait any more comes last: a page goes on with that
    function _answer(refused, error) {
        if (!_waits) return;
        _error = error;
        _refused = refused;
        if (refused !== "" && _writing && _draftId && !note(_draftId)) _orphan("");
        _waits = false;
    }
    on_ReadyChanged: if (!_ready && _waits)
        _answer(qsTr("The connection broke. If the note is not there when it is back, try again."), "")

    function _take(key, list) {
        if (key !== _key) _drop();
        _key = key;
        const before = _draftId ? note(_draftId) : null;
        _list = list.map(_read).filter(n => n);
        if (_writing && before) {
            const now = note(_draftId);
            if (now && now.written === before.written) _follow(before, now);
            else _orphan("");
        }
        changed();
    }
    function _put(one) {
        const now = _read(one);
        if (!now) return;
        const before = note(now.id);
        _list = before ? _list.map(n => n.id === now.id ? now : n) : _list.concat(now);
        if (_writing && before && _draftId === now.id) _follow(before, now);
        changed();
    }
    function _lose(id, by) {
        _list = _list.filter(n => n.id !== id);
        if (_writing && _draftId === id) _orphan(by);
        changed();
    }
    function _clear(by) {
        _list = [];
        if (_writing && _draftId) _orphan(by);
        changed();
    }
    // Not while this person waits: it may be their own doing, and _answer() tells
    function _follow(before, now) {
        if (_waits || now.text === before.text) return;
        if (_draftText === before.text) _draftText = now.text;
        else _meanwhile = now.changedBy === "" ? qsTr("Changed meanwhile. Saving yours takes its place.")
                 : qsTr("Changed meanwhile by %1. Saving yours takes its place.").arg(now.changedBy);
    }
    // What was typed is not lost with the note
    function _orphan(by) {
        if (_waits && _refused === "") return;
        _draftId = 0;
        _meanwhile = by === "" ? qsTr("This note was deleted meanwhile. You can leave it here again.")
                               : qsTr("Deleted meanwhile by %1. You can leave it here again.").arg(by);
    }
    // Who wrote a note, to be read
    function _who(n) {
        if (!n) return "";
        if (n.changedBy === "" || n.changedBy === n.by) return n.by;
        return (n.by === "" ? "" : n.by + ", ") + qsTr("changed by %1").arg(n.changedBy);
    }

    on_KeeperChanged: {
        _waits = false;
        _refused = "";
        _key = "";
    }

    // ---------------------------------------------------------------- the files

    property var _list: []
    property int _lastId: 0
    property string _error: ""
    // Whether the file may be written over: not when it could be neither read
    // nor copied aside
    property bool _mayWrite: true
    property bool _complete: false
    readonly property NoteFile _files: NoteFile {}

    function _copy(v) { return Qt.vector3d(v.x, v.y, v.z); }
    function _tidy(text) { return String(text === undefined || text === null ? "" : text).trim(); }

    function _set(list) {
        _list = list;
        _save();
        changed();
    }

    function _save() {
        const written = _list.map(_plain);
        // A place on one line, not on five. A text never matches: a line break in
        // one is written as \n.
        const text = JSON.stringify({ format: 1, scene: scene, notes: written }, null, 2)
            .replace(/\[\n\s+(-?[\d.e+-]+),\s+(-?[\d.e+-]+),\s+(-?[\d.e+-]+)\s+\]/g, "[$1, $2, $3]") + "\n";
        const kept = _mayWrite && _files.write(file, text);
        _error = kept ? "" : qsTr("The notes cannot be stored. What changes now is gone when the app ends.");
        if (!kept) console.warn("SceneNotes: cannot write " + file);
    }

    // A note as the file has it, and as it goes to others
    function _plain(n) {
        const rounded = (v) => [v.x, v.y, v.z].map(k => Math.round(k * 1000) / 1000 + 0);
        const out = { id: n.id, text: n.text, position: rounded(n.position),
                      normal: rounded(n.normal), object: n.object, written: n.written };
        if (n.by !== "") out.by = n.by;
        if (n.changedBy !== "") out.changedBy = n.changedBy;
        return out;
    }
    // And back; null for what is none
    function _read(n) {
        const place = (a) => a && a.length === 3 && [a[0], a[1], a[2]].every(k => Number.isFinite(k))
                             ? Qt.vector3d(a[0], a[1], a[2]) : null;
        const words = (t) => typeof t === "string" ? t : "";
        const position = n ? place(n.position) : null;
        if (!position || typeof n.text !== "string" || !Number.isInteger(n.id) || n.id < 1) return null;
        return { id: n.id, text: n.text, position: position,
                 normal: place(n.normal) || Qt.vector3d(0, 1, 0), object: words(n.object),
                 written: words(n.written), by: words(n.by), changedBy: words(n.changedBy) };
    }

    function _load() {
        _drop();
        _lastId = 0;
        _error = "";
        _mayWrite = true;
        let list = [];
        if (file !== "") {
            const found = _files.read(file);
            if (found.exists) {
                const all = found.ok ? _parse(found.text) : { whole: false, list: [] };
                list = all.list;
                if (!all.whole) {
                    const aside = _files.setAside(file);
                    _mayWrite = aside !== "";
                    if (!_mayWrite) _error = qsTr("The stored notes cannot be read.");
                    // Never what is in it: that is the person's
                    console.warn("SceneNotes: cannot read all of " + file
                                 + (aside ? ", kept as " + aside : ""));
                }
            }
        }
        _list = list;
        // A number is not given twice: in a session (#747) somebody may still
        // mean the note that had it
        _lastId = list.reduce((most, n) => Math.max(most, n.id), 0);
        changed();
    }

    // What can be understood of a file, and whether that is all of it
    function _parse(text) {
        let stored = null;
        try { stored = JSON.parse(text); } catch (e) {}
        if (!stored || !Array.isArray(stored.notes)) return { whole: false, list: [] };
        const list = [], ids = {};
        for (const one of stored.notes) {
            const n = _read(one);
            if (!n || ids[n.id]) continue;
            ids[n.id] = true;
            list.push(n);
        }
        return { whole: stored.format === 1 && list.length === stored.notes.length, list: list };
    }

    onFileChanged: if (_complete) _load()
    Component.onCompleted: {
        _complete = true;
        if (scene !== "") _load();
    }
}
