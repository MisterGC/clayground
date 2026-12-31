import QtQuick
import QtQuick3D
import Clayground.Canvas3D
import "../kit"

Node {
    id: elephant
    objectName: "Elefant"
    position: Qt.vector3d(0, 0, -260)

    readonly property color skin: "#8d8f98"
    readonly property real leg: 122      // from the hip to the ankle
    readonly property real swing: 15     // degrees
    readonly property real around: 180   // radius of the circle
    property real phase: 0
    readonly property real gone: phase / Math.PI * 2 * leg * Math.sin(swing * Math.PI / 180)
    // 0: the trunk hangs, 1: it is held up
    readonly property real lift: 0.5 - 0.5 * Math.cos(phase * 0.35)
    readonly property bool up: lift > 0.85
    onUpChanged: if (up) trumpet.play()
    FrameAnimation { running: true; onTriggered: elephant.phase += frameTime * 2.8 }

    component Leg: Limb3D {
        property real shift: 0
        readonly property real at: elephant.phase + shift
        readonly property real hip: -elephant.swing * Math.sin(at)
        readonly property real knee: 40 * Math.max(0, Math.cos(at))
        points: [Qt.vector3d(0, 140, 0), Qt.vector3d(0, 78, 3), Qt.vector3d(0, 18, 0), Qt.vector3d(0, 0, 1)]
        radii: [31, 21, 18, 20]
        flatEnd: true
        bend: [Qt.vector3d(hip, 0, 0), Qt.vector3d(knee, 0, 0), Qt.vector3d(-hip - knee, 0, 0)]
        color: elephant.skin
        pickable: true
    }

    Node {
        eulerRotation.y: -elephant.gone / elephant.around * 180 / Math.PI
        Node {
            x: elephant.around
            y: -2

            Limb3D {
                objectName: "Körper"
                points: [Qt.vector3d(0, 164, -82), Qt.vector3d(0, 174, -45), Qt.vector3d(0, 170, 15), Qt.vector3d(0, 182, 62)]
                radii: [50, 70, 73, 57]
                color: elephant.skin
                pickable: true
            }

            Limb3D {
                id: head
                objectName: "Rüssel"
                points: [Qt.vector3d(0, 188, 68), Qt.vector3d(0, 213, 105), Qt.vector3d(0, 204, 134),
                         Qt.vector3d(0, 170, 154), Qt.vector3d(0, 132, 162), Qt.vector3d(0, 95, 164),
                         Qt.vector3d(0, 62, 164), Qt.vector3d(0, 36, 169), Qt.vector3d(0, 24, 181)]
                radii: [48, 46, 33, 21, 17, 14, 12, 10, 8]
                bend: [Qt.vector3d(0, 0, 0), Qt.vector3d(0, 0, 0),
                       Qt.vector3d(-18 * elephant.lift, 0, 0), Qt.vector3d(-22 * elephant.lift, 0, 0),
                       Qt.vector3d(-28 * elephant.lift, 0, 0), Qt.vector3d(-32 * elephant.lift, 0, 0),
                       Qt.vector3d(-30 * elephant.lift, 0, 0), Qt.vector3d(-20 * elephant.lift, 0, 0)]
                color: elephant.skin
                pickable: true

                Sound3D {
                    id: trumpet
                    position: head.joints[8]
                    reach: 2000
                    volume: 0.6
                    recipe: ({ layers: [
                        { source: "sawtooth", freq: 390, length: 1300, gain: -8, drive: 12,
                          envelope: { attack: 90, release: 450 }, pitch: { start: -5, end: 3, time: 350 },
                          filter: { type: "bandpass", cutoff: 1300 },
                          lfo: { target: "pitch", shape: "sine", rate: 14, depth: 0.8 } },
                        { source: "noise", length: 1300, gain: -14, envelope: { attack: 120, release: 500 },
                          filter: { type: "bandpass", cutoff: 1800 } }
                    ] })
                }

                Node {
                    position: head.joints[1]
                    rotation: head.turns[1]
                    Repeater3D {
                        model: [-1, 1]
                        Node {
                            id: side
                            required property int modelData
                            Model {
                                objectName: "Auge"
                                source: "#Sphere"
                                position: Qt.vector3d(side.modelData * 37, 6, 28)
                                scale: Qt.vector3d(0.08, 0.08, 0.08)
                                pickable: true
                                materials: PrincipledMaterial { baseColor: "#1c1c1c"; roughness: 0.3 }
                            }
                            Node {
                                position: Qt.vector3d(side.modelData * 40, 8, -14)
                                eulerRotation.y: side.modelData * (-12 - 14 * Math.sin(elephant.phase * 0.9))
                                Limb3D {
                                    objectName: "Ohr"
                                    points: [Qt.vector3d(side.modelData * 8, 24, 0), Qt.vector3d(side.modelData * 35, 0, 0), Qt.vector3d(side.modelData * 27, -52, 0)]
                                    radii: [22, 40, 16]
                                    scale.z: 0.2
                                    color: "#7d7f89"
                                    pickable: true
                                }
                            }
                            Limb3D {
                                objectName: "Stoßzahn"
                                points: [Qt.vector3d(side.modelData * 20, -25, 22), Qt.vector3d(side.modelData * 25, -55, 52),
                                         Qt.vector3d(side.modelData * 26, -65, 82), Qt.vector3d(side.modelData * 25, -52, 106)]
                                radii: [8, 7, 5, 2]
                                color: "#efe3bd"
                                pickable: true
                            }
                        }
                    }
                }
            }

            Limb3D {
                objectName: "Schwanz"
                readonly property vector3d wag: Qt.vector3d(0, 0, 9 * Math.sin(elephant.phase))
                points: [Qt.vector3d(0, 185, -112), Qt.vector3d(0, 160, -138), Qt.vector3d(0, 115, -142), Qt.vector3d(0, 80, -140)]
                radii: [11, 7, 4, 7]
                bend: [wag, wag, wag]
                color: elephant.skin
                pickable: true
            }

            // One foot after the other, as an elephant walks
            Leg { objectName: "Linkes Vorderbein"; x: 40; z: 48; shift: -Math.PI / 2 }
            Leg { objectName: "Rechtes Vorderbein"; x: -40; z: 48; shift: Math.PI / 2 }
            Leg { objectName: "Linkes Hinterbein"; x: 40; z: -72 }
            Leg { objectName: "Rechtes Hinterbein"; x: -40; z: -72; shift: Math.PI }
        }
    }
}
