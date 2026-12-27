// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import Clayground.Canvas3D

/*!
    \qmltype ComfortPanel
    \inqmlmodule Clayground.Xr
    \brief The page that shows and changes \l ComfortSettings, and the question
    of the first start.

    Ordinary Qt Quick content of 680 x 900 pixels. \l XrScene shows it on a
    surface in front of the viewer, where the controller's ray and trigger use
    it; a window can lay it over its scene:

    \qml
    ComfortPanel {
        anchors.centerIn: parent
        settings: comfort
        locomotion: walker
        onDone: visible = false
    }
    \endqml

    A change holds at once and is stored by the settings object; there is
    nothing to confirm.

    \sa ComfortSettings, XrScene
*/
Rectangle {
    id: panel

    /*!
        \qmlproperty ComfortSettings ComfortPanel::settings
        \brief What the page shows and changes.
    */
    required property ComfortSettings settings

    /*!
        \qmlproperty Locomotion3D ComfortPanel::locomotion
        \brief The movement that knows where the head is: with it, choosing
        \e Raised measures how far a person who sits has to be raised to see
        from a standing height. Optional.
    */
    property Locomotion3D locomotion: null

    /*!
        \qmlproperty bool ComfortPanel::asking
        \brief True shows the question of the first start - the presets, the
        main hand - in place of every setting.
    */
    property bool asking: false

    /*!
        \qmlproperty bool ComfortPanel::offersMonitor
        \brief Whether \c "monitor" can be picked for the cover. Default
        false: \l XrScene can show it, a window cannot.
    */
    property bool offersMonitor: false

    /*!
        \qmlproperty SceneNotes ComfortPanel::notes
        \brief The notes whose mode a button on the page switches, which also
        ends the page. Null, the default, leaves the button out.
    */
    property SceneNotes notes: null

    /*!
        \qmlproperty string ComfortPanel::hint
        \brief A line at the bottom, such as which button opens the page.
    */
    property string hint: ""

    /*!
        \qmlsignal ComfortPanel::done()
        \brief The person is finished with the page.
    */
    signal done()

    width: 680
    height: 900
    radius: 18
    color: "#1c2333"
    border { color: "#53617e"; width: 2 }

    // Nothing behind the page is for the pointer
    MouseArea { anchors.fill: parent }

    // Someone who sits starts at a standing height; someone who stands gives
    // no measure, and the stored one holds.
    function _raiseUp() {
        settings.raised = true;
        if (!locomotion) return;
        const lift = locomotion.standingEyeHeight
                   - locomotion.headPosition.y / locomotion.unitsPerMeter;
        if (lift >= 0.1) settings.raisedBy = Math.min(1.2, Math.round(lift * 100) / 100);
    }

    function _raise(by) {
        settings.raisedBy = Math.max(0, Math.min(1.2,
            Math.round((settings.raisedBy + by) * 100) / 100));
    }

    readonly property var _presetNames: ({
        "comfortable": qsTr("Comfortable"), "default": qsTr("Default"),
        "advanced": qsTr("Advanced"), "custom": qsTr("Your own")
    })
    readonly property var _presetSays: ({
        "comfortable": qsTr("You jump from place to place and turn in steps. The gentlest."),
        "default": qsTr("You can walk by stick as well; the edge of the view is covered while you do."),
        "advanced": qsTr("Smooth turns, and speed by stick. Covering the edge may be switched off."),
        "custom": qsTr("Set by hand below.")
    })

    component Label: Text {
        color: "#dfe6f3"
        font.pixelSize: 24
        verticalAlignment: Text.AlignVCenter
    }

    component Chip: Rectangle {
        id: chip
        property alias text: chipText.text
        property bool chosen: false
        signal picked()
        width: 52
        height: 52
        radius: 10
        color: chosen ? "#3d7bd9" : area.containsMouse ? "#3a4865" : "#2a3449"
        border { color: area.containsMouse ? "#c9d8f5" : "transparent"; width: 2 }
        Label {
            id: chipText
            anchors { fill: parent; leftMargin: 6; rightMargin: 6 }
            horizontalAlignment: Text.AlignHCenter
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 14
            color: chip.chosen ? "white" : "#dfe6f3"
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            onClicked: chip.picked()
        }
    }

    // One setting: its name, and a chip for each value it may have. The chips
    // are named after setting and value for a test to find.
    component Choice: Item {
        id: choice
        property string text: ""
        property string setting: ""
        property var values: []
        property var names: []
        property var current: setting ? panel.settings[setting] : undefined
        property var pick: (value) => { panel.settings[setting] = value; }
        width: parent.width
        height: 60
        Label { text: choice.text; height: 52; width: 200 }
        Row {
            id: chips
            x: 200
            spacing: 8
            Repeater {
                model: choice.values.length
                Chip {
                    required property int index
                    width: (choice.width - chips.x + chips.spacing) / choice.values.length
                           - chips.spacing
                    objectName: choice.setting + ":" + choice.values[index]
                    text: choice.names[index]
                    chosen: choice.current === choice.values[index]
                    onPicked: choice.pick(choice.values[index])
                }
            }
        }
    }

    component HandChoice: Choice {
        text: qsTr("Main hand")
        setting: "mainHand"
        values: ["left", "right"]
        names: [qsTr("Left"), qsTr("Right")]
    }

    // How far the person is raised
    component RaisedBy: Item {
        width: parent.width
        height: 60
        visible: panel.settings.raised
        Label { text: qsTr("Raised by"); height: 52; width: 200 }
        Row {
            x: 200
            spacing: 8
            Chip { objectName: "lower"; text: "\u2212"; onPicked: panel._raise(-0.05) }
            Label {
                width: 110; height: 52
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("%1 cm").arg(Math.round(panel.settings.raisedBy * 100))
            }
            Chip { objectName: "raise"; text: "+"; onPicked: panel._raise(0.05) }
        }
    }

    Column {
        x: 30; y: 24
        width: parent.width - 60
        spacing: 4

        Label {
            text: panel.asking ? qsTr("How do you want to move?") : qsTr("Comfort")
            font { pixelSize: 34; bold: true }
            height: 56
        }

        // ---------------------------------------- the first start's question

        Column {
            visible: panel.asking
            width: parent.width
            spacing: 14
            Repeater {
                model: panel.asking ? panel.settings.presets : []
                Rectangle {
                    id: card
                    required property string modelData
                    readonly property bool chosen: panel.settings.preset === modelData
                    objectName: "preset:" + modelData
                    width: parent.width
                    height: 122
                    radius: 12
                    color: chosen ? "#3d7bd9" : cardArea.containsMouse ? "#3a4865" : "#2a3449"
                    border { color: cardArea.containsMouse ? "#c9d8f5" : "transparent"; width: 2 }
                    Label {
                        x: 20; y: 10
                        text: panel._presetNames[card.modelData]
                        font.bold: true
                        color: "white"
                    }
                    Label {
                        x: 20; y: 44
                        width: parent.width - 40
                        wrapMode: Text.WordWrap
                        text: panel._presetSays[card.modelData]
                        font.pixelSize: 22
                    }
                    MouseArea {
                        id: cardArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: panel.settings.applyPreset(card.modelData)
                    }
                }
            }
            HandChoice {}
        }

        // ---------------------------------------- every setting

        Column {
            visible: !panel.asking
            width: parent.width
            Row {
                id: presetRow
                width: parent.width
                spacing: 8
                Repeater {
                    model: panel.asking ? [] : panel.settings.presets
                    Chip {
                        required property string modelData
                        width: (presetRow.width - 2 * presetRow.spacing) / 3
                        objectName: "preset:" + modelData
                        text: panel._presetNames[modelData]
                        chosen: panel.settings.preset === modelData
                        onPicked: panel.settings.applyPreset(modelData)
                    }
                }
            }
            Label {
                width: parent.width; height: 70
                wrapMode: Text.WordWrap
                font.pixelSize: 21
                color: "#aebbd3"
                text: panel._presetSays[panel.settings.preset]
            }
            Choice {
                text: qsTr("Moving")
                setting: "movement"
                values: ["both", "teleport", "stick"]
                names: [qsTr("Both"), qsTr("Teleport"), qsTr("Stick")]
            }
            Choice {
                text: qsTr("Turning")
                setting: "turning"
                values: ["step", "smooth"]
                names: [qsTr("In steps"), qsTr("Smoothly")]
            }
            Choice {
                text: qsTr("One step")
                setting: "turnAngle"
                opacity: panel.settings.turning === "step" ? 1 : 0.4
                values: [30, 45, 90]
                names: ["30\u00b0", "45\u00b0", "90\u00b0"]
            }
            Choice {
                text: qsTr("Speed")
                setting: "speedByStick"
                values: [false, true]
                names: [qsTr("Fixed"), qsTr("By stick")]
            }
            Choice {
                text: qsTr("Cover the edge")
                setting: "narrowing"
                values: ["off", "low", "medium", "high"]
                names: [qsTr("Off"), qsTr("Low"), qsTr("Medium"), qsTr("High")]
            }
            Choice {
                text: qsTr("Cover with")
                setting: "narrowingLook"
                opacity: panel.settings.narrowing === "off" ? 0.4 : 1
                values: panel.offersMonitor ? ["grid", "black", "monitor"] : ["grid", "black"]
                names: [qsTr("Still grid"), qsTr("Black"), qsTr("Monitor")]
                // What a stored "monitor" is where there is none
                current: panel.settings.narrowingLook === "monitor" && !panel.offersMonitor
                         ? "grid" : panel.settings.narrowingLook
            }
            Choice {
                text: qsTr("Walk where")
                setting: "steering"
                values: ["hand", "head"]
                names: [qsTr("My hand points"), qsTr("I look")]
            }
            HandChoice {}
            // Sitting or standing, the ground is where the real floor is. It
            // moves away only from who asks for it.
            Choice {
                text: qsTr("My height")
                setting: "raised"
                values: [false, true]
                names: [qsTr("As I am"), qsTr("Raised")]
                pick: (up) => { if (up) panel._raiseUp(); else panel.settings.raised = false; }
            }
            RaisedBy {}
        }
    }

    // Beside the title: it is the one row with room left
    Chip {
        objectName: "notes"
        visible: panel.notes !== null && !panel.asking
        anchors { right: parent.right; top: parent.top; margins: 24 }
        width: 260
        text: panel.notes && panel.notes.on ? qsTr("Stop taking notes") : qsTr("Take notes")
        chosen: panel.notes !== null && panel.notes.on
        onPicked: {
            panel.notes.on = !panel.notes.on;
            panel.done();
        }
    }

    Label {
        x: 30; anchors { bottom: parent.bottom; bottomMargin: 20 }
        width: panel.width - 230; height: 52
        wrapMode: Text.WordWrap
        font.pixelSize: 19
        color: "#aebbd3"
        text: panel.hint
    }
    Chip {
        objectName: "done"
        anchors { right: parent.right; bottom: parent.bottom; margins: 20 }
        width: 150
        text: panel.asking ? qsTr("Start") : qsTr("Done")
        chosen: true
        onPicked: panel.done()
    }
}
