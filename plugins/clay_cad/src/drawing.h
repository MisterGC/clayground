// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QList>
#include <QMap>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>
#include <memory>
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

// Where something stands: the images of the three axes as the columns of m,
// and a point added to them, row after row. It turns, scales and moves.
struct Affine
{
    double m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};

    Vec3 map(const Vec3 &p) const
    {
        return {m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3],
                m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
                m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]};
    }
    // Below 0 when it mirrors
    double determinant() const
    {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
               - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
               + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    }
};
// First b, then a
Affine operator*(const Affine &a, const Affine &b);

// The fields every shape carries. The colour is resolved: when the entity
// says "by layer", it is the layer's colour and colorFromLayer is true. In a
// block, where layer and colour can depend on the place, Placed has the ones
// it is drawn with.
struct Shape
{
    QString entityType;
    int layer = 0;              // index into Drawing::layers
    Rgb color = rgb(255, 255, 255);
    bool colorFromLayer = false;
    bool colorFromBlock = false;
};

// Triangles of one entity (MESH, 3DFACE, a polyface or polygon mesh, a solid
// body). positions are x, y, z triples in file units and indices name three
// positions per triangle. The winding is the file's; that of a solid body is
// anticlockwise seen from outside.
//
// A shape is kept once, however often its block is placed. Drawing::placed
// says where it stands, and Drawing::place() leads from its positions to the
// drawing's, which are relative to Drawing::origin. A shape outside any block
// has its positions there already.
struct Mesh : Shape
{
    std::vector<float> positions;
    std::vector<quint32> indices;

    int vertexCount() const { return int(positions.size() / 3); }
    int triangleCount() const { return int(indices.size() / 3); }
};

// Line work broken into straight pieces: a LINE, a polyline with its arc
// segments, an arc or a circle. points are x, y, z triples, like a mesh's
// positions. A closed shape repeats its first point at the end, so drawing
// the points in order draws the whole shape.
struct Polyline : Shape
{
    std::vector<float> points;
    bool closed = false;

    int pointCount() const { return int(points.size() / 3); }
};

// What a CAD program would let you pick and name: a block where it is placed
// (INSERT), or a solid body or a mesh that stands by itself. Lines and single
// faces outside any block belong to no part.
struct Part
{
    // The name of the block - of the original, when the file holds a copy
    // that was made for one place - or the entity type of anything else,
    // which has no name in a DXF
    QString name;
    QString entityType;
    QString handle;             // the entity's number in the file, hexadecimal
    int layer = 0;
    Rgb color = rgb(255, 255, 255);
    // The part it lies in, or -1. It comes before its own parts in the list.
    int parent = -1;
    // The attributes of a placed block, tag and value, in the file's order
    QList<QPair<QString, QString>> attributes;
    // Where a block's own zero point stands, in file coordinates, and the
    // box around everything in the part, its own parts included
    Vec3 position;
    bool hasExtents = false;
    Vec3 extentsMin;
    Vec3 extentsMax;
    // From the positions of its shapes to the drawing's. It never mirrors: a
    // part that is placed mirrored has mirrored shapes of its own.
    Affine place;
    // What of it could not be read, and how often. Parts inside it say so
    // for themselves. All places of a block share one list. A POINT is not among it, as it has no shape to miss.
    QMap<QString, int> missing;

    bool complete() const { return missing.isEmpty(); }
};

// One shape in one place: what there is to draw.
struct Placed
{
    int part = -1;              // index into Drawing::parts, -1 for none
    int mesh = -1;              // index into Drawing::meshes, or -1
    int polyline = -1;          // index into Drawing::polylines, or -1
    // What it is drawn on and with here: a shape on layer 0 of a block takes
    // the layer of the place, one coloured "by block" the colour of it. What
    // a frozen layer hides because its block is placed there is on that one.
    int layer = 0;
    Rgb color = rgb(255, 255, 255);
};

