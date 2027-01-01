// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector3D>
#include <functional>
#include <optional>

class QObject;
class QQuickItem;

namespace ClayScene {

// What a viewport rectangle is actually ABOUT (issue #182).
//
// An annotation always keeps its pixel rect - pixels never fail. The anchor is
// the other half: the thing under those pixels, named well enough that a note
// can be acted on ("the coin sprite in Sandbox.qml") instead of looked at, and
// re-projected when the scene moves underneath it.
//
// Best-effort by contract. Empty space, a shader effect and instanced geometry
// (not pickable in Qt Quick 3D) all resolve to nothing, and nothing is what
// gets reported - a wrong anchor is worse than none, because it sends the
// reader to the wrong source file with confidence.

// The anchor for a viewport rect, resolved at the rect's centre.
//
// 3D first when a View3D covers that point, 2D otherwise. Shape:
//
//   resolved  bool          - false means "nothing meaningful there"
//   reason    string        - only when unresolved; why
//   kind      "2d" | "3d"
//   at        [x, y]        - the viewport point the resolution used
//   objectName, type, source
//   space     "world" | "scene" | "world3d"
//   world     [x, y] or [x, y, z] - read according to `space`
//   under     string        - the raw item/node hit, when the reported one is
//                             an ancestor of it (the walk up to something
//                             meaningful is visible, not silent)
//
// `space` says how to read `world`: "world" is canvas world units (2D scenes
// with a ClayCanvas), "scene" is scene pixels (a plain GUI app has no world),
// "world3d" is Qt Quick 3D scene coordinates.
QJsonObject resolveAnchor(QQuickItem* root, const QRectF& rect,
                          const QString& viewId = QString());

// What a person means who points at this place of the root, for somebody who is
// told and does not see it (#762): `name`, `kind` and `source`, each only when
// there is one. Null when they point at nothing that can be told. In a 3D scene
// `at` is the place they point at (#763), as placeList() has it, and `normal` the
// way the surface faces there (#800), of length 1. Qt meets no surface from its back.
//
// `draw` draws the root's window at once. Qt knows the surface of a model only when
// it was drawn as a pickable one, and otherwise the box around it, without a normal.
// So a model that is not pickable is made so for one picture, once.
QJsonValue pointedAt(QQuickItem* root, const QPointF& at, const std::function<void()>& draw = {});
// The same for a thing that is known already, as a headset's pointer has it:
// the thing itself, or the nearest one with a name that it is a part of
QJsonValue pointedAt(const QObject* thing);
// And when it is a part of something that answers for its parts, a CAD file
QJsonValue partTold(const QString& name);
// The same with a place, and with the way the surface faces unless that is null
QJsonValue withPlace(const QJsonValue& pointed, const QVector3D& place, const QVector3D& normal = {});
// Nothing when it has none
std::optional<QVector3D> placeOf(const QJsonValue& pointed);
// [x, y, z] for somebody to read: without the digits a float does not have
QJsonArray placeList(const QVector3D& place);

// Where a stored anchor is on screen NOW - the half that lets an annotation
// follow its object across a camera move, a reload or a restart.
//
//   resolved  bool
//   reason    string        - only when unresolved
//   x, y      viewport pixels
//   rect      [x, y, w, h]  - the object's current viewport rect, when the
//                             object was found by name (2D only)
//   via       "objectName"  - the object was found again and asked where it is
//             "world"       - the object is gone; the stored world point was
//                             re-projected through the live camera
//             "stored"      - nothing to re-project against; the stored point
//                             is returned unchanged
//   insideViewport bool
//   viewport  [w, h]
//
// `anchor` is the object resolveAnchor() produced, straight out of the store.
QJsonObject reproject(QQuickItem* root, const QJsonObject& anchor,
                      const QString& viewId = QString());

} // namespace ClayScene
