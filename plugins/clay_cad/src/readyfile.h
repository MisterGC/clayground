// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "drawing.h"

#include <QByteArray>
#include <QString>

// A Drawing as a file of its own (#856): what a CAD file was read into, so that
// the next start, and whoever joins a session, needs no CAD file any more. It
// holds each shape once, where it stands, and the parts with their names,
// layers and attributes; the blocks too, which saving a scene needs (#857).
//
// It is no CAD format, and another version of Clayground may write another
// one: the file it was made from stays the one to keep.
//
// Like a CAD file it can come from a stranger. readReady() checks every count
// before it makes room for it and every number that points at something, and
// keeps to the limits of ReadOptions and to an amount of memory that goes by the
// size of the file.
namespace Clayground::Cad {

// What the name of such a file ends with
constexpr const char *kReadySuffix = ".claycad";

// What tells by which file, and how, a ready one was made: another one is needed
// when the source was saved again, for another tolerance, and after Clayground was
// updated, whose reader may see more in the same file. A number that says nothing
// of the source, as the file can go to somebody else.
QByteArray madeFrom(const QString &path, double tolerance);

// `madeFrom` is that, or any text up to 200 bytes.
QByteArray writeReady(const Drawing &drawing, const QByteArray &madeFrom);
// Complete or not at all: a reader never finds half a file
bool writeReadyFile(const QString &path, const Drawing &drawing, const QByteArray &madeFrom,
                    QString *error = nullptr);

// What the file says it was made from, read without the rest. Null when it is
// no such file or one of another version.
QByteArray readyMadeFrom(const QString &path);

// Takes out of a drawing what nobody needs to see it: the attributes of its parts,
// the numbers its entities have in the CAD file, its blocks, which only saving it
// needs, what the file's header says of its size, and shapes that stand nowhere.
// What is left are the shapes, where they stand, and the names, layers and colours
// of the parts.
void stripForOthers(Drawing &drawing);
// The same for a file, which then does not say either what it was made from. Null
// when it cannot be read, and `error` says why.
QByteArray readyForOthers(const QByteArray &content, QString *error = nullptr);
// Whether this begins as such a file does
bool isReady(const QByteArray &content);

ReadResult readReady(const QByteArray &content, const ReadOptions &options = {});
ReadResult readReadyFile(const QString &path, const ReadOptions &options = {});

} // namespace Clayground::Cad
