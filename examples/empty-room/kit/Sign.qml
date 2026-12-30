// (c) Clayground Contributors - MIT License, see "LICENSE" file

// Words that face whoever looks, wherever they stand. The node's place is the
// middle of the text.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    id: sign

    property string text: ""
    property real size: 10              // height of the letters, in centimetres
    property color color: "white"

    LabelBatch3D {
        sizeMode: LabelBatch3D.World
        pill: true
        halo: false
        pillColor: "#d9303a48"
        labels: sign.text === "" ? [] : [{ text: sign.text, size: sign.size, color: sign.color,
                                           position: Qt.vector3d(0, 0, 0) }]
    }
}
