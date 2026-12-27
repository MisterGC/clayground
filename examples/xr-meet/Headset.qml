// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The meeting in a headset. The movement is XrScene's own; the board comes up
// at the start and goes away once two are together. A on the right controller
// brings it back.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr
import "poses.js" as Poses

XrScene {
    id: scene

    // "host" or "join" does at the start what the board's buttons do
    property string start: ""
    property bool againstMadeUp: false
    readonly property alias meeting: meeting

    startPosition: Poses.spots[0].p
    startYaw: Poses.spots[0].yaw

    Place {}

    Meeting {
        id: meeting
        // By the room the movement moves and not by where the headset is:
        // while the comfort settings' still screen shows a walk, the person is
        // on the way and the headset still where they left
        ownBody: () => {
            if (!scene.tracking) return null;
            const place = scene.locomotion.origin;
            const at = (tracked) => ({ p: place.mapPositionToScene(tracked.position),
                                       q: place.sceneRotation.times(tracked.rotation) });
            return { head: { p: scene.locomotion.headScenePosition(),
                             q: place.sceneRotation.times(scene.head.rotation) },
                     left: at(scene.leftHand), right: at(scene.rightHand),
                     leftSeen: scene.leftHand.visible, rightSeen: scene.rightHand.visible };
        }
        onPlaced: (point, yaw) => {
            scene.startPosition = point;
            scene.startYaw = yaw;
            scene.recenter();
            // The board stands where they stood
            Qt.callLater(scene._placeBoard);
        }
        // Gone once somebody is there, back when they have left
        onStageChanged: scene.boardWanted = stage !== "together"
    }
    Report { meeting: meeting; againstMadeUp: scene.againstMadeUp }

    // ---------------------------------------------------------------- the board

    property bool boardWanted: true
    // The comfort settings come first: they ask at the very first start
    readonly property bool boardShown: boardWanted && tracking && !settingsOpen
    pointing: boardShown
    // Later: once the headset is found, the person is still to be put at the
    // start, and the board would stand in front of where they were
    onBoardShownChanged: Qt.callLater(_placeBoard)
    function _placeBoard() { if (boardShown) placeInFront(boardPlace, 110); }
    Node {
        id: boardPlace
        Loader3D {
            active: scene.boardShown
            sourceComponent: Node {
                scale: Qt.vector3d(0.1, 0.1, 0.1)
                MeetBoard {
                    x: -width / 2; y: -height / 2
                    meeting: scene.meeting
                    // Later: the board is still handling its click
                    onDone: Qt.callLater(() => { scene.boardWanted = false; })
                }
            }
        }
    }
    XrInputAction {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button1Pressed]
        // It cannot be put away while there is nobody
        onPressedChanged: if (pressed) scene.boardWanted = !scene.boardWanted
                                                           || meeting.stage !== "together"
    }

    // A room on its own is joined by whoever starts with "join"
    onTrackingChanged: if (tracking && start === "host") meeting.openRoom()
    AutoJoin { meeting: scene.meeting; active: scene.start === "join" && scene.tracking }

    onInitializeFailed: Qt.exit(1)
}
