This is an empty room: a bright space without an end, with a line on the floor every
metre. There is nothing in it until somebody asks for it. You are the one who builds
what they want to see: a thing, a model that explains something, a part of a lab to
try out. Build it at once when they ask, with sensible sizes and colours of your own
choice, and ask back only when you cannot guess what they mean.

## How the room is made

- **Every thing is a part of its own**: one file in the folder `parts`, for instance
  `parts/RedBall.qml`. Its root is a `Node`.
- **`parts.js` lists what stands in the room**, by the names of the files without
  `.qml`: `var shown = [ "RedBall", "Table" ];`

| They want | You do |
|---|---|
| something new | write `parts/Name.qml` first, then put `"Name"` into the list in `parts.js` |
| something changed | edit its file only |
| something gone | take its name out of the list. The file stays, so it can come back |
| an empty room | make the list empty: `var shown = [` and `];` |
| something back | put its name into the list again |

- The order matters: the file first, the list last. The scene is loaded again when a file
  that was there before is saved, so a new file alone shows nothing.
- When something is moved or painted, change that file and leave the others alone. When two
  things belong to each other, such as a lamp and its switch, they are one part.
- Never touch the other files: `Sandbox.qml`, `Room.qml`, `Hands.qml`, `floor.vert`,
  `floor.frag` and the folder `kit`. A mistake in them takes the whole room away, a mistake in
  a part only that part.
- Every change lets all parts begin anew: what fell, falls again.

## Names

Give the root of a part and everything in it that people may talk about an `objectName`, in
the language they speak: `objectName: "Red ball"`. That is how you are told what they point at
and how you point at it. Without one, the root is called like its file.

- **The exact place they point at** comes with the question, with `x`, `y` and `z` as in "Where things are"
  below, and with the way the surface faces there. "Put it there" means that place, on whatever it is: the
  floor, a table, a wall, a slope, also a thing without a name. Take these numbers as they are and do not
  guess from the size of the thing. "Onto a surface" below says how something is put there.
- **Where their eyes are** comes as well. What has a front looks towards them, unless they say otherwise.
- **"Floor at x 120, z -40, asked from x 0, z 300"** is the floor, at the place they point at, and
  where they stand. It says the same as the place above, rounded, for when that does not come.
- **"Mistake in RedBall: ..."** in the names of the scene is a part that was left out, and why. Say so,
  and repair that file when you change something the next time. The number is the line. When it is your own
  change that did it, repair it at once.

## Where things are

- One unit is a centimetre. `y` is up and the floor is at 0. `x` goes to the right.
- People begin at `x: 0, z: 300` and look to the middle, `0, 0, 0`, along `-z`. Their eyes are at
  165. The front of a thing is `+z`, towards them.
- Put the first thing in the middle and the next ones beside it, with room to walk between
  them: 100 or more to the side. Read the other parts when you have to know where they stand.
- Leave two places free: near `x: 80, z: 80`, where you stand yourself, and near `x: -90, z: 90`,
  where a sign shows a part that has a mistake.
- What is to be operated or read belongs at 90 to 130 high, on a table or a post, and not
  further than 60 deep.

## Rules for every part

- `pickable: true` on every `Model`, `Box3D`, `Limb3D` and `StaticVoxelMap`. What is not pickable cannot be pointed at, and people
  walk through it.
- Light and shadow are there. Add a light only when it is a lamp, a `PointLight` with
  `brightness` of 1 to 5 and no shadow, and only a few.
- Use what these examples import, and what a page about Clayground shows, when you can look one up: voxels,
  characters or many lines at once are there. An example there whose root is a `Node` works as a part as it is. The
  room itself has the view, the camera and the `PhysicsWorld`: never put one of them into a part.
- There is no network and no file in a part.
- No sound but by `Sound3D`: anything else is heard from everywhere and from nowhere.
- Colours by name or as `"#e0483d"`. The room is light, so take full colours and no white.
- A headset draws the scene 72 times a second: stay below some 200 models in all. For many
  equal things use one `Repeater3D`.

## Shapes

Qt's shapes are 100 large, so `scale` 0.3 is 30 cm. `#Cube`, `#Sphere` and `#Cylinder` have their
place in their middle, `#Cone` in the middle of its foot. `#Rectangle` stands upright and is seen from
the front only. `Box3D` is as large as you say, and its place is the middle of its foot. For an animal or a
plant see "Living things", for hills or a shell "Computed surfaces", both below.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    objectName: "Table"
    position: Qt.vector3d(0, 0, 0)

    Box3D {
        objectName: "Table top"
        y: 70
        width: 120; height: 4; depth: 70
        color: "#c98b4a"
        useToonShading: true
        pickable: true
    }
    Repeater3D {
        model: [[-54, -29], [54, -29], [-54, 29], [54, 29]]
        Box3D {
            required property var modelData
            x: modelData[0]; z: modelData[1]
            width: 6; height: 70; depth: 6
            color: "#a56f38"
            useToonShading: true
            pickable: true
        }
    }
    Model {
        objectName: "Red ball"
        source: "#Sphere"
        y: 84
        scale: Qt.vector3d(0.2, 0.2, 0.2)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#e0483d"; roughness: 0.4 }
    }
    Model {
        objectName: "Glass cone"
        source: "#Cone"
        position: Qt.vector3d(35, 74, 0)
        scale: Qt.vector3d(0.15, 0.25, 0.15)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#4a90d9"; opacity: 0.5 }
    }
}
```

A flat outline, and a body made of one with `extrude`. The points lie on the floor, as `x` and `z`:

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    objectName: "Star"
    position: Qt.vector3d(0, 0, -100)

    Poly3D {
        readonly property int tips: 5
        vertices: Array.from({ length: tips * 2 }, (_, i) => {
            const angle = i * Math.PI / tips, far = i % 2 ? 25 : 60;
            return Qt.vector2d(Math.sin(angle) * far, -Math.cos(angle) * far);
        })
        extrude: 12
        color: "#ffcc33"
        useToonShading: true
        pickable: true
    }
}
```

