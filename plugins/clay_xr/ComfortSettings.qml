// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import Clayground.Storage

/*!
    \qmltype ComfortSettings
    \inqmlmodule Clayground.Xr
    \brief How a person wants to be moved in VR: one stored object with a few
    presets.

    What makes one person sick another does not notice, so the movement has to
    be the person's to set. This object holds the choices, keeps them across a
    restart of the app and offers presets that set them with one call. It moves
    nothing itself: \l XrScene binds its movement to one, and
    \l ComfortPanel shows and changes one.

    \table
    \header \li preset \li movement \li turning \li speed \li narrowing
    \row \li \c "default" \li stick and teleport \li steps \li fixed \li high
    \row \li \c "comfortable" \li teleport only \li steps \li - \li free
    \row \li \c "advanced" \li stick and teleport \li smooth \li by stick
         \li free, may be off
    \endtable

    \l preset is worked out from the values: changing one that a preset fixes
    makes it \c "custom", changing a free one, such as the turn angle, does
    not. Steering, main hand and height belong to the person and not to a
    preset; \l applyPreset() leaves them alone.

    \section2 An app's own defaults

    What an app sets here is what a person starts with; what the person has
    stored wins over it once the object is complete.

    \qml
    XrScene {
        comfort.turnAngle: 30
        comfort.narrowing: "medium"
    }
    \endqml

    \section2 Where they are kept

    In a \l KeyValueStore named \l storeName, which an installed app has to
    itself. A change is written at the end of the current event, so a preset
    is one write. A stored value this version does not know is left at its
    default. Only what a person changed or was asked is ever stored.

    The type knows nothing about VR, so a desktop window can use it, too.

    \sa ComfortPanel, XrScene
*/
QtObject {
    id: comfort

    /*!
        \qmlproperty string ComfortSettings::movement
        \brief \c "both" (the default: stick walking and teleport),
        \c "teleport" or \c "stick".
    */
    property string movement: "both"

    /*!
        \qmlproperty string ComfortSettings::turning
        \brief \c "step" (the default) or \c "smooth".
    */
    property string turning: "step"

    /*!
        \qmlproperty real ComfortSettings::turnAngle
        \brief Degrees of one step turn: 30, 45 (the default) or 90.
    */
    property real turnAngle: 45

    /*!
        \qmlproperty bool ComfortSettings::speedByStick
        \brief Whether walking and smooth turning go faster the further the
        stick is pushed. Default false.
    */
    property bool speedByStick: false

    /*!
        \qmlproperty string ComfortSettings::narrowing
        \brief How far the edge of the view is covered while the stick moves
        the viewer: \c "off", \c "low", \c "medium" or \c "high" (the default).
    */
    property string narrowing: "high"

    /*!
        \qmlproperty string ComfortSettings::narrowingLook
        \brief What the covered edge looks like: \c "grid" (the default) or
        \c "black"; or \c "monitor", where the person stands still and
        watches the walk on a flat screen.

        A \l narrowing of \c "off" switches all three off. \l XrScene shows
        the screen with Qt 6.11 or later and the grid with an earlier one, as
        a desktop window does.
    */
    property string narrowingLook: "grid"

    /*!
        \qmlproperty string ComfortSettings::steering
        \brief Which way the stick walks: where the \c "hand" points (the
        default) or where the \c "head" looks.
    */
    property string steering: "hand"

    /*!
        \qmlproperty string ComfortSettings::mainHand
        \brief The hand that aims, steers and turns, \c "right" (the default)
        or \c "left"; the other one walks.
    */
    property string mainHand: "right"

    /*!
        \qmlproperty bool ComfortSettings::raised
        \brief Whether the person sees the scene from \l raisedBy higher than
        they are. Default false: the ground is where the real floor is.
    */
    property bool raised: false

    /*!
        \qmlproperty real ComfortSettings::raisedBy
        \brief Metres the person is raised by while \l raised, 0 to 1.2.
        Default 0.4.
    */
    property real raisedBy: 0.4

    /*!
        \qmlproperty bool ComfortSettings::asked
        \brief Whether the person was asked how they want to move. Stored with
        the rest, so \l XrScene asks once.
    */
    property bool asked: false

    /*!
        \qmlproperty string ComfortSettings::preset
        \readonly
        \brief The preset the values belong to: \c "default",
        \c "comfortable", \c "advanced", or \c "custom" for none of them.
    */
    readonly property string preset: {
        for (const name of presets) {
            const fixed = _fixed[name];
            if (Object.keys(fixed).every(k => comfort[k] === fixed[k])) return name;
        }
        return "custom";
    }

    /*!
        \qmlproperty list<string> ComfortSettings::presets
        \readonly
        \brief The names \l applyPreset() takes, the gentlest first.
    */
    readonly property var presets: ["comfortable", "default", "advanced"]

    /*!
        \qmlproperty string ComfortSettings::storeName
        \brief The \l KeyValueStore the settings are kept in. Set it before
        the object is complete; empty keeps nothing.
    */
    property string storeName: "clayground-comfort"

    /*!
        \qmlmethod void ComfortSettings::applyPreset(string name)
        \brief Sets everything preset \a name decides, and what it leaves free
        to its usual value. An unknown name changes nothing.
    */
    function applyPreset(name) {
        if (!_fixed[name]) {
            console.warn("ComfortSettings: no preset \"" + name + "\"");
            return;
        }
        _take(Object.assign({}, _usual, _fixed[name]));
    }

    // ---------------------------------------------------------------- private

    // What a preset decides. The rest of _usual is the person's to change
    // without leaving the preset.
    readonly property var _fixed: ({
        "comfortable": { movement: "teleport", turning: "step" },
        "default": { movement: "both", turning: "step", speedByStick: false, narrowing: "high" },
        "advanced": { movement: "both", turning: "smooth", speedByStick: true }
    })
    readonly property var _usual: ({
        turnAngle: 45, speedByStick: false, narrowing: "high", narrowingLook: "grid"
    })

    // Every stored value and what it may be
    readonly property var _valid: ({
        movement: v => ["both", "teleport", "stick"].includes(v),
        turning: v => ["step", "smooth"].includes(v),
        turnAngle: v => [30, 45, 90].includes(v),
        speedByStick: v => typeof v === "boolean",
        narrowing: v => ["off", "low", "medium", "high"].includes(v),
        narrowingLook: v => ["grid", "black", "monitor"].includes(v),
        steering: v => ["hand", "head"].includes(v),
        mainHand: v => ["left", "right"].includes(v),
        raised: v => typeof v === "boolean",
        raisedBy: v => typeof v === "number" && v >= 0 && v <= 1.2,
        asked: v => typeof v === "boolean"
    })

    property KeyValueStore _store: null
    property Component _storeComponent: Component { KeyValueStore {} }
    property bool _keeping: false
    property bool _unsaved: false

    function _take(values) {
        for (const k in _valid)
            if (values[k] !== undefined && _valid[k](values[k])) comfort[k] = values[k];
    }

    function _changed() {
        if (!_keeping || _unsaved) return;
        _unsaved = true;
        Qt.callLater(_save);
    }

    function _load() {
        let stored = {};
        try {
            _store = _storeComponent.createObject(null, { name: storeName });
            stored = JSON.parse(_store.get("comfort", "{}")) || {};
        } catch (e) {
            console.warn("ComfortSettings: the stored settings cannot be read - " + e);
        }
        // Until #706 the choice was between standing and sitting, and sitting
        // raised the person: who chose that is still raised.
        if (stored.raised === undefined) stored.raised = stored.seated;
        if (stored.raisedBy === undefined) stored.raisedBy = stored.seatedLift;
        _take(stored);
        // A preset is kept by name: what it stands for may be tuned in a
        // later version, and who chose it gets the tuned one.
        if (_fixed[stored.preset]) _take(_fixed[stored.preset]);
    }

    function _save() {
        if (!_unsaved) return;
        _unsaved = false;
        const values = { preset: preset };
        for (const k in _valid) values[k] = comfort[k];
        try {
            _store.set("comfort", JSON.stringify(values));
        } catch (e) {
            console.warn("ComfortSettings: the settings cannot be stored - " + e);
        }
    }

    onMovementChanged: _changed()
    onTurningChanged: _changed()
    onTurnAngleChanged: _changed()
    onSpeedByStickChanged: _changed()
    onNarrowingChanged: _changed()
    onNarrowingLookChanged: _changed()
    onSteeringChanged: _changed()
    onMainHandChanged: _changed()
    onRaisedChanged: _changed()
    onRaisedByChanged: _changed()
    onAskedChanged: _changed()

    Component.onCompleted: {
        if (storeName === "") return;
        _load();
        _keeping = _store !== null;
    }
    Component.onDestruction: _save()
}
