// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

/*!
    \qmltype LaserPointer
    \inqmlmodule Clayground.Xr
    \brief A beam from a hand to what it points at, and what that is.

    \l XrScene has one as \c laser. The person switches it on and off with the
    grip, the button under the middle finger: a press shows the beam of that
    hand, another one puts it away, and a press of the other hand's grip moves
    it over. It is off at the start of the app, and nothing of it is stored.

    It only shows and reports. The trigger is left to the app, and walking,
    turning, teleporting and the comfort settings work as without it. While
    the settings are open they alone are pointed at; the beam is back when they
    are closed.

    \qml
    XrScene {
        id: scene
        laser.color: "#40ff80"
        laser.onMoved: if (scene.laser.object === pump) label.show(scene.laser.position)
    }
    \endqml

    \section2 What it meets

    Models with \c {pickable: true} and Qt Quick items in the scene, up to as
    far as the headset's camera shows, 100 m. What is not pickable is gone
    through, except a CAD file, whose parts answer for themselves. \l hit,
    \l position, \l normal, \l object, \l item and \l part are set
    together, once a frame, and \l moved() is emitted after all of them.

    \section2 While the still screen shows a walk

    With the look \c "monitor" of the comfort settings, the person may point at
    the screen or at the room around it. On the screen the dot is on the
    picture, and what is reported is what the picture shows under it. Beside
    the screen it is what stands there in the darkened room. On the
    screen's frame, and behind the screen where the person cannot see it,
    nothing is met.

    \sa XrScene
*/
QtObject {
    id: laser

    /*!
        \qmlproperty bool LaserPointer::on
        \brief Whether the pointer is switched on. Default false.

        It stays true while the beam is away for a moment; see \l shown.
    */
    property bool on: false

    /*!
        \qmlproperty string LaserPointer::hand
        \brief The hand the beam comes from, \c "left" or \c "right". The
        person's main hand until a grip is pressed.
    */
    property string hand: "right"

    /*!
        \qmlproperty string LaserPointer::button
        \brief What switches the pointer, on either controller: \c "grip" (the
        default), \c "stick" for pressing the stick in, or \c "none" for an app
        that keeps both to itself and calls \l toggle() or sets \l on.
    */
    property string button: "grip"

    /*!
        \qmlproperty color LaserPointer::color
        \brief The colour of the beam and its dot. The dot has a white rim.
    */
    property color color: "#ff3020"

    /*!
        \qmlproperty bool LaserPointer::shown
        \readonly
        \brief Whether there is a beam: the pointer is \l on, its controller is
        tracked, and the comfort settings are not open.
    */
    readonly property bool shown: _shown

    /*!
        \qmlproperty bool LaserPointer::hit
        \readonly
        \brief Whether the beam meets something. While it does not, the other
        values are empty: a zero vector or null.
    */
    readonly property bool hit: _hit

    /*!
        \qmlproperty vector3d LaserPointer::position
        \readonly
        \brief The place the beam meets, in scene space.
    */
    readonly property vector3d position: _position

    /*!
        \qmlproperty vector3d LaserPointer::normal
        \readonly
        \brief The way the surface faces there, in scene space, of length 1 and
        on the side that is looked at.
    */
    readonly property vector3d normal: _normal

    /*!
        \qmlproperty Model LaserPointer::object
        \readonly
        \brief The model the beam meets, or null. Its parents tell which of an
        app's things it is a part of.
    */
    readonly property Model object: _object

    /*!
        \qmlproperty Item LaserPointer::item
        \readonly
        \brief The Qt Quick item the beam meets, or null.
    */
    readonly property Item item: _item

    /*!
        \qmlproperty var LaserPointer::part
        \readonly
        \brief What of a thing with many parts the beam meets, or null.

        For a CAD file in a \c CadView3D it is the part, with its \c name,
        \c layer and \c attributes, as \c CadView3D::castRay() has it. \l object
        is then a model that holds many parts.
    */
    readonly property var part: _part

    /*!
        \qmlproperty bool LaserPointer::showsNames
        \brief Whether the name of \l part is written beside the dot. Default
        true. Not while the still screen shows a walk.
    */
    property bool showsNames: true

    /*!
        \qmlsignal LaserPointer::moved()
        \brief Something of what is reported has changed: \l shown, \l hand,
        \l hit, \l position, \l normal, \l object, \l item or \l part. At most once a
        frame while the beam wanders, and once more when it goes.
    */
    signal moved()

    /*!
        \qmlmethod void LaserPointer::toggle(string which)
        \brief What a press of the button does: switches the pointer of the
        hand \a which, \c "left" or \c "right", on or off, or moves it over
        from the other hand.
    */
    function toggle(which) {
        if (which !== "left" && which !== "right") {
            console.warn("LaserPointer: no hand \"" + which + "\"");
            return;
        }
        if (on && hand === which) {
            on = false;
            return;
        }
        hand = which;
        on = true;
    }

    // ---------------------------------------------------------------- private

    property bool _shown: false
    property bool _hit: false
    property vector3d _position
    property vector3d _normal
    property Model _object: null
    property Item _item: null
    property var _part: null
    property string _saidHand: ""

    // From XrScene: whether there is a beam, and what a ray along it found, a
    // pickResult or null. direction is the way it was looked at.
    function _report(shown, found, direction) {
        const hit = shown && !!found;
        const nowhere = Qt.vector3d(0, 0, 0);
        const position = hit ? found.scenePosition : nowhere;
        let normal = hit ? found.sceneNormal.normalized() : nowhere;
        // A surface seen from behind faces the other way
        if (hit && normal.dotProduct(direction) > 0) normal = normal.times(-1);
        const object = hit && found.objectHit ? found.objectHit : null;
        const item = hit && found.itemHit ? found.itemHit : null;
        // A new object each time, for the same part
        const part = hit && found.part ? found.part : null;
        const samePart = part === _part
            || (part !== null && _part !== null && part.index === _part.index && part.name === _part.name);
        const same = (a, b) => a.x === b.x && a.y === b.y && a.z === b.z;
        if (shown === _shown && hit === _hit && same(position, _position) && same(normal, _normal)
                && object === _object && item === _item && samePart && hand === _saidHand)
            return;
        _shown = shown;
        _hit = hit;
        _position = position;
        _normal = normal;
        _object = object;
        _item = item;
        if (!samePart) _part = part;
        _saidHand = hand;
        moved();
    }
}
