// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claythings.h"

#include <QCoreApplication>
#include <QDebug>
#include <QJSValue>
#include <QMatrix4x4>
#include <QMetaProperty>
#include <QPointF>
#include <QPointer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQmlListReference>
#include <QQuickItem>
#include <QSet>
#include <QVariant>
#include <algorithm>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <utility>

#ifdef CLAY_SCENE_QUICK3D
#include <QtQuick3D/qquick3dgeometry.h>
#endif

namespace ClayScene {
namespace {

// A scene is not endless, and neither is a question about it
constexpr int kMostNodes = 20000;

bool isPart(const QObject* node, const QQmlEngine* engine)
{
    const auto* of = qmlEngine(node);
    return (!of || of == engine) && node->property("visible").toBool();
}

// All below it, level by level. False from `visit` ends it.
void walkNodes(QObject* scene, const std::function<bool(QObject*)>& descend,
               const std::function<bool(QObject*)>& visit)
{
    QList<QObject*> nodes{scene};
    for (qsizetype i = 0; i < nodes.size() && i < kMostNodes; ++i) {
        const QQmlListReference children(nodes[i], "children");
        for (qsizetype c = 0; c < children.size(); ++c) {
            QObject* child = children.at(c);
            if (!child || !descend(child))
                continue;
            if (!visit(child))
                return;
            nodes << child;
        }
    }
}

bool canBeTold(const QString& name)
{
    if (name.isEmpty() || name.size() > kMostNameLetters || name != name.trimmed())
        return false;
    for (const QChar c : name)
        if (!c.isPrint() || c == u'[' || c == u']')
            return false;
    return true;
}

// Of a model, in its own coordinates. Low and high are the same before it was
// drawn once: it has no size then, but it is somewhere.
struct Bounds { QVector3D low, high; };
std::optional<Bounds> boundsOf(QObject* node)
{
    // One model that is drawn at many places says nothing about where
    if (node->property("instancing").value<QObject*>())
        return std::nullopt;
    const QVariant bounds = node->property("bounds");
    const QMetaObject* meta = bounds.metaType().metaObject();
    if (!meta || meta->indexOfProperty("minimum") < 0)
        return std::nullopt;
    const auto read = [&](const char* name) {
        return meta->property(meta->indexOfProperty(name)).readOnGadget(bounds.constData()).value<QVector3D>();
    };
    const QVector3D low = read("minimum"), high = read("maximum");
    if (!(high.x() >= low.x() && high.y() >= low.y() && high.z() >= low.z()))
        return Bounds();
    return Bounds{low, high};
}

// The nearest there was so far
struct Nearest
{
    QVector3D to;
    std::optional<QVector3D> at;
    float far = std::numeric_limits<float>::max();

    void take(const QVector3D& place)
    {
        const float here = (place - to).lengthSquared();
        if (here >= far)
            return;
        far = here;
        at = place;
    }
    // Of a triangle, by which of its corners, edges or its face is nearest
    void take(const QVector3D& a, const QVector3D& b, const QVector3D& c)
    {
        const QVector3D ab = b - a, ac = c - a, ap = to - a, bp = to - b, cp = to - c;
        const auto dot = [](const QVector3D& u, const QVector3D& v) { return QVector3D::dotProduct(u, v); };
        const float d1 = dot(ab, ap), d2 = dot(ac, ap), d3 = dot(ab, bp), d4 = dot(ac, bp), d5 = dot(ab, cp), d6 = dot(ac, cp);
        const float va = d3 * d6 - d5 * d4, vb = d5 * d2 - d1 * d6, vc = d1 * d4 - d3 * d2;
        if (d1 <= 0 && d2 <= 0)
            take(a);
        else if (d3 >= 0 && d4 <= d3)
            take(b);
        else if (d6 >= 0 && d5 <= d6)
            take(c);
        else if (vc <= 0 && d1 >= 0 && d3 <= 0)
            take(a + ab * (d1 / (d1 - d3)));
        else if (vb <= 0 && d2 >= 0 && d6 <= 0)
            take(a + ac * (d2 / (d2 - d6)));
        else if (va <= 0 && d4 >= d3 && d5 >= d6)
            take(b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6))));
        else if (va + vb + vc > 0)
            take(a + ab * (vb / (va + vb + vc)) + ac * (vc / (va + vb + vc)));
    }
};

