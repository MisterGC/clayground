// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Canvas3D

/*!
    \qmltype XrScene
    \inqmlmodule Clayground.Xr
    \inherits XrView
    \brief Shows a 3D scene in a VR headset and moves the viewer with its
    controllers.

    Put the scene inside and it shows in the headset, one unit a centimetre:

    \qml
    import Clayground.Xr

    XrScene {
        startPosition: Qt.vector3d(0, 0, 300)
        Room {}          // any Node: models, bodies, lights
    }
    \endqml

    The scene is a plain \c Node that names no view and no camera, so the same
    file also shows in a \c View3D on the desktop.

    \section2 Moving

    \table
    \header \li input \li what it does
    \row \li walking in the real room \li moves the viewer one to one
    \row \li left stick \li walks where the right controller points, 1 m/s
    \row \li right stick sideways \li turns by 45 degrees
    \row \li right stick forward \li aims a teleport, letting go jumps
    \endtable

    While the stick walks, the edge of the view is covered by a grid that
    stands still. All of it is a \l Locomotion3D and a \l ComfortVignette3D,
    reachable as \l locomotion and \l vignette to set or bind:

    \qml
    XrScene {
        locomotion.walkSpeed: 1.4
        vignette.strength: "medium"
    }
    \endqml

    Floors and walls must be \c {pickable: true}: they answer the rays that
    keep the viewer on the ground and out of walls.

    \section2 The real room

    The scene stands on the real floor. A virtual wall stops the stick, never
    the person: the headset's own boundary guards the edge of the real room,
    and nothing here switches it off or draws over it.

    \section2 Shadows

    With Qt's defaults a sun's shadow map is fitted to the view again each
    frame, so its edges crawl with a head that never stands still. Give the
    light in the scene \c {lockShadowmapTexels: true}, a \c shadowMapFar no
    larger than the scene, and \c {shadowMapQuality: Light.ShadowMapQualityHigh}.

    \section2 Without a headset

    When there is no VR runtime or no headset, nothing is shown, \l error says
    why and \c initializeFailed is emitted; the app runs on.

    \sa XrSticks, Locomotion3D, ComfortVignette3D
*/
XrView {
    id: xr

    /*!
        \qmlproperty Locomotion3D XrScene::locomotion
        \brief The movement; its inputs are bound to the headset.
    */
    property alias locomotion: walker

    /*!
        \qmlproperty ComfortVignette3D XrScene::vignette
        \brief The cover of the view's edge: \c "high" and a grid by default,
        fully closed at the walking speed.
    */
    property alias vignette: cover

    /*!
        \qmlproperty XrCamera XrScene::head
        \brief The camera both eyes see through, where the head is.
    */
    property alias head: headCamera

    /*!
        \qmlproperty XrController XrScene::leftHand
        \brief The left controller, for things held in it.
    */
    property alias leftHand: leftController

    /*!
        \qmlproperty XrController XrScene::rightHand
        \brief The right controller; it aims the teleport and steers the walk.
    */
    property alias rightHand: rightController

    /*!
        \qmlproperty vector3d XrScene::startPosition
        \brief The ground the viewer starts on, in scene space.

        Wherever the person stands in the real room when the headset begins to
        follow the head, the head is then over this point.
    */
    property vector3d startPosition: Qt.vector3d(0, 0, 0)

    /*!
        \qmlproperty real XrScene::startYaw
        \brief The direction the viewer starts in, in degrees to the left of -Z.
    */
    property real startYaw: 0

    /*!
        \qmlproperty bool XrScene::tracking
        \readonly
        \brief True once the headset has said where the head is.
    */
    readonly property bool tracking: _tracking

    /*!
        \qmlproperty bool XrScene::showControllers
        \brief Whether a plain grip is drawn where each controller is.
    */
    property bool showControllers: true

    /*!
        \qmlproperty size XrScene::eyePixelSize
        \readonly
        \brief The picture of one eye in pixels; 0 x 0 before the first frame.

        What a type that draws in pixels needs as its viewport, such as
        \l LineBatch3D and \l LabelBatch3D.
    */
    readonly property size eyePixelSize: Qt.size(eyeProbe.Window.width, eyeProbe.Window.height)

    /*!
        \qmlproperty string XrScene::error
        \readonly
        \brief Why the scene is not shown in a headset; empty while it is.
    */
    readonly property string error: _error

    /*!
        \qmlmethod void XrScene::recenter()
        \brief Puts the viewer back at \l startPosition, looking along
        \l startYaw.
    */
    function recenter() { walker.placeHead(startPosition, startYaw); }

    // ---------------------------------------------------------------- set up

    // The headset's own floor. Qt's other floor space is made from this one
    // once, at the start, and ends at eye height when a runtime moves its
    // spaces as the headset connects (#698).
    referenceSpace: XrView.ReferenceSpaceStage

    environment: SceneEnvironment {
        clearColor: "#1b2030"
        backgroundMode: SceneEnvironment.Color
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
    }

    onInitializeFailed: (errorString) => {
        _error = errorString;
        console.warn("XrScene: not shown in a headset - " + errorString);
    }

    property string _error: ""
    property bool _tracking: false

    // Until the first pose the camera is at the origin's own place, which no
    // head ever is: that would be an eye on the floor. Looked at once a frame
    // and not when the camera's position changes: the headset sets where the
    // head is and which way it looks one after the other.
    function _awaitHead() {
        if (headCamera.position.length() < 1) return;
        _tracking = true;
        recenter();
    }

    // Rendering for a headset while no window of the app is in front is what
    // macOS puts to sleep: a scene fell from 72 to 10 pictures a second after
    // half a minute (#698).
    KeepAwake { active: xr._error === "" }

    xrOrigin: room
    XrOrigin {
        id: room
        camera: headCamera

        XrCamera {
            id: headCamera
            clipNear: 5
            clipFar: 10000

            ComfortVignette3D {
                id: cover
                locomotion: walker
                strength: "high"
                look: "grid"
                fullSpeed: walker.walkSpeed
                fade: walker.fade
            }
        }

        XrController {
            id: leftController
            controller: XrController.LeftController
            poseSpace: XrController.AimPose
            Grip { visible: xr.showControllers }
        }
        XrController {
            id: rightController
            controller: XrController.RightController
            poseSpace: XrController.AimPose
            Grip { visible: xr.showControllers }
        }
    }

    // Points where the controller points, so an aim can be read off it. Qt
    // hides a controller that is not tracked, and with it what is inside; its
    // isActive is of no use for that, in Qt 6.11.1 it is false all the time.
    component Grip: Model {
        source: "#Cube"
        z: 4
        scale: Qt.vector3d(0.03, 0.03, 0.12)
        castsShadows: false
        receivesShadows: false
        materials: PrincipledMaterial { baseColor: "#8fa3bf"; roughness: 0.6 }
    }

    // ---------------------------------------------------------------- moving

    component Axis: XrInputAction {}
    Axis { id: leftX; controller: XrInputAction.LeftController; actionId: [XrInputAction.ThumbstickX] }
    Axis { id: leftY; controller: XrInputAction.LeftController; actionId: [XrInputAction.ThumbstickY] }
    Axis { id: rightX; controller: XrInputAction.RightController; actionId: [XrInputAction.ThumbstickX] }
    Axis { id: rightY; controller: XrInputAction.RightController; actionId: [XrInputAction.ThumbstickY] }

    FrameAnimation {
        running: !xr._tracking && xr._error === ""
        onTriggered: xr._awaitHead()
    }

    XrSticks { id: sticks }
    FrameAnimation {
        running: walker.running
        onTriggered: sticks.read(leftX.value, leftY.value, rightX.value, rightY.value)
    }

    Locomotion3D {
        id: walker
        origin: room
        view: xr
        walkSpeed: 1.0
        headPosition: headCamera.position
        headRotation: headCamera.rotation
        handPosition: rightController.position
        handRotation: rightController.rotation
        moveStick: sticks.moveStick
        turnStick: sticks.turnStick
        teleportAiming: sticks.teleportAiming
    }

    // An empty item lands in the window Qt renders the eyes with, and that
    // window is as large as one eye's picture.
    Node { Item { id: eyeProbe } }
}
