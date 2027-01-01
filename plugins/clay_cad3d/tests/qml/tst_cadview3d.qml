// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// CadView3D from QML on tests/data/scene.dxf (#664): the scale that follows
// the file's unit, the up axis, where the file stands, the layers and their
// switches, what is drawn, which part a ray meets, and framing a camera. Runs on the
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

        // The triangles that are drawn: 12 of Housing, 60 of Tower, 4 of Roof and
        // 12 of Cover
        function drawn(v) { return v._drawn.shownTriangles }

        function test_switchingALayer() {
            compare(drawn(view), 76)
            view.setLayerVisible("Housing", false)
            verify(!view.layerVisible("Housing"))
            verify(!view.layers.find(x => x.name === "Housing").visible)
            compare(drawn(view), 64)

            // The choice holds when the file is read again.
            scene.reload()
            compare(drawn(view), 64)
            view.setLayerVisible("Housing", true)
            compare(drawn(view), 76)

            view.setLayerVisible("Cover", true)
            compare(drawn(view), 88)
            view.setLayerVisible("Cover", false)

            compare(view._lineBatch.count, 2)
            view.setLayerVisible("Outline", false)
            compare(view._lineBatch.count, 0)
            verify(!view._lineBatch.visible)
            view.setLayerVisible("Outline", true)
            compare(view._lineBatch.count, 2)

            // Nothing left to draw is no draw call
            for (const l of ["Housing", "Tower", "Roof"])
                view.setLayerVisible(l, false)
            compare(drawn(view), 0)
            compare(view._drawn.pieces.map(p => p.visible), [false])
            for (const l of ["Housing", "Tower", "Roof"])
                view.setLayerVisible(l, true)
            compare(view._drawn.pieces.map(p => p.visible), [true])
        }

        function test_anotherFileSwitchesItsOwnLayers() {
            // The file's own on/off flag counts until a choice is made, and
            // follows the file the view is given.
            const shown = name => swapping.layers.find(x => x.name === name).visible
            verify(!shown("Cover"))
            swapping.file = coverOn
            verify(shown("Cover"), "the second file switches Cover on, nothing was chosen")
            verify(swapping.layerVisible("Cover"))
            compare(drawn(swapping), 88)
            swapping.file = scene
            verify(!shown("Cover"))
            compare(drawn(swapping), 76)

            // A choice wins over the file's flag, in both directions, and
            // holds when another file is given.
            swapping.setLayerVisible("Housing", false)
            swapping.setLayerVisible("Cover", true)
            swapping.file = coverOn
            verify(!shown("Housing"))
            compare(drawn(swapping), 76)
            swapping.file = scene
            verify(shown("Cover"), "Cover was chosen on")
            compare(drawn(swapping), 76)
        }

        function test_lineWidthAfterARead() {
            const outline = view._lineBatch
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

        function test_oneModelForASmallFile() {
            compare(view._drawn.pieces.length, 1)
            const pieces = view._drawn.pieces
            compare(pieces[0].instancing, null)
            // An empty one draws nothing and has nothing to draw with
            compare(empty._drawn.pieces.length, 0)
            compare(empty._lineBatch.count, 0)
        }

        function test_readyAfterEveryRead() {
            // A file read again is drawn from what was read, not kept from before
            const before = view._drawn.pieces[0]
            readySpy.clear()
            scene.reload()
            readySpy.wait(1000)
            compare(readySpy.count, 1)
            verify(view._drawn.pieces[0] !== before)
            compare(drawn(view), 76)
        }

        // Straight down on something in the file, from above
        function down(v, x, y, length) {
            return v.castRay(Qt.vector3d(x, 5, -y), Qt.vector3d(0, -1, 0), length || 100)
        }

        function test_aRayMeetsAPart() {
            view.frame(cam)
            const tower = view.layers.length > 0 && scene.parts().find(p => p.layer === "Tower")
            verify(tower)
            const at = Qt.vector3d(tower.center.x, tower.center.y, 0).times(0.001)
            const met = down(view, at.x, at.y)
            verify(met.hit)
            compare(met.part.index, tower.index)
            compare(met.part.name, "MESH")
            compare(met.part.within, [])
            compare(met.layer, "Tower")
            verify(met.object, "the model it is drawn with")
            verify(fuzzy(met.normal.y, 1, 1e-3), String(met.normal))
            verify(fuzzy(met.position.y + met.distance, 5), met.position + " " + met.distance)
            // Not as far as that
            verify(!down(view, at.x, at.y, 1).hit)
            verify(!down(view, 5, 5).hit)
            // A layer that is not shown is gone through
            view.setLayerVisible("Tower", false)
            const under = down(view, at.x, at.y)
            verify(!under.hit || under.layer !== "Tower")
            view.setLayerVisible("Tower", true)
            // Where the view stands, turned and scaled
            view.position = Qt.vector3d(10, 1, 0)
            view.eulerRotation.y = 90
            view.scale = Qt.vector3d(2, 2, 2)
            const moved = view.castRay(Qt.vector3d(10 - 2 * at.y, 9, -2 * at.x), Qt.vector3d(0, -1, 0), 100)
            view.position = Qt.vector3d(0, 0, 0)
            view.eulerRotation.y = 0
            view.scale = Qt.vector3d(1, 1, 1)
            verify(moved.hit)
            compare(moved.part.index, tower.index)
            verify(fuzzy(moved.position.y, 1 + 2 * met.position.y, 1e-3), String(moved.position))
            verify(!empty.castRay(Qt.vector3d(0, 5, 0), Qt.vector3d(0, -1, 0), 100).hit)
        }

        function test_theHubAsksTheNearest() {
            const all = SceneHub.castRay(world, Qt.vector3d(0, 5000, 0), Qt.vector3d(0, -1, 0), 1e6)
            verify(all.hit)
            // The one that is a thousand times as large is met first
            verify(all.position.y > 100, String(all.position))
            verify(SceneHub.castRay(view, Qt.vector3d(0, 5000, 0), Qt.vector3d(0, -1, 0), 1e6).position.y < 1)
            view.visible = false
            compare(SceneHub.castRay(view, Qt.vector3d(0, 5000, 0), Qt.vector3d(0, -1, 0), 1e6).hit, undefined)
            view.visible = true
            compare(SceneHub.castRay(cam, Qt.vector3d(0, 5000, 0), Qt.vector3d(0, -1, 0), 1e6).hit, undefined)
        }

        function test_partsInsideEachOther() {
            tryCompare(plant, "status", CadFile.Ready, 20000)
            plantSpy.clear()
            plantView.file = plant
            tryCompare(plantSpy, "count", 1, 20000)
            // A handwheel is in a valve, and that in a bay. What is met from
            // above there is the wheel or what is over it.
            const wheel = plantView.findNamed("Handwheel", Qt.vector3d(0, 0, 0))
            verify(wheel.hit)
            compare(wheel.part.within.length, 2)
            verify(wheel.part.within[0].startsWith("Valve DN"), wheel.part.within.join())
            verify(wheel.part.within[1].startsWith("Bay "), wheel.part.within.join())
            verify(!plantView.findNamed("handwheel?", Qt.vector3d(0, 0, 0)).hit)
            const tank = plantView.findNamed("Tank", Qt.vector3d(0, 20, 0))
            const met = plantView.castRay(tank.middle.plus(Qt.vector3d(0, 20, 0)), Qt.vector3d(0, -1, 0), 100)
            compare(met.part.name, "Tank")
            verify(/^T-10[01]$/.test(met.part.attributes.TAG), JSON.stringify(met.part.attributes))
            compare(SceneHub.findNamed(world, "Tank", Qt.vector3d(0, 20, 0)).part.index, tank.part.index)
            // Through the top of the tank's layer
            plantView.setLayerVisible("Tanks", false)
            verify(!plantView.findNamed("Tank", Qt.vector3d(0, 20, 0)).hit)
            plantView.setLayerVisible("Tanks", true)
            plantView.file = missing
        }

        // What a headset does not see is not drawn (the tangents are of half of
        // what it sees)
        function test_whatIsBehindIsLeftOut() {
            tryCompare(plant, "status", CadFile.Ready, 20000)
            plantView.cellTriangles = 2000
            plantSpy.clear()
            plantView.file = plant
            tryCompare(plantSpy, "count", 1, 20000)
            const pieces = plantView._drawn.pieces
            verify(pieces.length > 20 && pieces.length <= 64, String(pieces.length))
            const seen = () => pieces.filter(p => p.visible).length
            compare(seen(), pieces.length)
            const up = Qt.vector3d(0, 0, 1)
            // From the middle one way and the other way: nothing is in both, but
            // what is beside the eye, and together it is less than all
            const look = x => plantView._drawn.lookFrom(Qt.vector3d(0, 0, 0), Qt.vector3d(x, 0, 0), up, 1, 1)
            look(1)
            const ahead = pieces.map(p => p.visible)
            look(-1)
            const behind = pieces.map(p => p.visible)
            verify(ahead.filter(v => v).length > 3 && behind.filter(v => v).length > 3)
            verify(ahead.filter((v, i) => v && behind[i]).length < pieces.length / 4)
            // From outside all of it, and away from it
            plantView._drawn.lookFrom(Qt.vector3d(-40000, 0, 0), Qt.vector3d(1, 0, 0), up, 1, 1)
            compare(seen(), pieces.length)
            plantView._drawn.lookFrom(Qt.vector3d(-40000, 0, 0), Qt.vector3d(-1, 0, 0), up, 1, 1)
            compare(seen(), 0)
            plantView._drawn.lookFromAnywhere()
            compare(seen(), pieces.length)

            // By itself, once somebody looks through a headset in this scene
            const head = headComponent.createObject(world, { x: 100 })
            SceneHub.headset = head
            head.eulerRotation.y = -90      // along x, away from the plant
            tryVerify(() => seen() === 0)
            head.eulerRotation.y = 90
            tryVerify(() => seen() === pieces.length)
            head.eulerRotation.y = -90
            tryVerify(() => seen() === 0)
            SceneHub.headset = null
            tryVerify(() => seen() === pieces.length)
            head.destroy()
            plantView.cellTriangles = 20000
            plantView.file = missing
        }

        Component { id: headComponent; Node {} }

        function test_blocksAndBodiesInALargeFile() {
            tryCompare(plant, "status", CadFile.Ready, 20000)
            verify(plant.triangleCount > 20000, "more than 20,000 triangles: " + plant.triangleCount)
            plantSpy.clear()
            plantView.file = plant
            verify(plantView._drawn.building, "it is built in the background")
            compare(plantSpy.count, 0)
            // The lines come with the surfaces. Looked at with each change of either,
            // so none of them goes by between two looks.
            verify(plant.polylineCount > 0)
            compare(plantView._lineBatch.count, 0)
            const seen = []
            const look = () => seen.push([plantView._lineBatch.count, plantView._drawn.pieces.length, plantSpy.count])
            plantView._lineBatch.countChanged.connect(look)
            plantView._drawn.piecesChanged.connect(look)
            // What is asked of the view meanwhile brings them no earlier
            plantView.lineWidth = 3
            plantView.setLayerVisible("Ground", true)
            compare(plantView._lineBatch.count, 0)
            tryCompare(plantSpy, "count", 1, 20000)
            plantView._lineBatch.countChanged.disconnect(look)
            plantView._drawn.piecesChanged.disconnect(look)
            plantView.lineWidth = 1.5
            verify(seen.length > 0)
            for (const [lines, pieces, readies] of seen) {
                verify(lines === 0 || pieces > 0, "lines before the surfaces: " + JSON.stringify(seen))
                compare(readies, 0, "ready() comes after both")
            }
            // Everything is there when ready() comes
            verify(!plantView._drawn.building)
            compare(drawn(plantView), plant.triangleCount)
            verify(plantView._drawn.pieces.length > 1)
            compare(plantView._lineBatch.count, plant.polylineCount)
            wait(50)
            compare(plantSpy.count, 1)
            // Two bays of 9 by 7 m; what sticks out of them stays within a metre
            verify(plantView.worldSize.x > 17 && plantView.worldSize.x < 19,
                   String(plantView.worldSize))
            // A file that comes before the surfaces of the last one are there shows
            // its own lines
            plantView.file = missing
            plantView.file = plant
            verify(plantView._drawn.building)
            plantView.file = scene
            tryCompare(plantView._lineBatch, "count", 2)
            tryVerify(() => plantView._drawn.pieces.length === 1)
            plantView.file = plant
            tryCompare(plantView._lineBatch, "count", plant.polylineCount, 20000)
            // An empty view while another file is being read
            plantView.file = missing
            compare(plantView._lineBatch.count, 0)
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