// By the triangles of a geometry that was made in the scene, a ProceduralMesh for
// instance. False for a mesh from a file and for what is no triangles.
bool takeSurface(Nearest& nearest, QObject* node, const QMatrix4x4& transform)
{
#ifdef CLAY_SCENE_QUICK3D
    const auto* geometry = qobject_cast<QQuick3DGeometry*>(node->property("geometry").value<QObject*>());
    if (!geometry || geometry->primitiveType() != QQuick3DGeometry::PrimitiveType::Triangles)
        return false;
    using Attribute = QQuick3DGeometry::Attribute;
    int at = -1;
    auto kind = Attribute::U32Type;
    for (int i = 0; i < geometry->attributeCount(); ++i) {
        const auto attribute = geometry->attribute(i);
        if (attribute.semantic == Attribute::PositionSemantic && attribute.componentType == Attribute::F32Type)
            at = attribute.offset;
        else if (attribute.semantic == Attribute::IndexSemantic)
            kind = attribute.componentType;
    }
    const QByteArray corners = geometry->vertexData(), indexes = geometry->indexData();
    const qsizetype stride = geometry->stride();
    if (at < 0 || stride < at + 12)
        return false;
    const qsizetype count = corners.size() / stride;
    const qsizetype size = kind == Attribute::U16Type ? 2 : 4;
    const qsizetype all = indexes.isEmpty() ? count : indexes.size() / size;
    const auto corner = [&](qsizetype i) -> std::optional<QVector3D> {
        quint32 index = quint32(i);
        if (!indexes.isEmpty()) {
            quint16 brief = 0;
            if (size == 2) {
                std::memcpy(&brief, indexes.constData() + i * 2, 2);
                index = brief;
            } else {
                std::memcpy(&index, indexes.constData() + i * 4, 4);
            }
        }
        if (qsizetype(index) >= count)
            return std::nullopt;
        float xyz[3];
        std::memcpy(xyz, corners.constData() + qsizetype(index) * stride + at, sizeof xyz);
        return transform.map(QVector3D(xyz[0], xyz[1], xyz[2]));
    };
    bool any = false;
    for (qsizetype i = 0; i + 2 < all; i += 3) {
        const auto a = corner(i), b = corner(i + 1), c = corner(i + 2);
        if (!a || !b || !c)
            continue;
        nearest.take(*a, *b, *c);
        any = true;
    }
    return any;
#else
    Q_UNUSED(nearest)
    Q_UNUSED(node)
    Q_UNUSED(transform)
    return false;
#endif
}

void takeModel(Nearest& nearest, QObject* node)
{
    const auto bounds = boundsOf(node);
    if (!bounds)
        return;
    const auto transform = node->property("sceneTransform").value<QMatrix4x4>();
    if (takeSurface(nearest, node, transform))
        return;
    // Its box as it is turned: from its middle as far to each side as it goes
    const QVector3D half = (bounds->high - bounds->low) / 2;
    QVector3D at = transform.map(bounds->low + half);
    const QVector3D way = nearest.to - at;
    for (int i = 0; i < 3; ++i) {
        QVector3D side;
        side[i] = half[i];
        const QVector3D along = transform.mapVector(side);
        if (const float length = along.lengthSquared(); length > 0)
            at += along * qBound(-1.f, QVector3D::dotProduct(way, along) / length, 1.f);
    }
    nearest.take(at);
}

// Along the axes of the scene, around everything it was given
struct Box
{
    QVector3D low, high;
    bool any = false;

