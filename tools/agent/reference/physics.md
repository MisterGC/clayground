# physics

Things in 3D that fall, roll, bounce, are pushed and pile up.

It is `QtQuick3D.Physics`. A `PhysicsWorld` has to be there once in the scene, and works for what is below its `scene`:
look whether the scene has one already, as the empty room does, and never add a second one.

- `DynamicRigidBody` falls, `StaticRigidBody` holds. The place of a body is its middle, and so is that of a `BoxShape`.
- The shape has to be as large as what is seen: a `Box3D` in it is let down by half its height.
- Do not change the place of a body yourself. `reset(position, rotation)` puts it somewhere.
- Two bodies must not begin inside each other: leave a small gap.
- `gravity` is in the units of the scene: `Qt.vector3d(0, -981, 0)` when one unit is a centimetre.

| `DynamicRigidBody` | |
|---|---|
| `collisionShapes` | `BoxShape { extents }`, `SphereShape { diameter }`, `CapsuleShape { diameter; height }` along `x` |
| `massMode`, `density` | `DynamicRigidBody.CustomDensity`, and 0.0005 for light wood in centimetres |
| `physicsMaterial` | `PhysicsMaterial { staticFriction; dynamicFriction; restitution }`, the last for how it bounces |
| `isKinematic`, `kinematicPosition` | `true` for what moves by your code and pushes others |
| `applyCentralImpulse(vector)` | a push |

```qml
import QtQuick
import QtQuick3D
import QtQuick3D.Physics
import Clayground.Canvas3D

View3D {
    id: view
    anchors.fill: parent
    environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#cfe3f1" }
    PerspectiveCamera { position: Qt.vector3d(0, 150, 350); eulerRotation.x: -18 }
    DirectionalLight { eulerRotation: Qt.vector3d(-50, -30, 0); ambientColor: "#606060"; castsShadow: true }

    PhysicsWorld { scene: view.scene; gravity: Qt.vector3d(0, -981, 0) }

    StaticRigidBody {
        objectName: "Ground"
        position: Qt.vector3d(0, -5, 0)
        collisionShapes: BoxShape { extents: Qt.vector3d(400, 10, 400) }
        Box3D { y: -5; width: 400; height: 10; depth: 400; color: "#8fb56a"; useToonShading: true; pickable: true }
    }
    Repeater3D {
        model: 4
        DynamicRigidBody {
            required property int index
            objectName: "Block " + (index + 1)
            position: Qt.vector3d(index * 2, 20 + index * 40, 0)
            massMode: DynamicRigidBody.CustomDensity
            density: 0.0005
            physicsMaterial: PhysicsMaterial { staticFriction: 0.6; dynamicFriction: 0.5; restitution: 0.2 }
            collisionShapes: BoxShape { extents: Qt.vector3d(30, 30, 30) }
            Box3D { y: -15; width: 30; height: 30; depth: 30; color: Qt.hsva(parent.index / 4, 0.6, 0.9, 1); useToonShading: true; pickable: true }
        }
    }
}
```
