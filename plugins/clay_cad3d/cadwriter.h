// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QString>
#include <QVariant>
#include <qqmlregistration.h>

// What an object of a scene says about itself for a CAD file: CadPart.layer
class CadPart : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("CadPart is attached to a Node: CadPart.layer: \"Walls\"")
    QML_ATTACHED(CadPart)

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

// Writes a 3D scene, or a part of it, as a CAD file (#857)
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

    Q_INVOKABLE QVariantMap save(QObject *what, const QVariant &file,
                                 const QVariantMap &options = {});
};
