// (c) Clayground Contributors - MIT License, see "LICENSE" file

// What is in it can be carried: it hangs at the end of the hand's ray, as far
// away as it was taken. For something that falls, put this in the
// DynamicRigidBody and name that in `body`.

import QtQuick
import QtQuick3D

Handle {
    id: carry

    property var body: null
    readonly property Node _what: body || carry
    property real _reach: 0
    property vector3d _off

    onTaken: (from, direction, at) => {
        _reach = at.minus(from).length();
        _off = _what.scenePosition.minus(at);
        if (!body) return;
        body.kinematicPosition = body.position;
        body.kinematicRotation = body.rotation;
        body.isKinematic = true;
    }
    onMoved: (from, direction) => {
        const to = from.plus(direction.times(_reach)).plus(_off);
        to.y = Math.max(0, to.y);
        const place = _what.parent ? _what.parent.mapPositionFromScene(to) : to;
        if (body) body.kinematicPosition = place;
        else position = place;
    }
    onLetGo: if (body) body.isKinematic = false
}
