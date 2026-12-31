// (c) Clayground Contributors - MIT License, see "LICENSE" file

import QtQuick
import QtQuick3D

import Clayground.Canvas3D

/*!
    \qmltype Limb3D
    \inqmlmodule Clayground.Canvas3D
    \brief A body along a line that gets thicker and thinner on the way and bends at its points.

    Limb3D is what living things are made of: a trunk, a leg, a tail, a neck, a
    branch, and also the whole back of an animal from its chest to its hips. It
    takes the points of a line and how thick it is at each, and draws one smooth,
    closed skin around it.

    It bends like a chain of joints. \l bend turns everything after a point
    around that point, as a knee turns the shin and the foot. The skin is
    stretched over the outside of the bend and pressed together on its inside; it
    has no gap and is not folded, up to about 110 degrees between two sections
    that are longer than they are thick. It does not know of other sections or
    of other limbs: a trunk that is rolled up further than that goes through
    itself.

    Limbs that begin inside each other and have the same colour look like one
    body, as no edges are drawn.

    A limb is a Model: \c scale makes it flat, as an ear is, and what stands in
    it moves with it. Something that is to sit on a joint takes its place from
    \l joints and its direction from \l turns.

    Its skin is made anew whenever it bends, which takes about 0.03 ms for a limb
    of five points on an Apple M5 Max. It is meant for tens of limbs that move, and
    not for a forest.

    Example usage:
    \qml
    import QtQuick
    import QtQuick3D
    import Clayground.Canvas3D

    Node {
        id: elephant
        property real lift: 0
        SequentialAnimation on lift {
            loops: Animation.Infinite
            NumberAnimation { to: 1; duration: 2000; easing.type: Easing.InOutSine }
            NumberAnimation { to: 0; duration: 2000; easing.type: Easing.InOutSine }
        }

        // The trunk hangs down and is lifted forwards, to +z
        Limb3D {
            id: trunk
            points: [Qt.vector3d(0, 200, 0), Qt.vector3d(0, 160, 15), Qt.vector3d(0, 110, 20),
                     Qt.vector3d(0, 60, 20), Qt.vector3d(0, 20, 25)]
            radii: [28, 22, 16, 12, 9]
            bend: [Qt.vector3d(-30 * elephant.lift, 0, 0), Qt.vector3d(-35 * elephant.lift, 0, 0),
                   Qt.vector3d(-35 * elephant.lift, 0, 0), Qt.vector3d(-30 * elephant.lift, 0, 0)]
            color: "#8d939b"

            // An apple at its tip
            Model {
                source: "#Sphere"
                position: trunk.joints[4]
                scale: Qt.vector3d(0.16, 0.16, 0.16)
                materials: PrincipledMaterial { baseColor: "#d2432f" }
            }
        }
    }
    \endqml

    \sa Limb3DGeometry, Poly3D
*/
Model {
    id: root

    /*!
        \qmlproperty list<vector3d> Limb3D::points
        \brief The line at rest, two points or more.

        The line goes smoothly through all of them. Put one wherever it is to
        bend: a leg has one at the hip, the knee, the ankle and the sole.
    */
    property alias points: _geometry.points

    /*!
        \qmlproperty list<real> Limb3D::radii
        \brief How thick it is at each point, from the middle to the skin.

        One number for each point, or a single one for all. Between two points
        the thickness goes smoothly from the one to the other and never beyond.
    */
    property alias radii: _geometry.radii

    /*!
        \qmlproperty list<vector3d> Limb3D::bend
        \brief How far it is bent at each point, in degrees, as \c eulerRotation is.

        The first entry turns the whole limb around its first point, the second
        everything after the second point, and so on. They add up along the limb,
        and the axes turn with it. Its length stays as it is. The list may be
        shorter than \l points.
    */
    property alias bend: _geometry.bend

    /*!
        \qmlproperty bool Limb3D::flatStart
        \brief Whether it is cut off flat at its first point.

        An end is round otherwise and reaches beyond the point, by at most its
        radius there when the limb is as thick or thicker inside of it.
    */
    property alias flatStart: _geometry.flatStart

    /*!
        \qmlproperty bool Limb3D::flatEnd
        \brief Whether it is cut off flat at its last point, as a foot is that stands on the floor.
    */
    property alias flatEnd: _geometry.flatEnd

    /*!
        \qmlproperty color Limb3D::color
        \brief The colour of its skin.

        For another material put a Limb3DGeometry into a Model of your own: one
        given to \c materials here comes after the limb's and is not used.
    */
    property color color: "#8d939b"

    /*!
        \qmlproperty int Limb3D::corners
        \brief How many corners it has around, 16 by default.
    */
    property alias corners: _geometry.corners

    /*!
        \qmlproperty int Limb3D::rings
        \brief How many rings there are from one point to the next, 6 by default.

        More of them make a sharp bend rounder. A limb has about
        2 * corners * rings triangles for each section, and those of its ends.
    */
    property alias rings: _geometry.rings

    /*!
        \qmlproperty list<vector3d> Limb3D::joints
        \readonly
        \brief Where its points are now that it is bent, in the coordinates of the limb.
    */
    readonly property alias joints: _geometry.joints

    /*!
        \qmlproperty list<quaternion> Limb3D::turns
        \readonly
        \brief How far it is turned after each point, for the \c rotation of what sits there.
    */
    readonly property alias turns: _geometry.turns

    /*!
        \qmlproperty int Limb3D::triangles
        \readonly
        \brief How many triangles it has.
    */
    readonly property alias triangles: _geometry.triangles

    geometry: Limb3DGeometry { id: _geometry }
    materials: PrincipledMaterial {
        baseColor: root.color
        roughness: 0.9
    }
}
