// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QPointer>
#include <QThread>
#include <QtGlobal>
#include <chrono>

// When a message was logged (#799): one from another thread arrives later than
// that. In nanoseconds, of a clock that never goes back.
inline qint64 loggedNow()
{
    return std::chrono::nanoseconds(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// When and by which thread: each engine reads its files on a thread of its own,
// which ends with the engine (#859). Made where the message is logged.
struct Logged
{
    qint64 at = loggedNow();
    QPointer<QThread> thread = QThread::currentThread();

    bool threadEnded() const { return thread.isNull(); }
};
