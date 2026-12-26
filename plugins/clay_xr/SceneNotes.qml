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
    readonly property string file: scene === "" ? "" : _files.path(folder || _files.folder(), scene)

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
    function add(position, text, normal, object) {
        text = _tidy(text);
        if (scene === "" || text === "") return 0;
        const up = normal && normal.length() > 0 ? normal.normalized() : Qt.vector3d(0, 1, 0);
        const id = _list.reduce((most, n) => Math.max(most, n.id), _lastId) + 1;
        _lastId = id;
        _set(_list.concat({ id: id, text: text, position: _copy(position), normal: _copy(up),
                            object: object || "", written: new Date().toISOString() }));
        return id;
    }

    /*!
        \qmlmethod var SceneNotes::note(int id)
        \brief The note as an object with \c id, \c text, \c position,
        \c normal, \c object and \c written, or null.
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
    function change(id, text) {
        text = _tidy(text);
        if (text === "" || !note(id)) return false;
        _set(_list.map(n => n.id === id ? Object.assign({}, n, { text: text }) : n));
        return true;
    }

    /*!
        \qmlmethod bool SceneNotes::remove(int id)
        \brief Deletes one note.
    */
    function remove(id) {
        if (!note(id)) return false;
        _set(_list.filter(n => n.id !== id));
        return true;
    }

    /*!
        \qmlmethod void SceneNotes::removeAll()
        \brief Deletes all notes of this scene, without a question.
    */
    function removeAll() { if (count > 0) _set([]); }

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
        _writing = true;
    }
    function _open(id) {
        const n = note(id);
        if (!active || !n) return;
        _draftId = n.id;
        _draftText = n.text;
        _draftPosition = n.position;
        _draftNormal = n.normal;
        _draftObject = n.object;
        _writing = true;
    }
    // The page stays until _drop(): it is still handling its click
    function _keep() {
        if (!_writing || _tidy(_draftText) === "") return;
        if (_draftId) change(_draftId, _draftText);
        else _draftId = add(_draftPosition, _draftText, _draftNormal, _draftObject);
    }
    function _drop() { _writing = false; }

    onActiveChanged: if (!active) _drop()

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
        const rounded = (v) => [v.x, v.y, v.z].map(k => Math.round(k * 1000) / 1000 + 0);
        const written = _list.map(n => ({ id: n.id, text: n.text, position: rounded(n.position),
            normal: rounded(n.normal), object: n.object, written: n.written }));
        // A place on one line, not on five. A text never matches: a line break in
        // one is written as \n.
        const text = JSON.stringify({ format: 1, scene: scene, notes: written }, null, 2)
            .replace(/\[\n\s+(-?[\d.e+-]+),\s+(-?[\d.e+-]+),\s+(-?[\d.e+-]+)\s+\]/g, "[$1, $2, $3]") + "\n";
        const kept = _mayWrite && _files.write(file, text);
        _error = kept ? "" : qsTr("The notes cannot be stored. What changes now is gone when the app ends.");
        if (!kept) console.warn("SceneNotes: cannot write " + file);
    }

    function _load() {
        _drop();
        _lastId = 0;
        _error = "";
        _mayWrite = true;
        let list = [];
        if (scene !== "") {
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
        changed();
    }

    // What can be understood of a file, and whether that is all of it
    function _parse(text) {
        let stored = null;
        try { stored = JSON.parse(text); } catch (e) {}
        if (!stored || !Array.isArray(stored.notes)) return { whole: false, list: [] };
        const place = (a) => Array.isArray(a) && a.length === 3 && a.every(k => Number.isFinite(k))
                             ? Qt.vector3d(a[0], a[1], a[2]) : null;
        const list = [], ids = {};
        for (const n of stored.notes) {
            const position = n ? place(n.position) : null;
            if (!position || typeof n.text !== "string" || !Number.isInteger(n.id) || n.id < 1 || ids[n.id])
                continue;
            ids[n.id] = true;
            list.push({ id: n.id, text: n.text, position: position,
                        normal: place(n.normal) || Qt.vector3d(0, 1, 0),
                        object: typeof n.object === "string" ? n.object : "",
                        written: typeof n.written === "string" ? n.written : "" });
        }
        return { whole: stored.format === 1 && list.length === stored.notes.length, list: list };
    }

    onFileChanged: if (_complete) _load()
    Component.onCompleted: {
        _complete = true;
        if (scene !== "") _load();
    }
}
