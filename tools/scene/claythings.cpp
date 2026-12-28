// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claythings.h"

#include <QDebug>
#include <QJSValue>
#include <QMatrix4x4>
#include <QMetaProperty>
#include <QPointF>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQmlListReference>
#include <QQuickItem>
#include <QSet>
#include <QVariant>
#include <functional>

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

// The box around a model, as its corners in the scene
struct Box
{
    QVector3D low, high;
    bool any = false;

    void take(const QVector3D& corner)
    {
        for (int i = 0; i < 3; ++i) {
            low[i] = any ? qMin(low[i], corner[i]) : corner[i];
            high[i] = any ? qMax(high[i], corner[i]) : corner[i];
        }
        any = true;
    }
};

void addModel(Box& box, QObject* node)
{
    // One model that is drawn at many places says nothing about where
    if (node->property("instancing").value<QObject*>())
        return;
    const QVariant bounds = node->property("bounds");
    const QMetaObject* meta = bounds.metaType().metaObject();
    if (!meta || meta->indexOfProperty("minimum") < 0)
        return;
    const auto read = [&](const char* name) {
        return meta->property(meta->indexOfProperty(name)).readOnGadget(bounds.constData()).value<QVector3D>();
    };
    const QVector3D low = read("minimum"), high = read("maximum");
    // It has no size before it was drawn once, but it is somewhere
    if (!(high.x() >= low.x() && high.y() >= low.y() && high.z() >= low.z()) || high == low) {
        box.take(node->property("scenePosition").value<QVector3D>());
        return;
    }
    const auto transform = node->property("sceneTransform").value<QMatrix4x4>();
    for (int i = 0; i < 8; ++i)
        box.take(transform.map(QVector3D((i & 1) ? high.x() : low.x(), (i & 2) ? high.y() : low.y(),
                                         (i & 4) ? high.z() : low.z())));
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

QObject* thingNamed(QObject* scene, const QQmlEngine* engine, const QString& name)
{
    QObject* found = nullptr;
    if (!scene || name.isEmpty())
        return found;
    walkNodes(scene, [&](QObject* node) { return isPart(node, engine); }, [&](QObject* node) {
        if (node->objectName() == name)
            found = node;
        return !found;
    });
    return found;
}

std::optional<QVector3D> middleOf(QObject* thing)
{
    if (!thing || thing->metaObject()->indexOfProperty("scenePosition") < 0)
        return std::nullopt;
    Box box;
    addModel(box, thing);
    walkNodes(thing, [](QObject* node) { return node->property("visible").toBool(); }, [&](QObject* node) {
        addModel(box, node);
        return true;
    });
    if (box.any)
        return (box.low + box.high) / 2;
    return thing->property("scenePosition").value<QVector3D>();
}

std::optional<QVector3D> seenAt(QQuickItem* view, const QPointF& pixel, const QQmlEngine* engine)
{
    auto* own = view ? qmlEngine(view) : nullptr;
    if (!own)
        return std::nullopt;
    // Not in the view's context: an id of the sandbox comes before a property of
    // the view there, and somebody may call something else `scene`
    QQmlContext context(own->rootContext());
    // Gathered in JS, as resolve3d() does: a list of objects from here is none of
    // models for pickSubset. One without a material is there to be picked only.
    QQmlExpression expression(&context, view, QStringLiteral(
        "(function(){"
        "var out = [];"
        "function walk(n, opacity){"
        "  for (var i = 0; i < n.children.length && out.length < 20000; ++i) {"
        "    var c = n.children[i];"
        "    var o = opacity * (c.opacity === undefined ? 1 : c.opacity);"
        "    if (!c.visible || o < 0.1) continue;"
        "    if (c.materials !== undefined && c.materials.length > 0 && !c.instancing) out.push(c);"
        "    walk(c, o);"
        "  }"
        "}"
        "walk(scene, 1);"
        "return out.length ? pickSubset(%1, %2, out).map("
        "  function(r) { return [r.objectHit, r.scenePosition, r.distance]; }) : [];})()")
        .arg(pixel.x()).arg(pixel.y()));
    const auto listOf = [](const QVariant& value) {
        return value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant().toList()
                                                                   : value.toList();
    };
    std::optional<QVector3D> nearest;
    double least = 0;
    const auto hits = listOf(expression.evaluate());
    if (expression.hasError())
        qWarning().noquote() << "agent: what is seen in the scene cannot be told -" << expression.error().toString();
    for (const QVariant& hit : hits) {
        const QVariantList met = listOf(hit);
        const auto* thing = met.value(0).value<QObject*>();
        const double distance = met.value(2).toDouble();
        if (!thing || (qmlEngine(thing) && qmlEngine(thing) != engine) || (nearest && distance >= least))
            continue;
        least = distance;
        nearest = met.value(1).value<QVector3D>();
    }
    return nearest;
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
