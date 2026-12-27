// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D
import QtQuick3D.Xr

/*!
    \qmltype XrStage
    \inqmlmodule Clayground.Xr
    \inherits XrScene
    \brief A headset view that stays while the scene in it is exchanged.

    For a tool that reloads a scene, such as the Dojo with \c --xr. An app
    puts its scene into an \l XrScene.

    There can be only one VR view in a process, and making a new one leaves the
    headset without a picture. So the stage is made once, and \l takeOver()
    moves what a \c View3D shows into it. The next call puts the next scene in
    its place. What carries the person is not part of the scene, so they stay
    where they are, in the scene and in their real room.

    \qml
    XrStage { id: stage }
    // each time a new scene is loaded, before its window draws it:
    stage.letGo();
    stage.takeOver(loaded.view, firstTime);
    \endqml

    \note The \c View3D must not have been drawn yet. A drawn one keeps
    everything that has geometry of its own, and the headset shows the rest.

    \sa XrScene
*/
XrScene {
    id: stage

    /*!
        \qmlproperty Node XrStage::content
        \readonly
        \brief Holds what \l takeOver() moved in.
    */
    readonly property Node content: held

    /*!
        \qmlproperty bool XrStage::arriving
        \readonly
        \brief True from a \l takeOver() with a new start until the ground
        there was looked for.
    */
    readonly property bool arriving: _arriveFrom !== null

    /*!
        \qmlsignal XrStage::arrived()
        \brief The person stands where the scene starts them.
    */
    signal arrived()

    /*!
        \qmlmethod bool XrStage::works()
        \brief Whether there is a VR view to show something in.

        Right after the stage was made this is known before
        \c initializeFailed is emitted.
    */
    function works() { return error === "" && renderStats !== null; }

    /*!
        \qmlmethod void XrStage::takeOver(View3D view, bool start)
        \brief Moves the scene of \a view into the headset: its nodes, lights
        and environment.

        With \a start the person is put under the view's camera, looking its
        way: on the ground a ray down from the camera meets, else at y = 0.
        Without it they stay where they are. The ground must be
        \c {pickable: true} to be met.

        \a view shows nothing afterwards. It keeps its camera, though no longer
        a binding on it, and gets a plain environment, so that code which uses
        them goes on working.
    */
    function takeOver(view, start) {
        letGo();
        const camera = view.camera || _findCamera(view.scene);
        const place = start ? _placeOf(camera) : null;

        const nodes = [];
        for (let i = 0; i < view.scene.children.length; ++i)
            nodes.push(view.scene.children[i]);
        // The view holds on to its camera, and with it to what hangs on a
        // camera that sits in another node: that would not come along.
        const named = view.camera;
        view.camera = null;
        // All out, then all in: what two of them share is then free to go too
        for (const node of nodes) node.parent = null;
        const sky = view.environment;
        view.environment = plainSky.createObject(view.scene);
        if (sky) {
            // A headset shows every stair on an edge
            if (sky.antialiasingMode === SceneEnvironment.NoAA) {
                sky.antialiasingMode = SceneEnvironment.MSAA;
                sky.antialiasingQuality = SceneEnvironment.High;
            }
            _show(sky);
        }
        for (const node of nodes) node.parent = held;
        // Qt warns here that the camera is used in two windows. It is not: the
        // view draws nothing.
        view.camera = named;

        if (place) _startAt(place);
    }

    /*!
        \qmlmethod void XrStage::letGo()
        \brief Empties the stage. Call it before the scene in it is destroyed.
    */
    function letGo() {
        _show(ownSky);
        const left = [];
        for (let i = 0; i < held.children.length; ++i) left.push(held.children[i]);
        for (const node of left) node.parent = null;
    }

    /*!
        \qmlmethod string XrStage::place()
        \brief Where the person stands and which way the stage has turned them,
        as text for a log.
    */
    function place() {
        const p = locomotion.headScenePosition(), g = locomotion.groundPosition();
        // + 0 makes a 0 of -0
        const whole = v => Math.round(v) + 0;
        return whole(p.x) + " " + whole(g.y) + " " + whole(p.z)
             + ", turned " + whole(locomotion.origin.eulerRotation.y);
    }

    // The tool goes on without a headset
    quitOnSessionEnd: false

    Node { id: held }

    component Plain: SceneEnvironment {
        clearColor: "#1b2030"
        backgroundMode: SceneEnvironment.Color
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
    }
    environment: Plain { id: ownSky }
    Component { id: plainSky; Plain {} }
    // What the headset shows. Without one, Qt's view has no environment to ask
    // for and answers null.
    property SceneEnvironment _sky: ownSky
    function _show(sky) { environment = sky; _sky = sky; }

    // ---------------------------------------------------------------- the start

    property var _arriveFrom: null
    property int _looksLeft: 0

    function _findCamera(node) {
        if (node instanceof Camera) return node;
        for (let i = 0; i < node.children.length; ++i) {
            const found = _findCamera(node.children[i]);
            if (found) return found;
        }
        return null;
    }

    function _placeOf(camera) {
        if (!camera) return { eye: Qt.vector3d(0, 0, 0), yaw: 0 };
        let ahead = camera.forward;
        // Looking straight down, ahead is where the top of the picture is
        if (Math.hypot(ahead.x, ahead.z) < 0.1) ahead = camera.up;
        return { eye: camera.scenePosition,
                 yaw: Math.atan2(-ahead.x, -ahead.z) * 180 / Math.PI };
    }

    function _startAt(place) {
        startPosition = Qt.vector3d(place.eye.x, 0, place.eye.z);
        startYaw = place.yaw;
        if (tracking) recenter();
        _looksLeft = 30;
        _arriveFrom = place.eye;
    }

    // A scene can only be asked for its ground once it was drawn, and what it
    // loads by itself comes later still: a few looks, one a picture.
    function _lookForGround() {
        const eye = _arriveFrom;
        const ground = locomotion.castRay || _drawing
            ? locomotion._cast(eye, Qt.vector3d(0, -1, 0), 100000) : { hit: false };
        if (!ground.hit && --_looksLeft > 0) return;
        if (ground.hit) {
            startPosition = ground.position;
            recenter();
        }
        _arriveFrom = null;
        arrived();
    }
    FrameAnimation {
        running: stage.arriving && stage.tracking
        onTriggered: stage._lookForGround()
    }
}
