// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The scene itself: a made-up plant of some 6,000 parts at its real size, on a
// floor, one unit a centimetre. It names no view and no camera, so Headset.qml
// shows it in a headset and Sandbox.qml in a window.

import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d
import Clayground.Canvas3D

Node {
    id: hall

    property alias source: drawing.source
    // The picture's size in pixels, for the width of the file's lines
    property alias viewportSize: cad.viewportSize
    readonly property alias drawing: drawing
    readonly property alias plant: cad
    readonly property alias floor: floor

    signal ready()

    // What is going on with the file, for whoever waits for it
    readonly property string state_: {
        switch (drawing.status) {
        case CadFile.Loading: return qsTr("Reading the plant: %1 %").arg(Math.round(drawing.progress * 100));
        case CadFile.Error: return drawing.errorString;
        case CadFile.Ready: return qsTr("%1 parts, %2 triangles").arg(drawing.partCount.toLocaleString(Qt.locale("en"), "f", 0))
                                                                .arg(drawing.triangleCount.toLocaleString(Qt.locale("en"), "f", 0));
        }
        return "";
    }

    // A part in words: its name, and its tag and where it belongs below it
    function describe(part) {
        if (!part) return ["", ""];
        const more = [];
        for (const tag in part.attributes) more.push(tag + " " + part.attributes[tag]);
        if (part.within.length > 0) more.push(qsTr("in %1").arg(part.within.join(", ")));
        more.push(qsTr("layer %1").arg(part.layer));
        if (!part.complete) more.push(qsTr("not complete"));
        return [part.name, more.join("  \u00b7  ")];
    }

    CadView3D {
        id: cad
        objectName: "plant"
        file: CadFile { id: drawing; source: "plant.dxf" }
        // The file counts in millimetres
        fileUnitsPerWorldUnit: 10
        y: 1
        onReady: hall.ready()
    }

    // 1 cm below the plant's lines, so that the two do not flicker
    Model {
        id: floor
        objectName: "floor"
        source: "#Rectangle"
        eulerRotation.x: -90
        scale: Qt.vector3d(160, 160, 1)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#39465c"; roughness: 1 }
    }

    // No shadows: they would draw every triangle of the plant a second time
    DirectionalLight { eulerRotation: Qt.vector3d(-50, 35, 0); brightness: 0.8 }
    DirectionalLight { eulerRotation: Qt.vector3d(-20, -140, 0); brightness: 0.35 }
    DirectionalLight { eulerRotation: Qt.vector3d(70, 0, 0); brightness: 0.2 }
}
