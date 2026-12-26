// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claysandboxname.h"

#include <QCryptographicHash>
#include <QFileInfo>

QString ClayScene::sandboxName(const QString& file)
{
    const QFileInfo info(file);
    // Without links, so that every way to the file gives one name
    const QString real = info.canonicalFilePath();
    const QFileInfo found(real.isEmpty() ? info.absoluteFilePath() : real);
    const QByteArray sum = QCryptographicHash::hash(found.filePath().toUtf8(), QCryptographicHash::Sha256);
    return QFileInfo(found.path()).fileName() + QLatin1Char('-') + found.completeBaseName()
         + QLatin1Char('-') + QString::fromLatin1(sum.toHex().left(8));
}
