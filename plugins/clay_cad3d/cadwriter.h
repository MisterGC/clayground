// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QString>
#include <QVariant>
#include <qqmlregistration.h>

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
class CadPart : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("CadPart is attached to a Node: CadPart.layer: \"Walls\"")
    QML_ATTACHED(CadPart)

    /*!
        \qmlattachedproperty string CadPart::layer
        \brief The layer the object is written on.

        It holds for everything in the object too, as long as that names none
        of its own. Empty by default, which takes the layer CadWriter.save()
        was given.
    */
    Q_PROPERTY(QString layer READ layer WRITE setLayer NOTIFY layerChanged)

public:
    explicit CadPart(QObject *parent = nullptr) : QObject(parent) {}
    static CadPart *qmlAttachedProperties(QObject *object) { return new CadPart(object); }

    QString layer() const { return layer_; }
    void setLayer(const QString &layer);

signals:
    void layerChanged();

private:
    QString layer_;
};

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
class CadWriter : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    // The property of the application object that says why no scene may be
    // written here: a text, set by a host that shows somebody else's.
    static constexpr const char *REFUSED_PROPERTY = "clayCadWriteRefused";

    explicit CadWriter(QObject *parent = nullptr) : QObject(parent) {}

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
        \li \c metersPerWorldUnit: how long one unit of the scene is, 1 by default
        \li \c layer: the layer of what names none, \c "0" by default
        \li \c textHeight: how high a capital letter is of a label that has a
            size on the screen only, in units of the scene; by default 1 % of
            the size of everything
        \endlist

        Returns an object with \c ok, \c error (why not, when it is not ok),
        \c file (the path), \c parts (how many a reader finds), \c triangles and
        \c notWritten: a list of what is in the scene and not in the file,
        each with \c name, \c type, \c why and \c count.
    */
    Q_INVOKABLE QVariantMap save(QObject *what, const QVariant &file,
                                 const QVariantMap &options = {});
};
