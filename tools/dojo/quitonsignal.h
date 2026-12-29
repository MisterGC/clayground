// (c) Clayground Contributors - MIT License, see "LICENSE" file

#pragma once

// Lets SIGTERM, SIGINT (Ctrl+C) and SIGHUP (a closed terminal) end the Dojo the
// way closing its window does, with exit code 0 (#784). A second one of the same
// kind ends it at once. Call it once the application object is there.
//
// Does nothing on Windows, where a program is asked by closing its window
// (`taskkill /PID <pid>` does that).
void quitOnSignal();
