// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

/*!
    \internal
    What the laser pointer of XrScene points at, in words beside the dot (#856):
    the name of a part of a CAD file, and below it what it belongs to. As large
    for the eye from everywhere, and always turned to it.

    It knows nothing about VR, so a test runs it in a window.
*/
Node {
    id: sign

    // The part, as SceneHub has it, or null; where the dot is, and the eye
    property var part: null
    property vector3d at
    property Node eye: null

    // A file says the names, and any length of them
    function _fit(text) {
        const plain = String(text === undefined ? "" : text).replace(/[\u0000-\u001f\u007f]+/g, " ").trim();
        return plain.length > 60 ? plain.slice(0, 59) + "\u2026" : plain;
    }
    readonly property string title: part ? _fit(part.name) : ""
    readonly property string below: {
        if (!part) return "";
        const out = [], tags = part.attributes || {};
        // What it is numbered by first, when there is such a thing
        const first = tag => /tag|name|num/i.test(tag) ? 0 : 1;
        for (const tag of Object.keys(tags).sort((a, b) => first(a) - first(b)))
            if (tags[tag] && out.length < 2) out.push(_fit(tags[tag]));
        if (part.within && part.within.length > 0) out.push(qsTr("in %1").arg(_fit(part.within[0])));
        if (part.complete === false) out.push(qsTr("not complete"));
        return out.join("  \u00b7  ");
    }

    visible: title !== "" && eye !== null

    // A little towards the eye, so that what it names does not cover it, and
    // above the dot
    function _place() {
        const from = eye.scenePosition, way = at.minus(from), far = way.length();
        if (!(far > 0)) return;
        const size = far * 0.9;
        position = from.plus(way.times(0.9)).plus(eye.up.times(size * 0.035));
        rotation = eye.sceneRotation;
        // The letters of the name are 1.5 degrees high
        const k = size * 0.026 / 44;
        scale = Qt.vector3d(k, k, k);
    }
    FrameAnimation { running: sign.visible; onTriggered: sign._place() }
    onVisibleChanged: if (visible) _place()

    Rectangle {
        objectName: "partSign"
        x: -width / 2
        y: -height
        width: Math.max(name.implicitWidth, more.implicitWidth) + 36
        height: name.implicitHeight + (more.visible ? more.implicitHeight + 4 : 0) + 20
        radius: 10
        color: "#e0161b26"
        Text {
            id: name
            anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 10 }
            text: sign.title
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: 44
        }
        Text {
            id: more
            anchors { horizontalCenter: parent.horizontalCenter; top: name.bottom; topMargin: 4 }
            visible: text !== ""
            text: sign.below
            textFormat: Text.PlainText
            color: "#c3cad6"
            font.pixelSize: 28
        }
    }
}
