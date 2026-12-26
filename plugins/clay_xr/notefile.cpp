// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "notefile.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

QString NoteFile::folder()
{
    // Where a tool or a test keeps what an app stores (tools/scene/claystorage.h)
    const QString told = qEnvironmentVariable("CLAY_STORAGE_DIR");
    if (!told.isEmpty())
        return told + QStringLiteral("/notes");
#ifdef Q_OS_ANDROID
    // Android/data/<app>/files on the shared storage. The app's private folder,
    // which AppDataLocation is, can only be read from a build for debugging.
    const auto place = QStandardPaths::GenericDataLocation;
#else
    const auto place = QStandardPaths::AppDataLocation;
#endif
    return QStandardPaths::writableLocation(place) + QStringLiteral("/notes");
}

QString NoteFile::path(const QString &folder, const QString &scene)
{
    // Letters and digits stay readable; everything else, a slash first of all,
    // becomes its number. A long name ends in a checksum of all of it.
    QString name = QString::fromLatin1(QUrl::toPercentEncoding(scene));
    if (name.size() > 120)
        name = name.left(100) + QLatin1Char('-')
             + QString::fromLatin1(QCryptographicHash::hash(scene.toUtf8(), QCryptographicHash::Sha256)
                                       .toHex().left(8));
    return folder + QLatin1Char('/') + name + QStringLiteral(".json");
}

QVariantMap NoteFile::read(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return {{"exists", false}, {"ok", true}, {"text", QString()}};
    if (!file.open(QIODevice::ReadOnly))
        return {{"exists", true}, {"ok", false}, {"text", QString()}};
    const QByteArray content = file.readAll();
    return {{"exists", true}, {"ok", file.error() == QFileDevice::NoError},
            {"text", QString::fromUtf8(content)}};
}

bool NoteFile::write(const QString &path, const QString &text)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    // Written beside it and put in its place once it is complete
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) >= 0 && file.commit();
}

QString NoteFile::setAside(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray content = file.readAll();
    file.close();
    for (int n = 1; n < 1000; ++n) {
        const QString name = path + QStringLiteral(".unreadable")
                           + (n > 1 ? QString::number(n) : QString());
        QFile kept(name);
        if (!kept.exists())
            return QFile::copy(path, name) ? name : QString();
        if (kept.open(QIODevice::ReadOnly) && kept.readAll() == content)
            return name;
    }
    return {};
}
