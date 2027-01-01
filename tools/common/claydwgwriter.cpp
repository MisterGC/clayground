// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claydwgwriter.h"
#include "clayconvertercommand.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTimer>

#include <filesystem>
#include <system_error>

ClayDwgWriter::ClayDwgWriter(const QString& command, QObject* parent)
    : QObject(parent),
      command_(command.trimmed())
{
}

void ClayDwgWriter::write(const QString& dxf, const QString& dwg,
                          const std::function<void(const QString&)>& done)
{
    if (command_.isEmpty()) {
        done(QStringLiteral("the dojo writes a DWG file through a converter program, and none is "
                            "set: set the environment variable %1 to one - LibreDWG's dxf2dwg, "
                            "for example - and start the dojo again")
                 .arg(QLatin1String(SETTING)));
        return;
    }
    const QFileInfo target(dwg);
    const QString partial = target.absolutePath()
        + QStringLiteral("/%1.%2.part.dwg").arg(target.completeBaseName())
              .arg(QCoreApplication::applicationPid());
    ClayConverterCommand command;
    const QString why = command.read(SETTING, command_, dxf, partial,
                                     {QStringLiteral("-y"), QStringLiteral("-o"),
                                      QStringLiteral("{out}"), QStringLiteral("{in}")});
    if (!why.isEmpty()) {
        done(why);
        return;
    }
    QFile::remove(partial);

    // Deleted with this object while it runs, which ends the program
    auto* p = new QProcess(this);
    auto* timer = new QTimer(p);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, p, [p] {
        p->setProperty("tooSlow", true);
        p->kill();
    });
    connect(p, &QProcess::errorOccurred, this, [p, command, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;             // finished() follows
        p->deleteLater();
        done(QStringLiteral("the converter %1 did not start: %2").arg(command.shown, p->errorString()));
    });
    connect(p, &QProcess::finished, this, [p, command, partial, dwg, done] {
        p->deleteLater();
        const QString out = QString::fromLocal8Bit(p->readAllStandardError() + p->readAllStandardOutput());
        QString failed;
        if (p->property("tooSlow").toBool())
            failed = QStringLiteral("did not finish within %1 s").arg(TIMEOUT_MS / 1000);
        else if (p->exitStatus() != QProcess::NormalExit || p->exitCode() != 0)
            failed = QStringLiteral("stopped with exit code %1: %2")
                         .arg(p->exitStatus() == QProcess::NormalExit ? p->exitCode() : -1)
                         .arg(out.trimmed().right(300));
        else if (QFileInfo(partial).size() <= 0)
            failed = QStringLiteral("exited without writing a file");
        if (!failed.isEmpty()) {
            QFile::remove(partial);
            done(QStringLiteral("the converter %1 %2").arg(command.shown, failed));
            return;
        }
        // In one step, so that an older one is there until this one is. Qt's own
        // rename does not go over a file.
        std::error_code error;
        std::filesystem::rename(partial.toStdU16String(), dwg.toStdU16String(), error);
        if (error) {
            QFile::remove(partial);
            done(QStringLiteral("cannot write %1").arg(dwg));
            return;
        }
        done({});
    });
    timer->start(TIMEOUT_MS);
    p->setWorkingDirectory(target.absolutePath());
    p->start(command.program, command.arguments);
}
