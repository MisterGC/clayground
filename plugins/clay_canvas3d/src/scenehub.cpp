// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "scenehub.h"

#include <QCoreApplication>
#include <QJSValue>

#include <limits>

namespace {

// Nothing of the engine of a thing may stay with whoever asked: that one can
// outlive it
QVariantMap plain(const QVariant &value)
{
    const QVariant own = value.metaType() == QMetaType::fromType<QJSValue>()
        ? value.value<QJSValue>().toVariant() : value;
    QVariantMap out = own.toMap();
    for (QVariant &v : out)
        if (v.metaType() == QMetaType::fromType<QJSValue>())
            v = v.value<QJSValue>().toVariant();
    return out;
}

} // namespace

SceneHubCore::SceneHubCore(QObject *parent) : QObject(parent) {}

SceneHubCore *SceneHubCore::instance()
{
    // A child of the application: the plugin's code is there longer than that
    static QPointer<SceneHubCore> hub;
    if (!hub) {
        hub = new SceneHubCore(QCoreApplication::instance());
        if (auto *app = QCoreApplication::instance())
            app->setProperty("claySceneHub", QVariant::fromValue<QObject *>(hub));
    }
    return hub;
}

void SceneHubCore::add(QQuick3DObject *thing)
{
    things_.removeIf([thing](const auto &t) { return !t || t == thing; });
    if (thing)
        things_ << thing;
}

void SceneHubCore::remove(QObject *thing)
{
    things_.removeIf([thing](const auto &t) { return !t || t == thing; });
}

bool SceneHubCore::isIn(const QQuick3DObject *thing, const QObject *scene) const
{
    for (const QQuick3DObject *node = thing; node; node = node->parentItem()) {
        const QVariant visible = node->property("visible");
        if (visible.isValid() && !visible.toBool())
            return false;
        if (node == scene)
            return true;
    }
    return false;
}

template<typename Ask>
QVariantMap SceneHubCore::nearest(QObject *scene, const Ask &ask) const
{
    QVariantMap best;
    double reach = std::numeric_limits<double>::infinity();
    // A copy: one of them may go while another is asked
    const auto things = things_;
    for (const QPointer<QQuick3DObject> &thing : things) {
        if (!thing || !isIn(thing, scene))
            continue;
        QVariant answer;
        if (!ask(thing.data(), answer))
            continue;
        const QVariantMap found = plain(answer);
        bool isNumber = false;
        const double distance = found.value(QStringLiteral("distance")).toDouble(&isNumber);
        if (!found.value(QStringLiteral("hit")).toBool() || !isNumber || !(distance < reach))
            continue;
        reach = distance;
        best = found;
    }
    return best;
}

QVariantMap SceneHubCore::castRay(QObject *scene, const QVector3D &from, const QVector3D &direction,
                                  double length) const
{
    return nearest(scene, [&](QQuick3DObject *thing, QVariant &answer) {
        return QMetaObject::invokeMethod(thing, "castRay", Q_RETURN_ARG(QVariant, answer),
                                         Q_ARG(QVariant, QVariant::fromValue(from)),
                                         Q_ARG(QVariant, QVariant::fromValue(direction)),
                                         Q_ARG(QVariant, length));
    });
}

QVariantMap SceneHubCore::findNamed(QObject *scene, const QString &name, const QVector3D &to) const
{
    return nearest(scene, [&](QQuick3DObject *thing, QVariant &answer) {
        return thing->metaObject()->indexOfMethod("findNamed(QVariant,QVariant)") >= 0
            && QMetaObject::invokeMethod(thing, "findNamed", Q_RETURN_ARG(QVariant, answer),
                                         Q_ARG(QVariant, name), Q_ARG(QVariant, QVariant::fromValue(to)));
    });
}

bool SceneHubCore::seenByHeadsetAlone(const QQuick3DObject *thing) const
{
    if (!headset_ || !thing)
        return false;
    for (const auto &who : others_)
        if (who)
            return false;
    const auto top = [](const QQuick3DObject *node) {
        while (node->parentItem())
            node = node->parentItem();
        return node;
    };
    return top(thing) == top(headset_);
}

