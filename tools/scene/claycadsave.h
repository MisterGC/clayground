// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QString>
#include <QVariantMap>

class QQuickItem;

namespace ClayScene {

// What is in a 3D scene as a CAD file (#857), through CadWriter of
// Clayground.Cad3d, which the sandbox itself need not import.
struct CadRequest
{
    QString file;               // the whole path of a .dxf
    QString part;               // the objectName of the one thing to write, or all
    QString view;               // which View3D, when there are several
    QVariantMap options;        // those of CadWriter.save()
};

// What CadWriter.save() returns: ok, error, file, parts, triangles, notWritten.
QVariantMap saveCad(QQuickItem* root, const CadRequest& request);

} // namespace ClayScene
