// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "../../plugins/clay_xr/notefiles.h"

#include <QObject>

// The NoteFile of the SceneNotes that a session takes along (NoteFile.qml):
// the same files as in Clayground.Xr, whose own type is not there in a build
// without Qt's VR module.
class SessionNoteFile : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    Q_INVOKABLE static QString folder() { return NoteFiles::folder(); }
    Q_INVOKABLE static QString path(const QString& folder, const QString& scene) { return NoteFiles::path(folder, scene); }
    Q_INVOKABLE static QVariantMap read(const QString& path) { return NoteFiles::read(path); }
    Q_INVOKABLE static bool write(const QString& path, const QString& text) { return NoteFiles::write(path, text); }
    Q_INVOKABLE static QString setAside(const QString& path, const QString& as = QStringLiteral(".unreadable"))
    {
        return NoteFiles::setAside(path, as);
    }
};
