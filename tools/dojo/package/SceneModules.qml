// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The Qt modules a scene can import in the packaged Dojo (#786). Nothing a
// scene imports is compiled into the Dojo, so the tool that collects Qt for the
// package has to be told: it reads this file. As a sandbox, it shows that they
// are all there.

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.LocalStorage
import QtQuick.Particles
import QtQuick.Shapes
import QtQuick.Timeline
import QtQuick.Window
import QtQuick3D
import QtQuick3D.AssetUtils
import QtQuick3D.Effects
import QtQuick3D.Helpers
import QtQuick3D.Particles3D
import QtQuick3D.Physics
import QtQuick3D.Physics.Helpers
import QtCore
import QtMultimedia
import QtQml.Models
import Qt.labs.qmlmodels
import Qt5Compat.GraphicalEffects

Item {
    Component.onCompleted: console.log("Every module of Qt is there.")
}