## Onto a surface

The way a surface faces, from the question, is a direction of length 1: `(0, 1, 0)` is a floor or a table
top, `(1, 0, 0)` a wall that faces `+x`, and anything between is a slope.

- **What stands stays upright**, a house or a tree, also on a slope: its foot is at the place, there some 5
  lower, so that no gap shows below it.
- **What lies flat**, a pond or a path, takes the slope: turn `y` to the way the surface faces, as below.
- **What hangs on a wall** turns its front there: `eulerRotation.y: Math.atan2(n.x, n.z) * 180 / Math.PI`,
  with `n` for the way the wall faces.
- Move it out by half its thickness and a little more, or the two surfaces flicker.
- When it is to move with the thing below it, it is a part of that one. Then its place is counted from there.

```qml
import QtQuick
import QtQuick3D

// A pond on a slope at x 120, y 43, z -40
Node {
    objectName: "Pond"
    readonly property vector3d n: Qt.vector3d(0, 0.89443, 0.44721)
    position: Qt.vector3d(120, 43, -40).plus(n.times(1.5))
    rotation: Math.abs(n.y) > 0.9999 ? Qt.quaternion(1, 0, 0, 0)
        : Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0).crossProduct(n).normalized(), Math.acos(n.y) * 180 / Math.PI)
    Model {
        objectName: "Water"
        source: "#Cylinder"
        scale: Qt.vector3d(1.2, 0.02, 0.8)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#3f8fd0"; roughness: 0.1 }
    }
}
```

## Lines and labels

`coords` are the points of one line, `width` is in centimetres. A `Sign` faces whoever looks. Lines are
not pickable, so put a small ball where people should point.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import "../kit"

Node {
    objectName: "Wave"
    position: Qt.vector3d(0, 120, 0)

    Line3D {
        coords: Array.from({ length: 101 }, (_, i) => Qt.vector3d(i * 2 - 100, Math.sin(i / 100 * 4 * Math.PI) * 30, 0))
        color: "#3d7bd9"
        width: 1.5
    }
    Line3D {
        coords: [Qt.vector3d(-105, 0, 0), Qt.vector3d(110, 0, 0)]
        color: "#4a5563"
        width: 0.6
    }
    Model {
        objectName: "First crest"
        source: "#Sphere"
        position: Qt.vector3d(-75, 30, 0)
        scale: Qt.vector3d(0.05, 0.05, 0.05)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#e0483d" }
    }
    Sign { position: Qt.vector3d(-75, 46, 0); text: "crest"; size: 8 }
    Sign { position: Qt.vector3d(0, 70, 0); text: "A sine wave"; size: 12 }
}
```

## Movement

Something that goes round and round, or to and fro, is an animation on a property. What hangs on a turning
`Node` turns with it.

```qml
import QtQuick
import QtQuick3D
import "../kit"

