// (c) Clayground Contributors - MIT License, see "LICENSE" file

// Joins the first room that is found, once, for a start with --join: who
// leaves it has left

import QtQuick

QtObject {
    id: auto
    required property Meeting meeting
    property bool active: false
    property bool _done: false

    onActiveChanged: _try()
    // A room can be found while the window is still being made, before the
    // connection below stands
    Component.onCompleted: _try()
    property Connections _found: Connections {
        target: auto.meeting.rooms
        function onFoundChanged() { auto._try(); }
    }
    function _try() {
        const found = meeting.rooms.found;
        if (_done || !active || meeting.stage !== "alone" || found.length === 0) return;
        _done = true;
        meeting.join(found[0].code);
    }
}
