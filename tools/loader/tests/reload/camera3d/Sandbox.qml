// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// 3D camera reload sandbox (#662): which cameras look where they looked
// after a reload.
//
// - world:   a ClayWorld3d with a free camera - kept by the world's own part
// - still:   a ClayWorld3d with keepCameraState: false - starts where its code
//            puts it
// - orbit:   an OrbitCamera3D with a stateName - keeps pivot, yaw, pitch and
//            distance
// - plain:   an OrbitCamera3D without one - starts fresh
// - persp:   a plain PerspectiveCamera kept by a SceneState part of its own,
//            the manual's example as it stands there
//
// The root has neither viewState() nor applyViewState().
// run_camera3d_reload_test.py drives it through the loader's inspector. By
// hand: ./build/bin/claydojo --sbx tools/loader/tests/reload/camera3d/Sandbox.qml,
// click to move every camera, save this file, and the kept ones stay.

import QtQuick
import QtQuick3D
import Clayground.Common
import Clayground.Canvas3D
import Clayground.World

Item {
    id: root
    width: 900; height: 600

    Grid {
        anchors.fill: parent
        columns: 3

        ClayWorld3d {
            id: world
            width: 300; height: 300
            components: new Map()
            // the code places the camera when it is completed; the world's
            // part puts it back afterwards
            Component.onCompleted: {
                camera.position = Qt.vector3d(0, 30, 30);
                camera.lookAt(Qt.vector3d(0, 0, 0));
            }
        }

        ClayWorld3d {
            id: still
            width: 300; height: 300
            components: new Map()
            stateName: "still"
            keepCameraState: false
            Component.onCompleted: {
                camera.position = Qt.vector3d(0, 40, 20);
                camera.eulerRotation = Qt.vector3d(-60, 0, 0);
            }
        }

        View3D {
            width: 300; height: 300
            camera: orbit.camera
            OrbitCamera3D { id: orbit; stateName: "orbit"; distance: 60; pitch: 30 }
            Model { source: "#Cube"; materials: PrincipledMaterial { baseColor: "#c84" } }
        }

        View3D {
            width: 300; height: 300
            camera: plain.camera
            OrbitCamera3D { id: plain; distance: 60; pitch: 30 }
            Model { source: "#Cube"; materials: PrincipledMaterial { baseColor: "#48c" } }
        }

        View3D {
            width: 300; height: 300
            camera: persp
            PerspectiveCamera { id: persp; position: Qt.vector3d(0, 0, 300) }
            Model { source: "#Sphere"; materials: PrincipledMaterial { baseColor: "#4c8" } }
        }
    }

    // A camera of its own: its position and eulerRotation as plain numbers,
    // so they survive being written to a file.
    SceneState {
        name: "camera"
        save: () => {
            const p = persp.position, r = persp.eulerRotation;
            return { position: [p.x, p.y, p.z], eulerRotation: [r.x, r.y, r.z] };
        }
        load: (s) => {
            persp.position = Qt.vector3d(s.position[0], s.position[1], s.position[2]);
            persp.eulerRotation = Qt.vector3d(s.eulerRotation[0], s.eulerRotation[1],
                                              s.eulerRotation[2]);
        }
    }

    // Moves every camera somewhere its code does not put it.
    function move() {
        world.camera.position = Qt.vector3d(12.5, 7.25, -3.5);
        world.camera.eulerRotation = Qt.vector3d(-20, 135, 5);
        still.camera.position = Qt.vector3d(-8, 3, 2);
        still.camera.eulerRotation = Qt.vector3d(-10, -45, 0);
        // a glide the test catches mid-way: the goal comes back
        orbit.applyState({ yaw: 70, pitch: 55, distance: 42, px: 3, py: 1, pz: -2 });
        plain.applyState({ yaw: -40, pitch: 20, distance: 90, px: -5, py: 0, pz: 4 });
        persp.position = Qt.vector3d(40, -15, 120);
        persp.eulerRotation = Qt.vector3d(10, 20, -30);
        return 1;
    }

    MouseArea { anchors.fill: parent; onClicked: root.move() }

    // ---- what the test reads --------------------------------------------

    function _node(n) {
        const p = n.position, r = n.eulerRotation, q = n.rotation;
        return { p: [p.x, p.y, p.z], e: [r.x, r.y, r.z], q: [q.scalar, q.x, q.y, q.z] };
    }
    function _rig(o) {
        return { yaw: o.yaw, pitch: o.pitch, distance: o.distance,
                 pivot: [o.pivot.x, o.pivot.y, o.pivot.z],
                 goal: o.state(), cam: _node(o) };
    }
    function probe() {
        return { world: _node(world.camera), worldFree: world.freeCamera,
                 still: _node(still.camera),
                 orbit: _rig(orbit), plain: _rig(plain),
                 persp: _node(persp),
                 restoring: Clayground.restoring,
                 hasViewState: typeof root.viewState === "function" };
    }
}
