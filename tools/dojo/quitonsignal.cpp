// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "quitonsignal.h"

#include <QCoreApplication>
#include <QSocketNotifier>

#ifndef Q_OS_WIN

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>

namespace {

int wakeUp[2] = {-1, -1};

// Nearly nothing is allowed in a signal handler, writing to a pipe is
void onSignal(int)
{
    auto const before = errno;
    char const byte = 1;
    [[maybe_unused]] auto const written = write(wakeUp[1], &byte, 1);
    errno = before;
}

} // namespace

void quitOnSignal()
{
    if (pipe(wakeUp) != 0)
        return;
    for (int end : wakeUp)
        fcntl(end, F_SETFD, FD_CLOEXEC);

    auto* notifier = new QSocketNotifier(wakeUp[0], QSocketNotifier::Read, qApp);
    QObject::connect(notifier, &QSocketNotifier::activated, qApp, [notifier] {
        notifier->setEnabled(false);
        QCoreApplication::exit(0);
    });

    for (int number : {SIGTERM, SIGINT, SIGHUP}) {
        struct sigaction action = {};
        // Started with nohup, or in the background of a script: stays ignored
        if (sigaction(number, nullptr, &action) == 0 && action.sa_handler == SIG_IGN)
            continue;
        action = {};
        action.sa_handler = onSignal;
        action.sa_flags = SA_RESTART | SA_RESETHAND;
        sigemptyset(&action.sa_mask);
        sigaction(number, &action, nullptr);
    }
}

#else

void quitOnSignal() {}

#endif
