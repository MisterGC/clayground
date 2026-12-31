# lab

An experiment to try out: a model that follows a law, sliders for what can be changed, and curves of what comes out.

Take the real formula and real units, and keep it in one function that goes one step of time. All time comes from the
`SimClock` and never from a `Timer`: then the same settings always give the same result.

| `Parameter` | |
|---|---|
| `name`, `value`, `from`, `to`, `unit` | something that can be changed. `ParamPanel {}` has a slider for each |

| `Probe` | |
|---|---|
| `name`, `unit`, `expr` | something that is measured: `expr: () => number` |

| `SimClock` | |
|---|---|
| `fixedStep` | how long one step is, in seconds |
| `onStepped` | `dt => ...`, does one step |
| `time`, `sampleInterval` | how much time went by, and how often the probes are read |
| `reset()`, `wasReset()` | begins anew: `onWasReset` puts the model back |

| `Plot2D` | |
|---|---|
| `probes` | the names of the probes it draws |
| `windowSeconds` | how much time it shows |

There is one `SimClock` in a sandbox. Do not call a property of your own `x`, `y`, `width` or anything else its type has
already. `Lab.p("name")` is the value of a parameter, and `Lab.set("name", value)` sets it.
`LabTheme` has the colours and sizes of a lab. The ground of a lab in 3D is a `LabStage3D`, whose `environment` goes to the
`View3D`. Dials and digits are on the page `instruments`.

```qml
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import Clayground.Lab

Item {
    id: lab
    anchors.fill: parent

    // A mass on a spring: m * a = -k * position - c * speed, with m = 1 kg
    property real position: 1.5
    property real speed: 0
    Parameter { name: "stiffness"; value: 6; from: 0.5; to: 30; unit: "N/m" }
    Parameter { name: "damping"; value: 0.3; from: 0; to: 4; unit: "N·s/m" }
    SimClock {
        id: clock
        fixedStep: 1 / 60
        sampleInterval: 0.05
        onStepped: dt => {
            lab.speed += (-Lab.p("stiffness") * lab.position - Lab.p("damping") * lab.speed) * dt;
            lab.position += lab.speed * dt;
        }
        onWasReset: { lab.position = 1.5; lab.speed = 0; }
    }
    Probe { name: "position"; unit: "m"; expr: () => lab.position }

    View3D {
        anchors.fill: parent
        environment: stage.environment
        camera: rig.camera
        LabStage3D { id: stage; cellSize: 1; workExtent: Qt.vector2d(16, 8) }
        OrbitCamera3D { id: rig; distance: 16; pitch: 30; minDistance: 5 }
        Box3D { objectName: "Wall"; x: -5; width: 0.4; height: 2; depth: 2; color: LabTheme.muted; useToonShading: true; pickable: true }
        Line3D { coords: [Qt.vector3d(-5, 0.5, 0), Qt.vector3d(lab.position - 0.5, 0.5, 0)]; color: LabTheme.ink; width: 0.12 }
        Box3D { objectName: "Mass"; x: lab.position; width: 1; height: 1; depth: 1; color: LabTheme.primary; useToonShading: true; pickable: true }
    }
    ParamPanel { anchors { top: parent.top; right: parent.right; margins: LabTheme.spaceXl } }
    Plot2D {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: LabTheme.spaceXl }
        height: 160
        probes: ["position"]
        windowSeconds: 15
    }
}
```
