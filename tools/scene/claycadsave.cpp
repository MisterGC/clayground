// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claycadsave.h"
#include "clayscenequery.h"

#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QUrl>
#include <memory>

namespace ClayScene {

namespace {

QVariantMap failed(const QString& why)
{
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), why},
            {QStringLiteral("notWritten"), QVariantList()}};
}

// The one Node with this name in the scene of the view
QObject* nodeNamed(QObject* view, const QString& name, QString* error)
{
    QList<QObject*> found;
    walkScene(view, [&](QObject* object) {
        if (object->objectName() == name && object->inherits("QQuick3DNode"))
            found << object;
        return true;
    });
    if (found.size() == 1)
        return found.first();
    *error = found.isEmpty()
        ? QStringLiteral("nothing in the 3D scene has the objectName \"%1\"").arg(name)
        : QStringLiteral("%1 things in the 3D scene have the objectName \"%2\": name one that is there once")
              .arg(found.size()).arg(name);
    return nullptr;
}

} // namespace

QVariantMap saveCad(QQuickItem* root, const CadRequest& request)
{
    auto* engine = root ? qmlEngine(root) : nullptr;
    if (!engine)
        return failed(QStringLiteral("there is no scene"));
    QString error;
    QObject* what = findView3D(root, request.view, &error);
    if (!what)
        return failed(error.isEmpty() ? QStringLiteral("there is no 3D scene: only what is in a View3D "
                                                       "becomes a CAD file") : error);
    if (!request.part.isEmpty()) {
        what = nodeNamed(what, request.part, &error);
        if (!what)
            return failed(error);
    }

    QQmlComponent component(engine);
    component.setData("import QtQml\n"
                      "import Clayground.Cad3d\n"
                      "QtObject { function save(what, file, options) { return CadWriter.save(what, file, options) } }",
                      QUrl());
    const std::unique_ptr<QObject> writer(component.create());
    if (!writer)
        return failed(QStringLiteral("the module Clayground.Cad3d, which writes CAD files, cannot be loaded: %1")
                          .arg(component.errorString().trimmed()));
    QVariant out;
    if (!QMetaObject::invokeMethod(writer.get(), "save", Q_RETURN_ARG(QVariant, out),
                                   Q_ARG(QVariant, QVariant::fromValue(what)), Q_ARG(QVariant, request.file),
                                   Q_ARG(QVariant, request.options)))
        return failed(QStringLiteral("the scene could not be written"));
    return out.metaType() == QMetaType::fromType<QJSValue>() ? out.value<QJSValue>().toVariant().toMap()
                                                             : out.toMap();
}

} // namespace ClayScene
