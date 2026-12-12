// (c) Clayground Contributors - MIT License, see "LICENSE" file

/*!
    \qmltype ClayWorld3d
    \inqmlmodule Clayground.World
    \brief Complete 3D game world with physics, camera, and scene loading.

    ClayWorld3d provides a 3D game world with Qt Quick 3D physics, automatic
    camera following or free WASD camera control, and SVG-based scene loading
    where rectangles become 3D objects.

    Example usage:
    \qml
    import Clayground.World

    ClayWorld3d {
        anchors.fill: parent
        xWuMax: 200; zWuMax: 200
        observedObject: player

        Box3DBody {
            id: player
            position: Qt.vector3d(50, 10, 50)
            width: 20; height: 20; depth: 20
        }
    }
    \endqml

    \sa ClayWorldBase, ClayWorld2d
*/
import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import QtQuick3D.Physics
import QtQuick3D.Physics.Helpers

import Clayground.Svg
import Clayground.Common

ClayWorldBase {
    id: _clayWorld3d

    /*!
        \qmlproperty Node ClayWorld3d::root
        \readonly
        \brief Root 3D scene node for adding entities.
    */
    readonly property Node root: _daScene

    /*!
        \qmlproperty PhysicsWorld ClayWorld3d::physics
        \readonly
        \brief The Qt Quick 3D physics world.

        It stops while \c Clayground.paused is true and runs again with its
        own \c running value when the pause is lifted. It does not follow
        \c Clayground.timeScale or \c Clayground.physicsStep: Qt Quick 3D's
        physics world has no time scale and no step function.
    */
    readonly property PhysicsWorld physics: _physicsWorld

    /*!
        \qmlproperty Node ClayWorld3d::observedObject
        \brief Object the camera follows. Set to null for free camera.
    */
    property alias observedObject: _cameraRoot.parent

    /*!
        \qmlproperty vector3d ClayWorld3d::observationOffset
        \brief Camera offset from observed object.
    */
    property vector3d observationOffset: Qt.vector3d(0,100,0)

    /*!
        \qmlproperty PerspectiveCamera ClayWorld3d::camera
        \brief The main camera.
    */
    property alias camera: _camera

    /*!
        \qmlproperty bool ClayWorld3d::freeCamera
        \readonly
        \brief True when WASD camera control is active.
    */
    readonly property bool freeCamera: observedObject == _freeCamEnabled

    onObservedObjectChanged: {
        if (observedObject != _freeCamEnabled)
        {
           camera.position = Qt.binding(function() { return _clayWorld3d.observationOffset; })
        }
    }

    /*!
        \qmlproperty real ClayWorld3d::xWuMin
        \readonly
        \brief Minimum X coordinate (always 0).
    */
    readonly property real xWuMin: 0

    /*!
        \qmlproperty real ClayWorld3d::xWuMax
        \brief Maximum X world size.
    */
    property real xWuMax: 100

    /*!
        \qmlproperty real ClayWorld3d::zWuMin
        \readonly
        \brief Minimum Z coordinate (always 0).
    */
    readonly property real zWuMin: 0

    /*!
        \qmlproperty real ClayWorld3d::zWuMax
        \brief Maximum Z world size.
    */
    property real zWuMax: 100

    /*!
        \qmlproperty StaticRigidBody ClayWorld3d::floor
        \brief The ground plane physics body.
    */
    property alias floor: _floor

    _sceneLoader: SceneLoader3d {
        world: _clayWorld3d
        loadEntitiesAsync: _clayWorld3d.loadMapAsync
    }

    PhysicsWorld {
        id: _physicsWorld
        running: true
        scene: _daScene
        forceDebugDraw: _clayWorld3d.debugPhysics
        gravity: Qt.vector3d(0, -9.81, 0)
    }

    // Global pause overrides running and restores the user's value when
    // lifted, as in the 2D world. Qt's 3D physics world has neither a time
    // scale nor a step function, so Clayground.timeScale and physicsStep do
    // not reach it: a paused 3D world stays still until the pause is lifted.
    Binding {
        target: _physicsWorld
        property: "running"
        value: false
        when: Clayground.paused
        restoreMode: Binding.RestoreBindingOrValue
    }

    // ---- scene state (#661) ------------------------------------------------

    /*!
        \qmlproperty string ClayWorld3d::stateName
        \brief Preview: name of the SceneState part under which the world
        keeps its entities across a reload.

        The world declares that part itself: before a reload it saves every
        entity of its \l root that has a key and moves - a
        \c DynamicRigidBody, kinematic or not, and a \c CharacterController -
        and after the reload it puts each one back under its key, no code in
        the game. The key is its \c objectName unless
        \l {ClayWorldBase::entityKey}{entityKey} names another property; an
        entity with \c {keepState: false} is left out. An entity made from a
        map element is named after the element's SVG id unless it has a name
        of its own.

        Kept per entity: its \c position and \c eulerRotation - for a
        kinematic body its \c kinematicPosition and
        \c kinematicEulerRotation - and for a dynamic body its linear and
        angular velocity. Qt gives no way to read a body's velocity, so the
        world measures it: it keeps each such body's place and rotation of
        the last two frames of its \l physics world and divides their
        difference by the frame's time step. A dynamic body is put back with
        \c reset() and the two velocity setters, a character controller with
        \c teleport(). A kinematic pose that is bound in the code keeps its
        binding: the body stands where the binding puts it and goes on
        following it; only a pose the game writes is put back.

        Static bodies are left out: their place is the code's. So is a body
        that is not a direct child of \l root.

        An entity that is not there yet when the state comes back - one the
        map loads later, one the game creates again after the reload - takes
        its state when it is in \l root with its key: a map entity at once,
        one the game creates a turn of the event loop later, since
        \c createObject() puts it into root before it sets its properties.
        Until then its state waits, at most \l {ClayWorldBase::stateWaitMs}{stateWaitMs}
        after the state came back or the map finished loading. Once the
        world has put an entity back,
        \l {Clayground::restoring}{Clayground.restoring} stays true until
        its physics world has simulated the frame after it, the one in which
        the contacts of the restored bodies begin again.

        The same part keeps the \l camera while it is free - no
        \l observedObject - with its \c position and \c eulerRotation, unless
        \l keepCameraState is false. A camera that follows an object is not
        kept: it comes back with the object it follows.

        Not kept: whether a body sleeps (every restored body is awake), the
        contacts in progress, a character controller's fall speed (it falls
        from rest), and joints. The 3D physics world cannot be
        stepped frame by frame, so a run after a restore is not the same to
        the frame as the run that was never interrupted. The default name is
        \c "world"; give each world of a scene with several its own.

        \sa SceneState, Clayground::restoring
    */
    property string stateName: "world"

    /*!
        \qmlproperty bool ClayWorld3d::keepCameraState
        \brief Preview: whether the free camera keeps its place and direction
        across a reload.

        True by default: while the camera is free - no \l observedObject - the
        world's \l stateName part keeps the \l camera's \c position and
        \c eulerRotation, and after the reload the camera looks where it
        looked, also when the code places the camera when it is completed. Set
        it to false, and the camera starts where the code puts it after every
        reload. A camera that follows an object is never kept.

        \sa stateName
    */
    property bool keepCameraState: true

    SceneState {
        name: _clayWorld3d.stateName
        save: () => {
            const s = _clayWorld3d._captureEntities();
            const cam = _clayWorld3d._cameraState();
            if (cam) s.camera = cam;
            return s;
        }
        load: (s) => {
            _clayWorld3d._restoreEntities(s);
            _clayWorld3d._putCameraBack(s && s.camera);
        }
    }

    // The free camera as plain numbers; null when it is not kept.
    function _cameraState() {
        if (!keepCameraState || !freeCamera) return null;
        const p = _camera.position, r = _camera.eulerRotation;
        return { position: [p.x, p.y, p.z], eulerRotation: [r.x, r.y, r.z] };
    }

    // Only onto a camera that is free in the new code, too: one that follows
    // an object comes back with that object.
    function _putCameraBack(c) {
        if (!c || !keepCameraState || !freeCamera) return;
        if (c.position)
            _camera.position = Qt.vector3d(c.position[0], c.position[1], c.position[2]);
        if (c.eulerRotation)
            _camera.eulerRotation = Qt.vector3d(c.eulerRotation[0], c.eulerRotation[1],
                                                c.eulerRotation[2]);
    }

    _stateLabel: "ClayWorld3d"

    function _stateEntities() { return _daScene.children; }

    // What moves an entity's body: "dynamic", "kinematic", "character", or
    // "" for one the world does not keep - a static body, a model, a light.
    function _bodyKind(obj) {
        if (!obj) return "";
        if (typeof obj.teleport === "function" && ("movement" in obj)) return "character";
        if (("isKinematic" in obj) && typeof obj.reset === "function")
            return obj.isKinematic ? "kinematic" : "dynamic";
        return "";
    }

    function _keptEntity(obj) {
        return _bodyKind(obj) !== "" && _entityKeyOf(obj) !== "";
    }

    function _entityStateOf(obj) {
        const kind = _bodyKind(obj);
        // A kinematic body goes where its kinematic pose says; its node
        // follows a frame later.
        const p = kind === "kinematic" ? obj.kinematicPosition : obj.position;
        const r = kind === "kinematic" ? obj.kinematicEulerRotation : obj.eulerRotation;
        const s = { position: [p.x, p.y, p.z], eulerRotation: [r.x, r.y, r.z] };
        if (kind === "dynamic") {
            const m = _motionOf(obj);
            s.linearVelocity = m.v;
            s.angularVelocity = m.w;
        }
        return s;
    }

    // The node gets its pose at once, so the scene shows it while the world
    // is paused, and a body Qt has not made yet is made there. The body Qt
    // already has gets it on the world's next frame: reset() first, because
    // it zeroes the velocities, then the velocities.
    function _putEntityBack(obj, s) {
        const kind = _bodyKind(obj);
        const p = s.position ? Qt.vector3d(s.position[0], s.position[1], s.position[2]) : obj.position;
        const r = s.eulerRotation
                ? Qt.vector3d(s.eulerRotation[0], s.eulerRotation[1], s.eulerRotation[2])
                : obj.eulerRotation;
        if (kind === "kinematic") {
            // The game moves a kinematic body through its kinematic pose,
            // often by a binding: that binding stays, and decides.
            _writeUnlessBound(obj, "kinematicPosition", p);
            _writeUnlessBound(obj, "kinematicEulerRotation", r);
            _writeUnlessBound(obj, "position", obj.kinematicPosition);
            _writeUnlessBound(obj, "eulerRotation", obj.kinematicEulerRotation);
            _restoreFrames = 2;
            return;
        }
        obj.position = p;
        obj.eulerRotation = r;
        if (kind === "character") {
            const parentNode = obj.parent;
            obj.teleport(parentNode && parentNode.mapPositionToScene
                         ? parentNode.mapPositionToScene(p) : p);
        } else {
            const v = s.linearVelocity || [0, 0, 0];
            const w = s.angularVelocity || [0, 0, 0];
            obj.reset(p, r);
            obj.setLinearVelocity(Qt.vector3d(v[0], v[1], v[2]));
            obj.setAngularVelocity(Qt.vector3d(w[0], w[1], w[2]).times(Math.PI / 180));
            // Until the body has moved two frames on its own, its velocity
            // is the one it got back: the first frame may still show it
            // where it was before.
            _motion.set(obj, { prev: null, cur: null, dt: 0, settle: 2, v: v, w: w });
        }
        _restoreFrames = 2;
    }

    // Writes value to a property unless the property is bound: a Binding
    // that is switched on and off again with RestoreBinding hands a bound
    // property its binding back and leaves a plain one at the new value.
    // An assignment would replace the binding for good.
    Component {
        id: _writeOnce
        Binding { when: false; restoreMode: Binding.RestoreBinding }
    }
    function _writeUnlessBound(obj, prop, value) {
        const b = _writeOnce.createObject(null, { target: obj, property: prop, value: value });
        b.when = true;
        b.when = false;
        b.destroy();
    }

    // An entity created while states wait takes its own once its key is
    // set: createObject() puts it into root before its initial properties,
    // so the world looks a turn later.
    Connections {
        target: _daScene
        function onChildrenChanged() {
            if (_clayWorld3d._anyEntityWaiting())
                Qt.callLater(_clayWorld3d._takeWaitingStates);
        }
    }
    function _takeWaitingStates() {
        if (!_anyEntityWaiting()) return;
        for (const obj of Array.from(_daScene.children)) _takeEntityState(obj);
    }

    // ---- velocity, measured ------------------------------------------------
    // Qt's DynamicRigidBody can be given a velocity but has none to read. The
    // world keeps the pose of every kept dynamic body at the end of each of
    // the last two physics frames - the nodes are synced from the simulation
    // just before frameDone - and divides the difference by that frame's
    // time step: PhysX moves a body by its new velocity times the step, so
    // the quotient is the velocity at the end of the frame for a body in
    // free motion; a contact within the frame blurs it.

    property var _motion: new Map()
    property int _motionFrame: 0
    // Frames still to simulate before restoring ends: in the frame after the
    // restore the bodies get their pose, in the one after it their contacts
    // begin again.
    property int _restoreFrames: 0

    Connections {
        target: _physicsWorld
        function onFrameDone(timestep) { _clayWorld3d._trackMotion(timestep / 1000); }
    }

    function _trackMotion(dt) {
        const frame = ++_motionFrame;
        for (const obj of _daScene.children) {
            if (_bodyKind(obj) !== "dynamic" || _entityKeyOf(obj) === "") continue;
            const p = obj.position, q = obj.rotation;
            const pose = [p.x, p.y, p.z, q.scalar, q.x, q.y, q.z];
            let m = _motion.get(obj);
            if (!m) {
                m = { prev: null, cur: null, dt: 0, settle: 0, v: null, w: null };
                _motion.set(obj, m);
            }
            if (m.settle > 0) { --m.settle; m.prev = null; }
            else { m.prev = m.cur; m.dt = dt; }
            m.cur = pose;
            m.frame = frame;
        }
        // bodies that left the world, or lost their key
        for (const [obj, m] of _motion)
            if (m.frame !== frame) _motion.delete(obj);
        if (_restoreHeld && --_restoreFrames <= 0) _releaseRestoreHold();
    }

    // Linear velocity in world units per second and angular velocity in
    // degrees per second, both in scene axes.
    function _motionOf(obj) {
        const m = _motion.get(obj);
        if (!m) return { v: [0, 0, 0], w: [0, 0, 0] };
        if (!m.prev || !m.cur || !(m.dt > 0))
            return { v: m.v ? m.v.slice() : [0, 0, 0], w: m.w ? m.w.slice() : [0, 0, 0] };
        const a = m.prev, b = m.cur, dt = m.dt;
        const v = [(b[0] - a[0]) / dt, (b[1] - a[1]) / dt, (b[2] - a[2]) / dt];
        // The turn of the frame: d = cur * conjugate(prev), taken the short
        // way; PhysX turns a body by its angular velocity in scene axes.
        const cw = b[3], cx = b[4], cy = b[5], cz = b[6];
        const pw = a[3], px = -a[4], py = -a[5], pz = -a[6];
        let dw = cw * pw - cx * px - cy * py - cz * pz;
        let dx = cw * px + cx * pw + cy * pz - cz * py;
        let dy = cw * py - cx * pz + cy * pw + cz * px;
        let dz = cw * pz + cx * py - cy * px + cz * pw;
        if (dw < 0) { dw = -dw; dx = -dx; dy = -dy; dz = -dz; }
        const sinHalf = Math.sqrt(dx * dx + dy * dy + dz * dz);
        let w = [0, 0, 0];
        if (sinHalf > 1e-9) {
            const deg = 2 * Math.atan2(sinHalf, dw) * 180 / Math.PI / dt / sinHalf;
            w = [dx * deg, dy * deg, dz * deg];
        }
        return { v: v, w: w };
    }

    View3D {
        id: _viewport
        anchors.fill: parent

        environment: SceneEnvironment {
            clearColor: "black"
            backgroundMode: SceneEnvironment.Color
        }
        camera: _camera
        AxisHelper { id: _axisHelper; visible: _clayWorld3d.debugRendering }

        Loader3D {
            sourceComponent: _clayWorld3d.freeCamera ? _wasdCtrl : _orbitCtrl
            Component {
                id: _wasdCtrl
                WasdController {
                    parent: _viewport
                    controlledObject: _clayWorld3d.camera
                }
            }
            Component {
                id: _orbitCtrl
                OrbitCameraController {
                    parent: _viewport
                    camera: _clayWorld3d.camera
                    origin: _cameraRoot
                    panEnabled: false
                }
            }
        }

        Node {
            id: _freeCamEnabled
            Node {
                id: _cameraRoot
                PerspectiveCamera { id: _camera; clipFar: 5000; clipNear: 1}
            }
        }

        Node {
            id: _daScene

            DirectionalLight {
                eulerRotation: Qt.vector3d(-75, 0, 0)
                position: Qt.vector3d(-100, 400, -100)
                castsShadow: true
                brightness: 2
                shadowFactor: 100
            }

            DirectionalLight {
                parent: _camera
                position: Qt.vector3d(100, 400, -100)
                castsShadow: false
                brightness: 0.3
                shadowFactor: 100
            }

            component Floor : StaticRigidBody {

                eulerRotation: Qt.vector3d(-90, 0, 0)
                collisionShapes: PlaneShape {}
                Model {
                    id: _floorModel
                    source: "#Rectangle"
                    position: Qt.vector3d(_clayWorld3d.xWuMax * .5,
                                          -_clayWorld3d.zWuMax * .5, 0)
                    scale: Qt.vector3d(_clayWorld3d.xWuMax / 100,
                                       _clayWorld3d.zWuMax / 100,
                                       1)
                    materials: DefaultMaterial {
                        diffuseColor: "#214478"

                    }
                    castsShadows: false
                    receivesShadows: true
                }
            }
            Floor {
                id: _floor
            }
        }
    }

}