void SceneHubCore::setHeadset(QQuick3DObject *headset)
{
    if (headset_ == headset)
        return;
    headset_ = headset;
    emit headsetChanged();
}

void SceneHubCore::showAll(QObject *who)
{
    others_.removeIf([](const auto &o) { return !o; });
    others_ << who;
}

/*!
    \qmltype SceneHub
    \nativetype SceneHub
    \inqmlmodule Clayground.Canvas3D
    \brief Where the large things of a 3D scene and whoever points at them meet.

    The laser pointer, the notes and the agent ask Qt which model a ray meets.
    A thing that draws thousands of parts with a few models answers for itself
    instead, as \c CadView3D does: it joins with \l add(), and they ask it too.

    Such a thing is a Node with a function \c castRay(from, direction, length).
    All three are in scene space, and \c direction has length 1. It returns
    \c {{ hit: false }}, or an object with
    \list
    \li \c hit - true
    \li \c distance, \c position and \c normal - where, in scene space
    \li \c object - the Model that is met there, if it has one
    \li \c part - what is met, as an object with a \c name, or null
    \endlist

    A second function, \c findNamed(name, to), is optional. It returns the
    nearest place of a part with that name to the place \c to in the same form,
    with its middle as \c middle.

    \qml
    Node {
        id: shelf
        function castRay(from, direction, length) { return { hit: false } }
        Component.onCompleted: SceneHub.add(shelf)
    }
    \endqml

    The models it draws with should not be \c pickable, else Qt answers for them
    as well.
*/

/*!
    \qmlmethod void SceneHub::add(Node thing)
    \brief From now on \a thing is asked what a ray meets. It leaves by itself
    when it is destroyed.
*/

/*!
    \qmlmethod void SceneHub::remove(Node thing)
    \brief Asks \a thing no more.
*/

/*!
    \qmlmethod object SceneHub::castRay(Node scene, vector3d from, vector3d direction, real length)
    \brief What the nearest of the things below \a scene answers, or an object
    without anything in it. Nothing that is not visible is asked.
*/

/*!
    \qmlmethod object SceneHub::findNamed(Node scene, string name, vector3d to)
    \brief The place nearest to \a to on something called \a name in one of the
    things below \a scene, or an object without anything in it.
*/

/*!
    \qmlmethod bool SceneHub::seenByHeadsetAlone(Node thing)
    \brief Whether \a thing is drawn for a headset and nowhere else, so that it
    may leave out what \l headset does not see.
*/

/*!
    \qmlproperty Node SceneHub::headset
    \brief Where the head is that the scene is drawn for, or null at a window.
    \c XrScene sets it.
*/
SceneHub::SceneHub(QObject *parent) : QObject(parent)
{
    connect(SceneHubCore::instance(), &SceneHubCore::headsetChanged, this, &SceneHub::headsetChanged);
}

void SceneHub::add(QQuick3DObject *thing) { SceneHubCore::instance()->add(thing); }
void SceneHub::remove(QQuick3DObject *thing) { SceneHubCore::instance()->remove(thing); }

QVariantMap SceneHub::castRay(QQuick3DObject *scene, const QVector3D &from, const QVector3D &direction,
                              double length) const
{
    return SceneHubCore::instance()->castRay(scene, from, direction, length);
}

QVariantMap SceneHub::findNamed(QQuick3DObject *scene, const QString &name, const QVector3D &to) const
{
    return SceneHubCore::instance()->findNamed(scene, name, to);
}

bool SceneHub::seenByHeadsetAlone(QQuick3DObject *thing) const
{
    return SceneHubCore::instance()->seenByHeadsetAlone(thing);
}

QQuick3DObject *SceneHub::headset() const { return SceneHubCore::instance()->headset(); }
void SceneHub::setHeadset(QQuick3DObject *headset) { SceneHubCore::instance()->setHeadset(headset); }
