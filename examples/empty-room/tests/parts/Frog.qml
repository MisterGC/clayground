// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import "../../kit"

Node {
    property alias hum: hum
    property alias croak: croak
    property alias button: button
    Sound3D {
        id: hum
        on: true
        recipe: ({ layers: [{ source: "sine", freq: 300, length: 600, envelope: { attack: 100, release: 100 } }] })
    }
    Sound3D {
        id: croak
        recipe: ({ layers: [{ source: "square", freq: 200, length: 300 }] })
    }
    PushButton { id: button; onClicked: croak.play() }
}
