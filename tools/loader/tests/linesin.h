// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// How the processes of a session test talk to the test: it writes lines to
// their standard input and reads theirs.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

// Does `act` with every line that comes in, in the thread this was made in, and
// ends the program when no more can come. A thread of its own waits for them,
// because Windows cannot watch a pipe as QSocketNotifier does (#787).
class LinesIn
{
public:
    explicit LinesIn(std::function<void(const QString&)> act);
    ~LinesIn();

private:
    struct Shared;

    void take(const QByteArray& some);

    std::function<void(const QString&)> m_act;
    QByteArray m_read;
    std::shared_ptr<Shared> m_shared;
    // Last, so that nothing is taken any more once the rest is gone
    QObject m_here;
};

// Writes a line at once, and ends it with "\n" on Windows as well
void writeLine(const QByteArray& line);
