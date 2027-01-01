// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "cadscene.h"

#include "cadwriter.h"

#include <dxfreader.h>

#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMatrix4x4>
#include <QMetaObject>
#include <QMetaProperty>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlFile>
#include <QQmlListReference>
#include <QQuaternion>
#include <QUrl>
#include <QVariant>
#include <QVector3D>
#include <QtQuick3D/qquick3dgeometry.h>
#include <QtQuick3D/qquick3dinstancing.h>
#include <QtQuick3D/qquick3dobject.h>
#include <QtQuick3DUtils/private/qssgmesh_p.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <optional>

namespace Clayground::Cad {

namespace {

// The height of a capital letter, which is how a CAD program measures a text,
// in that of its font
constexpr double kCapital = 0.7;
// More than a reader of CAD files takes, and each is a place in the file
constexpr int kMostInstances = 1000000;
constexpr int kMostLabels = 10000;
// Colours that run into each other would make a mesh of every triangle
constexpr int kMostColors = 250;

// A 32-bit number as it was written: 0.1 and not 0.100000001
double exact(float v)
{
    return QByteArray::number(double(v), 'g', 7).toDouble();
}

Affine affine(const QMatrix4x4 &m)
{
    Affine a;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c)
            a.m[r][c] = double(m(r, c));
    return a;
}

Affine transformOf(const QVector3D &position, const QQuaternion &rotation, const QVector3D &scale,
                   const QVector3D &pivot)
{
    Affine a;
    double w = double(rotation.scalar()), x = double(rotation.x()), y = double(rotation.y()),
           z = double(rotation.z());
    const double l = std::sqrt(w * w + x * x + y * y + z * z);
    if (l > 0) {
        w /= l;
        x /= l;
        y /= l;
        z /= l;
    }
    const double r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
                            {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
                            {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
    for (int i = 0; i < 3; ++i) {
        a.m[i][3] = exact(position[i]);
        for (int k = 0; k < 3; ++k) {
            a.m[i][k] = r[i][k] * exact(scale[k]);
            a.m[i][3] -= a.m[i][k] * exact(pivot[k]);
        }
    }
    return a;
}

Affine transformOf(QObject *node)
{
    return transformOf(node->property("position").value<QVector3D>(),
                       node->property("rotation").value<QQuaternion>(),
                       node->property("scale").value<QVector3D>(),
                       node->property("pivot").value<QVector3D>());
}

double linearOf(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double shownAs(double c)
{
    return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055;
}

Rgb rgbOf(const QColor &c) { return rgb(c.red(), c.green(), c.blue()); }

// "Box3D" for a type that QML files made, however it is used: Box3D_QMLTYPE_12,
// and that one with properties added to it. Empty for a type of Qt.
QString typeMadeInQml(const QObject *object)
{
    for (const QMetaObject *m = object->metaObject(); m; m = m->superClass()) {
        const QString name = QString::fromLatin1(m->className());
        if (const qsizetype at = name.indexOf(QLatin1String("_QMLTYPE_")); at > 0)
            return name.left(at);
    }
    return {};
}

// Whether it is this type of QML or one made of it
bool isMade(const QObject *object, const char *type)
{
    const QString start = QLatin1String(type) + QLatin1String("_QMLTYPE_");
    for (const QMetaObject *m = object->metaObject(); m; m = m->superClass())
        if (QString::fromLatin1(m->className()).startsWith(start))
            return true;
    return false;
}

QString typeOf(const QObject *object)
{
    const QString made = typeMadeInQml(object);
    if (!made.isEmpty())
        return made;
    QString name = QString::fromLatin1(object->metaObject()->className());
    if (const qsizetype at = name.indexOf(QLatin1String("_QML_")); at > 0)
        name.truncate(at);
    if (name.startsWith(QLatin1String("QQuick3D")))
        name.remove(0, 8);
    return name;
}

// --- The shape of a Model ---------------------------------------------------

// Triangles, or lines, with what belongs to each material
struct Shape3d
{
    struct Piece { qsizetype first = 0, count = 0; };

    std::vector<QVector3D> positions;
    std::vector<QVector4D> colors;      // empty without
    std::vector<quint32> indices;
    std::vector<Piece> pieces;          // of the indices
    bool lines = false;
};

template<typename T>
T read(const QByteArray &from, qsizetype at)
{
    T v;
    std::memcpy(&v, from.constData() + at, sizeof v);
    return v;
}

// Corners from a buffer that holds one every `stride` bytes. False when it is too
// short for what it says of itself.
bool readCorners(const QByteArray &data, qsizetype stride, qsizetype position, qsizetype color,
                 Shape3d &out)
{
    if (stride < position + 12 || position < 0 || (color >= 0 && stride < color + 16))
        return false;
    const qsizetype count = data.size() / stride;
    out.positions.reserve(size_t(count));
    for (qsizetype i = 0; i < count; ++i) {
        const qsizetype at = i * stride + position;
        out.positions.push_back({read<float>(data, at), read<float>(data, at + 4), read<float>(data, at + 8)});
        if (color >= 0) {
            const qsizetype c = i * stride + color;
            out.colors.push_back({read<float>(data, c), read<float>(data, c + 4),
                                  read<float>(data, c + 8), read<float>(data, c + 12)});
        }
    }
    return true;
}

void readIndices(const QByteArray &data, bool brief, Shape3d &out)
{
    const qsizetype size = brief ? 2 : 4;
    if (data.isEmpty()) {
        for (size_t i = 0; i < out.positions.size(); ++i)
            out.indices.push_back(quint32(i));
        return;
    }
    for (qsizetype at = 0; at + size <= data.size(); at += size)
        out.indices.push_back(brief ? read<quint16>(data, at) : read<quint32>(data, at));
}

// A strip or a fan as triangles of their own, a strip of lines as lines
void unroll(Shape3d &shape, QQuick3DGeometry::PrimitiveType type)
{
    using Type = QQuick3DGeometry::PrimitiveType;
    if (type == Type::Triangles || type == Type::Lines)
        return;
    std::vector<quint32> out;
    for (Shape3d::Piece &piece : shape.pieces) {
        const qsizetype first = qsizetype(out.size());
        const quint32 *in = shape.indices.data() + piece.first;
        if (type == Type::LineStrip) {
            for (qsizetype i = 0; i + 1 < piece.count; ++i)
                out.insert(out.end(), {in[i], in[i + 1]});
        } else if (type == Type::TriangleStrip) {
            for (qsizetype i = 0; i + 2 < piece.count; ++i)
                out.insert(out.end(), {in[i], in[i + 1 + i % 2], in[i + 2 - i % 2]});
        } else {
            for (qsizetype i = 1; i + 1 < piece.count; ++i)
                out.insert(out.end(), {in[0], in[i], in[i + 1]});
        }
        piece = {first, qsizetype(out.size()) - first};
    }
    shape.indices = std::move(out);
}

// The pieces that lie within the indices there are
void clampPieces(Shape3d &shape)
{
    const qsizetype all = qsizetype(shape.indices.size());
    if (shape.pieces.empty())
        shape.pieces.push_back({0, all});
    for (Shape3d::Piece &p : shape.pieces) {
        p.first = std::clamp(p.first, qsizetype(0), all);
        p.count = std::clamp(p.count, qsizetype(0), all - p.first);
    }
}

std::optional<Shape3d> shapeOf(const QQuick3DGeometry *geometry)
{
    using Attribute = QQuick3DGeometry::Attribute;
    using Type = QQuick3DGeometry::PrimitiveType;
    if (geometry->primitiveType() == Type::Points)
        return std::nullopt;
    Shape3d shape;
    int position = -1, color = -1;
    bool brief = false;
    for (int i = 0; i < geometry->attributeCount(); ++i) {
        const Attribute a = geometry->attribute(i);
        if (a.semantic == Attribute::IndexSemantic)
            brief = a.componentType == Attribute::U16Type;
        else if (a.semantic == Attribute::PositionSemantic && a.componentType == Attribute::F32Type)
            position = a.offset;
        else if (a.semantic == Attribute::ColorSemantic && a.componentType == Attribute::F32Type)
            color = a.offset;
    }
    if (!readCorners(geometry->vertexData(), geometry->stride(), position, color, shape))
        return std::nullopt;
    readIndices(geometry->indexData(), brief, shape);
    for (int i = 0; i < geometry->subsetCount(); ++i)
        shape.pieces.push_back({geometry->subsetOffset(i), geometry->subsetCount(i)});
    clampPieces(shape);
    shape.lines = geometry->primitiveType() == Type::Lines || geometry->primitiveType() == Type::LineStrip;
    unroll(shape, geometry->primitiveType());
    return shape;
}

// A file made by Qt's asset importer, or one of Qt's own shapes: "#Cube"
std::optional<Shape3d> shapeOf(const QUrl &source)
{
    const QString text = source.toString();
    QString path;
    quint32 id = 0;
    if (text.startsWith(QLatin1Char('#'))) {
        path = QStringLiteral(":/res//primitives/%1.mesh").arg(text.mid(1));
    } else {
        // model.mesh#2 is the second one in it
        id = source.fragment().toUInt();
        path = QQmlFile::urlToLocalFileOrQrc(source.adjusted(QUrl::RemoveFragment));
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QSSGMesh::Mesh mesh = QSSGMesh::Mesh::loadMesh(&file, id);
    if (!mesh.isValid() || mesh.drawMode() != QSSGMesh::Mesh::DrawMode::Triangles)
        return std::nullopt;
    const auto corners = mesh.vertexBuffer();
    qsizetype position = -1;
    for (const auto &entry : corners.entries)
        if (entry.name == "attr_pos" && entry.componentCount == 3
            && entry.componentType == QSSGMesh::Mesh::ComponentType::Float32)
            position = entry.offset;
    Shape3d shape;
    if (!readCorners(corners.data, corners.stride, position, -1, shape))
        return std::nullopt;
    const auto indices = mesh.indexBuffer();
    readIndices(indices.data, indices.componentType == QSSGMesh::Mesh::ComponentType::UnsignedInt16, shape);
    for (const auto &subset : mesh.subsets())
        shape.pieces.push_back({qsizetype(subset.offset), qsizetype(subset.count)});
    clampPieces(shape);
    return shape;
}

// --- The scene --------------------------------------------------------------

// A part before it is known what it is placed in
struct ScenePart
{
    QString name;
    bool named = false;         // by whoever built the scene, not by its type
    int layer = -1;             // -1 when none was chosen
    OutContent content;
    // Where it is a block already, as one of many: nothing is in content then
    int block = -1;
    OutStyle style;
    Affine place;
    // A CAD file: its colours are left as they are. Without a name of its own
    // it is no part, and its parts stand where the scene's do.
    bool file = false;
    bool loose = false;
};

class Collector
{
public:
    Collector(OutModel &model, const SceneOptions &options, QList<NotWritten> &left)
        : model_(model), options_(options), left_(left)
    {
        const double unit = metersPerUnit(model.unitCode);
        scale_ = options.metersPerWorldUnit / (unit > 0 ? unit : 1);
        // The scene has Y up, a CAD file Z
        up_.m[1][1] = 0;
        up_.m[1][2] = -scale_;
        up_.m[2][1] = scale_;
        up_.m[2][2] = 0;
        up_.m[0][0] = scale_;
        down_.m[1][1] = 0;
        down_.m[1][2] = 1 / scale_;
        down_.m[2][1] = -1 / scale_;
        down_.m[2][2] = 0;
        down_.m[0][0] = 1 / scale_;
        if (options.textHeight > 0)
            model.textHeight = options.textHeight * scale_;
        defaultLayer_ = model.layer(options.layer);
    }

    void run(QObject *node)
    {
        engine_ = options_.engine;
        // Where what it lies in stands: a part of a scene is written where it is
        Affine outer;
        if (auto *parent = qobject_cast<QQuick3DObject *>(node->property("parent").value<QObject *>()))
            outer = affine(parent->property("sceneTransform").value<QMatrix4x4>());
        std::vector<ScenePart> parts;
        collect(node, turned(outer), -1, true, parts);
        for (ScenePart &part : parts)
            insert(model_.content, std::move(part), defaultLayer_);
    }

private:
    // The same move in the axes and the unit of the file
    Affine turned(const Affine &a) const { return up_ * a * down_; }

    void leave(QObject *node, const QString &why) { leave(nameOf(node), typeOf(node), why); }
    void leave(const QString &name, const QString &type, const QString &why, int count = 1)
    {
        const QString key = name + QChar(0) + type + QChar(0) + why;
        if (const auto known = leftIndex_.constFind(key); known != leftIndex_.cend()) {
            left_[known.value()].count += count;
            return;
        }
        leftIndex_.insert(key, left_.size());
        left_.append({name, type, why, count});
    }

    static QString nameOf(QObject *node)
    {
        if (const QString name = node->objectName().trimmed(); !name.isEmpty())
            return name;
        const QString type = typeMadeInQml(node);
        if (!type.isEmpty())
            return type;
        // A plain Model goes by its shape: "#Cube" or "meshes/pump.mesh"
        const QUrl source = node->property("source").toUrl();
        if (const QString text = source.toString(); text.startsWith(QLatin1Char('#')))
            return text.mid(1);
        if (const QString file = QFileInfo(source.path()).completeBaseName(); !file.isEmpty())
            return file;
        return typeOf(node);
    }

    // What stands below `node` and is drawn, each thing of its own as a part.
    // `place` leads from what `node` lies in to where the parts are put.
    void collect(QObject *node, const Affine &place, int layer, bool asked, std::vector<ScenePart> &into)
    {
        if (!node->inherits("QQuick3DNode"))
            return;
        // Somebody else's, as the people of a session
        if (const auto *of = qmlEngine(node); of && engine_ && of != engine_)
            return;
        if (!asked && (!node->property("visible").toBool() || node->property("opacity").toFloat() <= 0))
            return;
        // What hangs on a camera or a headset goes along with who looks, and is no
        // part of what is looked at
        for (const QMetaObject *m = node->metaObject(); m; m = m->superClass())
            if (!std::strncmp(m->className(), "QQuick3DXr", 10) || !std::strcmp(m->className(), "QQuick3DCamera"))
                return;
        if (node->inherits("QQuick3DParticleSystem")) {
            leave(node, QStringLiteral("particles are not written"));
            return;
        }
        if (node->inherits("QQuick3DItem2D")) {
            // By what it is in: what Qt wraps it into has no name
            auto *holder = node->property("parent").value<QObject *>();
            leave(nameOf(holder ? holder : node), QStringLiteral("Item"),
                  QStringLiteral("2D items are not written"));
            return;
        }

        if (const auto *chosen = qobject_cast<CadPart *>(qmlAttachedPropertiesObject<CadPart>(node, false));
            chosen && !chosen->layer().trimmed().isEmpty())
            layer = model_.layer(chosen->layer());

        const Affine here = place * turned(transformOf(node));
        ScenePart part;
        part.named = !node->objectName().trimmed().isEmpty();
        part.layer = layer;
        part.style.from = ColorFrom::Layer;
        part.place = here;

        std::vector<ScenePart> inside;
        Affine childrenAt;
        const char *whole = fill(node, place, part, inside, childrenAt);
        const bool isPart = part.named || !part.content.empty() || !inside.empty()
                            || !typeMadeInQml(node).isEmpty();
        // What is in a file without a name stands beside its parts
        const bool holds = isPart && !part.loose;
        const auto children = static_cast<QQuick3DObject *>(node)->childItems();
        for (QQuick3DObject *child : children)
            if (!whole || !isMadeOf(child, whole))
                collect(child, holds ? childrenAt : here, holds ? -1 : layer, false, holds ? inside : into);
        if (!isPart || (part.content.empty() && inside.empty()))
            return;
        if (!hasSize(here)) {
            leave(node, QStringLiteral("it has no size in one direction"));
            return;
        }
        part.name = nameOf(node);
        finish(std::move(part), std::move(inside), into);
    }

    static bool hasSize(const Affine &at)
    {
        const double size = at.determinant();
        return std::abs(size) > 0 && std::isfinite(size) && std::isfinite(at.m[0][3])
               && std::isfinite(at.m[1][3]) && std::isfinite(at.m[2][3]);
    }

    // Whether a child of a type of Clayground is what that is drawn with, and not
    // what somebody put into it: it comes from the file of the type
    static bool isMadeOf(QObject *child, const char *type)
    {
        const auto *context = qmlContext(child);
        // What Qt wraps a 2D item into comes from no file. Two of them draw with one.
        if (!context && child->inherits("QQuick3DItem2D"))
            return !std::strcmp(type, "Label3D") || !std::strcmp(type, "PathLabel3D");
        return !context || context->baseUrl().fileName() == QLatin1String(type) + QLatin1String(".qml");
    }

    // One colour for all of it belongs to the place, so that the same thing in
    // another colour is the same block
    static void nameColor(ScenePart &part)
    {
        std::vector<OutStyle *> styles;
        for (OutMesh &m : part.content.meshes)
            styles.push_back(&m.style);
        for (OutLine &l : part.content.lines)
            styles.push_back(&l.style);
        for (OutText &t : part.content.texts)
            styles.push_back(&t.style);
        for (OutStyle *s : styles)
            if (s->from == ColorFrom::Own) {
                part.style.color = s->color;
                part.style.from = ColorFrom::Own;
                break;
            }
        if (part.style.from != ColorFrom::Own)
            return;
        for (OutStyle *s : styles)
            if (s->from == ColorFrom::Own && s->color == part.style.color)
                s->from = ColorFrom::Block;
    }

    void finish(ScenePart &&part, std::vector<ScenePart> &&inside, std::vector<ScenePart> &into)
    {
        if (!part.file)
            nameColor(part);
        // A thing that is nothing but a wrapper of one without a name is that
        // one: Line3D has a MultiLine3D in it, and that a LineBatch3D
        if (part.content.empty() && inside.size() == 1 && !inside.front().named) {
            ScenePart &only = inside.front();
            part.content = mapped(only.content, only.place);
            part.style = only.style;
            if (only.layer >= 0)
                part.layer = only.layer;
        } else {
            for (ScenePart &p : inside)
                insert(part.content, std::move(p), 0);
        }
        into.push_back(std::move(part));
    }

    void insert(OutContent &into, ScenePart &&part, int layer)
    {
        if (part.loose) {
            OutContent own = mapped(part.content, part.place);
            std::move(own.meshes.begin(), own.meshes.end(), std::back_inserter(into.meshes));
            std::move(own.lines.begin(), own.lines.end(), std::back_inserter(into.lines));
            std::move(own.texts.begin(), own.texts.end(), std::back_inserter(into.texts));
            std::move(own.inserts.begin(), own.inserts.end(), std::back_inserter(into.inserts));
            return;
        }
        OutInsert i;
        i.style = part.style;
        i.style.layer = part.layer >= 0 ? part.layer : layer;
        i.place = part.place;
        i.block = part.block >= 0 ? part.block : model_.addBlock(part.name, std::move(part.content));
        into.inserts.push_back(std::move(i));
    }

    // --- What is drawn of one object ---

    // The type of Clayground it is, when that is all there is of it, and what it
    // is drawn with is not looked at
    const char *fill(QObject *node, const Affine &place, ScenePart &part, std::vector<ScenePart> &inside,
              Affine &childrenAt)
    {
        if (isMade(node, "CadView3D")) {
            fillFile(node, part);
            return "CadView3D";
        }
        if (isMade(node, "LineBatch3D")) {
            fillLines(node, node->property("lines").toList(), part);
            return "LineBatch3D";
        }
        if (isMade(node, "BoxLine3D")) {
            QVariantMap line;
            line[QStringLiteral("points")] = node->property("positions");
            line[QStringLiteral("color")] = node->property("color");
            line[QStringLiteral("width")] = 1;
            fillLines(node, {line}, part);
            return "BoxLine3D";
        }
        if (isMade(node, "LabelBatch3D")) {
            fillLabels(node, part);
            return "LabelBatch3D";
        }
        if (isMade(node, "Label3D")) {
            fillLabel(node, part);
            return "Label3D";
        }
        if (isMade(node, "PathLabel3D")) {
            fillPathLabel(node, part);
            return "PathLabel3D";
        }
        if (node->inherits("QQuick3DModel"))
            fillModel(node, place, part, inside, childrenAt);
        return nullptr;
    }

    Vec3 point(const QVector3D &p) const
    {
        return up_.map({double(p.x()), double(p.y()), double(p.z())});
    }
    Vec3 exactPoint(const QVector3D &p) const { return up_.map({exact(p.x()), exact(p.y()), exact(p.z())}); }

    static std::vector<QVector3D> pointsOf(const QVariant &value)
    {
        std::vector<QVector3D> out;
        if (value.canConvert<QList<QVector3D>>()
            && value.metaType() == QMetaType::fromType<QList<QVector3D>>()) {
            const auto list = value.value<QList<QVector3D>>();
            return {list.begin(), list.end()};
        }
        const auto list = value.toList();
        for (const QVariant &p : list)
            out.push_back(p.value<QVector3D>());
        return out;
    }

    void fillLines(QObject *node, const QVariantList &lines, ScenePart &part)
    {
        for (const QVariant &entry : lines) {
            const QVariantMap line = entry.toMap();
            const QColor color = line.value(QStringLiteral("color")).value<QColor>();
            // A connector without an end has no width
            if (line.value(QStringLiteral("width")).toDouble() <= 0 || color.alpha() == 0)
                continue;
            OutLine out;
            out.style.color = rgbOf(color);
            const auto points = pointsOf(line.value(QStringLiteral("points")));
            for (const QVector3D &p : points) {
                const Vec3 q = exactPoint(p);
                out.points.insert(out.points.end(), {q.x, q.y, q.z});
            }
            out.closed = points.size() > 3 && points.front() == points.back();
            if (!finite(out.points))
                leave(node, QStringLiteral("a line of it has a point that is no number"));
            else if (points.size() > 1)
                part.content.lines.push_back(std::move(out));
        }
    }

    static bool finite(const std::vector<double> &v)
    {
        return std::all_of(v.begin(), v.end(), [](double d) { return std::isfinite(d); });
    }

    // Labels lie on the ground, to be read from above: most turn to whoever
    // looks at them, which nothing does in a CAD file
    OutText *addText(QObject *node, ScenePart &part, const QString &text, const QVector3D &at,
                     const QColor &color, double height)
    {
        if (text.trimmed().isEmpty())
            return nullptr;
        if (!std::isfinite(at.x()) || !std::isfinite(at.y()) || !std::isfinite(at.z())
            || !std::isfinite(height)) {
            leave(node, QStringLiteral("a label of it has a place or a size that is no number"));
            return nullptr;
        }
        OutText out;
        out.text = text;
        out.at = exactPoint(at);
        out.height = height * scale_;
        out.style.color = rgbOf(color);
        part.content.texts.push_back(std::move(out));
        return &part.content.texts.back();
    }

    void fillLabels(QObject *node, ScenePart &part)
    {
        const bool inWorld = node->property("sizeMode").toInt() == 1;
        const auto labels = node->property("labels").toList();
        // Those that setCurvedLabels() was given, letter by letter
        if (labels.isEmpty() && node->property("glyphCount").toInt() > 0)
            leave(node, QStringLiteral("labels whose letters follow a curve are not written"));
        for (const QVariant &entry : labels) {
            const QVariantMap l = entry.toMap();
            if (l.value(QStringLiteral("opacity"), 1).toDouble() <= 0)
                continue;
            addText(node, part, l.value(QStringLiteral("text")).toString(),
                    l.value(QStringLiteral("position")).value<QVector3D>(),
                    l.value(QStringLiteral("color")).value<QColor>(),
                    inWorld ? l.value(QStringLiteral("size")).toDouble() * kCapital : 0);
        }
    }

    // Of a plate that is `height` high, with its text and room around it
    static double onPlate(double height, const QObject *style)
    {
        const double font = style ? style->property("fontSize").toDouble() : 0;
        const double around = style ? style->property("paddingV").toDouble() * 2 : 0;
        return font > 0 ? height * kCapital * font / (1.2 * font + around) : height / 2;
    }

    void fillLabel(QObject *node, ScenePart &part)
    {
        const auto *style = node->property("labelStyle").value<QObject *>();
        addText(node, part, node->property("text").toString(), {},
                style ? style->property("textColor").value<QColor>() : QColor(Qt::white),
                node->property("sizeMode").toInt() == 1
                    ? onPlate(node->property("worldHeight").toDouble(), style) : 0);
    }

    // A text that follows a line, at the places where its middle is
    void fillPathLabel(QObject *node, ScenePart &part)
    {
        auto *lines = node->property("lines").value<QObject *>();
        const QString text = node->property("text").toString().trimmed();
        if (!lines || text.isEmpty())
            return;
        const QVariant line = node->property("lineId");
        QVariant total;
        QMetaObject::invokeMethod(lines, "pathLength", Q_RETURN_ARG(QVariant, total), Q_ARG(QVariant, line));
        const double length = total.toDouble(), step = node->property("repeatEvery").toDouble();
        if (!(length > 0))
            return;
        const auto at = [&](double d) {
            QVariant p;
            QMetaObject::invokeMethod(lines, "positionAt", Q_RETURN_ARG(QVariant, p), Q_ARG(QVariant, line),
                                      Q_ARG(QVariant, qBound(0.0, d, length)));
            return p.value<QVector3D>();
        };
        const auto *style = node->property("labelStyle").value<QObject *>();
        const QVector2D reading = node->property("readingDirection").value<QVector2D>();
        const float above = node->property("groundOffset").toFloat();
        double d = node->property("at").toDouble();
        if (d < 0)
            d = step > 0 ? std::min(step, length) / 2 : length / 2;
        do {
            QVector3D along = at(d + length / 100) - at(d - length / 100);
            if (QVector2D::dotProduct({along.x(), along.z()}, reading) < 0)
                along = -along;
            QVector3D middle = at(d);
            middle.setY(above);
            OutText *out = addText(node, part, text, middle,
                    style ? style->property("textColor").value<QColor>() : QColor(Qt::white),
                    onPlate(node->property("worldHeight").toDouble(), style));
            if (!out)
                return;
            const Vec3 right = point({along.x(), 0, along.z()});
            if (right.x != 0 || right.y != 0) {
                out->right = right;
                out->up = {-right.y, right.x, 0};
            }
            d += step;
            if (part.content.texts.size() >= kMostLabels && step > 0 && d <= length) {
                leave(node, QStringLiteral("its text is there more than %1 times: the rest is not written")
                                .arg(kMostLabels));
                return;
            }
        } while (step > 0 && d <= length);
    }

    // --- A Model ---

    struct Paint
    {
        QColor color;
        bool byCorner = false;      // by the colours of the mesh, if it has any
        bool linear = true;         // in which those are, and times the colour
        bool known = true;
    };

    // Of a material with a shader of its own: the first its author gave it, which
    // may be called anything. Not that of the edges some of them draw.
    static QColor declaredColor(const QObject *material)
    {
        const QMetaObject *meta = material->metaObject(), *qt = meta;
        while (qt && std::strcmp(qt->className(), "QQuick3DCustomMaterial"))
            qt = qt->superClass();
        for (int i = qt ? qt->propertyCount() : 0; i < meta->propertyCount(); ++i) {
            const QMetaProperty property = meta->property(i);
            if (property.typeId() == QMetaType::QColor && !QByteArray(property.name()).startsWith("edge"))
                return property.read(material).value<QColor>();
        }
        return {};
    }

    // Of its materials the one for a piece; without any nothing is drawn
    static std::vector<Paint> paintsOf(QObject *node)
    {
        std::vector<Paint> out;
        const QQmlListReference materials(node, "materials");
        for (qsizetype i = 0; i < materials.size(); ++i) {
            QObject *m = materials.at(i);
            if (!m)
                continue;
            Paint p;
            // PrincipledMaterial and Clayground's own, SpecularGlossy, Default
            for (const char *name : {"baseColor", "albedoColor", "diffuseColor"})
                if (const QVariant c = m->property(name); !p.color.isValid() && c.canConvert<QColor>())
                    p.color = c.value<QColor>();
            const bool own = m->inherits("QQuick3DCustomMaterial");
            p.byCorner = own ? !p.color.isValid() : m->property("vertexColorsEnabled").toBool();
            p.linear = !own;
            if (const QVariant o = m->property("opacity"); o.isValid() && o.toDouble() <= 0)
                p.color = QColor(0, 0, 0, 0);
            if (!p.color.isValid() && own)
                p.color = declaredColor(m);
            if (!p.color.isValid())
                p.color = node->property("color").value<QColor>();
            p.known = p.color.isValid();
            if (!p.known)
                p.color = QColor(Qt::white);
            out.push_back(p);
        }
        return out;
    }

    static Rgb cornerColor(const Paint &paint, const QVector4D &c)
    {
        const float own[3] = {paint.color.redF(), paint.color.greenF(), paint.color.blueF()};
        int out[3];
        for (int i = 0; i < 3; ++i) {
            const double v = qBound(0.0, double(c[i]), 1.0);
            const double shown = paint.linear ? shownAs(v * linearOf(double(own[i]))) : v;
            out[i] = int(std::lround(shown * 255));
        }
        return rgb(out[0], out[1], out[2]);
    }

    void fillModel(QObject *node, const Affine &place, ScenePart &part, std::vector<ScenePart> &inside,
                   Affine &childrenAt)
    {
        const auto paints = paintsOf(node);
        if (paints.empty())
            return;
        if (std::all_of(paints.begin(), paints.end(), [](const Paint &p) { return p.color.alpha() == 0; }))
            return;
        auto *geometry = qobject_cast<QQuick3DGeometry *>(node->property("geometry").value<QObject *>());
        QUrl source = node->property("source").toUrl();
        // A wrapper of its children, as LineBatch3D is one
        if (!geometry && source.isEmpty())
            return;
        if (!geometry && !source.toString().startsWith(QLatin1Char('#')))
            if (const auto *context = qmlContext(node))
                source = context->resolvedUrl(source);

        // A limb makes its mesh when a picture is drawn
        if (geometry && geometry->metaObject()->indexOfMethod("buildNow()") >= 0)
            QMetaObject::invokeMethod(geometry, "buildNow");
        const auto shape = geometry ? shapeOf(geometry) : shapeOf(source);
        if (!shape) {
            leave(node, geometry ? QStringLiteral("its geometry has no triangles or lines")
                                 : QStringLiteral("its mesh cannot be read"));
            return;
        }
        if (shape->indices.empty()) {
            leave(node, QStringLiteral("it has no shape yet"));
            return;
        }
        if (node->property("skeleton").value<QObject *>() || node->property("skin").value<QObject *>()
            || QQmlListReference(node, "morphTargets").size() > 0)
            leave(node, QStringLiteral("it is written as its mesh is stored, without its bones and morph targets"));

        auto *instances = qobject_cast<QQuick3DInstancing *>(node->property("instancing").value<QObject *>());
        if (shape->colors.empty() && !instances
            && std::any_of(paints.begin(), paints.end(), [](const Paint &p) { return !p.known; }))
            leave(node, QStringLiteral("its material does not say which colour it has: it is written white"));

        OutContent content;
        int bad = 0;
        for (size_t i = 0; i < shape->pieces.size(); ++i)
            bad += addPiece(*shape, shape->pieces[i], paints[std::min(i, paints.size() - 1)], content);
        if (bad > 0)
            leave(node, QStringLiteral("triangles or lines of it have a corner that is no number, or not there"));
        if (content.empty()) {
            leave(node, QStringLiteral("its geometry has no triangles or lines"));
            return;
        }
        if (!instances) {
            part.content = std::move(content);
            return;
        }
        childrenAt = fillInstances(node, instances, place, std::move(content), part, inside);
    }

    // Returns how many triangles or lines of it have no place
    int addPiece(const Shape3d &shape, const Shape3d::Piece &piece, const Paint &paint, OutContent &into)
    {
        int bad = 0;
        const size_t count = shape.positions.size();
        const size_t corners = shape.lines ? 2 : 3;
        const bool byCorner = paint.byCorner && !shape.colors.empty();
        std::vector<std::pair<Rgb, std::array<quint32, 3>>> faces;
        for (qsizetype i = piece.first; i + qsizetype(corners) <= piece.first + piece.count;
             i += qsizetype(corners)) {
            std::array<quint32, 3> f{};
            bool good = true;
            for (size_t k = 0; k < corners; ++k) {
                f[k] = shape.indices[size_t(i) + k];
                good = good && f[k] < count;
                if (good) {
                    const QVector3D &p = shape.positions[f[k]];
                    good = std::isfinite(p.x()) && std::isfinite(p.y()) && std::isfinite(p.z());
                }
            }
            if (!good) {
                ++bad;
                continue;
            }
            if (byCorner && shape.colors[f[0]].w() <= 0)
                continue;
            faces.push_back({byCorner ? cornerColor(paint, shape.colors[f[0]]) : rgbOf(paint.color), f});
        }
        // Colours that run into each other are written in steps
        QHash<Rgb, size_t> colors;
        for (int bits = 8; bits > 0; --bits) {
            const Rgb step = Rgb(0xff & (0xff << (8 - bits)));
            const Rgb mask = 0xff000000 | (step << 16) | (step << 8) | step;
            colors.clear();
            for (auto &[color, face] : faces) {
                if (bits < 8)
                    color &= mask;
                if (!colors.contains(color))
                    colors.insert(color, size_t(colors.size()));
            }
            if (colors.size() <= kMostColors)
                break;
        }
        if (shape.lines) {
            for (const auto &[color, f] : faces) {
                const Vec3 a = point(shape.positions[f[0]]), b = point(shape.positions[f[1]]);
                into.lines.push_back({{0, color, ColorFrom::Own}, {a.x, a.y, a.z, b.x, b.y, b.z}, false});
            }
            return bad;
        }
        const size_t first = into.meshes.size();
        into.meshes.resize(first + size_t(colors.size()));
        for (const auto &[color, f] : faces) {
            OutMesh &mesh = into.meshes[first + colors.value(color)];
            mesh.style.color = color;
            for (const quint32 i : f) {
                const Vec3 p = point(shape.positions[i]);
                mesh.indices.push_back(quint32(mesh.positions.size() / 3));
                mesh.positions.insert(mesh.positions.end(), {p.x, p.y, p.z});
            }
        }
        return bad;
    }

    // One shape in many places, each of which is a part in this one. They stand
    // in the axes of what the model lies in, or of its instanceRoot; the
    // model's own move comes before, and is what this returns.
    Affine fillInstances(QObject *node, QQuick3DInstancing *instances, const Affine &place,
                       OutContent &&content, ScenePart &part, std::vector<ScenePart> &inside)
    {
        Affine before = turned(transformOf(node));
        part.place = place;
        if (auto *root = node->property("instanceRoot").value<QObject *>(); root && root != node) {
            const QMatrix4x4 from = root->property("sceneTransform").value<QMatrix4x4>();
            before = turned(affine(from.inverted() * node->property("sceneTransform").value<QMatrix4x4>()));
            QMatrix4x4 outer;
            if (auto *parent = node->property("parent").value<QObject *>())
                outer = parent->property("sceneTransform").value<QMatrix4x4>();
            part.place = place * turned(affine(outer.inverted() * from));
        }
        using Entry = QQuick3DInstancing::InstanceTableEntry;
        int count = 0;
        const QByteArray table = instances->instanceBuffer(&count);
        count = int(std::min(qsizetype(count), table.size() / qsizetype(sizeof(Entry))));
        if (const int most = instances->instanceCountOverride(); most >= 0)
            count = std::min(count, most);
        if (count > kMostInstances) {
            leave(node, QStringLiteral("it has more than %1 instances").arg(kMostInstances));
            return before;
        }
        ScenePart one;
        one.name = QStringLiteral("%1 element").arg(nameOf(node));
        one.named = true;
        one.content = std::move(content);
        one.style.from = ColorFrom::Layer;
        nameColor(one);
        const QColor own = one.style.from == ColorFrom::Own ? QColor::fromRgb(one.style.color) : QColor();
        // Once, and not with every instance
        one.block = model_.addBlock(one.name, std::move(one.content));
        one.content = {};
        inside.reserve(inside.size() + size_t(count));
        int flat = 0;
        for (int i = 0; i < count; ++i) {
            const Entry entry = read<Entry>(table, qsizetype(i) * qsizetype(sizeof(Entry)));
            // Of light, as Qt draws it, and not as it was named
            const QColor c = entry.getColor();
            const auto shown = [](float v) { return shownAs(qBound(0.0, double(v), 1.0)); };
            if (c.alpha() == 0)
                continue;
            ScenePart p = one;
            Affine at;
            const QVector4D rows[3] = {entry.row0, entry.row1, entry.row2};
            for (int k = 0; k < 3; ++k)
                for (int n = 0; n < 4; ++n)
                    at.m[k][n] = exact(rows[k][n]);
            p.place = turned(at) * before;
            if (!hasSize(p.place)) {
                ++flat;
                continue;
            }
            if (own.isValid())
                p.style.color = rgb(int(std::lround(own.red() * shown(c.redF()))),
                                    int(std::lround(own.green() * shown(c.greenF()))),
                                    int(std::lround(own.blue() * shown(c.blueF()))));
            inside.push_back(std::move(p));
        }
        if (flat > 0)
            leave(nameOf(node), typeOf(node), QStringLiteral("instances without a size in one direction"), flat);
        return before;
    }

    // --- A CAD file that is shown ---

    // From the parts it was read into and not from the meshes of the view. Where
    // it stands follows from what CadView3D promises: the middle of the file
    // above its own zero point, and the lowest of it at a height of 0.
    void fillFile(QObject *view, ScenePart &part)
    {
        part.file = true;
        part.loose = !part.named && part.layer < 0;
        auto *file = view->property("file").value<QObject *>();
        auto *source = qobject_cast<DrawingSource *>(file);
        if (!source)
            return;
        const QString name = QFileInfo(file->property("source").toUrl().path()).fileName();
        const Drawing &drawing = source->drawing();
        if (drawing.placed.empty() && drawing.parts.empty()) {
            leave(name, QStringLiteral("CadFile"), QStringLiteral("nothing of it has been read"));
            return;
        }
        const double unit = view->property("fileUnitsPerWorldUnit").toDouble();
        if (!(unit > 0)) {
            leave(name, QStringLiteral("CadFile"), QStringLiteral("its view has no scale"));
            return;
        }
        const bool yUp = view->property("upAxis").toInt() == 1;
        const Vec3 size{drawing.extentsMax.x - drawing.extentsMin.x, drawing.extentsMax.y - drawing.extentsMin.y,
                        drawing.extentsMax.z - drawing.extentsMin.z};
        const double scale = scale_ / unit;
        Affine at;
        if (yUp) {
            at.m[1][1] = at.m[2][2] = 0;
            at.m[1][2] = -1;
            at.m[2][1] = 1;
        }
        at.m[2][3] = (yUp ? size.y : size.z) / 2 * scale;
        addDrawing(model_, part.content, drawing, scale, at, [view](const Layer &layer) {
            QVariant shown;
            QMetaObject::invokeMethod(view, "layerVisible", Q_RETURN_ARG(QVariant, shown),
                                      Q_ARG(QVariant, layer.name));
            return shown.toBool();
        });
        for (const Part &p : drawing.parts) {
            if (p.complete())
                continue;
            QStringList what;
            for (auto it = p.missing.cbegin(); it != p.missing.cend(); ++it)
                what << QStringLiteral("%1 %2").arg(it.key()).arg(it.value());
            leave(p.name, QStringLiteral("part of %1").arg(name),
                  QStringLiteral("not read from the file: %1").arg(what.join(QStringLiteral(", "))));
        }
        if (!drawing.unknownEntities.isEmpty()) {
            QStringList what;
            for (auto it = drawing.unknownEntities.cbegin(); it != drawing.unknownEntities.cend(); ++it)
                what << QStringLiteral("%1 %2").arg(it.key()).arg(it.value());
            leave(name, QStringLiteral("CadFile"),
                  QStringLiteral("not read from the file: %1").arg(what.join(QStringLiteral(", "))));
        }
    }

    OutModel &model_;
    SceneOptions options_;
    QList<NotWritten> &left_;
    QHash<QString, qsizetype> leftIndex_;
    const QQmlEngine *engine_ = nullptr;
    double scale_ = 1;
    Affine up_, down_;
    int defaultLayer_ = 0;
};

} // namespace

double metersPerWorldUnit(QObject *node)
{
    auto *top = qobject_cast<QQuick3DObject *>(node);
    while (top && top->parentItem())
        top = top->parentItem();
    // What is further out first
    QList<QQuick3DObject *> all{top};
    for (qsizetype i = 0; top && i < all.size(); ++i) {
        bool isNumber = false;
        const double units = all[i]->property("unitsPerMeter").toDouble(&isNumber);
        if (isNumber && units > 1e-9 && units < 1e9)
            return 1 / units;
        all += all[i]->childItems();
    }
    return 1;
}

void addScene(OutModel &model, QObject *node, const SceneOptions &options, QList<NotWritten> &left)
{
    Collector(model, options, left).run(node);
}

} // namespace Clayground::Cad
