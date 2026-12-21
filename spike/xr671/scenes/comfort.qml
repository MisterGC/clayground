// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671), question 4: the room of examples/locomotion with the
// comfort shell on the head, held in turn in three states for "phase"
// seconds each (default 8), so one run measures all three:
//   open    - no cover (the shell is hidden at rest)
//   blend   - ComfortVignette3D fully narrowed at "high" (35 degrees): what
//             clayground does today, a blended shell drawn after the scene
//   opaque  - the same hole as an opaque shell that writes depth and is
//             drawn first: what a shell would have to be to save drawing
// Parameters: phase (s), radius (cm, the shell's distance; default 20, the
// vignette's 4 x clipNear), burn (0: the room only; n > 0: a wall 3 m ahead
// whose every pixel runs n loop turns, a stand-in for a scene limited by
// pixel work), only (open|blend|opaque: hold one state).

import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    id: scene
    property var rig
    readonly property real phaseSeconds: Number(Probe.param("phase", "8"))
    readonly property real radius: Number(Probe.param("radius", "20"))
    readonly property int burn: Number(Probe.param("burn", "0"))
    readonly property string only: Probe.param("only", "")
    readonly property var phases: ["open", "blend", "opaque"]
    property int phaseIndex: 0
    readonly property string phase: only !== "" ? only : phases[phaseIndex % 3]
    property string status: "comfort phase=" + phase + " radius=" + radius + " burn=" + burn
                            + " hole=" + vignette.holeAngle.toFixed(1)
    onPhaseChanged: Probe.log("phase " + phase)

    Timer {
        interval: scene.phaseSeconds * 1000; repeat: true; running: scene.only === ""
        onTriggered: scene.phaseIndex += 1
    }

    // the head: the shell sits on the camera
    ComfortVignette3D {
        id: vignette
        parent: scene.rig ? scene.rig.head : scene
        strength: "high"
        radius: scene.radius
        speed: scene.phase === "blend" ? fullSpeed : 0
        closeMs: 0
        openMs: 0
    }
    Model {
        id: opaqueShell
        parent: scene.rig ? scene.rig.head : scene
        visible: scene.phase === "opaque"
        source: "#Sphere"
        scale: Qt.vector3d(scene.radius / 50, scene.radius / 50, scene.radius / 50)
        castsShadows: false
        receivesShadows: false
        pickable: false
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unshaded
            cullMode: Material.NoCulling
            depthDrawMode: Material.AlwaysDepthDraw
            property real holeAngle: 35
            vertexShader: "opaque_shell.vert"
            fragmentShader: "opaque_shell.frag"
        }
    }

    // the burn wall
    Model {
        visible: scene.burn > 0
        source: "#Rectangle"
        position: Qt.vector3d(0, 150, -300)
        scale: Qt.vector3d(12, 8, 1)
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unshaded
            property real turns: scene.burn
            vertexShader: "burn.vert"
            fragmentShader: "burn.frag"
        }
    }

    // ---- the room, 8 m x 8 m (as examples/locomotion)
    component Block: Box3D { useToonShading: true; showEdges: true; edgeColorFactor: 0.6 }
    Block { y: -2; width: 800; depth: 800; height: 2; color: "#3a4a63"; showEdges: false }
    Block { z: -400; width: 800; height: 250; depth: 20; color: "#c9b79c" }
    Block { z:  400; width: 800; height: 250; depth: 20; color: "#c9b79c" }
    Block { x: -400; width: 20; height: 250; depth: 800; color: "#b8a68b" }
    Block { x:  400; width: 20; height: 250; depth: 800; color: "#b8a68b" }
    Block { x: 220; z: -220; width: 150; height: 40; depth: 150; color: "#5fb38a" }
    Block { x: -220; y: 30; z: -180; width: 220; height: 10; depth: 160; eulerRotation.z: 30; color: "#d8705a" }
    Block { x: 170; z: 60; width: 40; height: 250; depth: 40; color: "#8c7fd0" }
    Block { x: -170; z: 0; width: 40; height: 250; depth: 40; color: "#8c7fd0" }
}
