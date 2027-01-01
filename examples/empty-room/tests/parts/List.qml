// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import "../../kit"

Node {
    Sound3D { on: true; recipe: [{ source: "sine", freq: 300, length: 600 }] }
}
