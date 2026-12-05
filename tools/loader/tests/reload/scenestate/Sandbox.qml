// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Declared scene state sandbox (#647): the root has no viewState() and no
// applyViewState(); what survives a reload is declared part by part with
// SceneState, where it lives.
//
// - "player" lists four of the player's properties. `shown` is bound to the
//   health and is not listed: after a reload it follows the restored health.
// - "spawned" keeps the list of enemies the game created during play and
//   creates them again in its load. Each enemy declares its own part, named
//   after it, so an enemy created inside that load - or a moment later, for
//   one marked `later` - takes its own state as soon as it exists.
//
// run_scene_state_reload_test.py drives it through the loader's inspector.
// By hand: ./build/bin/claydojo --sbx tools/loader/tests/reload/scenestate/Sandbox.qml,
// click the arena a few times (each click spawns an enemy and costs the
// player health), save this file, and everything is still there.

import QtQuick
import Clayground.Common

Rectangle {
    id: root
    width: 640; height: 400
    color: "#1f2430"

    Item {
        id: player
        property int health: 100
        property string label: "fresh"
        property var inventory: []
        property real speed: 2
        // derived: never listed, comes from the code
        property int shown: health * 2
    }

    SceneState {
        name: "player"
        target: player
        properties: ["health", "label", "inventory", "speed"]
    }

    // the enemies the game created, in the order it created them
    property var spawned: []
    // true while the "spawned" part rebuilds: an enemy notes where it was made
    property bool _inLoad: false

    component Enemy: Rectangle {
        id: enemy
        property string kind: ""
        property int hp: 10
        property real px: 0
        property bool later: false
        property bool createdInLoad: false
        width: 24; height: 24; radius: 12
        x: 20 + px; y: 60 + 30 * root.spawned.indexOf(enemy)
        color: kind === "orc" ? "#5a9e4b" : kind === "bat" ? "#7a5aa0" : "#c0c0d0"

        SceneState {
            name: enemy.objectName
            target: enemy
            properties: ["hp", "px"]
        }
    }

    Component { id: enemyComponent; Enemy {} }

    SceneState {
        name: "spawned"
        save: () => root.spawned.map(e => ({ name: e.objectName, kind: e.kind, later: e.later }))
        load: (list) => {
            root._inLoad = true
            for (const rec of list) {
                if (root.findEnemy(rec.name)) continue
                if (rec.later) Qt.callLater(root.spawn, rec.name, rec.kind, true)
                else root.spawn(rec.name, rec.kind, false)
            }
            root._inLoad = false
        }
    }

    function findEnemy(name) {
        for (const e of spawned) if (e.objectName === name) return e
        return null
    }

    // What the game does when it spawns an enemy during play. The name goes
    // in as an initial property, so the enemy's part has it when it
    // registers.
    function spawn(name, kind, later) {
        if (findEnemy(name)) return findEnemy(name)
        const e = enemyComponent.createObject(root, {
            objectName: name, kind: kind, later: !!later,
            createdInLoad: _inLoad })
        spawned = spawned.concat([e])
        return e
    }

    // ---- what the test reads -------------------------------------------

    function probe() {
        const enemies = {}
        for (const e of spawned)
            enemies[e.objectName] = { kind: e.kind, hp: e.hp, px: e.px,
                                      createdInLoad: e.createdInLoad }
        return {
            player: { health: player.health, label: player.label,
                      inventory: player.inventory, speed: player.speed,
                      shown: player.shown },
            enemies: enemies,
            hasViewState: typeof viewState === "function"
                          || typeof applyViewState === "function"
        }
    }

    // ---- by hand ---------------------------------------------------------

    MouseArea {
        anchors.fill: parent
        onClicked: (mouse) => {
            const kinds = ["orc", "bat", "ghost"]
            const n = root.spawned.length
            const e = root.spawn("enemy-" + n, kinds[n % 3], false)
            e.px = mouse.x - 20
            player.health = Math.max(0, player.health - 7)
            player.label = "hit " + (n + 1) + " times"
        }
    }

    Column {
        x: 300; y: 20; spacing: 6
        Text { color: "white"; font.pixelSize: 18; text: "health " + player.health + "  (shown " + player.shown + ")" }
        Text { color: "white"; font.pixelSize: 18; text: player.label }
        Text { color: "#aab"; font.pixelSize: 14; text: root.spawned.length + " enemies - click to spawn one, save the file to reload" }
    }
}
