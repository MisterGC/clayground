// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// CadView3D from QML on tests/data/scene.dxf (#664): the scale that follows
// the file's unit, the up axis, where the file stands, the layers and their
// switches, what is drawn per layer, and framing a camera. Runs on the
// minimal platform: nothing is drawn, the scene graph is checked.
//
// scene.dxf is in millimetres with Z up; its extents are x -430..550,
// y -490..490, z -5..340, so its size is 980 x 980 x 345 mm.

import QtQuick
import QtQuick3D
import QtTest
import Clayground.Cad
import Clayground.Cad3d
import Clayground.Canvas3D

Item {
    id: root
    width: 400
    height: 300

    CadFile { id: scene; source: "../data/scene.dxf" }
    CadFile { id: missing; source: "../data/no-such-file.dxf" }
    // scene.dxf with Cover switched on
    CadFile { id: coverOn; source: "../data/scene-cover-on.dxf" }

    // The made-up plant of the reader's tests (#855): blocks and solid bodies.
    // Read this finely its layers are large enough to be built beside the
    // picture.
    CadFile { id: plant; source: "../../../clay_cad/tests/data/plant-small.dxf"; tolerance: 0.3 }

    Node {
        id: world
        CadView3D { id: plantView }
        CadView3D { id: view; file: scene }
        CadView3D { id: yUp; file: scene; upAxis: CadView3D.YUp }
        CadView3D { id: oneToOne; file: scene; fileUnitsPerWorldUnit: 1 }
        CadView3D { id: empty; file: missing }
        // scene.dxf at a hundredth of its size: under a centimetre.
        CadView3D { id: tiny; file: scene; fileUnitsPerWorldUnit: 100000 }
        CadView3D { id: swapping; file: scene }

        PerspectiveCamera { id: cam; fieldOfView: 60; eulerRotation: Qt.vector3d(-30, 40, 0) }
        PerspectiveCamera { id: tinyCam; fieldOfView: 60; eulerRotation: Qt.vector3d(-30, 40, 0) }
        OrbitCamera3D { id: orbit; pitch: 35; yaw: 30; smoothMs: 0; travelMs: 0 }
        OrbitCamera3D { id: tinyOrbit; pitch: 35; yaw: 30; smoothMs: 0; travelMs: 0 }
    }

    SignalSpy { id: plantSpy; target: plantView; signalName: "ready" }
    SignalSpy { id: readySpy; target: view; signalName: "ready" }

    function fuzzy(a, b, eps) { return Math.abs(a - b) <= (eps === undefined ? 1e-4 : eps) }

    function named(node, name, out) {
        out = out || []
        for (let i = 0; i < node.children.length; ++i) {
            const c = node.children[i]
            if (c.objectName === name)
                out.push(c)
            named(c, name, out)
        }
        return out
    }

    // What a corner list spans, per axis.
    function span(points) {
        const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity]
        for (const p of points) {
            const v = [p.x, p.y, p.z]
            for (let k = 0; k < 3; ++k) {
                lo[k] = Math.min(lo[k], v[k])
                hi[k] = Math.max(hi[k], v[k])
            }
        }
        return { lo: lo, hi: hi }
    }

    TestCase {
        name: "CadView3D"
        when: scene.status === CadFile.Ready

        function test_scaleFollowsTheUnit() {
            compare(scene.unit, "millimetres")
            compare(view.fileUnitsPerWorldUnit, 1000)
            verify(fuzzy(view.worldSize.x, 0.98) && fuzzy(view.worldSize.y, 0.345)
                   && fuzzy(view.worldSize.z, 0.98), String(view.worldSize))
            compare(oneToOne.worldSize, Qt.vector3d(980, 345, 980))
        }

        function test_upAxis() {
            compare(view.upAxis, CadView3D.ZUp)
            verify(fuzzy(yUp.worldSize.y, 0.98) && fuzzy(yUp.worldSize.z, 0.345),
                   String(yUp.worldSize))
        }

        function test_standsOnTheOrigin() {
            // Z up: the file's z becomes height, its x stays x, and its y
            // points away from the viewer (-z of the scene).
            const s = span(view.corners())
            compare(view.corners().length, 8)
            verify(fuzzy(s.lo[1], 0) && fuzzy(s.hi[1], 0.345), "height " + s.lo[1] + ".." + s.hi[1])
            verify(fuzzy(s.lo[0], -0.49) && fuzzy(s.hi[0], 0.49), "x " + s.lo[0] + ".." + s.hi[0])
            verify(fuzzy(s.lo[2], -0.49) && fuzzy(s.hi[2], 0.49), "z " + s.lo[2] + ".." + s.hi[2])

            const y = span(yUp.corners())
            verify(fuzzy(y.lo[1], 0) && fuzzy(y.hi[1], 0.98), "Y up height " + y.lo[1] + ".." + y.hi[1])
            verify(fuzzy(y.lo[2], -0.1725) && fuzzy(y.hi[2], 0.1725), "Y up z " + y.lo[2] + ".." + y.hi[2])

            // The view is a Node: moving it moves the file.
            view.position = Qt.vector3d(10, 0, 0)
            const moved = span(view.corners())
            view.position = Qt.vector3d(0, 0, 0)
            verify(fuzzy(moved.lo[0], 9.51), "moved x " + moved.lo[0])

            compare(empty.corners(), [])
            compare(empty.layers, [])
            compare(empty.worldSize, Qt.vector3d(0, 0, 0))
        }

        function test_layers() {
            const l = view.layers
            compare(l.map(x => x.name), ["0", "Housing", "Tower", "Roof", "Outline", "Cover"])
            compare(l.map(x => x.triangles), [0, 12, 60, 4, 0, 12])
            compare(l.map(x => x.polylines), [0, 0, 0, 0, 2, 0])
            // Cover is switched off in the file, so it starts hidden.
            compare(l.map(x => x.visible), [true, true, true, true, true, false])
            compare(l[1].color, "#ff0000")
        }

        function test_switchingALayer() {
            const node = named(world, "cadLayer:Housing").find(n => n.parent.parent === view
                                                                   || isIn(n, view))
            verify(node)
            verify(node.visible)
            view.setLayerVisible("Housing", false)
            verify(!view.layerVisible("Housing"))
            verify(!view.layers.find(x => x.name === "Housing").visible)
            verify(!node.visible)

            // The choice holds when the file is read again.
            scene.reload()
            const again = named(world, "cadLayer:Housing").find(n => isIn(n, view))
            verify(!again.visible)
            view.setLayerVisible("Housing", true)
            verify(again.visible)

            view.setLayerVisible("Cover", true)
            verify(named(world, "cadLayer:Cover").find(n => isIn(n, view)).visible)
            view.setLayerVisible("Cover", false)
        }

        function test_anotherFileSwitchesItsOwnLayers() {
            // The file's own on/off flag counts until a choice is made, and
            // follows the file the view is given.
            const shown = name => swapping.layers.find(x => x.name === name).visible
            const node = name => named(world, "cadLayer:" + name).find(n => isIn(n, swapping))
            verify(!shown("Cover"))
            swapping.file = coverOn
            verify(shown("Cover"), "the second file switches Cover on, nothing was chosen")
            verify(swapping.layerVisible("Cover"))
            verify(node("Cover").visible)
            swapping.file = scene
            verify(!shown("Cover"))

            // A choice wins over the file's flag, in both directions, and
            // holds when another file is given.
            swapping.setLayerVisible("Housing", false)
            swapping.setLayerVisible("Cover", true)
            swapping.file = coverOn
            verify(!shown("Housing"))
            verify(!node("Housing").visible)
            swapping.file = scene
            verify(shown("Cover"), "Cover was chosen on")
            verify(node("Cover").visible)
        }

        function test_lineWidthAfterARead() {
            const outline = named(world, "cadLines:Outline").find(n => isIn(n, view))
            // The line table sits on the batch's inner Model.
            let table = null
            for (let i = 0; i < outline.children.length; ++i)
                if (outline.children[i].instancing && outline.children[i].instancing.clayInspect)
                    table = table || outline.children[i].instancing
            verify(table)
            const widths = () => table.clayInspect().lines.map(l => l.width)
            compare(widths(), [1.5, 1.5])
            view.lineWidth = 4
            compare(widths(), [4, 4])
            view.lineWidth = 1.5
            compare(widths(), [1.5, 1.5])
        }

        function isIn(node, ancestor) {
            for (let n = node; n; n = n.parent)
                if (n === ancestor)
                    return true
            return false
        }

        function test_oneObjectPerLayerAndKind() {
            // A mesh Model where a layer has triangles, a LineBatch3D where it
            // has line work, and nothing drawn for the other kind.
            const meshes = ["0", "Housing", "Tower", "Roof", "Outline", "Cover"].map(
                n => named(world, "cadMesh:" + n).filter(m => isIn(m, view)))
            const lines = ["0", "Housing", "Tower", "Roof", "Outline", "Cover"].map(
                n => named(world, "cadLines:" + n).filter(m => isIn(m, view)))
            compare(meshes.map(m => m.length), [1, 1, 1, 1, 1, 1])
            compare(lines.map(m => m.length), [1, 1, 1, 1, 1, 1])
            compare(meshes.map(m => m[0].visible), [false, true, true, true, false, true])
            compare(lines.map(m => m[0].visible), [false, false, false, false, true, false])
            compare(meshes[2][0].geometry.triangleCount, 60)
            compare(lines[4][0].count, 2)
        }

        function test_readyAfterEveryRead() {
            // A file read again is drawn from what was read: the layers are
            // built anew, not kept from before.
            const before = named(world, "cadMesh:Tower").find(n => isIn(n, view))
            readySpy.clear()
            scene.reload()
            readySpy.wait(1000)
            compare(readySpy.count, 1)
            const after = named(world, "cadMesh:Tower").find(n => isIn(n, view))
            verify(after && after !== before)
            compare(after.geometry.triangleCount, 60)
        }

        function test_blocksAndBodiesInLargeLayers() {
            tryCompare(plant, "status", CadFile.Ready, 20000)
            const wanted = plant.layers.map(l => l.triangles)
            verify(Math.max(...wanted) > 20000, "a layer of more than 20,000: " + wanted)
            plantSpy.clear()
            plantView.file = plant
            const meshes = plant.layers.map(l => named(world, "cadMesh:" + l.name)
                                                 .find(n => isIn(n, plantView)).geometry)
            verify(meshes.some(m => m.building), "the largest are built in the background")
            compare(plantSpy.count, 0)
            tryCompare(plantSpy, "count", 1, 20000)
            // Every mesh is there when ready() comes
            compare(meshes.map(m => m.building), wanted.map(() => false))
            compare(meshes.map(m => m.triangleCount), wanted)
            wait(50)
            compare(plantSpy.count, 1)
            // Two bays of 9 by 7 m; what sticks out of them stays within a metre
            verify(plantView.worldSize.x > 17 && plantView.worldSize.x < 19,
                   String(plantView.worldSize))
            // An empty view while another file is being read
            plantView.file = missing
            compare(plantView.layers, [])
        }

        function test_framePlainCamera() {
            const forward = cam.forward
            verify(view.frame(cam))
            // Same direction, backed off from the centre of the box.
            verify(cam.forward.minus(forward).length() < 1e-4)
            const centre = Qt.vector3d(0, 0.1725, 0)
            const toCamera = cam.scenePosition.minus(centre)
            verify(toCamera.normalized().plus(cam.forward).length() < 1e-3,
                   "the camera does not look at the centre")
            const radius = Math.sqrt(0.98 * 0.98 * 2 + 0.345 * 0.345) / 2
            const expected = radius / Math.sin(30 * Math.PI / 180) * 1.1
            verify(fuzzy(toCamera.length(), expected, 1e-3), toCamera.length() + " vs " + expected)
            verify(cam.clipNear < toCamera.length() - radius, "near plane " + cam.clipNear)
            verify(cam.clipFar > toCamera.length() + radius, "far plane " + cam.clipFar)
            verify(!empty.frame(cam))
        }

        function test_frameOrbitCamera() {
            // The rig's limits are made for a room; a file under a metre is
            // smaller than its minimum distance and height.
            orbit.maxDistance = 0.5
            verify(view.frame(orbit))
            verify(orbit.minDistance <= 0.25 && orbit.minHeight <= 0.25)
            verify(orbit.goalDistance > 0.5 && orbit.goalDistance < 5, "distance " + orbit.goalDistance)
            verify(orbit.maxDistance >= orbit.goalDistance)
            compare(orbit.goalPitch, 35)
            compare(orbit.goalYaw, 30)
            const radius = Math.sqrt(0.98 * 0.98 * 2 + 0.345 * 0.345) / 2
            verify(orbit.camera.clipNear < orbit.goalDistance - radius,
                   "near plane " + orbit.camera.clipNear + " at distance " + orbit.goalDistance)
            verify(orbit.camera.clipFar > orbit.goalDistance + radius)
        }

        function test_frameTinyFile() {
            // Qt's cameras start with a near plane of 10 units; a file under
            // a centimetre, framed from a few centimetres, has to be in front
            // of the near plane after framing.
            const radius = Math.sqrt(0.0098 * 0.0098 * 2 + 0.00345 * 0.00345) / 2
            verify(tiny.frame(tinyCam))
            const d = tinyCam.scenePosition.minus(tiny.corners()[0]).length()
            verify(tinyCam.clipNear < d, "plain camera: near plane " + tinyCam.clipNear
                                         + ", file corner at " + d)
            verify(tinyCam.clipFar / tinyCam.clipNear <= 1e6 + 1,
                   "near " + tinyCam.clipNear + " far " + tinyCam.clipFar)

            verify(tiny.frame(tinyOrbit))
            verify(tinyOrbit.goalDistance < 0.1, "distance " + tinyOrbit.goalDistance)
            verify(tinyOrbit.camera.clipNear < tinyOrbit.goalDistance - radius,
                   "orbit: near plane " + tinyOrbit.camera.clipNear + " at distance "
                   + tinyOrbit.goalDistance)
        }
    }
}