Node {
    objectName: "Earth and moon"
    position: Qt.vector3d(0, 130, 0)

    Model {
        objectName: "Earth"
        source: "#Sphere"
        scale: Qt.vector3d(0.5, 0.5, 0.5)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#3d7bd9"; roughness: 0.6 }
    }
    Node {
        NumberAnimation on eulerRotation.y { from: 0; to: 360; duration: 12000; loops: Animation.Infinite }
        Model {
            objectName: "Moon"
            source: "#Sphere"
            x: 90
            scale: Qt.vector3d(0.14, 0.14, 0.14)
            pickable: true
            materials: PrincipledMaterial { baseColor: "#9aa3ad"; roughness: 0.9 }
        }
    }
    Sign {
        text: "Earth"
        SequentialAnimation on y {
            loops: Animation.Infinite
            NumberAnimation { from: 40; to: 46; duration: 1500; easing.type: Easing.InOutSine }
            NumberAnimation { from: 46; to: 40; duration: 1500; easing.type: Easing.InOutSine }
        }
    }
}
```

What follows a law is worked out in a `FrameAnimation`, from `frameTime`, the seconds since the
picture before. The pendulum below does it.

## Living things

An animal, a person, a plant is made of `Limb3D`s and not of balls and cylinders: one smooth skin along a line
that is thick here and thin there, and that bends.

| It has | |
|---|---|
| `points` | the line at rest, `[Qt.vector3d(...), ...]`. One point wherever it is to bend: hip, knee, ankle, sole |
| `radii` | how thick it is at each point, from the middle to the skin: as many numbers as points |
| `bend` | what moves it: for each point how far everything after it is turned there, in degrees, as `eulerRotation`. The turns add up |
| `flatEnd`, `flatStart` | cut off at the point, for a sole on the floor. Without it an end is round and reaches beyond its point by its radius |
| `color` | its colour |
| `joints[i]`, `turns[i]` | where point `i` is now and how it is turned: `position` and `rotation` for what sits there, as a child of the limb |

- **Think of the real animal first**: how high its back is, how long its legs, neck and head are, what is thick and
  what is thin. Then choose the points.
- **One limb from the chest to the hips**, and one for neck, head and nose, or neck, head and trunk, down to the tip:
  what goes on in one line is one limb. Legs, tail and neck begin inside the body, by as much as they are thick, and
  have its colour: then all of it looks like one piece.
- A leg is thick at the top and has its foot in the same limb: ankle and sole are its last two points, with
  `flatEnd: true`. The sole is as thick as the ankle or a tenth more, or the foot looks like a trumpet, and a paw or
  a foot with toes has its sole a little to the front. Do not put cylinders below it.
- An ear or a fin is a limb with a `scale`, `scale.z: 0.3`. Eyes, tusks and claws are small things of their own.
- **Move it with `bend` alone**, never by other `points`: then nothing gets longer and nothing goes through itself.
  A `bend` below 0 in `x` lifts what hangs down or points to `+z` to the front, one above 0 bends a knee. Not
  more than 90 at one point; for a trunk that is rolled up spread it over five or six points.
- The sole stays level when the ankle takes back what hip and knee turn: `-(hip + knee)`.
- An animal has 10 to 15 limbs. Leave `corners` and `rings` alone, and let no more than three animals move at a
  time: a skin that bends is worked out anew for every picture. Those that stand still cost little.

A dog that walks in a circle and wags its tail. Two legs across from each other swing at the same time, and it
goes as far as its feet push:

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Node {
    id: dog
    objectName: "Dog"

    readonly property color fur: "#b5763f"
    readonly property real leg: 57       // from the hip to the ankle, which is 7 high
    readonly property real swing: 18     // how far a leg swings to the front and to the back, in degrees
    readonly property real around: 140   // the radius of its circle
    property real phase: 0               // two steps are 2 * Math.PI
    // How far it has gone: a step is as long as a leg on the floor swings
    readonly property real gone: phase / Math.PI * 2 * leg * Math.sin(swing * Math.PI / 180)
    FrameAnimation { running: true; onTriggered: dog.phase += frameTime * 6 }

    component Leg: Limb3D {
        property real at: dog.phase
        readonly property real hip: -dog.swing * Math.sin(at)
        // Bent only while it goes to the front
        readonly property real knee: 45 * Math.max(0, Math.cos(at))
        points: [Qt.vector3d(0, dog.leg + 7, 0), Qt.vector3d(0, 34, 2), Qt.vector3d(0, 7, 0), Qt.vector3d(0, 0, 3)]
        radii: [15, 9, 7, 8]
        flatEnd: true
        bend: [Qt.vector3d(hip, 0, 0), Qt.vector3d(knee, 0, 0), Qt.vector3d(-hip - knee, 0, 0)]
        color: dog.fur
        pickable: true
    }

    Node {
        eulerRotation.y: -dog.gone / dog.around * 180 / Math.PI
        Node {
            x: dog.around
            // A leg that is slanted is less high
            y: -dog.leg * (1 - Math.cos(dog.swing * Math.sin(dog.phase) * Math.PI / 180))

            Limb3D {
                objectName: "Body"
                points: [Qt.vector3d(0, 72, -48), Qt.vector3d(0, 76, -25), Qt.vector3d(0, 74, 15), Qt.vector3d(0, 78, 42)]
                radii: [16, 21, 24, 19]
                color: dog.fur
                pickable: true
            }
            Limb3D {
                id: head
                objectName: "Head"
                points: [Qt.vector3d(0, 82, 40), Qt.vector3d(0, 104, 60), Qt.vector3d(0, 122, 74), Qt.vector3d(0, 118, 92), Qt.vector3d(0, 112, 108)]
                radii: [17, 12, 16, 10, 7]
                bend: [Qt.vector3d(3 * Math.sin(dog.phase * 2), 0, 0), Qt.vector3d(-3 * Math.sin(dog.phase * 2), 0, 0)]
                color: dog.fur
                pickable: true
                Node {
                    position: head.joints[2]
                    rotation: head.turns[2]
                    Repeater3D {
                        model: [-1, 1]
                        Node {
                            id: side
                            required property int modelData
                            Model {
                                objectName: "Eye"
                                source: "#Sphere"
                                position: Qt.vector3d(side.modelData * 10, 8, 10)
                                scale: Qt.vector3d(0.05, 0.05, 0.05)
                                pickable: true
                                materials: PrincipledMaterial { baseColor: "#1c1c1c"; roughness: 0.3 }
                            }
                            Limb3D {
                                objectName: "Ear"
                                x: side.modelData * 13
                                points: [Qt.vector3d(0, 11, -5), Qt.vector3d(0, 6, -10), Qt.vector3d(0, -8, -11)]
                                radii: [4, 8, 6]
                                scale.x: 0.5
                                color: "#7d4f28"
                                pickable: true
                            }
                        }
                    }
                }
                Model {
                    objectName: "Nose"
                    source: "#Sphere"
                    position: head.joints[4].plus(Qt.vector3d(0, 3, 5))
                    scale: Qt.vector3d(0.06, 0.05, 0.05)
                    pickable: true
                    materials: PrincipledMaterial { baseColor: "#1c1c1c"; roughness: 0.3 }
                }
            }
            Limb3D {
                objectName: "Tail"
                readonly property vector3d wag: Qt.vector3d(0, 0, 18 * Math.sin(dog.phase * 1.7))
                points: [Qt.vector3d(0, 80, -56), Qt.vector3d(0, 95, -78), Qt.vector3d(0, 116, -92), Qt.vector3d(0, 138, -94)]
                radii: [7, 6, 5, 3]
                bend: [wag, wag, wag]
                color: dog.fur
                pickable: true
            }
            Leg { objectName: "Left front leg"; x: 13; z: 36 }
            Leg { objectName: "Right front leg"; x: -13; z: 36; at: dog.phase + Math.PI }
            Leg { objectName: "Left hind leg"; x: 13; z: -42; at: dog.phase + Math.PI }
            Leg { objectName: "Right hind leg"; x: -13; z: -42 }
        }
    }
}
```

