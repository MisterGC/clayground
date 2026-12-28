import QtQuick
import QtQuick3D

import Clayground.Canvas3D

/*!
    \qmltype Box3D
    \inqmlmodule Clayground.Canvas3D
    \brief A 3D box with customizable dimensions, edge rendering, and toon shading.

    Box3D provides a convenient way to create 3D boxes with cartoon-style
    edge rendering and optional toon shading. The box origin is at the
    bottom center, making it easy to place objects on ground planes.

    Example usage:
    \qml
    import QtQuick3D
    import Clayground.Canvas3D

    Box3D {
        width: 100
        height: 150
        depth: 100
        color: "red"
        useToonShading: true
        showEdges: true
        edgeColorFactor: 0.4
    }
    \endqml

    \sa Box3DGeometry
*/
Model {
    id: root

    // Mirrors Box3DGeometry::EdgeMode so the documented "edgeMode:
    // Box3D.Triangles" spelling resolves without naming the geometry.
    enum EdgeMode { FaceBorders, Triangles }

    /*!
        \qmlproperty color Box3D::color
        \brief The base color of the box.

        Defaults to red.
    */
    property alias color: _material.baseColor

    /*!
        \qmlproperty real Box3D::width
        \brief Width of the box along the X axis.

        Defaults to 1.0.
    */
    property real width: 1.0

    /*!
        \qmlproperty real Box3D::height
        \brief Height of the box along the Y axis.

        Defaults to width (creating a cube by default).
    */
    property real height: width

    /*!
        \qmlproperty real Box3D::depth
        \brief Depth of the box along the Z axis.

        Defaults to width (creating a cube by default).
    */
    property real depth:  width

    /*!
        \qmlproperty enumeration Box3D::scaledFace
        \brief Which face of the box should be scaled.

        Use with faceScale to create pyramids, trapezoids, etc.
        \sa Box3DGeometry::scaledFace
    */
    property alias scaledFace: _geometry.scaledFace

    /*!
        \qmlproperty vector2d Box3D::faceScale
        \brief Scale factor for the selected face.

        \sa Box3DGeometry::faceScale
    */
    property alias faceScale: _geometry.faceScale

    /*!
        \qmlproperty real Box3D::bevel
        \brief Chamfers every edge and corner, as a fraction of the box's
               shortest edge. 0 (the default) is a hard box.

        Rounds the shape without rounding the cost: 44 triangles instead of 12
        and the same single draw call, which is the only budget that matters
        here. The outline is unaffected - it is drawn from the face UVs rather
        than from the triangulation, and the chamfers are given a flat UV so
        the shader skips them.

        Not for use with \c edgeMode: Triangles, which draws lines along the
        triangulation itself and will outline every chamfer seam.

        \sa Box3DGeometry::bevel
    */
    property alias bevel: _geometry.bevel

    /*!
        \qmlproperty bool Box3D::showEdges
        \brief Whether to render dark edge lines.

        Defaults to true.
    */
    property alias showEdges: _geometry.showEdges

    /*!
        \qmlproperty real Box3D::edgeThickness
        \brief Thickness of edge lines, in pixels.

        Screen-space, so an edge keeps its weight as the camera moves - and
        the same width VoxelMap::edgeThickness produces, not just the same
        unit. A line straddles the boundary it marks and each surface draws
        half of it, so a box border and a voxel map's border come out equal at
        the same setting; a voxel map's interior grid lines sit entirely on
        one face and so draw the full width.

        Defaults to 0.03, which is thinner than one pixel - set it to a few
        pixels to see anything.
    */
    property alias edgeThickness: _geometry.edgeThickness

    /*!
        \qmlproperty real Box3D::edgeColorFactor
        \brief Darkening factor for edges (0-1).

        Lower values create darker edges. Ignored once edgeColor is set.
    */
    property alias edgeColorFactor: _geometry.edgeColorFactor

    /*!
        \qmlproperty color Box3D::edgeColor
        \brief The edge color, as an absolute color rather than a factor.

        Wins over edgeColorFactor as soon as it has a visible alpha, which is
        what counts as set here - a fully transparent edge has no meaning, so
        it serves as the unset sentinel and leaves opaque black reachable.

        \qml
        Box3D {
            color: "#e6d2f2"
            edgeColor: "#2f3437"    // dark grey edges on a light face
        }
        \endqml
    */
    property alias edgeColor: _geometry.edgeColor

    /*!
        \qmlproperty int Box3D::edgeMask
        \brief Bitmask controlling which edges are visible.

        Use allEdges, topEdges, bottomEdges, etc. Applies in the default
        \c FaceBorders mode only - see \l edgeMode.
    */
    property alias edgeMask: _geometry.edgeMask

    /*!
        \qmlproperty enumeration Box3D::edgeMode
        \brief Which lines showEdges draws.

        \value Box3D.FaceBorders The twelve borders of the six faces - a box
               drawn as a box. The default.
        \value Box3D.Triangles The box's actual triangulation, so every face
               also shows the diagonal splitting it into two triangles. For
               showing how the mesh is built rather than what it depicts.

        \l edgeMask selects among the face borders and applies to
        \c FaceBorders only; in \c Triangles mode every triangle edge is drawn
        and the mask is ignored.

        \qml
        Box3D {
            color: "#0f9d9a"
            edgeMode: Box3D.Triangles
            edgeColor: "#101820"
            edgeThickness: 2
        }
        \endqml

        \sa Box3DGeometry::edgeMode
    */
    property int edgeMode: Box3D.FaceBorders

    property bool cullMode: false
    property alias lighting: _material.lighting

    /*!
        \qmlproperty bool Box3D::useToonShading
        \brief Enables cartoon-style rendering.

        When enabled, uses half-lambert lighting for softer shadows,
        disables specular highlights and IBL. Works best with strong
        directional light shadows.
    */
    property alias useToonShading: _material.useToonShading

    /*!
        \qmlproperty real Box3D::glow
        \brief How much of its own colour the box shows without any light, 0 to 1.

        0 by default: a box in a scene without lights is black. It is added to
        what the lights do and lights nothing else.
    */
    property alias glow: _material.glow

    /*!
        \qmlproperty int Box3D::allEdges
        \readonly
        \brief Convenience constant for showing all edges.
    */
    readonly property int allEdges: Box3DGeometry.AllEdges
    readonly property int topEdges: Box3DGeometry.TopEdges
    readonly property int bottomEdges: Box3DGeometry.BottomEdges
    readonly property int frontEdges: Box3DGeometry.FrontEdges
    readonly property int backEdges: Box3DGeometry.BackEdges
    readonly property int leftEdges: Box3DGeometry.LeftEdges
    readonly property int rightEdges: Box3DGeometry.RightEdges

    geometry: Box3DGeometry {
        id: _geometry
        size: Qt.vector3d(width, height, depth)
        edgeColorFactor: 0.4
        edgeMask: Box3DGeometry.AllEdges
        edgeMode: root.edgeMode
    }

    materials: [
        CustomMaterial {
            id: _material
            property color baseColor: "red"

            vertexShader: "box3d.vert"
            fragmentShader: "box3d.frag"
            shadingMode: CustomMaterial.Shaded

            // Add basic lighting
            property real lighting: 1.0
            
            // Of its own colour, without any light
            property real glow: 0.0

            // Toon shading control
            // When true, applies cartoon-style lighting in the fragment shader
            property bool useToonShading: false

            // Edge settings (connected to Box3D properties)
            property bool showEdges: _geometry.showEdges
            property real edgeThickness: _geometry.edgeThickness
            property real edgeColorFactor: _geometry.edgeColorFactor
            property color edgeColor: _geometry.edgeColor
            property int edgeMask: _geometry.edgeMask
            property int edgeMode: root.edgeMode
        }
    ]
}
