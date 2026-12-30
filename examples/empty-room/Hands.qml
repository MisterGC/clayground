// (c) Clayground Contributors - MIT License, see "LICENSE" file

// Operates what is made to be operated, a Handle of the folder kit: by the
// trigger of either controller in a headset, and by the mouse in a window. Both
// are a ray, which takes hold of a handle, goes on moving and lets go.

import QtQuick

Item {
    id: hands

    property var cast: null
    property var headset: null

    // Whether somebody holds something with it: "mouse", "left" or "right"
    function holds(who) { return !!_held[who]; }

    // True when there was a handle where the ray ends
    function take(who, from, direction) {
        letGo(who);
        const met = cast ? cast(from, direction) : null;
        for (let node = met ? met.objectHit : null; node; node = node.parent) {
            if (node.isHandle !== true) continue;
            if (!node.usable || node.held) return false;
            _held[who] = node;
            node._take(from, direction, met.scenePosition);
            return true;
        }
        return false;
    }
    function move(who, from, direction) {
        if (_held[who]) _held[who]._move(from, direction);
    }
    function letGo(who) {
        const handle = _held[who];
        delete _held[who];
        if (handle) handle._letGo();
    }

    property var _held: ({})

    // ---------------------------------------------------- the controllers

    function _controller(hand) { return hand === "left" ? headset.leftHand : headset.rightHand; }
    Connections {
        target: hands.headset
        function onTriggerPressed(hand) {
            const from = hands._controller(hand);
            carrying.running = hands.take(hand, from.scenePosition, from.forward) || carrying.running;
        }
        function onTriggerReleased(hand) { hands.letGo(hand); }
    }
    FrameAnimation {
        id: carrying
        running: false
        onTriggered: {
            const busy = ["left", "right"].filter(hand => hands.holds(hand));
            for (const hand of busy) {
                const from = hands._controller(hand);
                hands.move(hand, from.scenePosition, from.forward);
            }
            if (busy.length === 0) running = false;
        }
    }
}
