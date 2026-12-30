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

- **"Floor at x 120, z -40, asked from x 0, z 300"** is the floor, at the place they point at, and
  where they stand. "Put it there" means that place.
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

- `pickable: true` on every `Model` and `Box3D`. What is not pickable cannot be pointed at, and people
  walk through it.
- Light and shadow are there. Add a light only when it is a lamp, a `PointLight` with
  `brightness` of 1 to 5 and no shadow, and only a few.
- Use only what these examples import. There is no network, no file and no camera in a part.
- Colours by name or as `"#e0483d"`. The room is light, so take full colours and no white.
- A headset draws the scene 72 times a second: stay below some 200 models in all. For many
  equal things use one `Repeater3D`.

## Shapes

Qt's shapes are 100 large, so `scale` 0.3 is 30 cm. `#Cube`, `#Sphere` and `#Cylinder` have their
place in their middle, `#Cone` in the middle of its foot. `#Rectangle` stands upright and is seen from
the front only. `Box3D` is as large as you say, and its place is the middle of its foot.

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
