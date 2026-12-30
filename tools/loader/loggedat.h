// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QtGlobal>
#include <chrono>

// When a message was logged (#799): one from another thread arrives later than
// that. In nanoseconds, of a clock that never goes back.
inline qint64 loggedNow()
{
    return std::chrono::nanoseconds(std::chrono::steady_clock::now().time_since_epoch()).count();
}
