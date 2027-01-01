// (c) Clayground Contributors - MIT License, see "LICENSE" file

// The second view that a picture for the agent is taken with (#798). It is never
// shown and is drawn once. AgentPictures gives it the scene and its sky.
import QtQuick
import QtQuick3D

View3D {
    property alias eye: eye
    visible: false
    camera: PerspectiveCamera {
        id: eye
        fieldOfViewOrientation: PerspectiveCamera.Vertical
    }
}