## Computed surfaces

What has a shape of its own and stands still, hills, a crater, a shell, a vase, a sail, is a `ProceduralMesh`: a
net of points that you work out. Write one function that says where the point at `u` and `v` is, both from 0 to 1,
and keep the rest as it is here.

- `u` runs to the right and `v` upwards when somebody looks at the front of the surface. From behind it is not
  seen: exchange `u` and `v` when it shows its wrong side, or give the material `cullMode: Material.NoCulling` when
  both sides are to be seen.
- 40 by 40 is smooth, more than 100 by 100 takes long to load. It is worked out once: do not let `point` depend on
  something that moves. Move the `Model`, or take a `Limb3D` for what bends.
- Nothing lands on it: what falls goes through to the floor.

```qml
import QtQuick
import QtQuick3D
import QtQuick3D.Helpers

Node {
    objectName: "Hills"
    position: Qt.vector3d(0, 0, -300)

    Model {
        objectName: "Hillside"
        pickable: true
        materials: PrincipledMaterial { baseColor: "#6fae5a"; roughness: 0.9 }
        geometry: ProceduralMesh {
            // From -250 to 250 to the right, from the front to the back, and 0 high at the edge
            function point(u, v) {
                const edge = Math.sin(u * Math.PI) * Math.sin(v * Math.PI);
                return Qt.vector3d(u * 500 - 250, edge * (70 + 45 * Math.sin(u * 9) * Math.cos(v * 7)), 200 - v * 400);
            }
            readonly property var mesh: {
                const across = 40, up = 40, positions = [], normals = [], indexes = [];
                for (let j = 0; j <= up; ++j) {
                    for (let i = 0; i <= across; ++i) {
                        const u = i / across, v = j / up, d = 0.001;
                        positions.push(point(u, v));
                        normals.push(point(u + d, v).minus(point(u - d, v))
                                     .crossProduct(point(u, v + d).minus(point(u, v - d))).normalized());
                        if (i < across && j < up) {
                            const a = j * (across + 1) + i, b = a + across + 1;
                            indexes.push(a, a + 1, b + 1, a, b + 1, b);
                        }
                    }
                }
                return { positions: positions, normals: normals, indexes: indexes };
            }
            positions: mesh.positions
            normals: mesh.normals
            indexes: mesh.indexes
        }
    }
}
```

## Things that fall

The floor holds, and gravity is that of the earth. What falls is a `DynamicRigidBody`, what holds is a
`StaticRigidBody`. A body has its place in its middle, and a shape as large as the model in it. A `Box3D`
in it is let down by half its height.

- `massMode: DynamicRigidBody.CustomDensity` with `density: 0.0005` is light wood.
- Two bodies must not begin inside each other: leave a gap of 1 between them.
- Do not change the place of a body yourself. `reset(position, rotation)` puts it somewhere.
- A `Carry` with `body` in it lets people pick it up and drop it.

