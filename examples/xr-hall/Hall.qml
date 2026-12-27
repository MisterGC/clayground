// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The scene itself: an exhibition hall, one unit a centimetre. It names no view
// and no camera, so Headset.qml shows it in a headset and Sandbox.qml in a
// window.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Canvas3D
import "sizes.js" as Sizes

Node {
    id: hall

    readonly property color sky: "#c8d6e0"

    // The headset view this is shown in, or null in a window. Looked up, as a
    // tool may move the scene from one to the other.
    property XrView headset: null
    onParentChanged: {
        let node = parent;
        while (node && !(node instanceof XrView)) node = node.parent;
        headset = node;
    }
    // Whether the hardware makes sRGB of what flat.frag writes
    readonly property bool linear: headset !== null && headset.encodesColors === true

    // Puts somebody before the nth exhibit, looking at it
    function visit(walker, n) {
        const e = Sizes.exhibits[n];
        walker.placeHead(Qt.vector3d(e.at[0], e.floor, e.at[1] + 230), 0);
    }

    component Flat: CustomMaterial {
        property bool many: false       // for an instanced model
        property color tint: "white"
        property real encode: hall.linear ? 0 : 1
        shadingMode: CustomMaterial.Unshaded
        vertexShader: many ? "flat_many.vert" : "flat.vert"
        fragmentShader: "flat.frag"
    }
    // A box around its middle, met by the rays of whoever walks
    component Box: Model {
        id: box
        property vector3d size
        property color tint: "#d8d4cb"
        source: "#Cube"
        scale: size.times(0.01)
        pickable: true
        materials: Flat { tint: box.tint }
    }

    readonly property real wide: Sizes.hall.width
    readonly property real deep: Sizes.hall.depth
    readonly property real high: Sizes.hall.height

    Box { objectName: "Floor"; y: -10; size: Qt.vector3d(hall.wide, 20, hall.deep); tint: "#a9adb0" }
    Box { objectName: "Ceiling"; y: hall.high + 10; size: Qt.vector3d(hall.wide, 20, hall.deep); tint: "#e9e7e2" }
    Repeater3D {
        model: [-1, 1]
        Node {
            required property int modelData
            Box { objectName: "Side wall"; x: modelData * (hall.wide / 2 + 10); y: hall.high / 2; size: Qt.vector3d(20, hall.high, hall.deep) }
            Box { objectName: modelData < 0 ? "Back wall" : "Front wall"; z: modelData * (hall.deep / 2 + 10); y: hall.high / 2
                  size: Qt.vector3d(hall.wide, hall.high, 20) }
        }
    }

    // ---------------------------------------------------- what is instanced

    component At: InstanceListEntry {}
    Component { id: at; At {} }
    function fill(list, places) { list.instances = places.map(p => at.createObject(list, p)); }

    // Rays meet the instances as well: a panel keeps clear of them, and a stick
    // walks around
    readonly property alias columns: columns
    Model {
        objectName: "Column"
        source: "#Cylinder"
        pickable: true
        instancing: InstanceList { id: columns }
        materials: Flat { many: true; tint: "#f1eee6" }
        Component.onCompleted: {
            const c = Sizes.columns, places = [];
            for (let i = 0; i < c.across; ++i) for (let k = 0; k < c.along; ++k)
                places.push({ position: Qt.vector3d((i - (c.across - 1) / 2) * c.apart, hall.high / 2, 550 - k * 500),
                              scale: Qt.vector3d(c.radius / 50, hall.high / 100, c.radius / 50) });
            hall.fill(columns, places);
        }
    }
    // A lamp over every square, and a joint in the floor every two metres
    Model {
        source: "#Cube"
        instancing: InstanceList { id: strips }
        materials: Flat { many: true; tint: "#fffbe9" }
        Component.onCompleted: {
            const places = [];
            for (let x = -1200; x <= 1200; x += 600) for (let z = -750; z <= 750; z += 300)
                places.push({ position: Qt.vector3d(x, hall.high - 3, z), scale: Qt.vector3d(1.6, 0.05, 0.2) });
            for (let x = -1200; x <= 1200; x += 200)
                places.push({ position: Qt.vector3d(x, 0, 0), scale: Qt.vector3d(0.015, 0.004, hall.deep / 100) });
            hall.fill(strips, places);
        }
    }

    // ---------------------------------------------------- the gallery and its stairs

    readonly property real edge: -hall.deep / 2 + Sizes.gallery.depth
    readonly property int steps: Math.round(Sizes.gallery.height / Sizes.stairs.rise)
    readonly property real stairsX: hall.wide / 2 - Sizes.stairs.width / 2
    Box {
        objectName: "Gallery"
        position: Qt.vector3d(0, Sizes.gallery.height - 10, hall.edge - Sizes.gallery.depth / 2)
        size: Qt.vector3d(hall.wide, 20, Sizes.gallery.depth)
        tint: "#8f8577"
    }
    Box {
        objectName: "Railing"
        position: Qt.vector3d(-Sizes.stairs.width / 2, Sizes.gallery.height + 50, hall.edge + 3)
        size: Qt.vector3d(hall.wide - Sizes.stairs.width, 100, 6)
        tint: "#5c6670"
    }
    Repeater3D {
        model: hall.steps - 1
        Box {
            required property int index
            objectName: "Stairs"
            readonly property real top: (index + 1) * Sizes.stairs.rise
            position: Qt.vector3d(hall.stairsX, top / 2, hall.edge + (hall.steps - 1.5 - index) * Sizes.stairs.tread)
            size: Qt.vector3d(Sizes.stairs.width, top, Sizes.stairs.tread)
            tint: index % 2 ? "#8f8577" : "#9b9183"
        }
    }

    // ---------------------------------------------------- the exhibits and their names

    Repeater3D {
        model: Sizes.exhibits
        Model {
            required property var modelData
            readonly property bool upright: modelData.shape === "#Cone"      // stands on its origin
            objectName: modelData.name
            source: modelData.shape
            position: Qt.vector3d(modelData.at[0], modelData.floor + (upright ? 0 : modelData.size[1] / 2), modelData.at[1])
            scale: Qt.vector3d(modelData.size[0], modelData.size[1], modelData.size[2]).times(0.01)
            pickable: true
            materials: Flat { tint: modelData.color }
        }
    }
    LabelBatch3D {
        sizeMode: LabelBatch3D.World
        pill: true
        halo: false
        Component.onCompleted: setLabels(Sizes.exhibits.map(e => ({ text: e.name, size: 13,
            position: Qt.vector3d(e.at[0], e.floor + e.size[1] + 30, e.at[1]) })))
    }
}
