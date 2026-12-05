// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A static sensor of the world reload sandboxes (#648). `inside` is the
// bookkeeping of which crates touch it, and goes on during a restore: those
// contacts are real in the new scene. `hits` stands for an effect - damage,
// a score - and is skipped while Clayground.restoring is true, so the
// contacts that begin again after a reload do not count twice.

import QtQuick
import Box2D
import Clayground.Common
import Clayground.Physics

RectBoxBody {
    id: sensor
    bodyType: Body.Static
    sensor: true
    color: "#3044aa66"

    property int inside: 0
    property int hits: 0
    // contacts that began while a restore was under way
    property int skipped: 0

    function _counts(other) {
        const t = other.getBody().target;
        return !!t && !!t.objectName && t.bodyType === Body.Dynamic;
    }

    Connections {
        target: sensor.fixture
        function onBeginContact(other) {
            if (!sensor._counts(other)) return;
            ++sensor.inside;
            if (Clayground.restoring) ++sensor.skipped;
            else ++sensor.hits;
        }
        function onEndContact(other) {
            if (sensor._counts(other)) --sensor.inside;
        }
    }
}
