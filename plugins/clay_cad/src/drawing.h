// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

#include <vector>

// The model a CAD file is read into: layers, triangles and line work, with
// nothing about how they are drawn. It needs Qt Core alone - no Qt Quick and
// above all no Qt Quick 3D, which is under the GPL - so a 2D app or a tool can
// read a file without it (#663).
namespace Clayground::Cad {

// 0xAARRGGBB, the layout of Qt Gui's QRgb, which is not used here because
// the model links Qt Core alone.
using Rgb = quint32;

constexpr Rgb rgb(int r, int g, int b)
{
    return 0xff000000u | (quint32(r & 0xff) << 16) | (quint32(g & 0xff) << 8)
           | quint32(b & 0xff);
}

struct Vec3
{
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct Layer
{
    QString name;
    Rgb color = rgb(255, 255, 255);
    // A layer switched off in the file (a negative colour number) or frozen.
    // Its shapes are read all the same; a view decides whether to show them.
    bool on = true;
    bool frozen = false;
};

// The fields every shape carries. The colour is resolved: when the entity
// says "by layer", it is the layer's colour and colorFromLayer is true.
struct Shape
{
    QString entityType;
    int layer = 0;              // index into Drawing::layers
    Rgb color = rgb(255, 255, 255);
    bool colorFromLayer = false;
};

// Triangles of one entity (MESH, 3DFACE, a polyface or polygon mesh).
// positions are x, y, z triples relative to Drawing::origin, in file units;
// indices name three positions per triangle. The winding is the file's.
struct Mesh : Shape
{
    std::vector<float> positions;
    std::vector<quint32> indices;

    int vertexCount() const { return int(positions.size() / 3); }
    int triangleCount() const { return int(indices.size() / 3); }
};

// Line work broken into straight pieces: a LINE, a polyline with its arc
// segments, an arc or a circle. points are x, y, z triples relative to
// Drawing::origin, in file units. A closed shape repeats its first point at
// the end, so drawing the points in order draws the whole shape.
struct Polyline : Shape
{
    std::vector<float> points;
    bool closed = false;

    int pointCount() const { return int(points.size() / 3); }
};

struct Drawing
{
    // $INSUNITS of the header. metersPerUnit is 0 when the file names no unit.
    int unitCode = 0;
    QString unitName = QStringLiteral("unitless");
    double metersPerUnit = 0.0;

    // The box around every shape that was read, in file units. A file with
    // nothing readable has no extents.
    bool hasExtents = false;
    Vec3 extentsMin;
    Vec3 extentsMax;

    // $EXTMIN and $EXTMAX of the header, when the file has them. A writer may
    // leave them stale, which is why the extents above are measured.
    bool hasHeaderExtents = false;
    Vec3 headerExtentsMin;
    Vec3 headerExtentsMax;

    // Every position of a shape is relative to this point, the centre of the
    // extents: file coordinates can lie far from zero (a site plan in survey
    // coordinates), and a 32-bit float keeps only seven digits.
    Vec3 origin;

    std::vector<Layer> layers;
    std::vector<Mesh> meshes;
    std::vector<Polyline> polylines;

    // Entity types the reader does not read, with how many of each the file
    // holds. Nothing is dropped without being counted here.
    QMap<QString, int> unknownEntities;

    // What was read differently from the file, one sentence each: a mesh
    // read at a lower subdivision level, entities in paper space, ...
    QStringList warnings;

    int layerIndex(const QString &name) const;
    int triangleCount() const;
    int segmentCount() const;
};

struct ReadOptions
{
    // The largest distance between a curve and the straight pieces it is
    // broken into, in file units. 0 takes 1 % of each curve's radius.
    double tolerance = 0.0;
};

struct ReadResult
{
    bool ok = false;
    QString error;
    Drawing drawing;
};

} // namespace Clayground::Cad
