// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The program that turns a CAD file into another one, as whoever starts the
// dojo names it in an environment variable: a program, optionally with
// arguments, split like a shell command line. An argument that is {in} or {out}
// and nothing else stands for the file to read and the one to write; either
// inside a longer argument is refused. A program given by name is looked up in
// the absolute entries of PATH only.

#pragma once

#include <QString>
#include <QStringList>

struct ClayConverterCommand
{
    QString program;
    QString shown;              // the program's name in messages
    QStringList arguments;

    // Reads `command`, the value of the environment variable `setting`. Without
    // {in} in it, `usual` are its last arguments. Returns why it cannot be
    // run, written to be shown as it is, or nothing.
    QString read(const char* setting, const QString& command, const QString& in,
                 const QString& out, const QStringList& usual);

    // `program` in the absolute entries of PATH, empty when none has it.
    static QString findOnPath(const QString& program);
};
