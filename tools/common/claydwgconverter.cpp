// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claydwgconverter.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace {

QVariantMap failed(const QString& text)
{
    return {{QStringLiteral("error"), text}};
}

// The last lines the program wrote, enough to say why it failed without
// pasting a whole log into the place where QML errors show.
QString lastLines(const QByteArray& out, int count)
{
    QStringList lines = QString::fromLocal8Bit(out).split(QLatin1Char('\n'),
                                                         Qt::SkipEmptyParts);
    for (auto& l : lines)
        l = l.trimmed();
    lines.removeAll(QString());
    if (lines.size() > count)
        lines = lines.mid(lines.size() - count);
    return lines.join(QStringLiteral(" | "));
}

} // namespace

ClayDwgConverter::ClayDwgConverter(const QString& command, QObject* parent)
    : QObject(parent),
      command_(command.trimmed())
{
}

QString ClayDwgConverter::outputFile(const QString& outputDir, const QString& dwgPath)
{
    const QFileInfo fi(dwgPath);
    const QByteArray hash = QCryptographicHash::hash(
        fi.absoluteFilePath().toUtf8(), QCryptographicHash::Sha1).toHex().left(8);
    return QDir(outputDir).filePath(
        QStringLiteral("%1-%2.dxf").arg(fi.completeBaseName(), QString::fromLatin1(hash)));
}

QVariantMap ClayDwgConverter::convert(const QString& dwgPath)
{
    const QFileInfo dwg(dwgPath);
    if (!dwg.isFile())
        return failed(QStringLiteral("no such file: %1").arg(dwgPath));
    emit fileUsed(dwg.absoluteFilePath());

    if (command_.isEmpty()) {
        return failed(QStringLiteral(
            "the dojo reads a DWG file through a converter program, and none is "
            "set: set the environment variable %1 to one - LibreDWG's dwg2dxf, "
            "for example - and start the dojo again")
                          .arg(QLatin1String(SETTING)));
    }
    if (outputDir_.isEmpty())
        return failed(QStringLiteral("no sandbox to convert it for"));

    const QString target = outputFile(outputDir_, dwg.absoluteFilePath());
    const QDateTime stamp = dwg.lastModified();
    {
        const QFileInfo current(target);
        if (current.isFile() && current.lastModified() == stamp)
            return {{QStringLiteral("file"), target}};
    }

    QStringList parts = QProcess::splitCommand(command_);
    if (parts.isEmpty())
        return failed(QStringLiteral("%1 names no program: \"%2\"")
                          .arg(QLatin1String(SETTING), command_));
    QString program = parts.takeFirst();
    const QString shown = QFileInfo(program).fileName();
    if (!QFileInfo(program).isAbsolute()) {
        const QString found = QStandardPaths::findExecutable(program);
        if (found.isEmpty()) {
            return failed(QStringLiteral(
                "the converter %1 names, \"%2\", is not on the PATH: install it "
                "or give its full path in %1")
                              .arg(QLatin1String(SETTING), program));
        }
        program = found;
    } else if (!QFileInfo(program).isExecutable()) {
        return failed(QStringLiteral(
            "the converter %1 names, \"%2\", is not a program that can be run")
                          .arg(QLatin1String(SETTING), program));
    }

    if (!QDir().mkpath(outputDir_))
        return failed(QStringLiteral("cannot create %1").arg(outputDir_));

    // Written beside the target first and moved over it once complete: a
    // converter that stops halfway leaves the last good file in place. Named
    // after the process too - two loaders on one sandbox (--instance) may
    // convert the same file at once.
    const QString partial = target.left(target.size() - 4)
        + QStringLiteral(".%1.part.dxf").arg(QCoreApplication::applicationPid());
    QFile::remove(partial);

    bool named = false;
    for (auto& a : parts) {
        if (a.contains(QLatin1String("{in}")))
            named = true;
        a.replace(QLatin1String("{in}"), dwg.absoluteFilePath());
        a.replace(QLatin1String("{out}"), partial);
    }
    if (!named)
        parts << QStringLiteral("-o") << partial << dwg.absoluteFilePath();

    QProcess p;
    p.setProgram(program);
    p.setArguments(parts);
    p.setWorkingDirectory(outputDir_);
    ++runs_;
    p.start();
    if (!p.waitForStarted()) {
        return failed(QStringLiteral("the converter %1 did not start: %2")
                          .arg(shown, p.errorString()));
    }
    if (!p.waitForFinished(TIMEOUT_MS)) {
        p.kill();
        p.waitForFinished();
        QFile::remove(partial);
        return failed(QStringLiteral("the converter %1 did not finish within %2 s")
                          .arg(shown).arg(TIMEOUT_MS / 1000));
    }
    const QByteArray out = p.readAllStandardError() + p.readAllStandardOutput();
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        QFile::remove(partial);
        const QString said = lastLines(out, 3);
        return failed(QStringLiteral("the converter %1 stopped with exit code %2%3")
                          .arg(shown)
                          .arg(p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1)
                          .arg(said.isEmpty() ? QString() : QStringLiteral(": ") + said));
    }
    if (QFileInfo(partial).size() <= 0) {
        QFile::remove(partial);
        return failed(QStringLiteral("the converter %1 exited without writing a file")
                          .arg(shown));
    }

    QFile::remove(target);
    if (!QFile::rename(partial, target)) {
        QFile::remove(partial);
        return failed(QStringLiteral("cannot write %1").arg(target));
    }
    {
        QFile f(target);
        if (f.open(QIODevice::ReadWrite))
            f.setFileTime(stamp, QFileDevice::FileModificationTime);
    }
    emit converted(dwg.absoluteFilePath(), target);
    return {{QStringLiteral("file"), target}};
}
