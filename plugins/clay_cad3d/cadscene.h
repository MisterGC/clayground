// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <dxfwriter.h>

#include <QList>
#include <QString>

class QObject;
class QQmlEngine;

// From the objects of a 3D scene to what a CAD file holds (#857).
namespace Clayground::Cad {

struct SceneOptions
{
    // Of what names no layer of its own
    QString layer = QStringLiteral("0");
    double metersPerWorldUnit = 1;
    // Of a label that has a size on the screen only, in world units; 0 takes
    // 1 % of the size of everything
    double textHeight = 0;
    // What another engine made in the scene is not of it: the people of a
    // session, for instance. Null takes everything.
    const QQmlEngine *engine = nullptr;
};

// Something that is in the scene and not in the file, or not all of it
struct NotWritten
{
    QString name;
    QString type;
    QString why;
    int count = 1;
};

// Adds `node` with all below it to the model, whose unit has to be set. What
// stands where in the scene stands there in the file, with Z up. `node` is a Node
// or a scene, such as View3D.scene.
void addScene(OutModel &model, QObject *node, const SceneOptions &options, QList<NotWritten> &left);

} // namespace Clayground::Cad
