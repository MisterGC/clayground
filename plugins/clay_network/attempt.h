// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QString>

// Why no network came about (#796), for whoever has to say it in words. Never
// for a host that refused a joiner, which is joinRefused (handshake.h).
namespace clay::network::attempt {

// The signaling server cannot be reached, or closed the connection
inline QString noServer() { return QStringLiteral("no-server"); }
// Another host is registered there under this code
inline QString codeTaken() { return QStringLiteral("code-taken"); }
// Nobody is registered there under this code
inline QString nobodyThere() { return QStringLiteral("nobody-there"); }
// The host is there, and no way to it was found
inline QString noConnection() { return QStringLiteral("no-connection"); }

// How long a host waits for the connection to somebody who found it. Longer
// than Network's connectionTimeout, after which a joiner gives up.
constexpr int kJoinerMs = 20000;

// How long a relay server has to give an address before it counts as one that
// does not answer (#797)
constexpr int kRelayMs = 10000;

} // namespace clay::network::attempt
