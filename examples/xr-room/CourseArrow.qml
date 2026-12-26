// (c) Clayground Contributors - MIT License, see "LICENSE" file

// Where the next place of the comfort check is, for someone who walks on the
// still screen: its picture does not turn with the head, so a mark beside it
// cannot be found by looking around. A small arrow at the picture's left or
// right edge says which way to turn, and goes once the mark is on the picture.
//
// It stands on the screen in the viewer's own room, which the picture leaves
// out: put it under XrScene's xrOrigin.

import QtQuick
import QtQuick3D
import QtQuick3D.Helpers

Model {
    id: arrow

    // The camera the picture is taken with, the screen it shows on, its width
    property Camera camera: null
    property Node screen: null
    property real screenWidth: 120
    // Half of what the picture shows from side to side, in degrees
    property real halfView: 31
    // What to find, in the scene
    property vector3d target: Qt.vector3d(0, 0, 0)
    // May show; and is going to, some time soon
    property bool wanted: false
    property bool ready: wanted
    property color tint: "white"
    // A teleport's fade covers the picture, and this with it
    property real fade: 0

    // -1 to the left of the picture, 1 to the right, 0 on it
    readonly property int side: camera ? _sideOf(
        camera.sceneRotation.inverted().times(target.minus(camera.scenePosition))) : 0
    readonly property bool shown: wanted && side !== 0

    // Straight behind both ways are as long: it stays with the one it had, so
    // the arrow does not jump from edge to edge
    property int _last: 1
    onSideChanged: if (side !== 0) _last = side
    function _sideOf(p) {
        if (p.z < 0 && Math.abs(p.x) <= -p.z * Math.tan(halfView * Math.PI / 180) * 0.97) return 0;
        if (p.z > 0 && Math.abs(p.x) < p.z * 0.15) return _last;
        return p.x < 0 ? -1 : 1;
    }

    // While only ready it is a speck: its shader is built at the start of the
    // check and not in the middle of a walk, where the pause would show
    visible: ready
    scale: shown ? Qt.vector3d(1, 1, 1) : Qt.vector3d(1e-5, 1e-5, 1e-5)
    readonly property vector3d _at: screen ? screen.scenePosition.plus(
        screen.sceneRotation.times(Qt.vector3d((side || _last) * (screenWidth / 2 - 8), 0, 0)))
        : Qt.vector3d(0, 0, 0)
    readonly property quaternion _facing: screen ? screen.sceneRotation : Qt.quaternion(1, 0, 0, 0)
    position: parent ? parent.mapPositionFromScene(_at) : _at
    rotation: (parent ? parent.sceneRotation.inverted().times(_facing) : _facing)
              .times(Quaternion.fromAxisAndAngle(Qt.vector3d(0, 0, 1), side < 0 ? 180 : 0))

    castsShadows: false
    receivesShadows: false
    // Drawn after what darkens the room, as the screen's frame is
    depthBias: -1e6

    // Points to the right. A dark one below a smaller one in the mark's
    // colour, in this order: depth does not sort them.
    geometry: ProceduralMesh {
        readonly property var points: [
            [-6, 2.6], [-6, -2.6], [-0.6, -2.6], [-0.6, 2.6], [-0.6, 6.4], [-0.6, -6.4], [7, 0],
            [-4.8, 1.4], [-4.8, -1.4], [0.6, -1.4], [0.6, 1.4], [0.6, 3.9], [0.6, -3.9], [5.2, 0]]
        positions: points.map(p => Qt.vector3d(p[0], p[1], 0))
        colors: points.map((p, i) => i < 7 ? Qt.vector4d(0.01, 0.012, 0.02, 1) : Qt.vector4d(1, 1, 1, 0))
        indexes: [0, 1, 2, 0, 2, 3, 4, 5, 6, 7, 8, 9, 7, 9, 10, 11, 12, 13]
    }
    materials: CustomMaterial {
        shadingMode: CustomMaterial.Unshaded
        cullMode: Material.NoCulling
        depthDrawMode: Material.NeverDepthDraw
        sourceBlend: CustomMaterial.One
        destinationBlend: CustomMaterial.Zero
        property color tint: arrow.tint
        property real fade: Math.max(0, Math.min(1, arrow.fade))
        vertexShader: "course_arrow.vert"
        fragmentShader: "course_arrow.frag"
    }
}
