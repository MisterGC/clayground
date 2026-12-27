// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick

/*!
    \qmltype XrSticks
    \inqmlmodule Clayground.Xr
    \brief Turns the two sticks of a headset's controllers into what
    Locomotion3D takes: walk, turn, aim a teleport.

    The left stick walks. The right one, or the left one with \l mainHand
    \c "left", does two things - pushed sideways it turns, pushed forward it
    aims a teleport - and a thumb never pushes quite straight. So the direction it is pushed further decides, and holds until
    the stick is let go: aiming never turns the viewer, and a turn never ends
    in a jump.

    \l XrScene holds one, so an app does not need its own. The type knows
    nothing about VR: a test hands it made-up values with \l read().

    \sa XrScene, Locomotion3D
*/
QtObject {
    id: sticks

    /*!
        \qmlproperty string XrSticks::mainHand
        \brief The hand whose stick turns and aims, \c "right" (the default)
        or \c "left"; the other stick walks.
    */
    property string mainHand: "right"

    /*!
        \qmlproperty string XrSticks::movement
        \brief What the sticks may do besides turning: \c "both" (the
        default), only \c "teleport" or only walk (\c "stick").
    */
    property string movement: "both"

    /*!
        \qmlproperty vector2d XrSticks::moveStick
        \readonly
        \brief The walking stick, x to the right and y forward.
    */
    readonly property vector2d moveStick: _move

    /*!
        \qmlproperty real XrSticks::turnStick
        \readonly
        \brief The turning stick, positive to the right; 0 while a teleport is
        aimed.
    */
    readonly property real turnStick: _turn

    /*!
        \qmlproperty bool XrSticks::teleportAiming
        \readonly
        \brief True from the push forward until the main hand's stick is let
        go.
    */
    readonly property bool teleportAiming: _held === "teleport"

    /*!
        \qmlmethod void XrSticks::read(real leftX, real leftY, real rightX, real rightY)
        \brief Takes the four stick values of one frame, each in [-1, 1]:
        \a leftX and \a leftY of the left stick, \a rightX and \a rightY of
        the right one.

        All four at once: a push that arrives one axis after the other would
        be taken for the axis that came first.
    */
    function read(leftX, leftY, rightX, rightY) {
        const swapped = mainHand === "left";
        const x = swapped ? leftX : rightX;
        const y = swapped ? leftY : rightY;
        _move = movement === "teleport" ? Qt.vector2d(0, 0)
              : swapped ? Qt.vector2d(rightX, rightY) : Qt.vector2d(leftX, leftY);
        const across = Math.abs(x);
        if (Math.hypot(x, y) < _released)
            _held = "";
        else if (_held === "" && y > _aimAt && y > across)
            _held = movement === "stick" ? "nothing" : "teleport";
        else if (_held === "" && across >= _turnAt && across >= Math.abs(y))
            _held = "turn";
        _turn = _held === "turn" || (_held === "" && across > Math.abs(y)) ? x : 0;
    }

    /*!
        \qmlmethod void XrSticks::release()
        \brief Both sticks count as let go until the next \l read().
    */
    function release() { read(0, 0, 0, 0); }

    // ---------------------------------------------------------------- private

    readonly property real _aimAt: 0.7
    // Where Locomotion3D's step turn fires and where it is armed again
    readonly property real _turnAt: 0.6
    readonly property real _released: 0.3
    property vector2d _move: Qt.vector2d(0, 0)
    property real _turn: 0
    // what the main hand's stick does until it is let go: "", "turn",
    // "teleport", or "nothing" for a push forward with teleporting off
    property string _held: ""
}
