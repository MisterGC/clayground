// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Stands in for Clayground.Xr's XrStage in tst_xrpicture: it holds the scene as
// the real one does, and the test draws it in a window of its own in place of the
// headset's. What AgentPictures asks of it has the names of the real one, which
// plugins/clay_xr/tests/tst_xrstage.qml holds to them.

import QtQuick
import QtQuick3D

Node {
    readonly property QtObject runtimeInfo: QtObject { property string runtimeName: "stand-in" }
    readonly property QtObject notes: QtObject { property string scene: "" }
    readonly property Node content: held
    // Sees less far than the camera of the sandbox
    readonly property Camera head: PerspectiveCamera { clipNear: 5; clipFar: 1000 }
    readonly property QtObject _still: QtObject { property Item canvas: null }
    property SceneEnvironment _sky: null

    signal arrived()
    signal sessionEnded()
    signal initializeFailed(string errorString)

    function works() { return true; }
    function takeOver(view, start) {
        letGo();
        const nodes = [];
        for (let i = 0; i < view.scene.children.length; ++i) nodes.push(view.scene.children[i]);
        view.camera = null;
        for (const node of nodes) node.parent = null;
        _sky = view.environment;
        view.environment = null;
        for (const node of nodes) node.parent = held;
        if (start) arrived();
    }
    function letGo() {
        _sky = null;
        const left = [];
        for (let i = 0; i < held.children.length; ++i) left.push(held.children[i]);
        for (const node of left) node.parent = null;
    }
    function place() { return "0 0 0"; }

    Node { id: held }
}
