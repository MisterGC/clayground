// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claydwgconverter.h"
#include "clayconvertercommand.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTimer>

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
    Run run;
    QVariantMap result;
    if (!prepare(dwgPath, &run, &result))
        return result;
    QProcess p;
    start(p, run);
    if (!p.waitForStarted()) {
        return failed(QStringLiteral("the converter %1 did not start: %2")
                          .arg(run.shown, p.errorString()));
    }
    if (!p.waitForFinished(TIMEOUT_MS)) {
        p.kill();
        p.waitForFinished();
        QFile::remove(run.partial);
        return failed(QStringLiteral("the converter %1 did not finish within %2 s")
                          .arg(run.shown).arg(TIMEOUT_MS / 1000));
    }
    return takeOver(p, run);
}

void ClayDwgConverter::convertLater(const QString& dwgPath)
{
    if (running_.contains(dwgPath))
        return;
    running_.insert(dwgPath);
    auto done = [this, dwgPath](const QVariantMap& result) {
        running_.remove(dwgPath);
        emit finished(dwgPath, result);
    };
    Run run;
    QVariantMap result;
    if (!prepare(dwgPath, &run, &result)) {
        QMetaObject::invokeMethod(this, [done, result] { done(result); },
                                  Qt::QueuedConnection);
        return;
    }
    // Deleted with this object while it runs, which ends the program
    auto* p = new QProcess(this);
    auto* timer = new QTimer(p);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, p, [p] {
        p->setProperty("tooSlow", true);
        p->kill();
    });
    connect(p, &QProcess::errorOccurred, this, [p, run, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;             // finished() follows
        p->deleteLater();
        done(failed(QStringLiteral("the converter %1 did not start: %2")
                        .arg(run.shown, p->errorString())));
    });
    connect(p, &QProcess::finished, this, [this, p, run, done] {
        p->deleteLater();
        // Saved again meanwhile: what was converted is not what is there
        if (QFileInfo(run.dwg).lastModified() != run.stamp) {
            QFile::remove(run.partial);
            running_.remove(run.asked);
            convertLater(run.asked);
            return;
        }
        if (p->property("tooSlow").toBool()) {
            QFile::remove(run.partial);
            done(failed(QStringLiteral("the converter %1 did not finish within %2 s")
                            .arg(run.shown).arg(TIMEOUT_MS / 1000)));
            return;
        }
        done(takeOver(*p, run));
    });
    timer->start(TIMEOUT_MS);
    start(*p, run);
}

void ClayDwgConverter::start(QProcess& process, const Run& run)
{
    process.setProgram(run.program);
    process.setArguments(run.arguments);
    process.setWorkingDirectory(outputDir_);
    ++runs_;
    process.start();
}

bool ClayDwgConverter::prepare(const QString& dwgPath, Run* run, QVariantMap* result)
{
    auto refused = [result](const QString& why) {
        *result = failed(why);
        return false;
    };
    const QFileInfo dwg(dwgPath);
    // Before the check whether it exists: a .dwg that is not there yet is
    // watched too, so the sandbox reloads when it arrives.
    emit fileUsed(dwg.absoluteFilePath());
    if (!dwg.isFile())
        return refused(QStringLiteral("no such file: %1").arg(dwgPath));

    if (command_.isEmpty()) {
        return refused(QStringLiteral(
            "the dojo reads a DWG file through a converter program, and none is "
            "set: set the environment variable %1 to one - LibreDWG's dwg2dxf, "
            "for example - and start the dojo again")
                          .arg(QLatin1String(SETTING)));
    }
    if (outputDir_.isEmpty())
        return refused(QStringLiteral("no sandbox to convert it for"));

    const QString target = outputFile(outputDir_, dwg.absoluteFilePath());
    const QDateTime stamp = dwg.lastModified();
    {
        const QFileInfo current(target);
        if (current.isFile() && current.lastModified() == stamp) {
            *result = {{QStringLiteral("file"), target}};
            return false;
        }
    }

    // Written beside the target first and moved over it once complete: a
    // converter that stops halfway leaves the last good file in place. Named
    // after the process too - two loaders on one sandbox (--instance) may
    // convert the same file at once.
    const QString partial = target.left(target.size() - 4)
        + QStringLiteral(".%1.part.dxf").arg(QCoreApplication::applicationPid());
    ClayConverterCommand command;
    const QString why = command.read(SETTING, command_, dwg.absoluteFilePath(), partial,
                                     {QStringLiteral("-o"), QStringLiteral("{out}"),
                                      QStringLiteral("{in}")});
    if (!why.isEmpty())
        return refused(why);
    if (!QDir().mkpath(outputDir_))
        return refused(QStringLiteral("cannot create %1").arg(outputDir_));
    QFile::remove(partial);

    *run = {dwgPath, dwg.absoluteFilePath(), target, partial,
            command.program, command.shown, command.arguments, stamp};
    return true;
}

QVariantMap ClayDwgConverter::takeOver(QProcess& p, const Run& run)
{
    const QByteArray out = p.readAllStandardError() + p.readAllStandardOutput();
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        QFile::remove(run.partial);
        const QString said = lastLines(out, 3);
        return failed(QStringLiteral("the converter %1 stopped with exit code %2%3")
                          .arg(run.shown)
                          .arg(p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1)
                          .arg(said.isEmpty() ? QString() : QStringLiteral(": ") + said));
    }
    if (QFileInfo(run.partial).size() <= 0) {
        QFile::remove(run.partial);
        return failed(QStringLiteral("the converter %1 exited without writing a file")
                          .arg(run.shown));
    }

    QFile::remove(run.target);
    if (!QFile::rename(run.partial, run.target)) {
        QFile::remove(run.partial);
        return failed(QStringLiteral("cannot write %1").arg(run.target));
    }
    {
        QFile f(run.target);
        if (f.open(QIODevice::ReadWrite))
            f.setFileTime(run.stamp, QFileDevice::FileModificationTime);
    }
    emit converted(run.dwg, run.target);
    return {{QStringLiteral("file"), run.target}};
}
