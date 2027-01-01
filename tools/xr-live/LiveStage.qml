// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The headset's view, made once, and the board that says what is going on.

import QtQuick
import QtQuick3D
import QtQuick3D.Xr
import Clayground.Xr

XrStage {
    id: stage

    // Closing it in the headset ends the app, as with any other
    quitOnSessionEnd: true
    // A sandbox may play a sound file or a character's speech, of which the
    // headset's own sign knows nothing (#760)
    tellsVolume: true

    // What there is to say, empty for nothing. Set by main.cpp.
    property string message: ""

    // Where the person looks when it comes up, and then it stays there: text
    // that moves with the head is hard to read and makes people sick.
    onMessageChanged: _showBoard()
    onTrackingChanged: _showBoard()
    onArrived: { _showBoard(); Qt.callLater(_placeJoin); }
    // Not _show(): that is how XrStage puts up the sandbox's sky, and a function
    // of the same name here takes its place there too
    function _showBoard() { if (tracking && message !== "") placeInFront(messageBoard, 130); }

    // ---------------------------------------------------------------- a session

    // The page of the board somebody joins a session with (#743), empty for
    // none. Set by joining.cpp, as what is on it.
    property string page: ""
    property string pageTitle: ""
    property string pageText: ""
    property string pageNotice: ""
    property string build: ""
    signal codeEntered(string code)
    signal agreed()
    signal leaveAsked()

    // Inside, A on the right controller brings the board up and puts it away
    property bool _boardAsked: false
    readonly property bool _joinShown: tracking && page !== "" && (page !== "inside" || _boardAsked)
    pointing: _joinShown
    // The code so far, also over a while without the headset on. It is done with
    // once somebody is in the scene.
    property string _typed: ""
    onPageChanged: {
        _boardAsked = false;
        if (page === "inside") _typed = "";
    }
    // Later: once the headset is found, the person is still to be put at the
    // start, and the board would stand in front of where they were
    on_JoinShownChanged: Qt.callLater(_placeJoin)
    function _placeJoin() { if (_joinShown) placeInFront(joinPlace, 110); }
    function _aPressed() { if (page === "inside" && tracking) _boardAsked = !_boardAsked; }
    XrInputAction {
        controller: XrInputAction.RightController
        actionId: [XrInputAction.Button1Pressed]
        onPressedChanged: if (pressed) stage._aPressed()
    }

    // ---------------------------------------------------------------- the agent

    // The button that is held to ask the host's agent (#762). It is said here
    // and nowhere else.
    readonly property string askButton: qsTr("B on the right controller")
    Component {
        id: askAction
        XrInputAction {
            controller: XrInputAction.RightController
            actionId: [XrInputAction.Button2Pressed]
            onPressedChanged: stage._askPressed(pressed)
        }
    }
    readonly property XrController _askHand: rightHand

    signal askTurned(bool held)

    // For joining.cpp, once there is an agent and after each change of the scene.
    // When a scene goes that used the same button, Qt 6.11 takes every action on
    // it away, so there is a new one each time. The old ones stay, as one of them
    // that went would do the same to the new scene's; they say nothing new.
    property var _askActions: []
    function listenForAsk() { _askActions.push(askAction.createObject(stage)); }
    property bool _asks: false
    function _askPressed(pressed) {
        const held = pressed && tracking;
        if (held === _asks) return;
        _asks = held;
        askTurned(held);
    }
    // One that is laid down and falls asleep never says that it was let go
    Connections {
        target: stage._askHand
        function onVisibleChanged() { if (!stage._askHand.visible) stage._askPressed(false); }
    }

    // ---------------------------------------------------------------- its language

    // Y on the left controller, held for a second, switches a scene that has
    // languages of its own (#771): held, so that nobody does it by a touch
    readonly property int languageMs: 1000
    signal languageAsked()
    Component {
        id: languageAction
        XrInputAction {
            controller: XrInputAction.LeftController
            actionId: [XrInputAction.Button2Pressed]
            onPressedChanged: stage._languagePressed(pressed)
        }
    }
    // A new one after each change of the scene, for the reason above
    property var _languageActions: []
    function listenForLanguage() { _languageActions.push(languageAction.createObject(stage)); }
    function _languagePressed(pressed) {
        if (!pressed || !tracking) languageHeld.stop();
        // Each of the actions says it
        else if (!languageHeld.running && !_languageSaid) languageHeld.start();
        if (!pressed) _languageSaid = false;
    }
    property bool _languageSaid: false
    Timer {
        id: languageHeld
        interval: stage.languageMs
        onTriggered: { stage._languageSaid = true; stage.languageAsked(); }
    }
    readonly property XrController _languageHand: leftHand
    Connections {
        target: stage._languageHand
        function onVisibleChanged() { if (!stage._languageHand.visible) stage._languagePressed(false); }
    }

    // ---------------------------------------------------------------- its board

    readonly property Node joinBoard: joinPlace
    readonly property alias joinPage: joinLoader.item
    Node {
        id: joinPlace
        visible: stage._joinShown
        Loader3D {
            id: joinLoader
            active: stage._joinShown
            sourceComponent: Node {
                property alias board: board
                // A pixel is a millimetre
                scale: Qt.vector3d(0.1, 0.1, 0.1)
                JoinBoard {
                    id: board
                    x: -width / 2; y: -height / 2
                    page: stage.page
                    title: stage.pageTitle
                    text: stage.pageText
                    notice: stage.pageNotice
                    build: stage.build
                    Component.onCompleted: typed = stage._typed
                    onTypedChanged: stage._typed = typed
                    // Later: the board is still handling its click
                    onEntered: (code) => Qt.callLater(stage.codeEntered, code)
                    onAgreed: Qt.callLater(stage.agreed)
                    onLeaveAsked: Qt.callLater(stage.leaveAsked)
                    onClosed: Qt.callLater(() => { stage._boardAsked = false; })
                }
            }
        }
    }

    // ---------------------------------------------------------------- the message

    readonly property Node board: messageBoard
    Node {
        id: messageBoard
        visible: stage.tracking && stage.message !== ""
        Node {
            // A pixel is a millimetre
            scale: Qt.vector3d(0.1, 0.1, 0.1)
            Rectangle {
                x: -width / 2; y: 120
                width: 800; height: text.height + 48
                radius: 16
                color: "#e61b2030"
                border { color: "#8fa3bf"; width: 2 }
                Text {
                    id: text
                    x: 24; y: 24; width: parent.width - 48
                    text: stage.message
                    color: "white"
                    font.pixelSize: 32
                    wrapMode: Text.Wrap
                    maximumLineCount: 8
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
            }
        }
    }
}