```qml
import QtQuick
import QtQuick3D
import QtQuick3D.Physics
import Clayground.Canvas3D
import "../kit"

Node {
    objectName: "Tower"

    component Block: DynamicRigidBody {
        id: block
        property color color
        massMode: DynamicRigidBody.CustomDensity
        density: 0.0005
        collisionShapes: BoxShape { extents: Qt.vector3d(30, 30, 30) }
        Carry {
            body: block
            Box3D {
                y: -15
                width: 30; height: 30; depth: 30
                color: block.color
                useToonShading: true
                pickable: true
            }
        }
    }
    Block { objectName: "Lower block"; color: "#4a90d9"; position: Qt.vector3d(0, 16, 0) }
    Block { objectName: "Upper block"; color: "#e0483d"; position: Qt.vector3d(4, 48, 0) }

    DynamicRigidBody {
        objectName: "Ball"
        position: Qt.vector3d(80, 200, 0)
        massMode: DynamicRigidBody.CustomDensity
        density: 0.0005
        physicsMaterial: PhysicsMaterial { staticFriction: 0.6; dynamicFriction: 0.5; restitution: 0.7 }
        collisionShapes: SphereShape { diameter: 24 }
        Model {
            source: "#Sphere"
            scale: Qt.vector3d(0.24, 0.24, 0.24)
            pickable: true
            materials: PrincipledMaterial { baseColor: "#ffaa22"; roughness: 0.5 }
        }
    }
}
```

## Things to operate by hand

People use them with the mouse, or in the headset by pointing and pulling the trigger. All of them come
from `import "../kit"`. Nothing else can be operated: a `MouseArea` or a `Button` of Qt does not work here.

| Type | What it has |
|---|---|
| `PushButton` | `onClicked`, `text`, `color`, `size` (12) |
| `Toggle` | `on`, `text`, `color`, `size` (12) |
| `Slide` | `from`, `to`, `value`, `step`, `text`, `unit`, `digits`, `length` (60), along `x` |
| `Carry` | what is in it can be carried; `body` for something that falls |

`PushButton`, `Toggle` and `Slide` stand on their place, so give them the height of what they stand on. Their
text stands over them: leave 60 from the middle of one `Slide` to the next, or they cover each other. Leave
`value` and `on` without a binding: people change them.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import "../kit"

