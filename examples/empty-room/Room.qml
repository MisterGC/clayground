// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The room itself: the floor without an end, the light, what falls, and the
// parts that parts.js names. One unit is a centimetre. It names no view and no
// camera, so a tool can show it in a headset as well as in a window.

import QtQuick
import QtQuick3D
import QtQuick3D.Physics
import "parts.js" as Parts

Node {
    id: room

    // ---------------------------------------------------- how it looks

    readonly property color sky: "#eef0f3"
    readonly property color ground: "#e4e7eb"
    readonly property color line: "#8f9aa8"
    // One line a metre, a centimetre and a half wide
    readonly property real spacing: 100
    readonly property real lineWidth: 1.5
    // How far off the last line is gone, and where the floor has become the sky
    readonly property real lineEnd: 4000
    readonly property real groundEnd: 6000

    // ---------------------------------------------------- what stands in it

    property var shown: Parts.shown
    // Another folder is for the test alone
    property url folder: Qt.resolvedUrl("parts/")

    // The parts that are there, by the names of their files
    readonly property var parts: _parts
    // Why the others are not: [{ name, reason }]
    readonly property var mistakes: _mistakes
    // Those that are there with a mistake in a sound, in the same way
    readonly property var silent: _silent

    // ---------------------------------------------------- whoever is in it

    // The headset view this is shown in, or null in a window. Looked up, as a
    // tool may move the room from one to the other; and by what it can do, so
    // that the room also works where Qt has no VR module.
    property var headset: null
    onParentChanged: {
        let node = parent;
        while (node && !(node.laser && node.triggerPressed)) node = node.parent;
        headset = node || null;
    }
    // The View3D it is shown in, for the rays of the mouse
    property var view: null
    readonly property alias hands: hands
    Hands {
        id: hands
        headset: room.headset
        cast: (from, direction) => {
            const shown = room.headset || room.view;
            return shown ? shown.rayPick(from, direction) : null;
        }
    }

    // Where the ears are of whoever is in it, for Sound3D: { at, turned } in the
    // scene, or null while nobody knows.
    function ears() {
        if (headset) {
            const walk = headset.locomotion;
            return headset.tracking ? { at: walk.headScenePosition(),
                                        turned: walk.origin.sceneRotation.times(headset.head.rotation) } : null;
        }
        const camera = view ? view.camera : null;
        return camera ? { at: camera.scenePosition, turned: camera.sceneRotation } : null;
    }

    // What is pointed at has the place in its name while that is the floor: a
    // name is all that an agent is told. `at` is the place or null, `stand`
    // where whoever points stands.
    function pointAtFloor(at, stand) {
        const text = p => "x " + Math.round(p.x) + ", z " + Math.round(p.z);
        floor.objectName = at ? "Floor at " + text(at) + ", asked from " + text(stand) : "Floor";
    }
    readonly property alias floor: floor
    Connections {
        target: room.headset ? room.headset.laser : null
        function onMoved() {
            const laser = room.headset.laser;
            room.pointAtFloor(laser.object === floor ? laser.position : null,
                              room.headset.locomotion.headScenePosition());
        }
    }

    // ---------------------------------------------------- physics

    readonly property alias physics: world
    PhysicsWorld {
        id: world
        scene: room
        // 9.81 m/s^2 in centimetres
        gravity: Qt.vector3d(0, -981, 0)
        typicalLength: 100
        typicalSpeed: 1000
        // More steps than a headset shows pictures
        minimumTimestep: 10
    }
    StaticRigidBody {
        eulerRotation.x: -90
        collisionShapes: PlaneShape {}
    }

    // ---------------------------------------------------- light and floor

    // The shadow map stays where it is while the head moves, see xr-room
    DirectionalLight {
        eulerRotation: Qt.vector3d(-60, -30, 0)
        brightness: 0.9
        ambientColor: "#59606a"
        castsShadow: true
        shadowFactor: 45
        shadowMapQuality: Light.ShadowMapQualityHigh
        shadowMapFar: 1500
        lockShadowmapTexels: true
        softShadowQuality: Light.PCF8
        pcfFactor: 3
    }
    DirectionalLight {
        eulerRotation: Qt.vector3d(-25, 140, 0)
        brightness: 0.25
    }

    // Two kilometres to each side: half an hour on foot
    Model {
        id: floor
        objectName: "Floor"
        source: "#Rectangle"
        eulerRotation.x: -90
        scale: Qt.vector3d(4000, 4000, 1)
        pickable: true
        castsShadows: false
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Shaded
            property color ground: room.ground
            property color line: room.line
            property color sky: room.sky
            property real spacing: room.spacing
            property real lineWidth: room.lineWidth
            property real lineEnd: room.lineEnd
            property real groundEnd: room.groundEnd
            vertexShader: "floor.vert"
            fragmentShader: "floor.frag"
        }
    }

    // ---------------------------------------------------- the parts

    property var _parts: ({})
    property var _mistakes: []
    Node { id: stand }

    // Each by itself: one that does not load leaves the others and the room
    Component.onCompleted: {
        const there = {}, wrong = [];
        for (const entry of shown) {
            const name = String(entry).replace(/^(\.\/)?parts\//, "").replace(/\.qml$/, "");
            if (there[name] || wrong.some(w => w.name === name)) continue;
            const file = Qt.createComponent(Qt.resolvedUrl(folder + name + ".qml"));
            const part = file.status === Component.Ready ? file.createObject(stand) : null;
            if (part && part instanceof Node) {
                if (part.objectName === "") part.objectName = _spoken(name);
                there[name] = part;
                continue;
            }
            const reason = part ? name + ".qml: its root has to be a Node"
                                : _readable(file.errorString()) || name + ".qml: it could not be made";
            if (part) part.destroy();
            console.warn("empty-room: " + name + " is left out - " + reason);
            wrong.push({ name: name, reason: reason });
        }
        _parts = there;
        _mistakes = wrong;
    }

    // From a Sound3D: why it is silent, or "". Later, as it says so while its part
    // is still being made.
    property var _silent: []
    property var _told: []
    function tellSound(sound, reason) {
        _told.push({ sound: sound, reason: reason });
        Qt.callLater(_hearOfSounds);
    }
    function _hearOfSounds() {
        const of = _silent.filter(s => s.sound);
        for (const told of _told.splice(0)) {
            let part = told.sound;
            while (part && part.parent !== stand) part = part.parent;
            const name = Object.keys(_parts).find(n => _parts[n] === part);
            const known = of.findIndex(s => s.sound === told.sound);
            if (known >= 0) of.splice(known, 1);
            if (name && told.reason !== "")
                of.push({ name: name, sound: told.sound, reason: "sound: " + told.reason });
        }
        if (of.length > 0 || _silent.length > 0) _silent = of;
    }

    // "RedBall" is said "Red ball"
    function _spoken(name) {
        const words = name.replace(/_/g, " ").replace(/([a-z0-9])([A-Z])/g, "$1 $2").trim().toLowerCase();
        return words.charAt(0).toUpperCase() + words.slice(1);
    }
    // Without the folders, and what the loader adds to an address
    function _readable(errors) {
        return errors.trim().replace(/(file|qrc):\/*([A-Za-z]:)?[^:\n]*\//g, "").replace(/\?[^:\s]*/g, "");
    }

    // What is wrong stands to the left of where people begin, a place that agent.md
    // keeps free. The name says it to an agent, in the 100 letters it is told.
    Repeater3D {
        model: room._mistakes.concat(room._silent)
        Node {
            id: sign
            required property var modelData
            required property int index
            objectName: ("Mistake in " + modelData.name + ": " + modelData.reason.split("\n").pop())
                        .replace(/[\[\]]/g, "").replace(/[^\x20-\x7e\xa0-\uffff]/g, " ").slice(0, 100).trim()
            position: Qt.vector3d(-90, 130 + index * 35, 90)
            eulerRotation.y: 23
            Node {
                scale: Qt.vector3d(0.075, 0.075, 0.075)
                Rectangle {
                    x: -width / 2; y: -height
                    width: 1100; height: Math.min(400, text.implicitHeight + 40)
                    radius: 16
                    color: "#5c1a1a"
                    Text {
                        id: text
                        anchors { fill: parent; margins: 20 }
                        text: sign.modelData.name + (sign.modelData.sound ? " is silent, there is a mistake in its "
                                                                          : " is left out, it has a mistake:\n")
                              + sign.modelData.reason
                        color: "white"
                        font.pixelSize: 34
                        wrapMode: Text.Wrap
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                }
            }
        }
    }
}
