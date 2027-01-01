// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// CadFile from QML on the files of tests/data (#663): what it reports, the
// buffers lines() and triangles() hand over, and its errors - a .dwg outside
// the dojo among them (#665). Runs on the
// minimal platform: no window.

import QtQuick
import QtTest
import Clayground.Cad

Item {
    id: root

    CadFile { id: meshes; source: "../data/meshes.dxf" }
    CadFile { id: linework; source: "../data/linework.dxf" }
    CadFile { id: missing; source: "../data/no-such-file.dxf" }
    CadFile { id: unset }
    CadFile { id: dwgSource; source: "../data/dwg-source.dxf" }
    CadFile { id: blocks; source: "../data/blocks.dxf" }
    CadFile { id: plant; source: "../data/plant-small.dxf" }
    // Outside the dojo nothing converts a .dwg (#665)
    CadFile { id: dwg; source: "../data/dwg-source.dwg" }

    TestCase {
        name: "CadFile"

        function test_status() {
            compare(meshes.status, CadFile.Ready)
            compare(meshes.errorString, "")
            compare(unset.status, CadFile.Null)
            compare(missing.status, CadFile.Error)
            verify(missing.errorString.indexOf("no-such-file.dxf") >= 0, missing.errorString)
        }

        function test_report() {
            compare(meshes.unit, "millimetres")
            compare(meshes.metersPerUnit, 0.001)
            compare(meshes.meshCount, 7)
            compare(meshes.triangleCount, 27)
            compare(meshes.polylineCount, 0)
            compare(meshes.size, Qt.vector3d(84, 15, 10))
            compare(meshes.warnings.length, 1)

            compare(linework.unit, "metres")
            compare(linework.polylineCount, 8)
            compare(linework.segmentCount, 85)
            compare(linework.extentsMin, Qt.vector3d(-6, -1, 0))
            compare(linework.extentsMax, Qt.vector3d(32, 12, 3))
            compare(linework.origin, Qt.vector3d(13, 5.5, 1.5))
            compare(linework.unknownEntities, { "INSERT": 1, "TEXT": 2 })
        }

        function test_layers() {
            const l = meshes.layers
            compare(l.map(x => x.name), ["0", "Body", "Glass", "Hidden"])
            compare(l[1].color, "#ff0000")
            compare(l[2].color, "#3366cc")
            compare(l[3].on, false)
            compare(l.map(x => x.triangles), [2, 16, 8, 1])
        }

        function test_lines_buffers() {
            const all = linework.lines()
            compare(all.count, 8)
            const starts = new Uint32Array(all.starts)
            compare(starts.length, 9)
            compare(starts[0], 0)
            compare(starts[1], 2)
            compare(starts[8], 2 + 16 + 7 + 24 + 24 + 14 + 4 + 2)
            compare(new Float32Array(all.positions).length, starts[8] * 3)

            // The LINE on Walls: (0, 0, 0) to (10, 0, 0), less the origin,
            // in the layer's yellow
            const p = new Float32Array(all.positions)
            compare([p[0], p[1], p[2], p[3]], [-13, -5.5, -1.5, -3])
            const c = new Uint8Array(all.colors)
            compare([c[0], c[1], c[2], c[3]], [255, 255, 0, 255])

            const doors = linework.lines("Doors")
            compare(doors.count, 2)
            const dc = new Uint8Array(doors.colors)
            compare([dc[0], dc[1], dc[2]], [0x00, 0xA0, 0xFF])

            compare(linework.lines("No such layer").count, 0)
        }

        function test_triangles_buffers() {
            const glass = meshes.triangles("Glass")
            compare(glass.count, 8)
            const idx = new Uint32Array(glass.indices)
            compare(idx.length, 24)
            const vertices = new Float32Array(glass.positions).length / 3
            compare(vertices, 6 + 6)
            for (let i = 0; i < idx.length; ++i)
                verify(idx[i] < vertices, "index " + idx[i] + " past " + vertices)
            // The pentagon has its own green, the polygon mesh the layer's
            // blue: the indices of the second mesh are shifted past the first
            verify(idx[12] >= 6)
            const c = new Uint8Array(glass.colors)
            compare([c[0], c[1], c[2]], [0, 255, 0])
            compare([c[6 * 4], c[6 * 4 + 1], c[6 * 4 + 2]], [0x33, 0x66, 0xCC])

            compare(meshes.triangles().count, 27)
        }

        function test_dwg_source() {
            compare(dwgSource.status, CadFile.Ready)
            compare(dwgSource.meshCount, 2)
            compare(dwgSource.triangleCount, 14)
            compare(dwgSource.layers.map(x => x.triangles), [0, 12, 2])
            compare(dwgSource.size, Qt.vector3d(250, 100, 100))
        }

        function test_parts() {
            const valves = blocks.parts("valve")
            compare(valves.length, 2)
            const v = valves[0]
            compare([v.name, v.type, v.layer, v.parent], ["Valve", "INSERT", "Valves", -1])
            compare(v.attributes, { "TAG": "V-1", "SIZE": "DN 50" })
            compare(v.complete, true)
            compare(v.missing, {})
            compare(v.size, Qt.vector3d(1, 0, 0))
            // Relative to the origin, as the shapes are
            compare(v.position.plus(blocks.origin), Qt.vector3d(0, 0, 0))
            compare(blocks.part(v.index).handle, v.handle)
            compare(blocks.part(-1), {})
            compare(blocks.part(blocks.partCount), {})

            const crate = blocks.parts("Crate")[0]
            compare(crate.complete, false)
            compare(crate.missing, { "freeform faces": 1 })
            compare(blocks.parts().length, blocks.partCount)
            compare(blocks.incompletePartCount, blocks.parts().filter(p => !p.complete).length)
        }

        function test_plant() {
            compare(plant.status, CadFile.Ready)
            compare(plant.unknownEntities, {})
            compare(plant.warnings, [])
            compare(plant.incompletePartCount, 0)
            compare(plant.partCount, 354)
            compare(plant.parts("Pump").map(p => p.attributes.TAG),
                    ["P-101", "P-111", "P-201", "P-211"])
            // A straight pipe has a name of its own and says which line it is on
            const pipes = plant.parts().filter(p => p.name.startsWith("Pipe "))
            compare(pipes.length, 24)
            for (const p of pipes) {
                verify(/^Pipe DN(100|50) x [\d.]+$/.test(p.name), p.name)
                verify(/^L-\d+$/.test(p.attributes.LINE), p.attributes.LINE)
                // As long as its name says
                const long = Math.max(p.size.x, p.size.y, p.size.z)
                verify(Math.abs(long - Number(p.name.split(" x ")[1])) < 0.01, p.name + ": " + long)
            }
            const bay = plant.part(plant.parts("Tank")[1].parent)
            compare(bay.name, "Bay 2")
            // The layers a part stands on, not layer 0 its shapes are drawn on
            const on = name => plant.layers.find(l => l.name === name)
            compare(on("0").triangles, 0)
            verify(on("Valves").triangles > 1000)
            compare(plant.triangles().count, plant.triangleCount)
        }

        function test_dwg_outside_dojo() {
            compare(dwg.status, CadFile.Error)
            verify(dwg.errorString.indexOf("only in the dojo") >= 0, dwg.errorString)
            verify(dwg.errorString.indexOf("CLAY_DWG_CONVERTER") >= 0, dwg.errorString)
        }

        function test_tolerance_reads_again() {
            const before = linework.segmentCount
            linework.tolerance = 0.01
            verify(linework.segmentCount > before)
            linework.tolerance = 0
            compare(linework.segmentCount, before)
        }
    }
}
