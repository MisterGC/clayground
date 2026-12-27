// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The CAD example (#666): its drawing is read, the layer list switches
// layers through its check boxes, the scale slider draws the drawing at
// another size beside a figure that stays where the drawing puts it, and
// what the reader leaves out is listed. Runs on the minimal platform:
// nothing is drawn, the scene graph is checked.

import QtQuick
import QtTest
import Clayground.Cad
import ".."

Item {
    id: root
    width: 1200
    height: 800

    Sandbox { id: sandbox }

    TestCase {
        name: "CadExample"
        when: windowShown

        readonly property var cad: sandbox.cadView
        readonly property var drawing: sandbox.cadView.file

        function fuzzy(a, b) { return Math.abs(a - b) <= 1e-4 }

        function box(name) {
            const list = sandbox.layerList
            for (let i = 0; i < list.count; ++i) {
                if (list.itemAt(i).modelData.name === name)
                    return list.itemAt(i).toggle
            }
            return null
        }

        function init() {
            sandbox.scaleSlider.value = 0
        }

        function test_reads_the_drawing() {
            compare(drawing.status, CadFile.Ready, drawing.errorString)
            compare(drawing.unit, "millimetres")
            compare(cad.layers.map(l => l.name),
                    ["0", "Floor", "Walls", "Glass", "Roof", "Plan", "Garden", "Grid", "Notes"])
            verify(drawing.triangleCount > 0)
            verify(drawing.segmentCount > 0)
            compare(drawing.warnings.length, 0, drawing.warnings.join("; "))
            // The pavilion is 4.2 m to its ridge
            verify(fuzzy(cad.worldSize.y, 4.2), "height " + cad.worldSize.y)
        }

        function test_one_row_per_layer() {
            compare(sandbox.layerList.count, cad.layers.length)
        }

        function test_check_boxes_switch_layers() {
            // Grid is switched off in the file, so its box starts unchecked
            verify(!box("Grid").checked)
            verify(!cad.layerVisible("Grid"))
            box("Grid").click()
            verify(cad.layerVisible("Grid"))
            verify(box("Grid").checked)

            verify(box("Roof").checked)
            box("Roof").click()
            verify(!cad.layerVisible("Roof"))
            verify(!box("Roof").checked)
            box("Roof").click()
            verify(cad.layerVisible("Roof"))
        }

        function test_scale_slider() {
            // Numbers, not the vector: a value read from a property follows it
            const real = { x: cad.worldSize.x, y: cad.worldSize.y }
            const at = { x: sandbox.figure.x, z: sandbox.figure.z }
            sandbox.scaleSlider.value = 1
            verify(fuzzy(cad.worldSize.x, 2 * real.x), "width " + cad.worldSize.x)
            verify(fuzzy(cad.worldSize.y, 2 * real.y))
            verify(fuzzy(sandbox.figure.x, 2 * at.x))
            verify(fuzzy(sandbox.figure.z, 2 * at.z))
            // The figure keeps its own size: it is what the drawing is judged by
            verify(fuzzy(sandbox.figure.height, 1.8))
            sandbox.scaleSlider.value = -3
            verify(fuzzy(cad.worldSize.x, real.x / 8), "width " + cad.worldSize.x)
        }

        function test_lists_what_is_not_read() {
            compare(sandbox.notRead.text, "TEXT 2")
        }
    }
}
