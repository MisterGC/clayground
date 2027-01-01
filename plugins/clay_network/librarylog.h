// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QDebug>
#include <QString>
#include <rtc/global.hpp>

namespace clay::network {

// For finding out why a connection does not come about (#869): with
// CLAY_NETWORK_LOG=1 the lines of libdatachannel go into the program's own log.
// They hold the addresses and the keys of a connection, so nothing but that
// variable turns them on.
inline void logLibraryIfAsked()
{
    static bool on = false;
    if (on || qEnvironmentVariableIntValue("CLAY_NETWORK_LOG") != 1)
        return;
    on = true;
    // Called on the library's threads
    rtc::InitLogger(rtc::LogLevel::Verbose, [](rtc::LogLevel, std::string line) {
        qInfo().noquote() << "RTC" << QString::fromStdString(line);
    });
}

} // namespace clay::network
