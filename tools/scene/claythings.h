// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QList>
#include <QStringList>
#include <QVector3D>
#include <functional>
#include <optional>

class QObject;
class QPointF;
class QQmlEngine;
class QQuickItem;

namespace ClayScene {

// What stands in a 3D scene and has a name (#763), so that somebody who does not
// see the scene can talk about it and show it.
//
// `scene` is a Node, for instance View3D.scene. What another engine than
// `engine` made in it is no part of the scene: the people of a session, for
// instance. Neither is what is not visible.

// Each `objectName` once, what is further out first. No more than somebody can
// be told with a question; a name with a line break or a bracket is left out, as
// brackets are what a thing is marked with in an answer.
constexpr int kMostNames = 200;
constexpr int kMostNameLetters = 100;
constexpr int kMostLettersOfNames = 4000;
QStringList thingNames(QObject* scene, const QQmlEngine* engine);

// The place on all things with this name that is nearest to `to` (#771), as
// several can have one name and one can be a pipe through a whole hall, whose
// middle is in the air. On the surface where a thing has a geometry of its own,
// else on the box around each of its models. What draws nothing is where it is.
std::optional<QVector3D> nearestOn(QObject* scene, const QQmlEngine* engine, const QString& name, const QVector3D& to);

// The middle of the thing with this name (#798), to look at: of the box around all
// that is drawn of it. Of several with the name the one that is nearest to `to`.
std::optional<QVector3D> middleOf(QObject* scene, const QQmlEngine* engine, const QString& name, const QVector3D& to);

// What this View3D is seen through: its camera, or when it names none the first
// one in its scene, as Qt does. Null without one.
QObject* cameraOf(QObject* view);

// A model of a 3D scene that the ray through a pixel meets
struct Met
{
    QObject* model = nullptr;
    QVector3D at;
    // As long as the model's scale makes it. Null where Qt knows only the box around
    // the model and not its surface: until it was drawn once as a pickable one.
    QVector3D normal;
    bool drawn = false;     // it has a material, and can be seen through no more than 90 %
};

// All models in this pixel of the View3D, marked as pickable or not, the nearest
// first. Left out is what is not visible, what `engine` did not make and, unless it
// is marked, what is drawn as instances.
QList<Met> metAt(QQuickItem* view, const QPointF& pixel, const QQmlEngine* engine);

// Where the nearest thing is that is drawn in this pixel of the View3D (#763),
// whether it is marked as pickable or not. pointedAt() says what somebody means
// there. Not seen are what `engine` did not make and what is drawn as instances.
std::optional<QVector3D> seenAt(QQuickItem* view, const QPointF& pixel, const QQmlEngine* engine);

// The same for many pixels at once: the scene is gone through with the first one
// alone. For as long as nothing changes in it, so not to be kept.
std::function<std::optional<QVector3D>(const QPointF& pixel)> seenIn(QQuickItem* view, const QQmlEngine* engine);

} // namespace ClayScene
