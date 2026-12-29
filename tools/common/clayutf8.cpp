// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "clayutf8.h"

#include <QtLogging>

#include <cstdio>
#include <cstdlib>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

void print(FILE* stream, const QString& line)
{
    auto const bytes = (line + QLatin1Char('\n')).toUtf8();
    fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stream);
    fflush(stream);
}

#ifdef Q_OS_WIN
void onMessage(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    print(stderr, qFormatLogMessage(type, context, message));
}
#endif

} // namespace

void ClayUtf8::setUp()
{
#ifdef Q_OS_WIN
    SetConsoleOutputCP(CP_UTF8);
    qInstallMessageHandler(onMessage);
#endif
}

void ClayUtf8::printOut(const QString& line)
{
    print(stdout, line);
}

void ClayUtf8::printErr(const QString& line)
{
    print(stderr, line);
}

bool ClayUtf8::setEnvironment(const char* name, const QString& value)
{
#ifdef Q_OS_WIN
    // Not qputenv(): it takes bytes in the code page, which has no place for
    // most letters
    return _wputenv_s(reinterpret_cast<const wchar_t*>(QString::fromLatin1(name).utf16()),
                      reinterpret_cast<const wchar_t*>(value.utf16())) == 0;
#else
    return qputenv(name, value.toLocal8Bit());
#endif
}
