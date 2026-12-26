// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "viewplace.h"

#include <clayscenequery.h>

#include <QJSValue>
#include <QMetaObject>
#include <QQuickItem>
#include <QVariant>

namespace {
bool has(QObject* object, const char* signature)
{
    return object->metaObject()->indexOfMethod(signature) >= 0;
}

// OrbitCamera3D and whatever offers the same two: where such a rig stands
// follows from its angles, and a position written to it would not hold
bool isRig(QObject* node)
{
    return has(node, "state()") && has(node, "applyState(QVariant)");
}

bool near(const QVector3D& a, const QVector3D& b)
{
    return (a - b).length() < 1e-3f * qMax(1.f, a.length());
}

bool near(const QQuaternion& a, const QQuaternion& b)
{
    return qAbs(QQuaternion::dotProduct(a, b)) > 1.f - 1e-6f;
}
} // namespace

bool ViewPlace::Link::operator==(const Link& other) const
{
    return state == other.state && near(position, other.position) && near(rotation, other.rotation);
}

// The camera first, then what it hangs in, without the scene itself
QList<QObject*> ViewPlace::chain(QQuickItem* root)
{
    QList<QObject*> out;
    auto* view = root ? ClayScene::findView3D(root) : nullptr;
    if (!view)
        return out;
    auto* scene = view->property("scene").value<QObject*>();
    auto* node = view->property("camera").value<QObject*>();
    while (node && node != scene && out.size() < 32) {
        out << node;
        node = node->property("parent").value<QObject*>();
    }
    return out;
}

QList<ViewPlace::Link> ViewPlace::read(QQuickItem* root)
{
    QList<Link> out;
    const auto nodes = chain(root);
    for (QObject* node : nodes) {
        Link link{node->property("position").value<QVector3D>(),
                  node->property("rotation").value<QQuaternion>(), {}};
        if (isRig(node)) {
            QVariant state;
            QMetaObject::invokeMethod(node, "state", Q_RETURN_ARG(QVariant, state));
            if (state.metaType() == QMetaType::fromType<QJSValue>())
                state = state.value<QJSValue>().toVariant();
            link = {{}, {}, QJsonValue::fromVariant(state)};
        }
        out << link;
    }
    return out;
}

void ViewPlace::begin(QQuickItem* root)
{
    m_startBefore = m_start;
    m_start = read(root);
}

void ViewPlace::end(QQuickItem* root)
{
    m_last = read(root);
}

void ViewPlace::restore(QQuickItem* root)
{
    const auto last = std::exchange(m_last, {});
    const auto nodes = chain(root);
    // Another build of the camera, or the save moved where it starts
    if (last.size() != nodes.size() || m_startBefore != m_start || m_start.size() != nodes.size())
        return;
    for (int i = 0; i < nodes.size(); ++i) {
        if (last[i] == m_start[i])
            continue;
        if (!last[i].state.isNull()) {
            const char* put = has(nodes[i], "_restoreState(QVariant)") ? "_restoreState" : "applyState";
            QMetaObject::invokeMethod(nodes[i], put, Q_ARG(QVariant, last[i].state.toVariant()));
        } else {
            nodes[i]->setProperty("position", last[i].position);
            nodes[i]->setProperty("rotation", last[i].rotation);
        }
    }
}

void ViewPlace::forget()
{
    m_start.clear();
    m_startBefore.clear();
    m_last.clear();
}
