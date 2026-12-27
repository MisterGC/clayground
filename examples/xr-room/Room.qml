// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The scene itself: a room of 8 m x 8 m, one unit a centimetre, its floor at
// y = 0. It names no view and no camera, so Headset.qml shows it in a headset
// and Sandbox.qml in a window.

import QtQuick
import QtQuick3D
import QtQuick3D.Physics
import Clayground.Canvas3D

Node {
    id: room

    // The physics world, for a test that measures a fall
    property alias physics: world
    property alias ball: ball

    // Lets the loose things start over from where they were
    function dropAgain() {
        for (const body of [ball, redBox, blueBox, smallBox])
            body.startOver();
    }

    // ---------------------------------------------------- physics

    PhysicsWorld {
        id: world
        scene: room
        // 9.81 m/s^2 in centimetres. ClayWorld3d's 9.81 is a value for a
        // scene in metres: here a body would take ten times as long to fall.
        gravity: Qt.vector3d(0, -981, 0)
        typicalLength: 100
        typicalSpeed: 1000
        // A headset shows 72 pictures a second or more; the default of 60
        // steps would let a falling body stand still in every sixth.
        minimumTimestep: 10
    }

    // ---------------------------------------------------- light

    // With Qt's defaults the shadow map is 256 x 256 over up to 50 m and
    // fitted to the view again each frame, and the edges of shadows crawl
    // with a head that is never still. Locked to its texels, no larger than
    // the room and with more of them, the map stays where it is.
    property alias sun: sun
    DirectionalLight {
        id: sun
        eulerRotation: Qt.vector3d(-60, -30, 0)
        brightness: 1.2
        castsShadow: true
        shadowFactor: 60
        shadowMapQuality: Light.ShadowMapQualityHigh
        shadowMapFar: 1200
        lockShadowmapTexels: true
    }
    DirectionalLight {
        eulerRotation: Qt.vector3d(-20, 150, 0)
        brightness: 0.4
        ambientColor: "#303848"
    }

    // ---------------------------------------------------- what does not move

    // A box around its own centre, for the eye and for the bodies. Pickable:
    // the viewer's rays find ground and walls by it.
    component Solid: StaticRigidBody {
        id: solid
        property vector3d size: Qt.vector3d(100, 100, 100)
        property alias color: shape.color
        property alias showEdges: shape.showEdges
        collisionShapes: BoxShape { extents: solid.size }
        Box3D {
            id: shape
            y: -solid.size.y / 2     // Box3D stands on its origin
            width: solid.size.x; height: solid.size.y; depth: solid.size.z
            pickable: true
            useToonShading: true
            showEdges: true
            edgeColorFactor: 0.6
        }
    }

    Solid { y: -10; size: Qt.vector3d(800, 20, 800); color: "#3a4a63"; showEdges: false }

    // Tiles of a metre, for a sense of motion; the floor answers the rays
    Repeater3D {
        model: 32
        Model {
            required property int index
            readonly property int row: Math.floor(index / 4)
            source: "#Rectangle"
            eulerRotation.x: -90
            position: Qt.vector3d(-350 + (index % 4) * 200 + (row % 2) * 100, 0.2, -350 + row * 100)
            castsShadows: false
            materials: PrincipledMaterial { baseColor: "#45587a"; roughness: 1 }
        }
    }

    Solid { position: Qt.vector3d(0, 125, -400); size: Qt.vector3d(800, 250, 20); color: "#c9b79c" }
    Solid { position: Qt.vector3d(0, 125, 400); size: Qt.vector3d(800, 250, 20); color: "#c9b79c" }
    Solid { position: Qt.vector3d(-400, 125, 0); size: Qt.vector3d(20, 250, 800); color: "#b8a68b" }
    Solid { position: Qt.vector3d(400, 125, 0); size: Qt.vector3d(20, 250, 800); color: "#b8a68b" }

    // The ramp: 15 degrees up along the far wall, from x = 16 to a platform
    // of 60 cm in the corner. A thick block, tilted and sunk into the floor,
    // so its sides are closed.
    readonly property real rampAngle: 15
    readonly property vector3d rampNormal: Qt.vector3d(-Math.sin(rampAngle * Math.PI / 180),
                                                       Math.cos(rampAngle * Math.PI / 180), 0)
    Solid {
        position: Qt.vector3d(240 - 30 / Math.tan(room.rampAngle * Math.PI / 180), 30, -315)
                  .minus(room.rampNormal.times(size.y / 2))
        eulerRotation.z: room.rampAngle
        size: Qt.vector3d(60 / Math.sin(room.rampAngle * Math.PI / 180), 60, 150)
        color: "#d8705a"
    }
    Solid {
        position: Qt.vector3d(315, 30, -315)
        size: Qt.vector3d(150, 60, 150)
        color: "#5fb38a"
    }

    // pillars to walk around
    Solid { position: Qt.vector3d(170, 125, 60); size: Qt.vector3d(40, 250, 40); color: "#8c7fd0" }
    Solid { position: Qt.vector3d(-170, 125, 0); size: Qt.vector3d(40, 250, 40); color: "#8c7fd0" }

    // ---------------------------------------------------- what falls

    component Loose: DynamicRigidBody {
        property vector3d start: Qt.vector3d(0, 0, 0)
        property vector3d startRotation: Qt.vector3d(0, 0, 0)
        function startOver() {
            reset(start, startRotation);
            setLinearVelocity(Qt.vector3d(0, 0, 0));
            setAngularVelocity(Qt.vector3d(0, 0, 0));
        }
        Component.onCompleted: { position = start; eulerRotation = startRotation; }
        massMode: DynamicRigidBody.CustomDensity
        density: 0.0005              // kg per cubic centimetre, light wood
        physicsMaterial: PhysicsMaterial { staticFriction: 0.6; dynamicFriction: 0.5; restitution: 0.3 }
    }
    component LooseBox: Loose {
        id: box
        property real size: 40
        property alias color: look.color
        collisionShapes: BoxShape { extents: Qt.vector3d(box.size, box.size, box.size) }
        Box3D {
            id: look
            y: -box.size / 2
            width: box.size; height: box.size; depth: box.size
            pickable: true
            useToonShading: true
            showEdges: true
            edgeColorFactor: 0.6
        }
    }

    LooseBox { id: blueBox; start: Qt.vector3d(-60, 20, -150); color: "#4a90d9" }
    LooseBox { id: redBox; start: Qt.vector3d(-52, 120, -146); startRotation: Qt.vector3d(0, 25, 0); color: "#e0483d" }
    LooseBox { id: smallBox; size: 25; start: Qt.vector3d(-66, 200, -154); startRotation: Qt.vector3d(20, 0, 30); color: "#ffcc33" }

    // 30 cm across, its lowest point 2 m up: 0.64 s to the floor
    Loose {
        id: ball
        start: Qt.vector3d(40, 215, -150)
        collisionShapes: SphereShape { diameter: 30 }
        Model {
            source: "#Sphere"
            scale: Qt.vector3d(0.3, 0.3, 0.3)
            pickable: true
            materials: PrincipledMaterial { baseColor: "#f0a040"; roughness: 0.5 }
        }
    }
}
