// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Stands in for Clayground.Xr's XrStage in tst_xrmode: a headset that always
// answers and writes down what the loader asks of it.

import QtQuick

QtObject {
    property var calls: []
    readonly property QtObject runtimeInfo: QtObject { property string runtimeName: "stand-in" }

    readonly property QtObject notes: QtObject { property string scene: "" }

    signal arrived()
    signal sessionEnded()
    signal initializeFailed(string errorString)

    function works() { return true; }
    function takeOver(view, start) {
        calls.push((start ? "start " : "stay ") + view.objectName);
        if (start) arrived();
    }
    function letGo() { calls.push("let go"); }
    function place() { return "0 0 0"; }
}
