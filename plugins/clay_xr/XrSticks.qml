// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick

/*!
    \qmltype XrSticks
    \inqmlmodule Clayground.Xr
    \brief Turns the two sticks of a headset's controllers into what
    Locomotion3D takes: walk, turn, aim a teleport.

    The left stick walks. The right one does two things - pushed sideways it
    turns, pushed forward it aims a teleport - and a thumb never pushes quite
    straight. So the direction it is pushed further decides, and holds until
    the stick is let go: aiming never turns the viewer, and a turn never ends
    in a jump.

    \l XrScene holds one, so an app does not need its own. The type knows
    nothing about VR: a test hands it made-up values with \l read().

    \sa XrScene, Locomotion3D
*/
QtObject {
    id: sticks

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
        \brief True from the push forward until the right stick is let go.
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
        _move = Qt.vector2d(leftX, leftY);
        const across = Math.abs(rightX);
        if (Math.hypot(rightX, rightY) < _released)
            _held = "";
        else if (_held === "" && rightY > _aimAt && rightY > across)
            _held = "teleport";
        else if (_held === "" && across >= _turnAt && across >= Math.abs(rightY))
            _held = "turn";
        _turn = _held === "turn" || (_held === "" && across > Math.abs(rightY)) ? rightX : 0;
    }

    // ---------------------------------------------------------------- private

    readonly property real _aimAt: 0.7
    // Where Locomotion3D's step turn fires and where it is armed again
    readonly property real _turnAt: 0.6
    readonly property real _released: 0.3
    property vector2d _move: Qt.vector2d(0, 0)
    property real _turn: 0
    // what the right stick does until it is let go: "", "turn", "teleport"
    property string _held: ""
}
