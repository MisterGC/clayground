// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick

/*!
    \internal
    The page XrScene shows for a note (#735): its text, phrases to pick, a
    keyboard for the controller's ray, and the buttons to keep or delete it.
    Ordinary Qt Quick content of 900 x 760 pixels.

    The keyboard is part of the page because Qt has none that shows in a headset,
    and needs neither a service nor a permission.
*/
Rectangle {
    id: panel

    required property SceneNotes notes

    // The person is finished with the page. What they decided is done by then.
    signal done()

    width: 900
    height: 760
    radius: 18
    color: "#1c2333"
    border { color: "#53617e"; width: 2 }

    // Nothing behind the page is for the pointer
    MouseArea { anchors.fill: parent }

    property bool _shift: false
    property bool _signs: false
    property bool _asksAll: false       // the question before all of them go
    property bool _tells: false         // that nothing was stored
    readonly property bool _empty: notes._draftText.trim() === ""
    // Nothing but a phrase so far, so another one takes its place
    readonly property bool _onlyPhrase: notes.phrases.indexOf(notes._draftText.trim()) >= 0

    // Not SS for the last of the German ones
    function _capital(letters) { return letters === "\u00df" ? letters : letters.toUpperCase(); }
    function _type(letters) {
        const all = field.text, at = field.cursorPosition;
        const more = _shift ? _capital(letters) : letters;
        _shift = false;
        if (all.length + more.length > notes._mostLetters) return;
        notes._draftText = all.slice(0, at) + more + all.slice(at);
        field.cursorPosition = at + more.length;
    }
    function _erase() {
        const all = field.text, at = field.cursorPosition;
        if (at === 0) return;
        // A letter outside the first 65536 is two of a string
        const code = all.charCodeAt(at - 1);
        const units = code >= 0xdc00 && code <= 0xdfff && at > 1 ? 2 : 1;
        notes._draftText = all.slice(0, at - units) + all.slice(at);
        field.cursorPosition = at - units;
    }
    // As the only text it is the whole note, and one pull is enough; a wrong
    // one is mended as quickly. In a longer text it is typed.
    function _pick(phrase) {
        if (_empty || _onlyPhrase) {
            notes._draftText = phrase;
            _finish();
            return;
        }
        _shift = false;
        const before = field.text.slice(0, field.cursorPosition);
        _type((before === "" || /\s$/.test(before) ? "" : " ") + phrase);
    }
    function _finish() {
        notes._keep();
        _end();
    }
    // Something was decided. Whoever is in the headset sees no log, so a page
    // whose change was not stored stays and says so. In a session (#747) somebody
    // else does it: the page goes on once they have said what became of it, and
    // one that was refused stays as it is.
    property bool _ends: false
    Connections {
        target: panel.notes
        function on_WaitsChanged() { if (panel._ends && !panel.notes._waits) panel._end(); }
    }
    readonly property bool _shared: notes._keeper !== null
    readonly property bool _free: notes._ready && !notes._waits
    function _end() {
        _ends = notes._waits;
        if (_ends) return;
        _asksAll = false;
        if (notes._refused !== "") return;
        if (notes.error === "") done();
        else _tells = true;
    }

    // In German the keyboard has y and z the German way: in the language the app
    // was given, else in the system's. The umlauts are on both.
    property bool german: (Qt.uiLanguage || Qt.locale().name).startsWith("de")
    readonly property var _rows: _signs
        ? ["1234567890\u00b0", "-+/:;()&%=\u20ac", ".,?!'\"@#"]
        : german ? ["qwertzuiop\u00fc", "asdfghjkl\u00f6\u00e4", "yxcvbnm\u00df"]
                 : ["qwertyuiop\u00fc", "asdfghjkl\u00f6\u00e4", "zxcvbnm\u00df"]

    component Label: Text {
        color: "#dfe6f3"
        font.pixelSize: 24
        verticalAlignment: Text.AlignVCenter
        textFormat: Text.PlainText
    }
    component Button: Rectangle {
        id: button
        property alias text: caption.text
        property bool usable: true
        property color fill: "#2a3449"
        property alias pressed: area.pressed
        signal picked()
        width: 72; height: 66
        radius: 10
        opacity: usable ? 1 : 0.35
        color: area.pressed ? "#c9d8f5" : area.containsMouse ? Qt.lighter(fill, 1.5) : fill
        border { color: area.containsMouse ? "#c9d8f5" : "transparent"; width: 2 }
        Label {
            id: caption
            anchors { fill: parent; leftMargin: 6; rightMargin: 6 }
            horizontalAlignment: Text.AlignHCenter
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 14
            color: area.pressed ? "#1c2333" : "white"
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            enabled: button.usable
            onClicked: button.picked()
        }
    }
    // A letter comes with the pull and not when it is let go: a hand moves a
    // little in between, and the letter would be lost
    component Key: Button {
        id: key
        signal typed()
        height: 62
        onPressedChanged: if (pressed) typed()
    }

    Label {
        x: 30; y: 18; height: 44
        text: panel.notes._draftId ? qsTr("Note") : qsTr("New note")
        font { pixelSize: 32; bold: true }
    }
    Label {
        objectName: "about"
        x: 200; y: 18; width: panel.width - 230; height: 44
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideRight
        font.pixelSize: 22
        color: "#aebbd3"
        text: {
            const who = panel.notes._draftId ? panel.notes._who(panel.notes.note(panel.notes._draftId)) : "";
            const thing = panel.notes._draftObject;
            return who + (who !== "" && thing !== "" ? " \u00b7 " : "")
                 + (thing === "" ? "" : qsTr("about %1").arg(thing));
        }
    }

    Rectangle {
        x: 30; y: 70
        width: panel.width - 60; height: 134
        radius: 10
        color: "#0f1420"
        border { color: "#53617e"; width: 2 }
        clip: true
        TextEdit {
            id: field
            objectName: "text"
            x: 14; width: parent.width - 28
            // The line that is written stays in sight
            y: Math.min(8, parent.height - 8 - cursorRectangle.y - cursorRectangle.height)
            text: panel.notes._draftText
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            // Changed by the keys below only: no focus, so that Android brings
            // no keyboard of its own up where nobody sees it
            readOnly: true
            activeFocusOnPress: false
            color: "white"
            font.pixelSize: 28
            Component.onCompleted: cursorPosition = length
            // Qt draws its own only with the focus
            Rectangle {
                objectName: "caret"
                x: field.cursorRectangle.x; y: field.cursorRectangle.y
                width: 3; height: field.cursorRectangle.height
                color: panel.notes.color
            }
        }
        Label {
            x: 14; y: 8
            visible: field.text === ""
            font.pixelSize: 28
            color: "#6b7894"
            text: qsTr("Pick a phrase, or type")
        }
        MouseArea {
            anchors.fill: parent
            onPressed: (mouse) => { field.cursorPosition = field.positionAt(mouse.x - field.x, mouse.y - field.y); }
        }
    }

    // ---------------------------------------- phrases and keys

    Item {
        id: keys
        x: 30; y: 216
        width: panel.width - 60
        height: 396
        visible: !panel._asksAll && !panel._tells

        Row {
            id: phraseRow
            spacing: 8
            Repeater {
                model: panel.notes.phrases
                Button {
                    required property string modelData
                    objectName: "phrase:" + modelData
                    width: (keys.width + phraseRow.spacing) / panel.notes.phrases.length - phraseRow.spacing
                    height: 58
                    fill: "#3b4a2a"
                    text: modelData
                    onPicked: panel._pick(modelData)
                }
            }
        }
        Column {
            y: 72
            spacing: 6
            Repeater {
                model: 3
                Row {
                    id: row
                    required property int index
                    // The last row has a wide key on either side
                    readonly property string letters: panel._rows[index]
                    readonly property bool last: index === 2
                    readonly property real keyWidth: (keys.width - 10 * 6) / 11
                    spacing: 6
                    Key {
                        objectName: "shift"
                        visible: row.last
                        width: row.keyWidth * 1.5 + 3
                        fill: panel._shift ? "#3d7bd9" : "#39445c"
                        text: "\u21e7"
                        onTyped: panel._shift = !panel._shift
                    }
                    Repeater {
                        model: row.letters.length
                        Key {
                            required property int index
                            readonly property string letter: row.letters.charAt(index)
                            objectName: "key:" + letter
                            width: row.keyWidth
                            text: panel._shift ? panel._capital(letter) : letter
                            onTyped: panel._type(letter)
                        }
                    }
                    Key {
                        id: eraser
                        objectName: "erase"
                        visible: row.last
                        width: row.keyWidth * 1.5 + 3
                        fill: "#39445c"
                        text: "\u232b"
                        onTyped: panel._erase()
                        Timer {
                            interval: 70; repeat: true
                            running: eraser.pressed && held.done
                            onTriggered: panel._erase()
                        }
                        Timer {
                            id: held
                            property bool done: false
                            interval: 450
                            running: eraser.pressed
                            onTriggered: done = true
                            onRunningChanged: if (running) done = false
                        }
                    }
                }
            }
            Row {
                spacing: 6
                Key {
                    objectName: "signs"
                    width: 140
                    fill: "#39445c"
                    text: panel._signs ? "abc" : "123 ?"
                    onTyped: panel._signs = !panel._signs
                }
                Key {
                    objectName: "key: "
                    width: keys.width - 146
                    text: qsTr("space")
                    onTyped: panel._type(" ")
                }
            }
        }
    }

    // ---------------------------------------- the question before all go

    Item {
        anchors.fill: keys
        visible: panel._asksAll
        Label {
            y: 40; width: parent.width; height: 100
            objectName: "question"
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font { pixelSize: 32; bold: true }
            text: (panel.notes.count === 1 ? qsTr("Delete the only note of this scene")
                                           : qsTr("Delete all %1 notes of this scene").arg(panel.notes.count))
                  + (panel._shared ? qsTr(" for everybody?") : "?")
        }
        Label {
            y: 140; width: parent.width; height: 40
            horizontalAlignment: Text.AlignHCenter
            color: "#aebbd3"
            text: panel._shared ? qsTr("They go for all of you, whoever left them.")
                  : panel.notes.count === 1 ? qsTr("It cannot be brought back.")
                                          : qsTr("They cannot be brought back.")
        }
        Button {
            objectName: "keepAll"
            x: parent.width - width; y: parent.height - height
            width: 330
            fill: "#3d7bd9"
            text: panel.notes.count === 1 ? qsTr("Keep it") : qsTr("Keep them")
            onPicked: panel._asksAll = false
        }
        Button {
            objectName: "removeAll"
            y: 210
            width: 330
            fill: "#8c2f2f"
            usable: panel._free
            text: panel.notes.count === 1 ? qsTr("Delete it") : qsTr("Delete all %1").arg(panel.notes.count)
            onPicked: {
                panel.notes.removeAll();
                panel._end();
            }
        }
    }

    // ---------------------------------------- nothing was stored

    Item {
        anchors.fill: keys
        visible: panel._tells
        Label {
            objectName: "failed"
            y: 60; width: parent.width; height: 120
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font { pixelSize: 32; bold: true }
            color: "#ff9a8a"
            text: panel.notes.error
        }
        Button {
            objectName: "close"
            x: (parent.width - width) / 2; y: 230
            width: 330
            fill: "#3d7bd9"
            text: qsTr("Close")
            onPicked: panel.done()
        }
    }

    // ---------------------------------------- what becomes of it

    Row {
        x: 30; y: 624
        spacing: 10
        visible: !panel._asksAll && !panel._tells
        Button {
            objectName: "keep"
            width: 270
            fill: "#3d7bd9"
            usable: !panel._empty && panel._free
            text: panel.notes._draftId ? qsTr("Save") : qsTr("Leave it here")
            onPicked: panel._finish()
        }
        Button {
            objectName: "cancel"
            width: 270
            text: qsTr("Cancel")
            onPicked: panel.done()
        }
        Button {
            objectName: "remove"
            visible: panel.notes._draftId > 0
            usable: panel._free
            width: 280
            fill: "#8c2f2f"
            text: qsTr("Delete this note")
            onPicked: {
                panel.notes.remove(panel.notes._draftId);
                panel._end();
            }
        }
    }
    Label {
        objectName: "state"
        x: 30; y: 704
        width: panel.width - 260; height: 42
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 14
        font.pixelSize: 20
        color: panel.notes.error !== "" || panel.notes._refused !== "" ? "#ff9a8a"
               : _aside !== "" ? "#ffcc80" : "#aebbd3"
        // What the person did not do and should know of
        readonly property string _aside: !panel.notes._ready ? panel.notes._keeper.away : panel.notes._meanwhile
        text: panel.notes._refused !== "" ? panel.notes._refused
              : panel.notes.error !== "" ? panel.notes.error
              : _aside !== "" ? _aside
              : panel.notes.count === 0 ? qsTr("No notes in this scene yet")
              : panel.notes.count === 1 ? qsTr("1 note in this scene")
              : qsTr("%1 notes in this scene").arg(panel.notes.count)
    }
    // Small, and away from everything else that is pulled at
    Button {
        objectName: "askAll"
        visible: panel.notes.count > 0 && panel._free && !panel._asksAll && !panel._tells
        anchors { right: parent.right; rightMargin: 30 }
        y: 704
        width: 170; height: 42
        text: qsTr("Delete all \u2026")
        onPicked: panel._asksAll = true
    }
}