// A block placed in model space or in another block, as the file says it: what
// Part and Placed have worked out - the layer and the colour taken from the
// place - is open here. A row of blocks is one of these for each of them.
struct KeptInsert
{
    int block = -1;             // index into Drawing::blocks
    // From the block's zero point to that of the block it stands in, or in
    // model space to the drawing's positions
    Affine place;
    int layer = 0;
    Rgb color = rgb(255, 255, 255);
    bool colorFromLayer = false;
    bool colorFromBlock = false;
    QList<QPair<QString, QString>> attributes;
};

// A block that is placed somewhere, kept as the file holds it so that it can
// be written again as one block (#857)
struct KeptBlock
{
    QString name;
    // Its shapes: indices into Drawing::meshes and Drawing::polylines. Their
    // positions are relative to `middle`, and with `mirrored` x is turned
    // round, as no place of this block was the other way.
    std::vector<int> meshes;
    std::vector<int> polylines;
    Vec3 middle;
    bool mirrored = false;
    std::vector<KeptInsert> inserts;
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

    // Every position in the drawing is relative to this point, the centre of
    // the extents: file coordinates can lie far from zero (a site plan in survey
    // coordinates), and a 32-bit float keeps only seven digits.
    Vec3 origin;

    std::vector<Layer> layers;
    // Shapes, each once, and where they stand
    std::vector<Mesh> meshes;
    std::vector<Polyline> polylines;
    std::vector<Part> parts;
    std::vector<Placed> placed;
    // The same once more as the file is built: its blocks, and where they are
    // placed in model space. A block that contains itself does so here too.
    std::vector<KeptBlock> blocks;
    std::vector<KeptInsert> inserts;

    // Entity types the reader does not read, with how many of each the file
    // holds. What is in a block counts once, and only when the block is
    // placed. Nothing is dropped without being counted here.
    QMap<QString, int> unknownEntities;

    // Solid bodies the file names without holding their shape, as LibreDWG's
    // dwg2dxf writes them. They are among the unknown entities too.
    int bodiesWithoutShape = 0;

    // What was read differently from the file, one sentence each: a mesh
    // read at a lower subdivision level, entities in paper space, ...
    QStringList warnings;

    int layerIndex(const QString &name) const;
    // From the positions of a shape to the drawing's
    const Affine &place(const Placed &p) const;
    // The same, or null for a shape whose positions are the drawing's already:
    // one outside any block
    const Affine *moved(const Placed &p) const;
    // As drawn: a block placed twice counts twice
    int triangleCount() const;
    int segmentCount() const;
    int meshCount() const;
    int polylineCount() const;
};

// Who has a drawing that was read: what CadFile is to a library that links no
// other plugin. qobject_cast finds it by the name below.
class DrawingSource
{
public:
    virtual ~DrawingSource() = default;
    virtual const Drawing &drawing() const = 0;
    // The same for whoever goes on with it on another thread, or after the
    // source has read another file. Nobody changes it any more.
    virtual std::shared_ptr<const Drawing> sharedDrawing() const = 0;
};

struct ReadOptions
{
    // The largest distance between a curve and the straight pieces it is
    // broken into, in file units. 0 takes 1 % of each curve's radius.
    double tolerance = 0.0;

    // A file comes from a stranger, and a few lines of it can ask for more
    // than any computer has: blocks within blocks multiply. Past one of these
    // limits it is not read, and the error says which.
    qint64 maxBytes = qint64(1) << 30;
    qint64 maxValues = 100000000;       // lines of the file, two to a value
    int maxDepth = 64;                  // blocks inside each other
    int maxParts = 1000000;
    qint64 maxTriangles = 20000000;     // as drawn
    // Corners of meshes and points of line work, as kept and as drawn
    qint64 maxPoints = 20000000;
    int maxBodyTriangles = 2000000;     // of one solid body
    double maxSeconds = 600;            // 0 for no limit

    // For reading on another thread: how far it is, 0 to 1, and a flag that
    // ends it
    std::function<void(double)> progress;
    const std::atomic<bool> *cancelled = nullptr;
};

struct ReadResult
{
    bool ok = false;
    // Ended by maxSeconds or by the cancelled flag
    bool interrupted = false;
    QString error;
    Drawing drawing;
};

} // namespace Clayground::Cad

Q_DECLARE_INTERFACE(Clayground::Cad::DrawingSource, "clayground.Cad.DrawingSource/2")
