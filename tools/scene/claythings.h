// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QStringList>
#include <QVector3D>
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

// The first one with this name, or null
QObject* thingNamed(QObject* scene, const QQmlEngine* engine, const QString& name);

// The middle of all that is drawn of it, in the scene; where it is when it
// draws nothing. Nothing for what is not in a 3D scene.
std::optional<QVector3D> middleOf(QObject* thing);

// What this View3D is seen through: its camera, or when it names none the first
// one in its scene, as Qt does. Null without one.
QObject* cameraOf(QObject* view);

// Where the nearest thing is that is drawn in this pixel of the View3D (#763),
// whether it is marked as pickable or not. pointedAt() says what somebody means
// there, and takes what is marked first. Not seen are what `engine` did not make
// and, as nothing can pick it, what is drawn as instances.
std::optional<QVector3D> seenAt(QQuickItem* view, const QPointF& pixel, const QQmlEngine* engine);

} // namespace ClayScene
