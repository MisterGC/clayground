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

/*!
    \qmltype CadPart
    \inqmlmodule Clayground.Cad3d
    \brief What an object of a scene says about itself for a CAD file.

    An attached property of any Node. CadWriter looks at it:

    \qml
    Box3D {
        objectName: "North wall"
        CadPart.layer: "Walls"
    }
    \endqml

    \sa CadWriter
*/

/*!
    \qmlattachedproperty string CadPart::layer
    \brief The layer the object is written on.

    It holds for everything in the object too, as long as that names none
    of its own. Empty by default, which takes the layer CadWriter.save()
    was given.
*/

void CadPart::setLayer(const QString &layer)
{
    if (layer_ == layer)
        return;
    layer_ = layer;
    emit layerChanged();
}

/*!
    \qmltype CadWriter
    \inqmlmodule Clayground.Cad3d
    \brief Writes a 3D scene, or a part of it, as a CAD file.

    One call writes what is in a View3D, or a Node with all below it, as a DXF:

    \qml
    import QtQuick.Controls
    import QtQuick3D
    import Clayground.Cad3d

    Button {
        text: "Save as CAD file"
        onClicked: {
            const saved = CadWriter.save(view, Qt.resolvedUrl("house.dxf"), { replace: true })
            if (!saved.ok)
                console.warn(saved.error)
            for (const left of saved.notWritten)
                console.log(left.name, "-", left.why)
        }
    }
    \endqml

    An object becomes a part that goes by its \c objectName, or by its type when it
    has none. What stands in the scene many times is written once and placed
    many times. CadPart::layer chooses the layer. The manual page "Saving a
    Scene as a CAD File" says what is written and how.

    \sa CadPart, CadView3D
*/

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

/*!
    \qmlmethod object CadWriter::save(Object3D what, url file, object options)
    \brief Writes \a what, a View3D or a Node, into the DXF \a file.

    The file has to be local and named with its whole path, and ends in
    \c .dxf. \a options may have:

    \list
    \li \c replace: whether a file that is there already is replaced; false
        by default, and then nothing is written over
    \li \c unit: the unit of the file, \c "metres" by default, or
        \c "millimetres", \c "centimetres", \c "inches" or \c "feet"
    \li \c metersPerWorldUnit: how long one unit of the scene is. By default
        what the scene says: one with a Locomotion3D or an XrScene has
        \c unitsPerMeter, and any other Node can have that property. Without
        it a unit is a metre
    \li \c layer: the layer of what names none, \c "0" by default
    \li \c textHeight: how high a capital letter is of a label that has a
        size on the screen only, in units of the scene; by default 1 % of
        the size of everything
    \endlist

    Returns an object with \c ok, \c error (why not, when it is not ok),
    \c file (the path), \c parts (how many a reader finds), \c triangles,
    \c size (of everything in metres, with z up) and
    \c notWritten: a list of what is in the scene and not in the file,
    each with \c name, \c type, \c why and \c count.
*/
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
    const bool isView = what->inherits("QQuick3DViewport");
    scene.metersPerWorldUnit = metersPerWorldUnit(isView ? what->property("scene").value<QObject *>() : what);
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
    if (isView) {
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

    Written written;
    const QByteArray dxf = writeDxf(model, &written);
    if (!written.error.isEmpty()) {
        QVariantMap out = failed(written.error);
        out[QStringLiteral("notWritten")] = notWritten;
        return out;
    }
    const Vec3 size = written.size;
    const double metres = metersPerUnit(model.unitCode);
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(dxf) != dxf.size() || isThere() || !out.commit())
        return failed(isThere() ? there
                                : QStringLiteral("cannot write %1: %2").arg(path, out.errorString()));
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("file"), path},
            {QStringLiteral("parts"), written.parts},
            {QStringLiteral("triangles"), written.triangles},
            {QStringLiteral("size"), QVariantList{size.x * metres, size.y * metres, size.z * metres}},
            {QStringLiteral("notWritten"), notWritten}};
}
