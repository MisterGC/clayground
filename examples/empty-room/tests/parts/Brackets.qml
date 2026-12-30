// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import "../../kit"

// Without its round brackets QML reads { layers: [...] } as code whose value is
// the list
Node {
    Sound3D { on: true; recipe: { layers: [{ source: "sine", freq: 300, length: 600 }] } }
}
