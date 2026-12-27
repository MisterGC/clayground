// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

/*!
    \internal
    The files SceneNotes keeps its notes in (#735): one for each scene, in a
    place from where they can be copied off a headset.
*/
class NoteFile : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    using QObject::QObject;

    // Where notes are kept unless somebody says otherwise. On Android it is the
    // app's folder that adb reads without root, from a release build too.
    Q_INVOKABLE static QString folder();
    // The file of a scene. Whatever its name is, it is one file in the folder.
    Q_INVOKABLE static QString path(const QString &folder, const QString &scene);

    // {exists, ok, text}: a file that is there and cannot be read is not ok
    Q_INVOKABLE static QVariantMap read(const QString &path);
    // All of it or nothing: when it fails, or the app ends in the middle, the
    // file is as it was.
    Q_INVOKABLE static bool write(const QString &path, const QString &text);
    // Copies a file to a free name beside it, before it is written over. The
    // name, empty when it could not be copied. The same content is kept once.
    // The names are the file's and `as`, and a number from the second one on.
    Q_INVOKABLE static QString setAside(const QString &path, const QString &as = QStringLiteral(".unreadable"));
};
