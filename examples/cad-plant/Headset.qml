// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The plant in a headset. Moving is XrScene's own: walk for real, left stick
// walks, right stick turns and teleports. A press of the grip gives that hand a
// laser pointer, which names the part it is on.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr

XrScene {
    id: scene

    property alias source: hall.source
    property alias hall: hall

    startPosition: Qt.vector3d(-900, 0, 2700)
    laser.on: true

    // What is measured moves past the head and not the other way round: nobody has
    // to wear the headset, and its own place does not matter
    Node {
        id: world
        Hall {
            id: hall
            viewportSize: Qt.vector2d(scene.eyePixelSize.width, scene.eyePixelSize.height)
        }
    }
    readonly property Node world: world

    onInitializeFailed: Qt.exit(1)
}
