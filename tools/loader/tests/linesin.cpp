// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "linesin.h"

#include <QCoreApplication>

#include <cstdio>
#include <mutex>
#include <thread>

// Not in the header: windows.h makes words like "near" and "far" macros
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <cerrno>
#include <unistd.h>
#endif

namespace {
// Waits for what comes next; 0 when the other side has closed
qsizetype readSome(char* to, int most)
{
#ifdef Q_OS_WIN
    // Past the C library, whose lock on stdin would hold up the program's end
    DWORD size = 0;
    return ::ReadFile(::GetStdHandle(STD_INPUT_HANDLE), to, DWORD(most), &size, nullptr) ? qsizetype(size) : 0;
#else
    ssize_t size;
    do
        size = ::read(STDIN_FILENO, to, size_t(most));
    while (size < 0 && errno == EINTR);
    return size > 0 ? size : 0;
#endif
}
} // namespace

// What the thread may touch. It waits until the program ends, longer than the
// one it works for may live.
struct LinesIn::Shared
{
    std::mutex mutex;
    LinesIn* to = nullptr;
};

LinesIn::LinesIn(std::function<void(const QString&)> act)
    : m_act(std::move(act)), m_shared(std::make_shared<Shared>())
{
    m_shared->to = this;
    std::thread([shared = m_shared] {
        char some[4096];
        for (;;) {
            const QByteArray came(some, readSome(some, sizeof some));
            const std::lock_guard<std::mutex> lock(shared->mutex);
            auto* to = shared->to;
            if (!to)
                return;
            QMetaObject::invokeMethod(&to->m_here, [to, came] { to->take(came); }, Qt::QueuedConnection);
            if (came.isEmpty())
                return;
        }
    }).detach();
}

LinesIn::~LinesIn()
{
    const std::lock_guard<std::mutex> lock(m_shared->mutex);
    m_shared->to = nullptr;
}

void LinesIn::take(const QByteArray& some)
{
    if (some.isEmpty()) {
        QCoreApplication::quit();
        return;
    }
    m_read += some;
    for (qsizetype end; (end = m_read.indexOf('\n')) >= 0;) {
        const QString line = QString::fromUtf8(m_read.left(end));
        m_read.remove(0, end + 1);
        m_act(line);
    }
}

void writeLine(const QByteArray& line)
{
#ifdef Q_OS_WIN
    // As text, the C library would make "\r\n" of the end
    [[maybe_unused]] static const int before = ::_setmode(::_fileno(stdout), _O_BINARY);
#endif
    const QByteArray whole = line + '\n';
    std::fwrite(whole.constData(), 1, size_t(whole.size()), stdout);
    std::fflush(stdout);
}