    void take(const QVector3D& place)
    {
        for (int i = 0; i < 3; ++i) {
            low[i] = any ? qMin(low[i], place[i]) : place[i];
            high[i] = any ? qMax(high[i], place[i]) : place[i];
        }
        any = true;
    }
    void takeModel(QObject* node)
    {
        const auto bounds = boundsOf(node);
        if (!bounds)
            return;
        const auto transform = node->property("sceneTransform").value<QMatrix4x4>();
        for (int corner = 0; corner < 8; ++corner)
            take(transform.map(QVector3D(corner & 1 ? bounds->high.x() : bounds->low.x(),
                                         corner & 2 ? bounds->high.y() : bounds->low.y(),
                                         corner & 4 ? bounds->high.z() : bounds->low.z())));
    }
};

// `visit` gets each thing with this name, and all that is a part of it
void walkThings(QObject* scene, const QQmlEngine* engine, const QString& name,
                const std::function<void(QObject* thing, const QList<QObject*>& parts)>& visit)
{
    if (!scene || name.isEmpty())
        return;
    const auto isIn = [&](QObject* node) { return isPart(node, engine); };
    walkNodes(scene, isIn, [&](QObject* node) {
        if (node->objectName() != name)
            return true;
        QList<QObject*> parts{node};
        walkNodes(node, isIn, [&](QObject* part) {
            parts << part;
            return true;
        });
        visit(node, parts);
        return true;
    });
}

} // namespace

namespace {
// The nodes a View3D shows, or a headset
QList<QObject*> scenesOf(QObject* view)
{
    QList<QObject*> out;
    if (!view)
        return out;
    for (const char* name : {"scene", "importScene"})
        if (auto* scene = view->property(name).value<QObject*>())
            out << scene;
    return out.isEmpty() ? QList<QObject*>{view} : out;
}

template<typename... Args>
QVariantMap askHub(const char* what, QObject* scene, Args&&... args)
{
    auto* app = QCoreApplication::instance();
    auto* hub = app ? app->property("claySceneHub").value<QObject*>() : nullptr;
    QVariantMap out;
    if (hub && scene)
        QMetaObject::invokeMethod(hub, what, Qt::DirectConnection, Q_RETURN_ARG(QVariantMap, out),
                                  Q_ARG(QObject*, scene), std::forward<Args>(args)...);
    return out;
}
} // namespace

QString plainName(const QString& name)
{
    QString out;
    for (const QChar c : name.left(4 * kMostNameLetters))
        out += c.isPrint() && c != u'[' && c != u']' ? c : QChar(u' ');
    return out.simplified().left(kMostNameLetters).trimmed();
}

std::optional<MetPart> partAlong(QObject* view, const QVector3D& from, const QVector3D& direction, float length)
{
    std::optional<MetPart> best;
    for (QObject* scene : scenesOf(view)) {
        const double reach = best ? best->distance : length;
        const QVariantMap met = askHub("castRay", scene, Q_ARG(QVector3D, from), Q_ARG(QVector3D, direction),
                                       Q_ARG(double, reach));
        if (!met.value("hit").toBool())
            continue;
        MetPart out;
        out.distance = met.value("distance").toFloat();
        out.at = met.value("position").value<QVector3D>();
        out.normal = met.value("normal").value<QVector3D>();
        out.model = met.value("object").value<QObject*>();
        const QVariantMap part = met.value("part").toMap();
        out.isPart = !part.isEmpty();
        out.name = plainName(part.value("name").toString());
        best = out;
    }
    return best;
}

std::optional<MetPart> partAt(QQuickItem* view, const QPointF& pixel)
{
    if (!view)
        return std::nullopt;
    const auto inScene = [&](float z) {
        QVector3D out;
        QMetaObject::invokeMethod(view, "mapTo3DScene", Q_RETURN_ARG(QVector3D, out),
                                  Q_ARG(QVector3D, QVector3D(float(pixel.x()), float(pixel.y()), z)));
        return out;
    };
    const QVector3D from = inScene(0), way = (inScene(1000) - from).normalized();
    return way.isNull() ? std::nullopt : partAlong(view, from, way, std::numeric_limits<float>::max());
}

