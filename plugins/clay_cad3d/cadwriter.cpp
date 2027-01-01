// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "cadwriter.h"

#include "cadscene.h"

#include <dxfreader.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJSValue>
#include <QQmlEngine>
#include <QSaveFile>
#include <QUrl>

using namespace Clayground::Cad;

void CadPart::setLayer(const QString &layer)
{
    if (layer_ == layer)
        return;
    layer_ = layer;
    emit layerChanged();
}

namespace {

QVariantMap failed(const QString &why)
{
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), why},
            {QStringLiteral("notWritten"), QVariantList()}};
}

// The path of a url or a text, or why it is none to write to
QString pathOf(const QVariant &file, QString *why)
{
    const QString text = file.toString();
    const QUrl url(text);
    const QString path = url.isLocalFile() ? url.toLocalFile() : text;
    if (path.isEmpty())
        *why = QStringLiteral("no file is named");
    else if (!QDir::isAbsolutePath(path))
        *why = QStringLiteral("\"%1\" is no whole path of a file on this computer: give one, or use "
                              "Qt.resolvedUrl(\"%1\") for one beside the QML file").arg(text);
    else if (path.endsWith(QLatin1String(".dwg"), Qt::CaseInsensitive))
        *why = QStringLiteral("a DWG is written by the Dojo alone, which needs a converter for it: "
                              "name a .dxf");
    else if (!path.endsWith(QLatin1String(".dxf"), Qt::CaseInsensitive))
        *why = QStringLiteral("the file has to end in .dxf: %1").arg(path);
    return path;
}

// What the options say, or which of them says something that cannot be
QString take(const QVariantMap &options, OutModel &model, SceneOptions &scene, bool *replace)
{
    for (auto it = options.cbegin(); it != options.cend(); ++it) {
        const QString &name = it.key();
        QVariant value = it.value();
        if (value.metaType() == QMetaType::fromType<QJSValue>())
            value = value.value<QJSValue>().toVariant();
        bool isNumber = false;
        const double number = value.toDouble(&isNumber);
        if (name == QLatin1String("replace")) {
            // A "false" that came as a text is none
            if (value.typeId() != QMetaType::Bool)
                return QStringLiteral("replace is true or false");
            *replace = value.toBool();
        } else if (name == QLatin1String("layer")) {
            if (value.toString().trimmed().isEmpty())
                return QStringLiteral("layer is the name of a layer");
            scene.layer = value.toString();
        } else if (name == QLatin1String("metersPerWorldUnit")) {
            if (!isNumber || !(number > 1e-9) || !(number < 1e9))
                return QStringLiteral("metersPerWorldUnit is a number above 0");
            scene.metersPerWorldUnit = number;
        } else if (name == QLatin1String("textHeight")) {
            if (!isNumber || !(number >= 0) || !(number < 1e9))
                return QStringLiteral("textHeight is a number, and 0 for a height that fits");
            scene.textHeight = number;
        } else if (name == QLatin1String("unit")) {
            int code = 1;
            while (code <= 24 && unitName(code) != value.toString())
                ++code;
            if (!(metersPerUnit(code) > 0))
                return QStringLiteral("\"%1\" is no unit: take metres, millimetres, centimetres, "
                                      "inches or feet").arg(value.toString());
            model.unitCode = code;
        } else {
            return QStringLiteral("there is no option \"%1\": replace, unit, metersPerWorldUnit, "
                                  "layer and textHeight are").arg(name);
        }
    }
    return {};
}

} // namespace

QVariantMap CadWriter::save(QObject *what, const QVariant &file, const QVariantMap &options)
{
    if (const auto *app = QCoreApplication::instance()) {
        if (const QString why = app->property(REFUSED_PROPERTY).toString(); !why.isEmpty())
            return failed(why);
    }
    if (!what || !(what->inherits("QQuick3DViewport") || what->inherits("QQuick3DNode")))
        return failed(QStringLiteral("what to write has to be a View3D or a Node"));
    QString why;
    const QString path = pathOf(file, &why);
    if (!why.isEmpty())
        return failed(why);
    OutModel model;
    SceneOptions scene;
    bool replace = false;
    if (why = take(options, model, scene, &replace); !why.isEmpty())
        return failed(why);
    auto isThere = [&] {
        return !replace && QFileInfo::exists(path);
    };
    const QString there = QStringLiteral("%1 is there already, and is replaced only with "
                                         "replace: true").arg(path);
    if (isThere())
        return failed(there);

    QList<NotWritten> left;
    scene.engine = qmlEngine(what);
    if (what->inherits("QQuick3DViewport")) {
        for (const char *name : {"scene", "importScene"})
            if (auto *root = what->property(name).value<QObject *>())
                addScene(model, root, scene, left);
    } else {
        addScene(model, what, scene, left);
    }
    QVariantList notWritten;
    for (const NotWritten &l : std::as_const(left))
        notWritten << QVariantMap{{QStringLiteral("name"), l.name}, {QStringLiteral("type"), l.type},
                                  {QStringLiteral("why"), l.why}, {QStringLiteral("count"), l.count}};
    if (model.content.empty()) {
        QVariantMap out = failed(QStringLiteral("there is nothing in it that can be written"));
        out[QStringLiteral("notWritten")] = notWritten;
        return out;
    }

    const QByteArray dxf = writeDxf(model);
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(dxf) != dxf.size() || isThere() || !out.commit())
        return failed(isThere() ? there
                                : QStringLiteral("cannot write %1: %2").arg(path, out.errorString()));
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("file"), path},
            {QStringLiteral("parts"), model.partCount()},
            {QStringLiteral("triangles"), model.triangleCount()},
            {QStringLiteral("notWritten"), notWritten}};
}
