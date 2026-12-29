// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Text that leaves the Dojo or its live loader - to a console, a log file, the
// other of the two - or goes into the environment. On Windows Qt writes and
// reads both in the code page of the computer's language, so a path with an
// umlaut came out as other letters, and one with a letter the code page lacks
// was lost (#783). Here it is UTF-8 on every platform.

#pragma once

#include <QString>

namespace ClayUtf8 {

// Call first thing in main(): a Windows console then shows what the functions
// below write, and Qt's own messages go to stderr in UTF-8 as well. Does
// nothing on other platforms.
void setUp();

// One line, written in one piece: a console on Windows shows a letter only
// when its bytes arrive together.
void printOut(const QString& line);
void printErr(const QString& line);

// Sets a variable for this process and the ones it starts, in a way that
// qEnvironmentVariable() reads back unchanged.
bool setEnvironment(const char* name, const QString& value);

} // namespace ClayUtf8
