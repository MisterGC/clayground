// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671), question 9: a scene the probe loads from a URL
// (--url http://<mac>:8671/Remote.qml). It imports Clayground.Canvas3D,
// which is compiled into the app, and uses RemoteBlock.qml beside it, which
// has to come over the network too (an http directory needs its qmldir).

import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    id: scene
    property var rig
    property string status: "remote loaded from " + Qt.resolvedUrl(".")
    RemoteBlock { position: Qt.vector3d(-40, 100, -200); color: "#5fb38a" }
    RemoteBlock { position: Qt.vector3d(40, 100, -200); color: "#d8705a" }
    LabelBatch3D {
        viewportSize: Qt.vector2d(1512, 1680)
        Component.onCompleted: setLabels([{ position: Qt.vector3d(0, 170, -200),
                                            text: "LOADED OVER HTTP", color: "#00d9ff", size: 22 }])
    }
}
