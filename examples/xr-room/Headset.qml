// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The room in a headset. The movement is XrScene's own: walk for real, left
// stick walks, right stick turns and teleports, and the menu button on the
// left controller opens the comfort settings. The grip of either hand switches a
// laser pointer; what it is on is in the log. Notes can be left in the room.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr

XrScene {
    id: scene
    startPosition: Qt.vector3d(0, 0, 250)
    // With a name the scene has notes: "Take notes" on the comfort settings
    notes.scene: "xr-room"

    Room { id: room }

    // A lets the boxes and the ball fall again, B puts you back at the start
    XrInputAction {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button1Pressed]
        onPressedChanged: if (pressed) room.dropAgain()
    }
    XrInputAction {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button2Pressed]
        onPressedChanged: if (pressed) scene.recenter()
    }

    // X on the left controller starts the two-minute comfort check, or gives
    // it up. The same start and the same room each time.
    XrInputAction {
        controller: XrInputAction.LeftController
        actionId: [XrInputAction.Button1Pressed]
        onPressedChanged: {
            if (!pressed || !scene.tracking || scene.settingsOpen) return;
            if (course.running) { course.stop(); return; }
            scene.marking = false;
            scene.courseWith = scene.comfort.preset;
            scene.recenter();
            room.dropAgain();
            course.start();
        }
    }

    property string courseWith: ""
    property bool marking: false
    pointing: marking

    Course {
        id: course
        walker: scene.locomotion
        onFinished: {
            scene.placeInFront(boardPlace, 110);
            scene.marking = true;
        }
    }
    CourseArrow {
        parent: scene.xrOrigin
        camera: scene.monitorCamera
        screen: scene.monitorScreen
        screenWidth: scene.monitorWidth
        halfView: Math.atan(scene.monitorWidth / 2 / scene.monitorDistance) * 180 / Math.PI
        target: Qt.vector3d(course.place.x, course.place.y + 150, course.place.z)
        ready: course.running
        wanted: course.running && scene.monitorShown
        tint: course.place.jump ? "#ffcc33" : "#3ddc97"
        fade: scene.locomotion.fade
    }
    Node {
        id: boardPlace
        Loader3D {
            active: scene.marking
            sourceComponent: Node {
                scale: Qt.vector3d(0.1, 0.1, 0.1)
                MarkBoard {
                    x: -width / 2; y: -height / 2
                    Component.onCompleted: ask(scene.courseWith)
                    onMarked: (mark) => console.log("xr-room: comfort check with \"" + preset
                        + "\" and the look \"" + scene.comfort.narrowingLook + "\", "
                        + course.duration + " s, " + course.reached
                        + " places reached, discomfort " + mark + " of 10")
                    onDone: Qt.callLater(() => { scene.marking = false; })
                }
            }
        }
    }

    // Without a headset this app has nothing to show
    onInitializeFailed: Qt.exit(1)

    Timer {
        interval: 5000; repeat: true; running: scene.error === ""
        onTriggered: {
            const h = scene.locomotion.headScenePosition();
            console.log("xr-room: " + scene.renderStats.fps + " pictures a second, "
                        + scene.eyePixelSize.width + "x" + scene.eyePixelSize.height + " an eye, head at "
                        + h.x.toFixed(0) + " " + h.y.toFixed(0) + " " + h.z.toFixed(0)
                        + ", ground " + scene.locomotion.groundPosition().y.toFixed(0)
                        + ", look " + scene.comfort.narrowingLook
                        + (scene.laser.hit ? ", laser on " + scene.laser.object + " at "
                           + scene.laser.position.x.toFixed(0) + " " + scene.laser.position.y.toFixed(0)
                           + " " + scene.laser.position.z.toFixed(0) : scene.laser.shown ? ", laser on nothing" : "")
                        + (scene.monitorShown ? ", walking on the screen"
                           : scene.locomotion.walking ? ", walking" : ""));
        }
    }
}
