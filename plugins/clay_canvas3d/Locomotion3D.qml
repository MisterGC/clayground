// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

/*!
    \qmltype Locomotion3D
    \inqmlmodule Clayground.Canvas3D
    \brief Moves a viewer through a 3D scene by teleport, step or smooth turns
    and stick walking, from plain stick and head values.

    The type knows nothing about VR. It moves one node, the \l origin - the
    viewer's room, which carries the camera - from a move stick, a turn stick,
    a teleport button and the place and direction of the head and of the
    aiming hand inside the room. In a headset the origin is Qt's \c XrOrigin
    and the head and hand values come from the tracked camera and controller;
    on the desktop the origin is an ordinary \c Node with a camera in it and
    the values come from the keyboard or a gamepad. Because nothing else goes
    in, a test can feed made-up values and check where the viewer ends up.

    \qml
    import QtQuick
    import QtQuick3D
    import Clayground.Canvas3D

    View3D {
        id: view
        camera: head

        Node {
            id: room                 // the viewer's room: this is what moves
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
            }
        }

        Locomotion3D {
            id: walker
            origin: room
            view: view               // walls and ground come from rayPick
            moveStick: Qt.vector2d(pad.axisX, pad.axisY)
            turnStick: pad.axisRightX
            teleportAiming: pad.axisRightY > 0.7
        }

        // the floor, the walls: pickable: true
    }
    \endqml

    \section2 Real walking comes first

    Where the head is inside the room is an input (\l headPosition), never an
    assumption. Every movement starts from the head, not from the room's
    centre: walking casts its wall ray from the head, a turn pivots around
    the head so the person does not swing around the room's middle, and a
    teleport puts the head - not the room's centre - on the marker. On the
    desktop the head simply stays where it is put.

    \section2 Units and spaces

    Lengths given in metres (\l walkSpeed, \l bodyRadius, \l seatedLift, ...)
    are converted with \l unitsPerMeter, 100 by default - one unit is one
    centimetre, as in Qt's VR module. The origin's parent and this node must
    not be rotated or scaled against the scene: positions are worked out in
    the origin's parent space and handed to rays and markers as scene
    positions. Put both under the scene root.

    \section2 Walls and ground

    Every collision question is one ray: \l castRay, a function of
    \c {(from, direction, length)} that returns
    \c {{hit, distance, position, normal}} in scene space. When \l view is set
    and \l castRay is not, rays go to \c View3D.rayPick, so the floor, the
    walls and anything that should stop the viewer or take a teleport must be
    \c {pickable: true}. Tests hand in a made-up function instead. Without
    either, nothing stops the viewer and no teleport target is ever valid.

    \section2 Up and down

    With \l followGround the room stands on the ground under the head, so the
    eyes keep their height above it on a ramp, over a step and on a platform,
    whether the person walks by stick or for real. The stick does not climb
    what is steeper than \l maxSlope or higher than \l stepHeight, and it does
    not fall: at an edge deeper than \l stepHeight the walk stops, or carries
    on beside it. Real walking is never stopped - over such an edge the room
    keeps its height until the person comes back or teleports. A scene whose
    rays find no ground is walked at a constant height.

    \section2 Driven by frames, or by a test

    While \l running is true a frame animation calls \l step() with each
    frame's time. A test sets \l running to false and calls \l step() itself
    with the times it wants, so every result is exact.

    \sa OrbitCamera3D, ComfortVignette3D
*/