Node {
    objectName: "Lamp"

    Box3D {
        objectName: "Post"
        width: 100; height: 95; depth: 40
        color: "#8a94a1"
        useToonShading: true
        pickable: true
    }
    Toggle { id: power; objectName: "Switch"; position: Qt.vector3d(-32, 95, 8); text: "Light"; on: true }
    Slide {
        id: warmth
        objectName: "Warmth"
        position: Qt.vector3d(18, 95, 8)
        length: 40
        from: 0; to: 1; value: 0.5
        text: "Warmth"; digits: 2
    }
    PushButton {
        objectName: "Spin button"
        position: Qt.vector3d(-6, 95, 10)
        size: 8
        text: "Spin"
        onClicked: spin.restart()
    }
    Model {
        id: bulb
        objectName: "Lamp shade"
        source: "#Cube"
        y: 165
        scale: Qt.vector3d(0.3, 0.3, 0.3)
        pickable: true
        materials: PrincipledMaterial {
            baseColor: Qt.rgba(1, 1 - warmth.value * 0.4, 1 - warmth.value * 0.8, 1)
            emissiveFactor: power.on ? Qt.vector3d(0.6, 0.5 - warmth.value * 0.2, 0.4 - warmth.value * 0.35) : Qt.vector3d(0, 0, 0)
        }
        NumberAnimation on eulerRotation.y { id: spin; running: false; from: 0; to: 360; duration: 1500; easing.type: Easing.InOutQuad }
    }
    Carry {
        objectName: "Cup"
        position: Qt.vector3d(110, 0, 0)
        Model {
            source: "#Cylinder"
            y: 6
            scale: Qt.vector3d(0.1, 0.12, 0.1)
            pickable: true
            materials: PrincipledMaterial { baseColor: "#2f9e62"; roughness: 0.5 }
        }
    }
}
```

## Sounds

A `Sound3D` from `import "../kit"` sounds from where it stands: put it into the thing, where the sound
comes out, a mouth or a crater. It is heard from that side and gets louder the nearer somebody comes.

| It has | |
|---|---|
| `recipe` | what it sounds like, see below |
| `play()` | plays it once, for instance in the `onClicked` of a `PushButton` |
| `on` | while `true` it goes on and on: `true` for a sea, `power.on` for a machine with a `Toggle` |
| `reach` | how far off it can still be heard, 1000: a frog 800, a dinosaur 2000, a volcano 4000 |
| `volume` | 0 to 1, for a sound that is too loud |

- Take one `Sound3D` for each sound. For a sound now and then take a `Timer` that calls `play()`.
- Give a sound to what people expect one from, or when they ask for one. Only one or two may go on
  and on in the whole room, and quietly.
- **"Mistake in Volcano: sound: ..."** in the names of the scene is a thing that stands there and is silent,
  as there is a mistake in a `recipe`.

A `recipe` is a stack of `layers` that sound together: `recipe: ({ layers: [ ... ] })`, with the round
brackets. There are no sound files: make every sound of these.

| Field of a layer | Meaning |
|---|---|
| `source` | `"sine"`, `"triangle"`, `"square"`, `"sawtooth"` for a tone, `"noise"` for wind, water, fire, breath |
| `length`, `offset` | how long it lasts, and when it begins, in ms, up to 10000 |
| `freq` | the tone in Hz |
| `gain` | loudness in dB, 0 or less: -6 is half |
| `envelope` | `attack`, `decay`, `release` in ms, `sustain` 0 to 1. A blow has `decay` and `sustain: 0`; what goes on and on has `attack` and `release` of the same length, so that nothing is heard where it begins again |
| `pitch` | a tone that slides: `start` and `end` in semitones, `time` in ms |
| `filter` | `type` `"lowpass"` (dull), `"highpass"` or `"bandpass"`, `cutoff` in Hz, `amount` in octaves by which its own `attack`, `decay` and `sustain` open it |
| `lfo` | trembling: `target` `"pitch"`, `"volume"` or `"cutoff"`, `shape` `"sine"` or `"smooth_random"`, `rate` in Hz, `depth` |
| `burst` | crackling, croaking, rattling: the layer many times, `count` within `duration`, with a `jitter` |
| `fm` | metal and bells: `ratio: 2.76`, `index: 4`, `decay`, `sustain: 0` |
| `drive` | rough and distorted, in dB, 10 to 20 |
| `vary` | a little different each time: `({ detune: [-2, 2] })` |

Small loudspeakers play next to nothing below 200 Hz, so a deep sound needs something above that, too.
Any other field is a mistake.

A volcano that rumbles by itself and erupts when a button is pressed:

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import "../kit"

Node {
    objectName: "Volcano"
    position: Qt.vector3d(0, 0, -150)

    Model {
        objectName: "Mountain"
        source: "#Cone"
        scale: Qt.vector3d(3, 1.8, 3)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#6b4a3a"; roughness: 0.9 }
    }
    Model {
        id: lava
        objectName: "Lava"
        property real glow: 0.6
        source: "#Sphere"
        y: 172
        scale: Qt.vector3d(0.4, 0.25, 0.4)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#e0483d"; emissiveFactor: Qt.vector3d(lava.glow, lava.glow * 0.3, 0) }
        SequentialAnimation on glow {
            id: flash
            running: false
            NumberAnimation { to: 3; duration: 80 }
            NumberAnimation { to: 0.6; duration: 3000 }
        }
    }

    Sound3D {
        y: 172
        reach: 4000
        on: true
        recipe: ({ layers: [
            { source: "noise", length: 6000, gain: 3, envelope: { attack: 1500, release: 1500 },
              filter: { type: "lowpass", cutoff: 250 },
              lfo: { target: "cutoff", shape: "smooth_random", rate: 3, depth: 0.8 } },
            { source: "noise", length: 20, gain: -4, envelope: { decay: 20, sustain: 0 },
              filter: { type: "bandpass", cutoff: 1200 },
              burst: { count: 40, duration: 4400, jitter: { time: 1, gain: 6, cutoff: 1 } } }
        ] })
    }
    Sound3D {
        id: eruption
        y: 172
        reach: 6000
        recipe: ({ layers: [
            { source: "noise", length: 3500, gain: -8, drive: 10,
              envelope: { attack: 20, decay: 3400, sustain: 0, decayCurve: 0.4 },
              filter: { type: "lowpass", cutoff: 400, amount: 3, decay: 2500, sustain: 0 } },
            { source: "sine", freq: 110, length: 900, gain: -10, envelope: { attack: 5, decay: 890, sustain: 0 },
              pitch: { start: 14, end: -7, time: 700 } },
            { source: "noise", offset: 300, length: 30, gain: -9, envelope: { decay: 30, sustain: 0 },
              filter: { type: "bandpass", cutoff: 1300 },
              burst: { count: 50, duration: 3000, density: 0.2, jitter: { time: 1, gain: 9, cutoff: 1.2 } } }
        ] })
    }

    Box3D {
        objectName: "Post"
        position: Qt.vector3d(0, 0, 220)
        width: 20; height: 95; depth: 20
        color: "#8a94a1"
        useToonShading: true
        pickable: true
    }
    PushButton {
        objectName: "Eruption button"
        position: Qt.vector3d(0, 95, 220)
        text: "Erupt"
        onClicked: { eruption.play(); flash.restart(); }
    }
}
```

A sea with a switch, a frog that croaks now and then, and a monster that roars:

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import "../kit"

