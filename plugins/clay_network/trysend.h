// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QDebug>
#include <exception>
#include <rtc/websocket.hpp>

namespace clay::network {

// A signaling socket is closed on a thread of libdatachannel, so it can be
// closed before what it said is read here, and also right after isOpen() said
// yes. send() throws then, as it does for a message that is too long, and out
// of a slot that ends the program (#833). False when nothing was sent.
inline bool trySend(rtc::WebSocket &socket, const QByteArray &text)
{
    try {
        socket.send(text.toStdString());
        return true;
    } catch (const std::exception &e) {
        qWarning() << "Signaling: a message was not sent:" << e.what();
        return false;
    }
}

} // namespace clay::network
