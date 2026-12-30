// (c) Clayground Contributors - MIT License, see "LICENSE" file

// A knob on a rail for a number, along x. It stands on its place, its front is +z.

import QtQuick
import QtQuick3D

Handle {
    id: slide

    property real from: 0
    property real to: 1
    property real value: from
    property real step: 0               // 0 for any value in between
    property string text: ""
    property string unit: ""
    property int digits: 1              // of the number that is shown
    property real length: 60            // of the rail, in centimetres
    property color color: "#3d7bd9"

    readonly property real _share: to === from ? 0 : Math.max(0, Math.min(1, (value - from) / (to - from)))
    property real _off: 0

    // Where the hand's ray comes nearest to the rail
    function _along(start, direction) {
        const a = mapPositionFromScene(start), b = mapPositionFromScene(start.plus(direction));
        const d = b.minus(a), up = a.y - knob.y;
        const flat = d.y * d.y + d.z * d.z;
        if (flat < 1e-9) return knob.x;
        return a.x + d.x * Math.max(0, -(up * d.y + a.z * d.z) / flat);
    }
    onTaken: (from, direction) => { _off = knob.x - _along(from, direction); }
    onMoved: (start, direction) => {
        const share = Math.max(0, Math.min(1, (_along(start, direction) + _off) / length + 0.5));
        let next = from + share * (to - from);
        if (step > 0) next = from + Math.round((next - from) / step) * step;
        value = Math.max(Math.min(from, to), Math.min(Math.max(from, to), next));
    }

    Model {
        source: "#Cube"
        y: 3
        scale: Qt.vector3d(slide.length + 12, 6, 8).times(0.01)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#4a5563"; roughness: 0.7 }
    }
    Model {
        id: knob
        source: "#Sphere"
        x: (slide._share - 0.5) * slide.length
        y: 9
        scale: Qt.vector3d(0.1, 0.1, 0.1)
        pickable: true
        materials: PrincipledMaterial { baseColor: slide.held ? Qt.lighter(slide.color, 1.3) : slide.color; roughness: 0.4 }
    }
    Sign {
        y: 24; size: 6
        text: (slide.text + " " + slide.value.toFixed(slide.digits) + " " + slide.unit).trim()
    }
}