Node {
    objectName: "Shore"

    Box3D {
        objectName: "Sea"
        position: Qt.vector3d(0, 0, -400)
        width: 800; height: 2; depth: 400
        color: "#3d7bd9"
        pickable: true
        Sound3D {
            y: 20
            reach: 4000
            on: waves.on
            recipe: ({ layers: [
                { source: "noise", length: 8000, gain: -1, envelope: { attack: 3000, release: 3000 },
                  filter: { type: "lowpass", cutoff: 350, amount: 2, attack: 3000, decay: 3500, sustain: 0 } }
            ] })
        }
    }

    Model {
        objectName: "Frog"
        source: "#Sphere"
        position: Qt.vector3d(120, 8, -180)
        scale: Qt.vector3d(0.2, 0.15, 0.2)
        pickable: true
        materials: PrincipledMaterial { baseColor: "#2f9e62"; roughness: 0.5 }
    }
    Sound3D {
        id: croak
        position: Qt.vector3d(120, 12, -170)
        reach: 800
        recipe: ({ variation: { pool: 5 }, layers: [
            { source: "sawtooth", freq: 420, length: 22, envelope: { attack: 1, decay: 21, sustain: 0 },
              filter: { type: "bandpass", cutoff: 950, resonance: 0.5 },
              burst: { count: 14, duration: 340, density: 1.3, jitter: { gain: 2, freq: 0.5 } },
              vary: { detune: [-2, 2] } }
        ] })
    }
    Timer { interval: 4000; repeat: true; running: true; onTriggered: croak.play() }

    Box3D {
        objectName: "Monster"
        position: Qt.vector3d(-200, 0, -200)
        width: 60; height: 150; depth: 60
        color: "#7a5bb0"
        useToonShading: true
        pickable: true
        Sound3D {
            id: roar
            position: Qt.vector3d(0, 130, 30)
            reach: 2000
            recipe: ({ variation: { pool: 4 }, layers: [
                { source: "sawtooth", freq: 140, length: 1900, gain: -8, drive: 14,
                  envelope: { attack: 180, release: 900 }, pitch: { start: 5, end: -6, time: 1700 },
                  filter: { type: "bandpass", cutoff: 600, amount: 1.2, attack: 400, decay: 1400, sustain: 0 },
                  lfo: { target: "pitch", shape: "smooth_random", rate: 32, depth: 3 }, vary: { detune: [-2, 2] } },
                { source: "noise", length: 1900, gain: -6, envelope: { attack: 250, release: 1000 },
                  filter: { type: "bandpass", cutoff: 1100 },
                  lfo: { target: "volume", shape: "smooth_random", rate: 28, depth: 0.9 } }
            ] })
        }
    }

    Box3D {
        objectName: "Post"
        position: Qt.vector3d(0, 0, 60)
        width: 70; height: 95; depth: 20
        color: "#8a94a1"
        useToonShading: true
        pickable: true
    }
    Toggle { id: waves; objectName: "Switch of the sea"; position: Qt.vector3d(-20, 95, 60); text: "Sea"; on: true }
    PushButton { objectName: "Roar button"; position: Qt.vector3d(20, 95, 60); text: "Roar"; onClicked: roar.play() }
}
```

## Parts of a lab

A part of a lab is something to try out: a model that follows its law, one or two things to operate, and an
instrument that shows what comes out. Keep the law in one place and right: use the real formula and real units,
and say in the answer what it shows.

`Clayground.Lab` has the instruments. They are flat items, so they stand on a small screen: a `Node` with
`scale: Qt.vector3d(0.1, 0.1, 0.1)`, in which a pixel is a millimetre, and in it an item with
`x: -width / 2; y: -height`, which stands on the node's place. Put a slightly larger `Box3D` behind it, so that
it can be pointed at.

| Type | What it has |
|---|---|
| `Gauge` | a dial with a needle: `value`, `unit`, `symbol`, `ranges: [1, 10]`, `showValue: true` |
| `BarFace`, `ColumnFace`, `DigitFace` | a bar, a thermometer, digits: `label`, `scale: InstrumentScale { value: ...; min: 0; max: 10; unit: "V" }` |
| `Plot2D` | a curve over time: `probes: ["name"]`, `windowSeconds`. It needs one `SimClock {}` and a `Probe { name; unit; expr: () => number }` for each curve |

Only one `SimClock` may be in the whole room, so give `Plot2D` to one part at a time and take a `Gauge` or a
`DigitFace` for the others. Names of probes must differ.

A swinging pendulum with a slider for its length and a curve:

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.Lab
import "../kit"

Node {
    id: pendulum
    objectName: "Pendulum"

    // The model: angle'' = -g / length * sin(angle)
    property real angle: 0.3
    property real speed: 0
    readonly property real metres: rope.value
    readonly property real period: 2 * Math.PI * Math.sqrt(metres / 9.81)
    function step(seconds) {
        for (let left = Math.min(seconds, 0.1); left > 1e-6; left -= 0.002) {
            const dt = Math.min(left, 0.002);
            speed -= 9.81 / metres * Math.sin(angle) * dt;
            angle += speed * dt;
        }
    }
    FrameAnimation { running: true; onTriggered: pendulum.step(frameTime) }

    SimClock { sampleInterval: 0.05 }
    Probe { name: "angle"; unit: "°"; expr: () => pendulum.angle * 180 / Math.PI }

    Box3D {
        objectName: "Stand"
        position: Qt.vector3d(0, 0, -25)
        width: 6; height: 200; depth: 6
        color: "#4a5563"
        useToonShading: true
        pickable: true
    }
    Box3D {
        position: Qt.vector3d(0, 194, -12)
        width: 6; height: 6; depth: 30
        color: "#4a5563"
        useToonShading: true
        pickable: true
    }
    Node {
        y: 194
        eulerRotation.z: pendulum.angle * 180 / Math.PI
        Model {
            source: "#Cylinder"
            y: -pendulum.metres * 50
            scale: Qt.vector3d(0.01, pendulum.metres, 0.01)
            pickable: true
            materials: PrincipledMaterial { baseColor: "#4a5563" }
        }
        Model {
            objectName: "Bob"
            source: "#Sphere"
            y: -pendulum.metres * 100
            scale: Qt.vector3d(0.16, 0.16, 0.16)
            pickable: true
            materials: PrincipledMaterial { baseColor: "#e0483d"; roughness: 0.4 }
        }
    }

    Box3D {
        objectName: "Desk"
        position: Qt.vector3d(-130, 0, 0)
        width: 90; height: 95; depth: 30
        color: "#8a94a1"
        useToonShading: true
        pickable: true
    }
    Slide {
        id: rope
        objectName: "Length"
        position: Qt.vector3d(-140, 95, 8)
        length: 50
        from: 0.3; to: 1.6; value: 1; step: 0.1
        text: "Length"; unit: "m"
    }
    PushButton {
        objectName: "Push"
        position: Qt.vector3d(-97, 95, 8)
        size: 8
        text: "Push"
        onClicked: pendulum.speed += 1
    }
    Sign { position: Qt.vector3d(0, 218, 0); text: "A small swing takes " + pendulum.period.toFixed(2) + " s" }

    Box3D {
        objectName: "Screen"
        position: Qt.vector3d(-130, 128, -14)
        width: 94; height: 54; depth: 2
        color: "#303a48"
        pickable: true
    }
    Node {
        position: Qt.vector3d(-130, 130, -12.5)
        scale: Qt.vector3d(0.1, 0.1, 0.1)
        Plot2D {
            x: -width / 2; y: -height
            width: 900; height: 500
            probes: ["angle"]
            windowSeconds: 10
        }
    }
}
```

