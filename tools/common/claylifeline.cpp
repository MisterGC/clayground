// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claylifeline.h"
#include "clayutf8.h"

#include <QProcess>
#include <QProcessEnvironment>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <cerrno>
#include <thread>
#include <unistd.h>
#endif

#ifdef Q_OS_WIN

void ClayLifeline::hold()
{
    // Never closed here: it is open for as long as this program runs
    HANDLE const job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    // This program goes into the job, and not each loader after its start:
    // the Dojo could end between the two
    if (!job
        || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits))
        || !AssignProcessToJobObject(job, GetCurrentProcess()))
        ClayUtf8::printErr(QString("ClayDojo: the live loader may stay when the Dojo is killed, "
                                   "no job object (error %1)").arg(GetLastError()));
}

void ClayLifeline::tie(QProcess&) {}

void ClayLifeline::follow() {}

#else

namespace {
// Says that standard input is the Dojo's pipe. A loader started by hand or by
// a test has another one, often at its end from the beginning.
constexpr const char* TIED = "CLAY_LOADER_TIED";
}

void ClayLifeline::hold() {}

void ClayLifeline::tie(QProcess& child)
{
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(TIED, "1");
    child.setProcessEnvironment(environment);
}

void ClayLifeline::follow()
{
    if (!qEnvironmentVariableIsSet(TIED))
        return;
    // Not for the programs the loader starts
    qunsetenv(TIED);
    // A thread of its own, and no orderly quit: a scene that keeps the main
    // thread busy must not keep the loader. The Dojo ends it as hard itself,
    // at every restart.
    std::thread([] {
        char ignored[64];
        ssize_t got;
        do
            got = read(STDIN_FILENO, ignored, sizeof(ignored));
        while (got > 0 || (got < 0 && errno == EINTR));
        _exit(0);
    }).detach();
}

#endif
