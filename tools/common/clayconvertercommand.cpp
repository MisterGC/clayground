// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "clayconvertercommand.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

QString ClayConverterCommand::findOnPath(const QString& program)
{
    // Only the absolute entries of PATH. A relative one - ".", an empty
    // entry, "bin" - is resolved against the loader's working directory,
    // which is often the sandbox's folder, and would run a program the
    // sandbox brings under the name the setting gives.
    QStringList dirs;
    const QStringList entries = qEnvironmentVariable("PATH").split(QDir::listSeparator());
    for (auto const& e : entries) {
        if (!e.isEmpty() && QDir::isAbsolutePath(e))
            dirs << e;
    }
    if (dirs.isEmpty())
        return {};
    return QStandardPaths::findExecutable(program, dirs);
}

QString ClayConverterCommand::read(const char* setting, const QString& command, const QString& in,
                                   const QString& out, const QStringList& usual)
{
    arguments = QProcess::splitCommand(command);
    if (arguments.isEmpty())
        return QStringLiteral("%1 names no program: \"%2\"").arg(QLatin1String(setting), command);
    program = arguments.takeFirst();
    // {in} and {out} stand for a whole argument, never for a piece of one:
    // inside a longer argument - a shell's -c string, say - the file name the
    // sandbox chose would become part of a command.
    for (auto const& a : std::as_const(arguments)) {
        for (auto const& mark : {QStringLiteral("{in}"), QStringLiteral("{out}")}) {
            if (a.contains(mark) && a != mark) {
                return QStringLiteral(
                    "%1: %2 is replaced only as an argument of its own, not "
                    "inside \"%3\"")
                    .arg(QLatin1String(setting), mark, a);
            }
        }
    }

    shown = QFileInfo(program).fileName();
    if (!QFileInfo(program).isAbsolute()) {
        // A name alone, looked up on the PATH; a relative path such as
        // ./dwg2dxf would be resolved against the working directory
        if (program.contains(QLatin1Char('/')) || program.contains(QLatin1Char('\\'))) {
            return QStringLiteral(
                "the converter %1 names, \"%2\", is a relative path: give a "
                "program on the PATH or its full path")
                .arg(QLatin1String(setting), program);
        }
        const QString found = findOnPath(program);
        if (found.isEmpty()) {
            return QStringLiteral(
                "the converter %1 names, \"%2\", is not on the PATH: install it "
                "or give its full path in %1")
                .arg(QLatin1String(setting), program);
        }
        program = found;
    } else if (!QFileInfo(program).isExecutable()) {
        return QStringLiteral(
            "the converter %1 names, \"%2\", is not a program that can be run")
            .arg(QLatin1String(setting), program);
    }

    if (!arguments.contains(QStringLiteral("{in}")))
        arguments << usual;
    for (auto& a : arguments) {
        if (a == QLatin1String("{in}"))
            a = in;
        else if (a == QLatin1String("{out}"))
            a = out;
    }
    return {};
}
