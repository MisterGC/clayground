// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The comfort check: the same way through the room every time, for two
// minutes, so that two ways of moving can be compared by how one feels
// afterwards. One place is marked at a time; reaching it marks the next. The
// way has long straights, turns to both sides, two places to jump to and the
// ramp, up and down.

import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    id: course

    // Whose way it is, and what tells where they stand
    required property Locomotion3D walker

    property real duration: 120             // seconds
    readonly property bool running: _running
    readonly property real elapsed: _elapsed
    readonly property int reached: _reached
    readonly property var place: _places[_reached % _places.length]

    signal finished()

    function start() {
        _elapsed = 0;
        _reached = 0;
        _running = true;
    }
    function stop() { _running = false; }

    // Frames call it; a test does so by hand
    function step(seconds) {
        if (!_running) return;
        _elapsed += seconds;
        const head = walker.headScenePosition();
        const p = place;
        if (Math.hypot(head.x - p.x, head.z - p.z) < 45
                && Math.abs(walker.groundPosition().y - p.y) < 25)
            ++_reached;
        if (_elapsed >= duration) {
            _running = false;
            finished();
        }
    }

    property bool _running: false
    property real _elapsed: 0
    property int _reached: 0

    // Clear of the pillars, the ramp's sides and where the loose things lie,
    // so that a stick walks straight from each to the next
    readonly property var _places: [
        { x: -280, y: 0, z: 200, jump: false },
        { x: -280, y: 0, z: -250, jump: false },
        { x: -60, y: 0, z: -315, jump: false },
        { x: 315, y: 60, z: -315, jump: false },     // up the ramp
        { x: -60, y: 0, z: -315, jump: false },      // and down again
        { x: -310, y: 0, z: 60, jump: false },
        { x: 290, y: 0, z: 250, jump: true },
        { x: 290, y: 0, z: -130, jump: false },
        { x: 0, y: 0, z: -20, jump: true }
    ]

    FrameAnimation {
        running: course._running
        onTriggered: course.step(frameTime)
    }

    Node {
        id: mark
        visible: course._running
        position: Qt.vector3d(course.place.x, course.place.y, course.place.z)
        readonly property color tint: course.place.jump ? "#ffcc33" : "#3ddc97"

        component Glow: Model {
            source: "#Cylinder"
            castsShadows: false
            receivesShadows: false
            materials: PrincipledMaterial {
                baseColor: mark.tint
                lighting: PrincipledMaterial.NoLighting
            }
        }
        Glow { y: 1; scale: Qt.vector3d(0.9, 0.01, 0.9); opacity: 0.6 }
        // Seen over the pillars and from behind the ramp
        Glow { y: 125; scale: Qt.vector3d(0.05, 2.5, 0.05); opacity: 0.8 }

        Node {
            // Turned to the viewer about the vertical
            readonly property vector3d to: course.walker.origin
                ? course.walker.origin.position.plus(
                      course.walker.origin.rotation.times(course.walker.headPosition))
                : Qt.vector3d(0, 0, 0)
            y: 150
            eulerRotation.y: Math.atan2(to.x - mark.x, to.z - mark.z) * 180 / Math.PI
            Node {
                z: 6
                scale: Qt.vector3d(0.5, 0.5, 0.5)
                Rectangle {
                    x: -width / 2; y: -height / 2
                    width: say.implicitWidth + 28; height: say.implicitHeight + 14
                    radius: 8
                    color: "#e0141a28"
                    Text {
                        id: say
                        anchors.centerIn: parent
                        color: mark.tint
                        font { pixelSize: 36; bold: true }
                        text: course.place.jump ? qsTr("Jump here") : qsTr("Go here")
                    }
                }
            }
        }
    }
}