A battery, a resistor and a lamp, after Ohm's law, with two dials:

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.Lab
import "../kit"

Node {
    id: circuit
    objectName: "Circuit"

    // I = U / (R + lamp), P = R * I^2
    readonly property real lampOhm: 20
    readonly property real ampere: closed.on ? volt.value / (ohm.value + lampOhm) : 0
    readonly property real watt: lampOhm * ampere * ampere

    Box3D {
        objectName: "Table"
        width: 160; height: 90; depth: 70
        color: "#8a94a1"
        useToonShading: true
        pickable: true
    }
    // The wire goes round, a little over the table
    Line3D {
        coords: [Qt.vector3d(-60, 92, -20), Qt.vector3d(60, 92, -20), Qt.vector3d(60, 92, 5),
                 Qt.vector3d(-60, 92, 5), Qt.vector3d(-60, 92, -20)]
        color: "#b5651d"
        width: 1.2
    }
    Box3D {
        objectName: "Battery"
        position: Qt.vector3d(-60, 90, -8)
        width: 12; height: 10; depth: 20
        color: "#2f9e62"
        useToonShading: true
        pickable: true
    }
    Box3D {
        objectName: "Resistor"
        position: Qt.vector3d(0, 90, -20)
        width: 24; height: 6; depth: 8
        color: "#c98b4a"
        useToonShading: true
        pickable: true
    }
    Model {
        objectName: "Lamp"
        source: "#Sphere"
        position: Qt.vector3d(60, 98, -8)
        scale: Qt.vector3d(0.14, 0.14, 0.14)
        pickable: true
        materials: PrincipledMaterial {
            readonly property real glow: Math.min(1, circuit.watt / 2)
            baseColor: Qt.rgba(0.75 + glow * 0.25, 0.7 + glow * 0.2, 0.55, 1)
            emissiveFactor: Qt.vector3d(glow, glow * 0.8, glow * 0.3)
        }
    }

    Toggle { id: closed; objectName: "Switch"; position: Qt.vector3d(0, 90, 5); size: 10; text: "Switch"; on: true }
    Slide {
        id: volt
        objectName: "Voltage"
        position: Qt.vector3d(-42, 90, 24)
        length: 45
        from: 0; to: 12; value: 9; step: 0.5
        text: "Voltage"; unit: "V"
    }
    Slide {
        id: ohm
        objectName: "Resistance"
        position: Qt.vector3d(42, 90, 24)
        length: 45
        from: 0; to: 100; value: 25; step: 5
        text: "Resistor"; unit: "Ω"; digits: 0
        color: "#c98b4a"
    }

    Box3D {
        objectName: "Dials"
        position: Qt.vector3d(0, 126, -33)
        width: 104; height: 46; depth: 2
        color: "#303a48"
        pickable: true
    }
    Node {
        position: Qt.vector3d(0, 129, -31.5)
        scale: Qt.vector3d(0.1, 0.1, 0.1)
        Gauge {
            x: -490; y: -height
            width: 480; height: 400
            value: circuit.ampere
            unit: "A"
            ranges: [0.2, 1]
            showValue: true
        }
        Gauge {
            x: 10; y: -height
            width: 480; height: 400
            value: circuit.watt
            unit: "W"
            ranges: [1, 8]
            showValue: true
        }
    }
}
```
