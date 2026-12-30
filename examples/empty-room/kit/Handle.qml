// (c) Clayground Contributors - MIT License, see "LICENSE" file

// What a hand can take hold of: the mouse in a window, the trigger in a headset.
// Put models with `pickable: true` in it, and react to its signals. PushButton,
// Toggle, Slide and Carry are made of it.

import QtQuick
import QtQuick3D

Node {
    id: handle

    property bool usable: true
    readonly property bool held: _held

    // The hand is a ray: from where, and which way. `at` is the place it took
    // hold of. All of it is in the scene, not in this node.
    signal taken(vector3d from, vector3d direction, vector3d at)
    signal moved(vector3d from, vector3d direction)
    signal letGo()

    // For Hands.qml
    readonly property bool isHandle: true
    property bool _held: false
    function _take(from, direction, at) { _held = true; taken(from, direction, at); }
    function _move(from, direction) { moved(from, direction); }
    function _letGo() { _held = false; letGo(); }
}
