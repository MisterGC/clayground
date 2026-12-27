// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "notefile.h"
#include "notefiles.h"

QString NoteFile::folder() { return NoteFiles::folder(); }

QString NoteFile::path(const QString &folder, const QString &scene) { return NoteFiles::path(folder, scene); }

QVariantMap NoteFile::read(const QString &path) { return NoteFiles::read(path); }

bool NoteFile::write(const QString &path, const QString &text) { return NoteFiles::write(path, text); }

QString NoteFile::setAside(const QString &path, const QString &as) { return NoteFiles::setAside(path, as); }