namespace {
// Of a part with this name
std::optional<QVector3D> partNamed(QObject* scene, const QString& name, const QVector3D& to, const char* which)
{
    const QVariantMap found = askHub("findNamed", scene, Q_ARG(QString, name), Q_ARG(QVector3D, to));
    return found.value("hit").toBool() ? std::optional(found.value(QLatin1String(which)).value<QVector3D>()) : std::nullopt;
}
} // namespace

QStringList thingNames(QObject* scene, const QQmlEngine* engine)
{
    QStringList out;
    QSet<QString> seen;
    qsizetype letters = 0;
    if (!scene)
        return out;
    walkNodes(scene, [&](QObject* node) { return isPart(node, engine); }, [&](QObject* node) {
        const QString name = node->objectName();
        if (!canBeTold(name) || seen.contains(name))
            return true;
        letters += name.size();
        if (out.size() >= kMostNames || letters > kMostLettersOfNames)
            return false;
        seen << name;
        out << name;
        return true;
    });
    return out;
}

std::optional<QVector3D> nearestOn(QObject* scene, const QQmlEngine* engine, const QString& name, const QVector3D& to)
{
    Nearest nearest{to};
    walkThings(scene, engine, name, [&](QObject* thing, const QList<QObject*>& parts) {
        Nearest here{to};
        for (QObject* part : parts)
            takeModel(here, part);
        nearest.take(here.at.value_or(thing->property("scenePosition").value<QVector3D>()));
    });
    return nearest.at ? nearest.at : partNamed(scene, name, to, "position");
}

std::optional<QVector3D> middleOf(QObject* scene, const QQmlEngine* engine, const QString& name, const QVector3D& to)
{
    std::optional<QVector3D> middle;
    float far = std::numeric_limits<float>::max();
    walkThings(scene, engine, name, [&](QObject* thing, const QList<QObject*>& parts) {
        Nearest here{to};
        Box box;
        for (QObject* part : parts) {
            takeModel(here, part);
            box.takeModel(part);
        }
        // What draws nothing is where it is
        const auto place = thing->property("scenePosition").value<QVector3D>();
        here.take(here.at.value_or(place));
        if (here.far >= far)
            return;
        far = here.far;
        middle = box.any ? (box.low + box.high) / 2 : place;
    });
    return middle ? middle : partNamed(scene, name, to, "middle");
}

namespace {
// The models of a scene, gathered once
class Models
{
public:
    Models(QQuickItem* view, const QQmlEngine* engine)
        : m_view(view)
        , m_engine(engine)
    {
        // Not in the view's context: an id of the sandbox comes before a property of
        // the view there, and somebody may call something else `scene`
        if (auto* own = view ? qmlEngine(view) : nullptr)
            m_context = std::make_unique<QQmlContext>(own->rootContext());
    }
    QList<Met> at(const QPointF& pixel);
    std::optional<QVector3D> seenAt(const QPointF& pixel);

private:
    QVariant evaluate(const QString& script)
    {
        QQmlExpression expression(m_context.get(), m_view, script);
        const QVariant out = expression.evaluate();
        if (expression.hasError())
            qWarning().noquote() << "agent: what is seen in the scene cannot be told -" << expression.error().toString();
        return out;
    }

