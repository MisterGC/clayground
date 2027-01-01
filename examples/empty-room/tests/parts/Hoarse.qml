// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import "../../kit"

Node {
    property alias voice: voice
    Sound3D {
        id: voice
        property string field: "lenght"
        on: true
        recipe: ({ layers: [{ source: "sine", freq: 300, [field]: 600 }] })
    }
}
