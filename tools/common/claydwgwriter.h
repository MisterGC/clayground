// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// ClayDwgWriter - makes a .dwg of a .dxf that Clayground wrote (#857).
//
// The other way round of ClayDwgConverter, and under the same rule: Clayground
// links no DWG library, and whoever starts the dojo names the program that does
// it, in the environment variable CLAY_DWG_WRITER - LibreDWG's dxf2dwg, for
// example. A scene cannot name it, and cannot ask for a .dwg either: only
// the person at the dojo and its inspector can.

#pragma once

#include <QObject>
#include <QString>
#include <functional>

class ClayDwgWriter : public QObject
{
    Q_OBJECT

public:
    static constexpr const char* SETTING = "CLAY_DWG_WRITER";
    static constexpr int TIMEOUT_MS = 120000;

    // `command` is the setting's value, as clayconvertercommand.h reads it.
    // Without {in}, dxf2dwg's "-y -o {out} {in}" is appended.
    explicit ClayDwgWriter(const QString& command, QObject* parent = nullptr);

    QString command() const { return command_; }

    // Calls `done` from the event loop, or at once when nothing can be
    // started: with why there is no `dwg`, or with nothing when there is one.
    // The file is written beside it first and moved over it once complete.
    void write(const QString& dxf, const QString& dwg, const std::function<void(const QString&)>& done);

private:
    QString command_;
};