    QPointer<QQuickItem> m_view;
    const QQmlEngine* m_engine;
    std::unique_ptr<QQmlContext> m_context;
    bool m_gathered = false;
};

QList<Met> Models::at(const QPointF& pixel)
{
    if (!m_view || !m_context)
        return {};
    if (!std::exchange(m_gathered, true))
        // Gathered in JS: a list of objects from here is none of models for pickSubset,
        // which then finds nothing and does not complain. It warns of each entry that is
        // no model. One without a material is there to be picked only. Of what is drawn as
        // instances it says the model that carries them, whose own place is nowhere near
        // the one that was met, so that counts only for whoever marked it.
        m_context->setContextProperty(QStringLiteral("_clayModels"), evaluate(QStringLiteral(
            "(function(){"
            "var out = { all: [], drawn: new Map() };"
            "function shows(c, opacity){"
            "  for (var i = 0; i < c.materials.length; ++i) {"
            "    var m = c.materials[i];"
            "    if (m && opacity * (m.opacity === undefined ? 1 : m.opacity) >= 0.1) return true;"
            "  }"
            "  return false;"
            "}"
            "function walk(n, opacity){"
            "  for (var i = 0; i < n.children.length && out.all.length < 20000; ++i) {"
            "    var c = n.children[i];"
            "    if (!c.visible || c.drawnByHub === true) continue;"
            "    var o = opacity * (c.opacity === undefined ? 1 : c.opacity);"
            "    if (c.materials !== undefined && (!c.instancing || c.pickable)) {"
            "      out.all.push(c);"
            "      out.drawn.set(c, shows(c, o));"
            "    }"
            "    walk(c, o);"
            "  }"
            "}"
            "walk(scene, 1);"
            "if (importScene) walk({ children: [importScene] }, 1);"
            "return out;})()")));
    const auto listOf = [](const QVariant& value) {
        return value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant().toList()
                                                                   : value.toList();
    };
    const auto hits = listOf(evaluate(QStringLiteral(
        "_clayModels && _clayModels.all.length ? pickSubset(%1, %2, _clayModels.all).map(function(r) {"
        "  return [r.objectHit, r.scenePosition, r.sceneNormal, r.distance, _clayModels.drawn.get(r.objectHit) === true]; }) : []")
        .arg(pixel.x()).arg(pixel.y())));
    QList<std::pair<double, Met>> found;
    for (const QVariant& hit : hits) {
        const QVariantList met = listOf(hit);
        auto* model = met.value(0).value<QObject*>();
        if (model && (!qmlEngine(model) || qmlEngine(model) == m_engine))
            found.append({met.value(3).toDouble(), Met{model, met.value(1).value<QVector3D>(),
                                                       met.value(2).value<QVector3D>(), met.value(4).toBool()}});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    QList<Met> out;
    for (const auto& one : std::as_const(found))
        out << one.second;
    return out;
}

bool nearer(QQuickItem* view, const QPointF& pixel, const QVector3D& a, const QVector3D& b)
{
    QVector3D from;
    QMetaObject::invokeMethod(view, "mapTo3DScene", Q_RETURN_ARG(QVector3D, from),
                              Q_ARG(QVector3D, QVector3D(float(pixel.x()), float(pixel.y()), 0)));
    return (a - from).lengthSquared() < (b - from).lengthSquared();
}

std::optional<QVector3D> Models::seenAt(const QPointF& pixel)
{
    const QList<Met> all = at(pixel);
    const auto part = partAt(m_view, pixel);
    for (const Met& met : all)
        if (met.drawn && !met.model->property("instancing").value<QObject*>())
            return part && nearer(m_view, pixel, part->at, met.at) ? part->at : met.at;
    return part ? std::optional(part->at) : std::nullopt;
}
} // namespace

QList<Met> metAt(QQuickItem* view, const QPointF& pixel, const QQmlEngine* engine)
{
    return Models(view, engine).at(pixel);
}

std::optional<QVector3D> seenAt(QQuickItem* view, const QPointF& pixel, const QQmlEngine* engine)
{
    return Models(view, engine).seenAt(pixel);
}

std::function<std::optional<QVector3D>(const QPointF&)> seenIn(QQuickItem* view, const QQmlEngine* engine)
{
    return [models = std::make_shared<Models>(view, engine)](const QPointF& pixel) { return models->seenAt(pixel); };
}

QObject* cameraOf(QObject* view)
{
    if (!view)
        return nullptr;
    if (auto* named = view->property("camera").value<QObject*>())
        return named;
    QObject* found = nullptr;
    if (auto* scene = view->property("scene").value<QObject*>())
        walkNodes(scene, [](QObject*) { return true; }, [&](QObject* node) {
            if (node->inherits("QQuick3DCamera"))
                found = node;
            return !found;
        });
    return found;
}

} // namespace ClayScene