Node {
    id: loco

    // ---------------------------------------------------------------- what it moves

    /*!
        \qmlproperty Node Locomotion3D::origin
        \brief The node that is moved and turned: the viewer's room.

        In a headset this is the \c XrOrigin; on the desktop a plain node with
        the camera inside it. Only its \c position and \c rotation are written.

        While \l seated, \c origin.position holds the ground position plus
        the seated lift, and a write to it is taken as it is: a move relative
        to the position read from it - a moving platform, a knockback,
        \c {origin.x = 50} - keeps the lift. To place the viewer on the ground
        by an absolute position - a spawn point, a respawn, a restored save -
        call \l placeRoom() or \l teleportTo(), and read the position a save
        keeps with \l groundPosition(); both leave the lift to this type, so
        that code never needs to know whether the person sits. A room that
        stops being the origin is put back on its ground.
    */
    property Node origin: null

    /*!
        \qmlproperty real Locomotion3D::unitsPerMeter
        \brief How many scene units make one metre. Default 100.
    */
    property real unitsPerMeter: 100

    // ---------------------------------------------------------------- inputs

    /*!
        \qmlproperty vector3d Locomotion3D::headPosition
        \brief Where the head is inside the room, in the origin's own space.

        In a headset bind it to the tracked camera's \c position. The default
        is the room's centre at \l standingEyeHeight.
    */
    property vector3d headPosition: Qt.vector3d(0, standingEyeHeight * unitsPerMeter, 0)

    /*!
        \qmlproperty quaternion Locomotion3D::headRotation
        \brief Which way the head faces inside the room. Identity looks down -Z.
    */
    property quaternion headRotation: Qt.quaternion(1, 0, 0, 0)

    /*!
        \qmlproperty vector3d Locomotion3D::handPosition
        \brief Where the aiming hand is inside the room. The teleport arc
        starts here. Defaults to the head's position.
    */
    property vector3d handPosition: headPosition

    /*!
        \qmlproperty quaternion Locomotion3D::handRotation
        \brief Which way the aiming hand points inside the room. Identity
        points down -Z. Defaults to the head's rotation.
    */
    property quaternion handRotation: headRotation

    /*!
        \qmlproperty vector2d Locomotion3D::moveStick
        \brief The walking stick: x to the right, y forward, each in [-1, 1].
    */
    property vector2d moveStick: Qt.vector2d(0, 0)

    /*!
        \qmlproperty real Locomotion3D::turnStick
        \brief The turning stick, sideways only: positive turns right.
    */
    property real turnStick: 0

    /*!
        \qmlproperty bool Locomotion3D::teleportAiming
        \brief True while the teleport is aimed; going false jumps to a valid
        target.

        Bind it to a button, or to the turn stick pushed forward
        (\c {axisRightY > 0.7}), as most VR apps do.
    */
    property bool teleportAiming: false

    // ---------------------------------------------------------------- settings

    /*!
        \qmlproperty real Locomotion3D::walkSpeed
        \brief Stick walking speed in metres per second. Default 1.4.

        The speed is fixed: walking starts at full speed and stops at once,
        however far the stick is pushed past the dead zone, unless
        \l speedByStick is set.
    */
    property real walkSpeed: 1.4

    /*!
        \qmlproperty bool Locomotion3D::speedByStick
        \brief Walk and turn smoothly at a speed set by how far the stick is
        pushed, rather than at a fixed one. Default false.
    */
    property bool speedByStick: false

    /*!
        \qmlproperty string Locomotion3D::steering
        \brief Which way forward is when walking by stick: \c "hand" (where the
        aiming hand points, the default) or \c "head" (where the head looks).
    */
    property string steering: "hand"

    /*!
        \qmlproperty string Locomotion3D::turnMode
        \brief \c "step" (the default) turns by \l turnStep each time the stick
        is pushed; \c "smooth" turns at \l smoothTurnSpeed while it is held.
    */
    property string turnMode: "step"

    /*!
        \qmlproperty real Locomotion3D::turnStep
        \brief Degrees of one step turn: 30, 45 (the default) or 90 are usual.
    */
    property real turnStep: 45

    /*!
        \qmlproperty real Locomotion3D::smoothTurnSpeed
        \brief Degrees per second of a smooth turn. Default 90.
    */
    property real smoothTurnSpeed: 90

    /*!
        \qmlproperty real Locomotion3D::deadZone
        \brief Stick values up to this length count as released. Default 0.15.
    */
    property real deadZone: 0.15

    /*!
        \qmlproperty real Locomotion3D::bodyRadius
        \brief How close, in metres, the head comes to a wall before stick
        walking stops. Default 0.25.
    */
    property real bodyRadius: 0.25

    /*!
        \qmlproperty bool Locomotion3D::wallsHoldSteps
        \brief Whether a real step into a wall is held as a stick walk is.
        Default false: a wall stops the stick, never the person.

        For a viewer who cannot see the wall, such as one who watches the walk
        on a screen: a step into it moves the room back by as much, so the
        head stays \l bodyRadius away from the wall.
    */
    property bool wallsHoldSteps: false

    /*!
        \qmlproperty int Locomotion3D::fadeMs
        \brief Milliseconds of the teleport fade, each way: the view fades
        out over this time, jumps, and fades back in. Default 150; 0 jumps
        without a fade.
    */
    property int fadeMs: 150

    /*!
        \qmlproperty real Locomotion3D::maxSlope
        \brief Steepest ground, in degrees from level, a teleport may land on
        and, with \l followGround, the stick may walk on. Default 25.
    */
    property real maxSlope: 25

    /*!
        \qmlproperty bool Locomotion3D::followGround
        \brief Whether the room goes up and down with the ground under the
        head. Default true.

        False keeps the room at its height: a stick walk then goes straight
        through anything lower than the eyes.
    */
    property bool followGround: true

    /*!
        \qmlproperty real Locomotion3D::stepHeight
        \brief Highest step, in metres, that is walked up or down with
        \l followGround; a higher one stops a stick walk. Default 0.3.
    */
    property real stepHeight: 0.3

    /*!
        \qmlproperty real Locomotion3D::teleportRange
        \brief Farthest a teleport reaches, in metres along the ground.
        Default 10.
    */
    property real teleportRange: 10

    /*!
        \qmlproperty real Locomotion3D::arcSpeed
        \brief Launch speed of the teleport arc in metres per second; with
        gravity it sets how far the arc carries. Default 8.
    */
    property real arcSpeed: 8

    /*!
        \qmlproperty bool Locomotion3D::seated
        \brief Seated use: the room is raised by \l seatedLift so a seated
        person sees from a standing height. Default false.
    */
    property bool seated: false

    /*!
        \qmlproperty real Locomotion3D::seatedLift
        \brief Metres the room is raised in seated use. Default 0.4; see
        \l calibrateSeated().
    */
    property real seatedLift: 0.4

    /*!
        \qmlproperty real Locomotion3D::standingEyeHeight
        \brief Eye height in metres that \l calibrateSeated() lifts a seated
        person to, and the desktop head's default height. Default 1.6.
    */
    property real standingEyeHeight: 1.6

    // ---------------------------------------------------------------- rays

    /*!
        \qmlproperty var Locomotion3D::view
        \brief The view whose \c rayPick answers wall and ground rays when
        \l castRay is not set.

        Usually the \c View3D the scene is in. Any object with a
        \c {rayPick(origin, direction)} that answers like \c View3D.rayPick
        - \c objectHit, \c distance, \c scenePosition, \c sceneNormal - will
        do, which is how a test reaches this path without a GPU.
    */
    property var view: null

    /*!
        \qmlproperty var Locomotion3D::castRay
        \brief A function \c {(from, direction, length)} returning
        \c {{hit, distance, position, normal}}, all in scene space; null
        uses \l view.
    */
    property var castRay: null

    // ---------------------------------------------------------------- driving

    /*!
        \qmlproperty bool Locomotion3D::running
        \brief Whether frames call \l step(). Default true; tests set it false
        and step by hand.

        Turning it off, like taking the \l origin away, stops the viewer:
        \l walking, \l turning, \l speed and \l turnRate go to false and 0
        until the next \l step(). A teleport being aimed is given up, as with
        \l cancelTeleport().
    */
    property bool running: true

    // ---------------------------------------------------------------- outputs

    /*!
        \qmlproperty bool Locomotion3D::walking
        \readonly
        \brief True while the stick moves the viewer.
    */
    readonly property bool walking: _walking

    /*!
        \qmlproperty bool Locomotion3D::turning
        \readonly
        \brief True while a smooth turn is under way.
    */
    readonly property bool turning: _turning

    /*!
        \qmlproperty real Locomotion3D::speed
        \readonly
        \brief How fast the stick walk moved the viewer in the last step, in
        metres per second along the ground; 0 when not walking.

        It is the distance actually covered, so it drops at a wall that stops
        the walk. Teleports, step turns and the head moving in the room do not
        count. \l ComfortVignette3D narrows the view by it.
    */
    readonly property real speed: _speed

    /*!
        \qmlproperty real Locomotion3D::turnRate
        \readonly
        \brief How fast a smooth turn turned the viewer in the last step, in
        degrees per second, either way; 0 when not turning smoothly.

        Step turns are instant and do not count. \l ComfortVignette3D narrows
        the view by it.
    */
    readonly property real turnRate: _turnRate

    /*!
        \qmlproperty list<vector3d> Locomotion3D::arcPoints
        \readonly
        \brief The teleport arc while aiming, from the hand to where it lands,
        in scene space; empty otherwise.
    */
    readonly property var arcPoints: _arc

    /*!
        \qmlproperty bool Locomotion3D::targetValid
        \readonly
        \brief True while aiming at ground a teleport may land on.
    */
    readonly property bool targetValid: _targetValid

    /*!
        \qmlproperty vector3d Locomotion3D::target
        \readonly
        \brief Where the arc lands, in scene space; meaningful while
        \l targetValid.
    */
    readonly property vector3d target: _target

    /*!
        \qmlproperty real Locomotion3D::fade
        \readonly
        \brief How dark the view should be, 0 clear to 1 black, during a
        teleport. Bind a black overlay's opacity to it.
    */
    readonly property real fade: _fade

    /*!
        \qmlproperty bool Locomotion3D::teleporting
        \readonly
        \brief True from the start of a teleport's fade to its end.
    */
    readonly property bool teleporting: _fadePhase !== 0

    /*!
        \qmlproperty bool Locomotion3D::showArc
        \brief Whether the arc and the landing marker are drawn. Default true.
    */
    property bool showArc: true

    /*!
        \qmlproperty color Locomotion3D::validColor
        \brief Colour of the arc and marker on valid ground.
    */
    property color validColor: "#3ddc97"

    /*!
        \qmlproperty color Locomotion3D::invalidColor
        \brief Colour of the arc where no teleport is possible.
    */
    property color invalidColor: "#e5484d"

    /*!
        \qmlsignal Locomotion3D::teleported(vector3d point)
        \brief The head was put on \a point, in scene space.
    */
    signal teleported(vector3d point)

    /*!
        \qmlsignal Locomotion3D::turned(real degrees)
        \brief The viewer turned by \a degrees, positive to the left.
    */
    signal turned(real degrees)

    // ---------------------------------------------------------------- functions

    /*!
        \qmlmethod void Locomotion3D::step(real seconds)
        \brief Advances walking, smooth turning, aiming and the fade by
        \a seconds. Called every frame while \l running.
    */
    function step(seconds) {
        if (!origin) { _halt(); return; }
        const dt = Math.max(0, Math.min(seconds, 0.1));
        _holdSteps();
        _stepTurn(dt);
        _stepWalk(dt);
        _stepGround();
        if (teleportAiming && !_aimGivenUp) _updateArc();
        _stepFade(dt);
    }

    /*!
        \qmlmethod void Locomotion3D::turnBy(real degrees)
        \brief Turns the viewer by \a degrees about the head, positive to the
        left. The head stays where it is.
    */
    function turnBy(degrees) {
        if (!origin || degrees === 0) return;
        const pivot = headScenePosition();
        const q = Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0), degrees);
        const rot = q.times(origin.rotation).normalized();
        origin.rotation = rot;
        _place(pivot.minus(rot.times(headPosition)));
        turned(degrees);
    }

    /*!
        \qmlmethod void Locomotion3D::teleportTo(vector3d point)
        \brief Fades out, puts the head on \a point (scene space, the ground
        under the head), and fades back in. No checks are made on \a point.
    */
    function teleportTo(point) {
        if (!origin) return;
        _pending = point;
        if (fadeMs <= 0) {
            _jump(point);
            return;
        }
        _fadePhase = 1;
    }

    /*!
        \qmlmethod void Locomotion3D::cancelTeleport()
        \brief Gives up the teleport being aimed: the arc goes, and letting go
        does not jump. The next aim starts when \l teleportAiming goes true
        again. For whatever takes the viewer's hands off the movement, such as
        a menu that opens. A jump whose fade has begun is not called back.
    */
    function cancelTeleport() {
        _aimGivenUp = teleportAiming;
        _arc = [];
        _targetValid = false;
    }

    /*!
        \qmlmethod vector3d Locomotion3D::headScenePosition()
        \brief Where the head is in scene space.
    */
    function headScenePosition() {
        return origin ? origin.position.plus(origin.rotation.times(headPosition))
                      : headPosition;
    }

    /*!
        \qmlmethod void Locomotion3D::placeRoom(vector3d position)
        \brief Puts the origin at \a position, in its parent's space, with
        \c y at the ground the room stands on; the seated lift is added. The
        rotation is kept. The way to place a viewer at a spawn point or from a
        save; \l teleportTo() places the head instead.
    */
    function placeRoom(position) {
        if (!origin) return;
        _place(Qt.vector3d(position.x, position.y + _appliedLift, position.z));
    }

    /*!
        \qmlmethod void Locomotion3D::placeHead(vector3d point, real yaw)
        \brief Puts the head over \a point - the ground under it, scene space -
        looking \a yaw degrees to the left of -Z, at once and without a fade.

        Where the person stands and looks in the real room does not matter, so
        this is how a headset app starts at its start: the room is turned and
        moved until the head is there. Looking up or down is left alone.
    */
    function placeHead(point, yaw) {
        if (!origin) return;
        let f = headRotation.times(Qt.vector3d(0, 0, -1));
        // Looking straight down or up says nothing about the direction; the
        // top of the head does.
        if (Math.hypot(f.x, f.z) < 0.1)
            f = headRotation.times(Qt.vector3d(0, f.y < 0 ? 1 : -1, 0));
        const headYaw = Math.atan2(-f.x, -f.z) * 180 / Math.PI;
        const rot = Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0), yaw - headYaw);
        origin.rotation = rot;
        const head = rot.times(headPosition);
        placeRoom(Qt.vector3d(point.x - head.x, point.y, point.z - head.z));
        _groundedAt = null;
    }

    /*!
        \qmlmethod vector3d Locomotion3D::groundPosition()
        \brief The origin's position with the seated lift taken out: the
        ground the room stands on. What a save keeps, to hand back to
        \l placeRoom().
    */
    function groundPosition() {
        if (!origin) return Qt.vector3d(0, 0, 0);
        const p = origin.position;
        return Qt.vector3d(p.x, p.y - _appliedLift, p.z);
    }

    /*!
        \qmlmethod void Locomotion3D::calibrateSeated()
        \brief Sets \l seatedLift so that a person sitting now, with the head
        at \l headPosition, sees from \l standingEyeHeight.
    */
    function calibrateSeated() {
        seatedLift = Math.max(0, standingEyeHeight - headPosition.y / unitsPerMeter);
    }

    // ---------------------------------------------------------------- private

    property bool _walking: false
    property bool _turning: false
    property real _speed: 0
    property real _turnRate: 0
    property var _arc: []
    property bool _targetValid: false
    property vector3d _target: Qt.vector3d(0, 0, 0)
    property real _fade: 0
    // 0 none, 1 fading out, 2 fading in
    property int _fadePhase: 0
    property vector3d _pending: Qt.vector3d(0, 0, 0)
    // True from cancelTeleport() until the aim that was given up is let go
    property bool _aimGivenUp: false
    // A step turn fires once per push; the stick has to come back first.
    property bool _turnArmed: true
    // The lift that is in origin.position.y right now, in scene units, and
    // the room it is in. Writes from outside are taken as they are, in the
    // lifted frame: guessing whether a write meant the ground or the lifted
    // room cannot be right for both an absolute placement and a move relative
    // to the position read back, so absolute placements go through
    // placeRoom() and the guess is never made.
    property real _appliedLift: 0
    property Node _liftedOrigin: null
    // Where the head was over the ground at the last step; null before the
    // first one and for a room just taken over.
    property var _groundedAt: null

    readonly property real _lift: seated ? seatedLift * unitsPerMeter : 0

    onTurnStickChanged: {
        if (turnMode !== "step") return;
        const s = turnStick;
        if (Math.abs(s) < 0.3) _turnArmed = true;
        else if (Math.abs(s) >= 0.6 && _turnArmed) {
            _turnArmed = false;
            turnBy(s > 0 ? -turnStep : turnStep);
        }
    }

    onTeleportAimingChanged: {
        _aimGivenUp = false;
        if (teleportAiming) {
            _updateArc();
            return;
        }
        if (_targetValid && _fadePhase === 0) teleportTo(_target);
        _arc = [];
        _targetValid = false;
    }

    on_LiftChanged: _syncLift()
    onOriginChanged: {
        if (!origin) _halt();
        _groundedAt = null;
        _syncLift();
    }
    onRunningChanged: {
        if (running) return;
        _halt();
        // Whoever feeds the inputs may stop with the frames: an aim left
        // standing would jump at the first value read afterwards.
        cancelTeleport();
    }
    Component.onCompleted: _syncLift()

    // Once frames stop stepping it - running off, the origin gone - nothing
    // moves the viewer any more, so nothing may still say it does: a speed
    // left from the last step kept a ComfortVignette3D closed with the
    // viewer standing still (#669). A test that steps by hand recomputes
    // them on its next step().
    function _halt() {
        _walking = false;
        _turning = false;
        _speed = 0;
        _turnRate = 0;
    }

    function _syncLift() {
        if (origin !== _liftedOrigin) {
            // The room left behind goes back on its ground, so a room that
            // comes back later is lifted once, not twice.
            if (_liftedOrigin && _appliedLift !== 0) {
                const q = _liftedOrigin.position;
                _liftedOrigin.position = Qt.vector3d(q.x, q.y - _appliedLift, q.z);
            }
            _liftedOrigin = origin;
            _appliedLift = 0;
        }
        if (!origin) return;
        const p = origin.position;
        _place(Qt.vector3d(p.x, p.y + _lift - _appliedLift, p.z));
        _appliedLift = _lift;
    }

    function _place(p) { origin.position = p; }

    function _stickAmount(len) {
        if (!speedByStick) return 1;
        return Math.min(1, (len - deadZone) / (1 - deadZone));
    }

    function _stepTurn(dt) {
        const s = turnStick;
        if (turnMode !== "smooth" || Math.abs(s) <= deadZone) {
            _turning = false;
            _turnRate = 0;
            return;
        }
        _turning = true;
        const rate = smoothTurnSpeed * _stickAmount(Math.abs(s));
        _turnRate = rate;
        turnBy(-Math.sign(s) * rate * dt);
    }

    // Forward along the ground, in the origin's parent space.
    function _groundForward() {
        const q = steering === "head" ? headRotation : handRotation;
        const f = origin.rotation.times(q.times(Qt.vector3d(0, 0, -1)));
        let flat = Qt.vector3d(f.x, 0, f.z);
        if (flat.length() < 1e-4) {
            // Pointing straight up or down: walk where the room faces.
            const r = origin.rotation.times(Qt.vector3d(0, 0, -1));
            flat = Qt.vector3d(r.x, 0, r.z);
        }
        return flat.normalized();
    }

    function _stepWalk(dt) {
        const s = moveStick;
        const len = Math.hypot(s.x, s.y);
        if (len <= deadZone || dt <= 0) {
            _walking = false;
            _speed = 0;
            return;
        }
        _walking = true;
        const fwd = _groundForward();
        const right = fwd.crossProduct(Qt.vector3d(0, 1, 0));
        const dir = fwd.times(s.y).plus(right.times(s.x)).normalized();
        const dist = walkSpeed * _stickAmount(len) * unitsPerMeter * dt;
        const from = headScenePosition();
        const delta = _keepOnGround(from, _slide(from, dir.times(dist)));
        _speed = delta.length() / unitsPerMeter / dt;
        _place(origin.position.plus(delta));
    }

    function _cast(from, dir, length) {
        if (castRay) return castRay(from, dir, length);
        if (view) {
            const r = view.rayPick(from, dir);
            // Qt's normal is as long as the model's scale makes it (#736)
            if (r && r.objectHit && r.distance <= length)
                return { hit: true, distance: r.distance,
                         position: r.scenePosition, normal: r.sceneNormal.normalized() };
        }
        return { hit: false };
    }

    // Where the head was in the room when its steps were last looked at. In
    // the room and not in the scene: a teleport or a turn is no step.
    property var _steppedFrom: null
    onWallsHoldStepsChanged: _steppedFrom = wallsHoldSteps ? _headInRoom() : null
    function _headInRoom() { return Qt.vector3d(headPosition.x, headPosition.y, headPosition.z); }

    function _holdSteps() {
        if (!wallsHoldSteps) return;
        const was = _steppedFrom;
        _steppedFrom = _headInRoom();
        if (!was) return;
        const moved = origin.rotation.times(_steppedFrom.minus(was));
        const step = Qt.vector3d(moved.x, 0, moved.z);
        if (step.length() < 1e-4) return;
        const held = _slide(headScenePosition().minus(step), step).minus(step);
        if (held.length() > 1e-6) _place(origin.position.plus(held));
    }

    // The ground a person at \a pos (the head, scene space) can stand on
    // without climbing or falling more than stepHeight; null when there is
    // none. The ray starts at the head, so a shelf above it is not ground.
    function _groundUnder(pos) {
        const base = groundPosition().y;
        const step = stepHeight * unitsPerMeter;
        const top = Math.max(pos.y, base + step);
        const hit = _cast(Qt.vector3d(pos.x, top, pos.z), Qt.vector3d(0, -1, 0),
                          top - base + step);
        if (!hit.hit || !_walkable(hit.normal) || hit.position.y - base > step + 1e-3)
            return null;
        return hit.position;
    }

    function _walkable(normal) {
        return normal.y >= Math.cos(maxSlope * Math.PI / 180) - 1e-6;
    }

    // What is left of a stick move that would leave the ground: nothing, or
    // the part that runs beside the edge or the foot of a steep slope. A ray
    // down has no side to slide along, so a few directions are tried. Only a
    // person who stands on ground can leave it: a scene without any, or a
    // room that real walking carried over an edge, moves freely.
    function _keepOnGround(from, delta) {
        if (!followGround || delta.length() < 1e-6) return delta;
        if (_groundUnder(from.plus(delta)) || !_groundUnder(from)) return delta;
        for (const degrees of [30, -30, 60, -60, 85, -85]) {
            const q = Quaternion.fromAxisAndAngle(Qt.vector3d(0, 1, 0), degrees);
            const beside = q.times(delta).times(Math.cos(degrees * Math.PI / 180));
            const free = _slide(from, beside);
            if (_groundUnder(from.plus(free))) return free;
        }
        return Qt.vector3d(0, 0, 0);
    }

    // Puts the room on the ground under the head once the head has moved over
    // it, by stick or for real. A head that only nods stays where it is.
    function _stepGround() {
        if (!followGround) { _groundedAt = null; return; }
        const head = headScenePosition();
        const last = _groundedAt;
        _groundedAt = Qt.vector2d(head.x, head.z);
        if (!last || Math.hypot(head.x - last.x, head.z - last.y) < 1e-3) return;
        const ground = _groundUnder(head);
        if (!ground) return;
        const p = origin.position;
        _place(Qt.vector3d(p.x, ground.y + _appliedLift, p.z));
    }

    // A wall in the way of the body: at the height of the head and, with
    // followGround, just above the highest step, where a platform or a table
    // lower than the eyes stands. Ground that can be walked is no wall.
    function _castWall(from, dir, length) {
        const atHead = _cast(from, dir, length);
        if (!followGround) return atHead;
        const wall = (h) => h.hit && !_walkable(h.normal) ? h : { hit: false };
        const low = groundPosition().y + stepHeight * unitsPerMeter * 1.02;
        const head = wall(atHead);
        if (low >= from.y) return head;
        const knee = wall(_cast(Qt.vector3d(from.x, low, from.z), dir, length));
        return !head.hit || (knee.hit && knee.distance < head.distance) ? knee : head;
    }

    // The part of a horizontal move that keeps the head bodyRadius away from
    // every wall. Into a wall the move stops short; along it, it slides - so
    // walking at a wall at an angle carries on beside it instead of sticking.
    function _slide(from, delta) {
        const radius = bodyRadius * unitsPerMeter;
        let pos = from;
        let move = delta;
        // A ray meeting the wall at a slant reaches it later than the head
        // does: the gap is kept square to the wall, so along the ray it is
        // radius / cos. Below this cosine the side check below takes over.
        const minCos = 0.25;
        let total = Qt.vector3d(0, 0, 0);
        for (let pass = 0; pass < 2; ++pass) {
            const len = move.length();
            if (len < 1e-6) break;
            const d = move.times(1 / len);
            const hit = _castWall(pos, d, len + radius / minCos);
            if (!hit.hit) { total = total.plus(move); pos = pos.plus(move); break; }
            let n = Qt.vector3d(hit.normal.x, 0, hit.normal.z);
            n = n.length() < 1e-6 ? d.times(-1) : n.normalized();
            const cos = Math.max(minCos, -d.dotProduct(n));
            const allowed = Math.max(0, hit.distance - radius / cos);
            const free = d.times(Math.min(allowed, len));
            total = total.plus(free);
            pos = pos.plus(free);
            if (pass === 1) break;
            // Keep the rest of the move that runs along the wall.
            const rest = move.minus(free);
            const into = rest.dotProduct(n);
            move = into < 0 ? rest.minus(n.times(into)) : rest;
        }
        // A wall walked along at a shallow angle is caught from the side:
        // the head is eased back out along the wall's normal to the radius,
        // never by more than this step carried it, so the push cannot throw
        // the viewer backwards.
        const len = delta.length();
        if (len > 1e-6) {
            const d = delta.times(1 / len);
            const sides = [Qt.vector3d(-d.z, 0, d.x), Qt.vector3d(d.z, 0, -d.x)];
            for (const side of sides) {
                const hit = _castWall(pos, side, radius);
                if (!hit.hit) continue;
                let n = Qt.vector3d(hit.normal.x, 0, hit.normal.z);
                if (n.length() < 1e-6) continue;
                n = n.normalized();
                const gap = hit.distance * Math.max(0, -side.dotProduct(n));
                const back = n.times(Math.min(Math.max(0, radius - gap), len));
                total = total.plus(back);
                pos = pos.plus(back);
            }
        }
        return total;
    }

    function _updateArc() {
        if (!origin) return;
        const upm = unitsPerMeter;
        const start = origin.position.plus(origin.rotation.times(handPosition));
        const dir = origin.rotation.times(handRotation.times(Qt.vector3d(0, 0, -1))).normalized();
        const v = dir.times(arcSpeed * upm);
        const g = 9.81 * upm;
        const dt = 0.02;
        const minUp = Math.cos(maxSlope * Math.PI / 180);
        const pts = [start];
        let pos = start;
        let valid = false;
        let target = Qt.vector3d(0, 0, 0);
        for (let i = 1; i <= 150; ++i) {
            const t = i * dt;
            const next = start.plus(v.times(t)).plus(Qt.vector3d(0, -0.5 * g * t * t, 0));
            const seg = next.minus(pos);
            const segLen = seg.length();
            const hit = _cast(pos, seg.times(1 / segLen), segLen);
            if (hit.hit) {
                pts.push(hit.position);
                const along = Math.hypot(hit.position.x - start.x, hit.position.z - start.z);
                valid = hit.normal.y >= minUp && along <= teleportRange * upm;
                target = hit.position;
                break;
            }
            pts.push(next);
            pos = next;
        }
        _arc = pts;
        _targetValid = valid;
        _target = target;
    }

    function _stepFade(dt) {
        if (_fadePhase === 0) return;
        const rate = dt * 1000 / Math.max(1, fadeMs);
        if (_fadePhase === 1) {
            _fade = Math.min(1, _fade + rate);
            if (_fade >= 1) {
                _jump(_pending);
                _fadePhase = 2;
            }
        } else {
            _fade = Math.max(0, _fade - rate);
            if (_fade <= 0) _fadePhase = 0;
        }
    }

    function _jump(point) {
        const head = origin.rotation.times(headPosition);
        _place(Qt.vector3d(point.x - head.x, point.y + _appliedLift, point.z - head.z));
        teleported(point);
    }

    FrameAnimation {
        running: loco.running && loco.origin !== null
        onTriggered: loco.step(frameTime)
    }

    // ---------------------------------------------------------------- visuals

    Repeater3D {
        model: loco.showArc ? loco._arc.length : 0
        Model {
            required property int index
            source: "#Sphere"
            position: loco._arc[index]
            readonly property real _s: 0.04 * loco.unitsPerMeter / 100
            scale: Qt.vector3d(_s, _s, _s)
            castsShadows: false
            receivesShadows: false
            materials: PrincipledMaterial {
                baseColor: loco._targetValid ? loco.validColor : loco.invalidColor
                lighting: PrincipledMaterial.NoLighting
            }
        }
    }

    Node {
        visible: loco.showArc && loco._targetValid && loco.teleportAiming
        position: loco._target
        Model {
            source: "#Cylinder"
            // 0.6 m across, 1 cm high, lifted off the ground against z-fighting
            y: 0.01 * loco.unitsPerMeter
            scale: Qt.vector3d(0.006 * loco.unitsPerMeter, 0.0001 * loco.unitsPerMeter,
                               0.006 * loco.unitsPerMeter)
            castsShadows: false
            receivesShadows: false
            materials: PrincipledMaterial {
                baseColor: loco.validColor
                opacity: 0.7
                lighting: PrincipledMaterial.NoLighting
            }
        }
    }
}
