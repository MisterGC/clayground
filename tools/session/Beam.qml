// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The beam of somebody who points (#746), drawn as the laser pointer of a
// headset is: from their hand, or the screen they look out of, to the place
// they said it ends at, with a dot when it meets something there.

import QtQuick
import QtQuick3D
import "poses.js" as Poses

HandRay {
    id: beam

    // As poses.js has it; null for nobody
    property var body: null
    // The colour it is seen in, that of the person
    property color tint: "#ff3020"
    // XrScene.encodesColors, and false in a window
    property bool encodes: false

    readonly property var _pointer: body && body.pointer ? body.pointer : null
    readonly property vector3d _start: _pointer ? Poses.beamStart(body) : Qt.vector3d(0, 0, 0)
    readonly property var _way: _pointer ? Poses.toward(_start, _pointer.end) : null

    // Qt makes a colour linear before its shader gets it. Where the hardware does
    // not turn it back, as in a window and on a Quest, it would be a darker one
    // than the person's.
    color: encodes ? tint : Qt.rgba(_shown(tint.r), _shown(tint.g), _shown(tint.b), 1)
    function _shown(v) { return v <= 0.0031308 ? 12.92 * v : 1.055 * Math.pow(v, 1 / 2.4) - 0.055; }

    laser: true
    on: _pointer !== null
    meets: _pointer !== null && _pointer.meets
    reach: _way ? _way.length : 0
    from: Node {
        position: beam._start
        rotation: beam._way ? beam._way.q : Qt.quaternion(1, 0, 0, 0)
    }
}
