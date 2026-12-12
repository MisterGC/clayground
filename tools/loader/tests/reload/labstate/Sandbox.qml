// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A lab scene that declares SceneState parts (#656). Its root has
// viewState() and applyViewState(), built on Lab.viewState() as every lab's
// is, so the loader hands the parts nothing itself: they come back through
// the lab's own view state - a "player" part of listed properties and a
// "camera" part with save and load - beside the lab's parameter and the
// root's own toggle.

import QtQuick
import Clayground.Common
import Clayground.Lab

Item {
    id: root
    width: 320; height: 120

    property bool showGrid: false

    Parameter { id: gain; name: "gain"; value: 1; from: 0; to: 10 }

    Item {
        id: player
        property int health: 100
        property string label: "fresh"
    }

    QtObject {
        id: camera
        property real x: 0
        property real y: 0
        property real zoom: 1
    }

    SceneState {
        name: "player"
        target: player
        properties: ["health", "label"]
    }

    SceneState {
        name: "camera"
        save: () => [camera.x, camera.y, camera.zoom]
        load: (s) => { camera.x = s[0]; camera.y = s[1]; camera.zoom = s[2] }
    }

    function viewState() {
        return Object.assign(Lab.viewState(), { showGrid: root.showGrid })
    }

    function applyViewState(s) {
        if (!s) return
        Lab.applyViewState(s)
        if (s.showGrid !== undefined) root.showGrid = s.showGrid
    }

    function probe() {
        return { health: player.health, label: player.label,
                 camera: [camera.x, camera.y, camera.zoom],
                 gain: Lab.p("gain"), showGrid: root.showGrid }
    }

    Text { anchors.centerIn: parent; text: "health " + player.health }
}
