// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QString>

namespace ClayScene {

// A name for a sandbox that stays its own, for what is kept outside of it - the
// notes left in its scene (#735). Folder and file to be read, and a checksum of
// the whole path, as half of all sandboxes are a Sandbox.qml: the same file is
// the same name, another one, also in another checkout, is another.
//
// tools/quest-run/live_server.py makes the same one, for the app on the Quest.
QString sandboxName(const QString& file);

} // namespace ClayScene
