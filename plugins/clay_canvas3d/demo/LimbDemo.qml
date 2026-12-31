// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Limb3D Examples - bodies along a line that bend
//
// In front an animal of eleven limbs that walks: its back is one limb from the
// chest to the hips, and neck, legs, tail and ears begin inside it. Behind it
// the same limb at five bends, for a look at the skin in the hollow of a knee.

import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import Clayground.Canvas3D

View3D {
    id: view3D
    anchors.fill: parent

    // For a picture: walking false, and phase at a place of its own
    property bool walking: true
    property real phase: 0
    property real from: -35     // the side it is seen from, in degrees

    FrameAnimation {
        running: view3D.walking
        onTriggered: view3D.phase += frameTime * 5
    }

    environment: SceneEnvironment {
        clearColor: "#eef0f3"
        backgroundMode: SceneEnvironment.Color
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
    }

    Node {
        id: around
        eulerRotation.y: view3D.from
        PerspectiveCamera {
            id: camera
            position: Qt.vector3d(0, 150, 420)
            eulerRotation.x: -12
            fieldOfView: 45
        }
    }
    camera: camera
    OrbitCameraController { origin: around; camera: camera }

    DirectionalLight {
        eulerRotation: Qt.vector3d(-50, -30, 0)
        ambientColor: "#59606a"
        castsShadow: true
        shadowFactor: 45
        shadowMapQuality: Light.ShadowMapQualityHigh
        shadowMapFar: 1500
    }
    Model {
        source: "#Rectangle"
        eulerRotation.x: -90
        scale: Qt.vector3d(12, 12, 1)
        materials: PrincipledMaterial { baseColor: "#dfe3e8"; roughness: 1 }
    }

    // It looks to +x
    Node {
        id: animal
        readonly property color fur: "#b5763f"
        readonly property real step: Math.sin(view3D.phase)

        component Leg: Limb3D {
            property real at: 0      // where in the step it is
            readonly property real swing: Math.sin(view3D.phase + at)
            readonly property real lift: Math.max(0, Math.cos(view3D.phase + at))
            points: [Qt.vector3d(0, 66, 0), Qt.vector3d(-2, 36, 0), Qt.vector3d(0, 8, 0), Qt.vector3d(4, 0, 0)]
            radii: [15, 9, 6.5, 8]
            flatEnd: true
            bend: [Qt.vector3d(0, 0, 22 * swing), Qt.vector3d(0, 0, -45 * lift), Qt.vector3d(0, 0, 20 * lift - 12 * swing)]
            color: animal.fur
        }

        Limb3D {
            points: [Qt.vector3d(-48, 72, 0), Qt.vector3d(-25, 76, 0), Qt.vector3d(15, 74, 0), Qt.vector3d(42, 78, 0)]
            radii: [16, 21, 24, 19]
            color: animal.fur
        }
        // Neck, head and muzzle
        Limb3D {
            id: head
            points: [Qt.vector3d(40, 82, 0), Qt.vector3d(60, 104, 0), Qt.vector3d(74, 122, 0), Qt.vector3d(90, 118, 0), Qt.vector3d(108, 112, 0)]
            radii: [17, 12, 16, 11, 7]
            bend: [Qt.vector3d(0, 0, 4 * animal.step), Qt.vector3d(0, 0, -3 * animal.step)]
            color: animal.fur
            Repeater3D {
                model: [-1, 1]
                Node {
                    required property int modelData
                    position: head.joints[2]
                    rotation: head.turns[2]
                    Model {
                        source: "#Sphere"
                        position: Qt.vector3d(10, 7, parent.modelData * 11)
                        scale: Qt.vector3d(0.045, 0.045, 0.045)
                        materials: PrincipledMaterial { baseColor: "#1c1c1c"; roughness: 0.3 }
                    }
                    Limb3D {
                        points: [Qt.vector3d(-6, 12, parent.modelData * 8), Qt.vector3d(-12, 8, parent.modelData * 15), Qt.vector3d(-12, -8, parent.modelData * 18)]
                        radii: [4, 8, 6]
                        scale.z: 0.6
                        color: Qt.darker(animal.fur, 1.4)
                    }
                }
            }
        }
        Limb3D {
            points: [Qt.vector3d(-58, 80, 0), Qt.vector3d(-80, 95, 0), Qt.vector3d(-94, 116, 0), Qt.vector3d(-96, 138, 0)]
            radii: [7, 6, 5, 3]
            bend: [Qt.vector3d(20 * animal.step, 0, 0), Qt.vector3d(15 * animal.step, 0, 0), Qt.vector3d(15 * animal.step, 0, 0)]
            color: animal.fur
        }
        Leg { x: 36; z: 13; at: 0 }
        Leg { x: 36; z: -13; at: Math.PI }
        Leg { x: -42; z: 13; at: Math.PI * 1.25 }
        Leg { x: -42; z: -13; at: Math.PI * 0.25 }
    }

    Repeater3D {
        model: [0, 30, 60, 90, 110]
        Limb3D {
            required property int index
            required property int modelData
            position: Qt.vector3d(index * 95 - 230, 0, -150)
            points: [Qt.vector3d(0, 130, 0), Qt.vector3d(0, 70, 0), Qt.vector3d(0, 0, 0)]
            radii: [22, 17, 12]
            bend: [Qt.vector3d(0, 0, 0), Qt.vector3d(0, 0, modelData)]
            color: "#4a90d9"
        }
    }
}
