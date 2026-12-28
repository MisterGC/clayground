// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

/*!
    \internal
    What XrScene shows at the lower edge of the view while the microphone is
    open, and when a voice cannot be heard because the headset's volume is at 0
    (#760). It belongs into the head's camera: whoever looks elsewhere has to see
    that they are recorded, too.

    The red dot is drawn over everything. The words beside it stand 60 cm ahead,
    where something nearer can cover them.

    It knows nothing about VR and nothing about the microphone, so a test runs
    it in a window.
*/
Node {
    id: sign

    property bool recording: false
    property bool playing: false
    // The volume is at 0
    property bool silenced: false
    // Say so without a voice, too: when the scene comes up, and when it is
    // turned down to it
    property bool tellsVolume: false
    // Somebody is there to read it
    property bool seen: true
    // How long the words about the volume stay
    property int stay: 6000

    readonly property bool warning: silenced && seen && (playing || told.running)
    readonly property string text: recording ? qsTr("Recording")
                                 : warning ? qsTr("The volume of the headset is at 0: you hear nothing") : ""

    readonly property bool _tell: silenced && seen && (tellsVolume || playing)
    on_TellChanged: if (_tell) told.restart()
    // A voice of a second is over before anybody has read a word
    onPlayingChanged: if (playing && _tell) told.restart()
    Timer { id: told; interval: sign.stay }

    // 13 degrees below the middle: in the view, and not in the way
    position: Qt.vector3d(0, -14, -60)
    visible: recording || warning

    Model {
        objectName: "dot"
        visible: sign.recording
        source: "#Sphere"
        x: -9
        scale: Qt.vector3d(0.018, 0.018, 0.018)
        castsShadows: false
        receivesShadows: false
        // After the cover of the view and the still screen, see HandRay
        depthBias: -3e6
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unshaded
            sourceBlend: CustomMaterial.One
            destinationBlend: CustomMaterial.Zero
            depthDrawMode: Material.AlwaysDepthDraw
            property color tint: "#ff2020"
            property real rim: 0
            property real spread: 1
            property vector3d eye: Qt.vector3d(0, 0, 0)
            property real depth: 1e-7
            property color coverColor: "black"
            property real fade: 0
            vertexShader: "hand_ray.vert"
            fragmentShader: "hand_ray.frag"
        }
    }
    // A pixel is half a millimetre: letters of a degree
    Node {
        scale: Qt.vector3d(0.05, 0.05, 0.05)
        Rectangle {
            // Not in the way of a pointer's ray
            enabled: false
            visible: sign.text !== ""
            x: sign.recording ? -150 : -width / 2
            y: -height / 2
            width: words.width + 32; height: words.height + 20
            radius: 12
            color: "#d0101420"
            Text {
                id: words
                objectName: "words"
                x: 16; y: 10
                width: Math.min(implicitWidth, 440)
                text: sign.text
                color: "white"
                font.pixelSize: 26
                wrapMode: Text.WordWrap
            }
        }
    }
}
