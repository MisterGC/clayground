// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Ties the live loader to the Dojo that started it: when the Dojo is gone, no
// matter how - killed, crashed, asked to quit - its loader ends too (#784).
// Nothing in here needs the Dojo to do something at its end, because a killed
// program does nothing any more; it is the system that notices.
//
// - macOS, Linux: the loader's standard input is a pipe the Dojo holds. The
//   system closes it together with the Dojo, and the loader sees its end.
// - Windows: a job object that the Dojo holds and is in itself. Every program
//   it starts is in it from its first moment, and the system ends them all
//   when the Dojo's handle is closed.

#pragma once

class QProcess;

namespace ClayLifeline {

// In the Dojo, before it starts a program
void hold();

// In the Dojo, on every loader, before QProcess::start()
void tie(QProcess& child);

// In the loader, first thing in main(). Does nothing in one that was started
// without a Dojo.
void follow();

} // namespace ClayLifeline
