// (c) Clayground Contributors - MIT License, see "LICENSE" file
// @brief Endless seed-deterministic synthwave city, streamed as you fly
// @tags 3D, Procedural, Streaming, Instancing, Showcase
// @category Showcases

import QtQuick
import Clayground.Common

Item {
    id: root
    anchors.fill: parent

    // Tweak these to explore the generator. The same globalSeed always yields
    // the identical city, and roads stay seamless across every tile border.
    property int globalSeed: 42
    property real tileSize: 200
    property int streamRadius: 2

    CityView3D {
        id: cityView
        anchors.fill: parent
        globalSeed: root.globalSeed
        tileSize: root.tileSize
        streamRadius: root.streamRadius
    }

    // Surfaces streaming/city state to the Clayground inspector (snapshot/flag).
    function flagInfo() {
        return {
            seed: root.globalSeed,
            tileSize: root.tileSize,
            tile: { x: cityView.currentTileX, z: cityView.currentTileZ },
            loadedTiles: cityView.loadedCount,
            buildings: cityView.buildingCount,
            labels: cityView.showLabels,
            links: cityView.showConnections,
            linkTags: cityView.linkTagCount,
            traffic: cityView.trafficStats()
        }
    }

    // What comes back after a dojo reload. Traffic is procedural and not
    // deterministic across a reload, so this keeps what the user set up: the
    // fly camera, as plain numbers so it also survives a restart, and the
    // prominent display toggles.
    SceneState {
        name: "camera"
        save: () => {
            const p = cityView.cameraPosition, r = cityView.cameraRotation
            return { position: [p.x, p.y, p.z], eulerRotation: [r.x, r.y, r.z] }
        }
        load: (s) => {
            cityView.cameraPosition = Qt.vector3d(s.position[0], s.position[1], s.position[2])
            cityView.cameraRotation = Qt.vector3d(s.eulerRotation[0], s.eulerRotation[1],
                                                  s.eulerRotation[2])
        }
    }
    SceneState {
        name: "toggles"
        target: cityView
        properties: ["overview", "showLanes", "showCars", "showConnections", "showLabels"]
    }
}
