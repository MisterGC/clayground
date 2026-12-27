// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

/*!
    \qmltype ComfortVignette3D
    \inqmlmodule Clayground.Canvas3D
    \brief Covers the edge of the view while the viewer is moved by stick, to
    keep motion sickness down.

    Narrowing the view while the viewer is moved without walking is the best
    studied way to keep motion sickness down in VR, and it is rarely noticed.
    The type is a dark shell around the eye, fixed to the camera, with a hole
    in the middle. At rest the hole is wider than any view and nothing is
    covered. While a stick walk or a smooth turn moves the viewer, the hole
    shrinks by how fast it moves, and when the movement stops it opens again
    within \l openMs.

    Put it inside the camera and give it the \l Locomotion3D that moves the
    viewer:

    \qml
    Node {
        id: room
        PerspectiveCamera {
            id: head
            position: walker.headPosition
            rotation: walker.headRotation
            ComfortVignette3D { locomotion: walker }
        }
    }
    Locomotion3D { id: walker; origin: room }
    \endqml

    \section2 How much is covered

    The hole is measured as an angle off the view's centre, the same in every
    direction, so it covers the same part of what the eye sees on any screen
    and in any headset; a narrow desktop view shows less of it than a
    headset does. \l strength sets how narrow the hole gets at full speed:

    \table
    \header \li strength \li hole at full speed
    \row \li \c "off"    \li never narrowed
    \row \li \c "low"    \li 55 degrees off the centre
    \row \li \c "medium" \li 45 degrees (the default)
    \row \li \c "high"   \li 35 degrees
    \endtable

    Full speed is \l fullSpeed for walking and \l fullTurnRate for turning,
    the defaults of \l Locomotion3D; below them the hole narrows in
    proportion, and the faster of the two counts. At rest the hole is at 75
    degrees, outside any view.

    \section2 Black or a grid

    \l look \c "grid" draws a faint grid on the cover. The grid stands still
    in the room the person stands in (\l restFrame), so walking and turning by
    stick do not move it and the edge of the view shows something that agrees
    with what the body feels.

    \section2 The teleport's fade

    A window can lay a black rectangle over the view while a teleport jumps; a
    headset has no such layer. \l fade covers the whole view with the same
    shell: bind it to \l Locomotion3D's \c fade there. It works whatever the
    \l strength.

    \section2 What it does not do

    It draws on top of the scene; it may save some drawing work behind the
    cover, but nothing should rely on that. Whether the shell looks right with
    two eyes in a headset is not checked yet.

    The cover is drawn in front of everything in the scene, also a wall
    nearer to the eye than the shell, such as one the viewer slides along.

    \section2 Driven by frames, or by a test

    While \l running is true a frame animation calls \l step() with each
    frame's time. A test sets \l running to false and calls \l step() itself.

    \sa Locomotion3D
*/

