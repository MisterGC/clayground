// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <QByteArray>
#include <QHash>
#include <QString>

#include <functional>
#include <vector>

// What becomes a DXF file, and the writer of it (#857). Like the reader it
// needs Qt Core alone. Coordinates are those of the file: its unit, Z up.
namespace Clayground::Cad {

enum class ColorFrom { Own, Layer, Block };

// On layer 0 of a block a thing is on the layer its block is placed on.
struct OutStyle
{
    int layer = 0;              // index into OutModel::layers
    Rgb color = rgb(255, 255, 255);
    ColorFrom from = ColorFrom::Own;
};

struct OutMesh
{
    OutStyle style;
    std::vector<double> positions;      // x, y, z
    std::vector<quint32> indices;       // three per triangle
};

struct OutLine
{
    OutStyle style;
    std::vector<double> points;         // x, y, z
    bool closed = false;                // the last point repeats the first
};

// Around `at`, its lines along `right`
struct OutText
{
    OutStyle style;
    QString text;
    Vec3 at;
    Vec3 right{1, 0, 0};
    Vec3 up{0, 1, 0};
    double height = 0;                  // 0 takes OutModel::textHeight
};

struct OutInsert
{
    OutStyle style;
    int block = -1;
    Affine place;
    QList<QPair<QString, QString>> attributes;
};

struct OutContent
{
    std::vector<OutMesh> meshes;
    std::vector<OutLine> lines;
    std::vector<OutText> texts;
    std::vector<OutInsert> inserts;

    bool empty() const
    {
        return meshes.empty() && lines.empty() && texts.empty() && inserts.empty();
    }
};

// What is in it where `at` takes it
OutContent mapped(const OutContent &from, const Affine &at);

struct OutBlock
{
    QString name;
    OutContent content;
};

// Built from the inside out: a block is added before what places it, so none
// can contain itself.
class OutModel
{
public:
    int unitCode = 6;                   // $INSUNITS: metres
    double textHeight = 0;              // 0 takes 1 % of the size of everything
    OutContent content;                 // model space

    // A layer with this name that can be seen, made if there is none. When the one
    // that has the name is switched off, it is another with a number behind it.
    int layer(const QString &name);
    // One that looks like this one, and is switched on or off as it is. When
    // another has the name already, it gets a number behind it. Layer 0 is
    // never switched off: what names no layer is on it.
    int layerLike(const Layer &like);
    // A block with the same name and content as one before is that one.
    int addBlock(const QString &name, OutContent &&content);

    const std::vector<Layer> &layers() const { return layers_; }
    const std::vector<OutBlock> &blocks() const { return blocks_; }

private:
    int layerNamed(const QString &name, int number, bool *made);

    std::vector<Layer> layers_{{QStringLiteral("0")}};
    std::vector<bool> colored_{false};
    QHash<QString, int> layerIndex_{{QStringLiteral("0"), 0}};
    std::vector<OutBlock> blocks_;
    QHash<QByteArray, int> blockIndex_;
};

// Puts a drawing that was read into `into`: its blocks as its blocks, with
// their names, layers, colours and attributes, whatever a view has made of
// them. `scale` is the length of its unit in that of the model, and `place`
// leads from the positions of the scaled drawing into `into`. `shown` says
// whether a layer is switched on; without it the drawing does.
void addDrawing(OutModel &model, OutContent &into, const Drawing &drawing, double scale,
                const Affine &place, const std::function<bool(const Layer &)> &shown = {});

// The file, as DXF 2013 and text. What no block can be placed as, because it
// would be skewed, gets a block of its own with the skew in its shapes; what
// no size in some direction is left out.
//
// Empty when it would be more than the reader takes (ReadOptions), or more than
// five million triangles to store: a stretched group around many turned things
// needs each of them anew. `written` says why, and else what is in the file.
struct Written
{
    QString error;
    Vec3 size;                  // of the box around everything
    qint64 parts = 0;           // as the reader finds them: every place of a block
    qint64 triangles = 0;
};
QByteArray writeDxf(const OutModel &model, Written *written = nullptr);

// What a name of a block or a layer becomes: characters a CAD program does not
// allow there are an underscore.
QString allowedName(const QString &name);

} // namespace Clayground::Cad