Node {
    id: vignette

    /*!
        \qmlproperty Locomotion3D ComfortVignette3D::locomotion
        \brief The movement whose speeds narrow the view. Optional: \l speed,
        \l turnRate and \l restFrame can be bound by hand instead.
    */
    property Locomotion3D locomotion: null

    /*!
        \qmlproperty string ComfortVignette3D::strength
        \brief How narrow the hole gets: \c "off", \c "low", \c "medium" (the
        default) or \c "high".
    */
    property string strength: "medium"

    /*!
        \qmlproperty string ComfortVignette3D::look
        \brief \c "black" (the default) covers the edge in \l color;
        \c "grid" draws a faint grid on it that stands still in
        \l restFrame.
    */
    property string look: "black"

    /*!
        \qmlproperty real ComfortVignette3D::speed
        \brief How fast the viewer is moved along the ground, in metres per
        second. Defaults to \l locomotion's \c speed.
    */
    property real speed: locomotion ? locomotion.speed : 0

    /*!
        \qmlproperty real ComfortVignette3D::turnRate
        \brief How fast the viewer is turned, in degrees per second. Defaults
        to \l locomotion's \c turnRate.
    */
    property real turnRate: locomotion ? locomotion.turnRate : 0

    /*!
        \qmlproperty real ComfortVignette3D::fullSpeed
        \brief Walking speed in metres per second at which the hole is at its
        narrowest. Default 1.4, the walking speed of \l Locomotion3D.
    */
    property real fullSpeed: 1.4

    /*!
        \qmlproperty real ComfortVignette3D::fullTurnRate
        \brief Turning speed in degrees per second at which the hole is at its
        narrowest. Default 90, the smooth turn of \l Locomotion3D.
    */
    property real fullTurnRate: 90

    /*!
        \qmlproperty int ComfortVignette3D::closeMs
        \brief The longest the hole takes to close from open to its narrowest,
        in milliseconds. Default 100; 0 closes at once.
    */
    property int closeMs: 100

    /*!
        \qmlproperty int ComfortVignette3D::openMs
        \brief The longest the hole takes to open again from its narrowest
        once the movement stops, in milliseconds. Default 300; 0 opens at
        once.
    */
    property int openMs: 300

    /*!
        \qmlproperty real ComfortVignette3D::feather
        \brief Degrees over which the edge of the hole goes from clear to
        covered. Default 10.
    */
    property real feather: 10

    /*!
        \qmlproperty color ComfortVignette3D::color
        \brief The colour of the cover. Default black.
    */
    property color color: "black"

    /*!
        \qmlproperty real ComfortVignette3D::fade
        \brief How far the whole view is covered in \l color, from 0 (the
        default) to 1, on top of the narrowing. Meant for the teleport's fade
        in a headset.
    */
    property real fade: 0

    /*!
        \qmlproperty color ComfortVignette3D::gridColor
        \brief The colour of the grid's lines with \l look \c "grid"; its
        alpha is how faint they are.
    */
    property color gridColor: Qt.rgba(0.62, 0.70, 0.82, 0.45)

    /*!
        \qmlproperty Node ComfortVignette3D::restFrame
        \brief The node the grid stands still in: the room the person stands
        in. Defaults to \l locomotion's \c origin; without one, the scene.
    */
    property Node restFrame: locomotion ? locomotion.origin : null

    /*!
        \qmlproperty real ComfortVignette3D::radius
        \brief The shell's radius in scene units. Default four times the
        parent camera's \c clipNear.

        The cover is drawn at the near end of the depth range whatever the
        radius, so neither something nearer to the eye than the shell nor
        the near plane can cut into it.
    */
    property real radius: (parent && parent.clipNear > 0) ? parent.clipNear * 4 : 40

    /*!
        \qmlproperty bool ComfortVignette3D::running
        \brief Whether frames call \l step(). Default true; tests set it false
        and step by hand.
    */
    property bool running: true

    /*!
        \qmlproperty real ComfortVignette3D::narrowing
        \readonly
        \brief How far the hole is closed now, from 0 (open) to 1 (as narrow as
        \l strength allows).
    */
    readonly property real narrowing: _narrowing

    /*!
        \qmlproperty real ComfortVignette3D::holeAngle
        \readonly
        \brief Degrees off the view's centre at which the edge is half covered
        now.
    */
    readonly property real holeAngle: _openAngle + (narrowestAngle - _openAngle) * _narrowing

    /*!
        \qmlproperty real ComfortVignette3D::narrowestAngle
        \readonly
        \brief The hole at full speed for the current \l strength, in degrees
        off the view's centre.
    */
    readonly property real narrowestAngle: strength === "low" ? 55
                                         : strength === "high" ? 35
                                         : strength === "off" ? _openAngle : 45

    /*!
        \qmlmethod void ComfortVignette3D::step(real seconds)
        \brief Moves the hole towards what the current speeds ask for, by
        \a seconds. Called every frame while \l running.
    */
    function step(seconds) {
        const dt = Math.max(0, Math.min(seconds, 0.1));
        const want = _target();
        if (want > _narrowing) {
            _narrowing = closeMs <= 0 ? want
                       : Math.min(want, _narrowing + dt * 1000 / closeMs);
        } else if (want < _narrowing) {
            _narrowing = openMs <= 0 ? want
                       : Math.max(want, _narrowing - dt * 1000 / openMs);
        }
    }

    // ---------------------------------------------------------------- private

    // At rest the hole is wider than any headset's or window's view: the
    // corner of a Quest 3 view is about 61 degrees off its centre.
    readonly property real _openAngle: 75
    property real _narrowing: 0

    function _target() {
        if (strength === "off") return 0;
        const s = fullSpeed > 0 ? Math.abs(speed) / fullSpeed : 0;
        const t = fullTurnRate > 0 ? Math.abs(turnRate) / fullTurnRate : 0;
        return Math.max(0, Math.min(1, Math.max(s, t)));
    }

    // The shell's rotation in the rest frame, for the grid.
    readonly property quaternion _gridRotation: restFrame
        ? restFrame.sceneRotation.inverted().times(_shell.sceneRotation).normalized()
        : _shell.sceneRotation

    FrameAnimation {
        running: vignette.running
        onTriggered: vignette.step(frameTime)
    }

    Model {
        id: _shell
        // #Sphere is 100 units across.
        readonly property real _s: vignette.radius / 50
        scale: Qt.vector3d(_s, _s, _s)
        source: "#Sphere"
        visible: vignette._narrowing > 0 || vignette.fade > 0
        castsShadows: false
        receivesShadows: false
        pickable: false
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unshaded
            // Seen from inside: the faces turn away from the eye.
            cullMode: Material.NoCulling
            depthDrawMode: Material.NeverDepthDraw
            sourceBlend: CustomMaterial.SrcAlpha
            destinationBlend: CustomMaterial.OneMinusSrcAlpha
            // Alpha is laid over, not blended like the colour: SrcAlpha on
            // alpha too would leave a^2 + (1 - a) in the view's own picture,
            // and wherever the View3D is drawn over the window - its default
            // - the window then shows through the soft edge, which moved the
            // half-covered point outward by a degree and a half in the
            // picture test.
            sourceAlphaBlend: CustomMaterial.One
            destinationAlphaBlend: CustomMaterial.OneMinusSrcAlpha
            property real holeAngle: vignette.holeAngle
            property real feather: vignette.feather
            property color coverColor: vignette.color
            property real fade: Math.max(0, Math.min(1, vignette.fade))
            property real gridLook: vignette.look === "grid" ? 1 : 0
            property color gridColor: vignette.gridColor
            property real gridCells: 8
            property vector4d gridRotation: Qt.vector4d(vignette._gridRotation.x,
                                                        vignette._gridRotation.y,
                                                        vignette._gridRotation.z,
                                                        vignette._gridRotation.scalar)
            vertexShader: "comfort_vignette.vert"
            fragmentShader: "comfort_vignette.frag"
        }
    }
}
