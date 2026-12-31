// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "signaling_local.h"
#include "testhooks.h"
#include "trysend.h"
#include <rtc/rtc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QDebug>

using clay::network::trySend;

// ============================================================================
// LocalSignalingServer - PeerJS-compatible signaling server for LAN
// ============================================================================

LocalSignalingServer::LocalSignalingServer(QObject *parent)
    : QObject(parent)
{
}

LocalSignalingServer::~LocalSignalingServer()
{
    stop();
}

bool LocalSignalingServer::start(uint16_t port)
{
    if (running_) {
        return true;
    }

    try {
        rtc::WebSocketServer::Configuration config;
        config.port = port;
        config.enableTls = false;
        // IPv4 only, as a LAN code is. Listening on IPv6 and IPv4 at once,
        // libdatachannel's default, macOS hands out a "free" port that
        // another program has on 127.0.0.1: 26 of 4000 with 85 such programs
        // running, none this way. The host then reached that program instead
        // of itself, and opening the network failed.
        config.bindAddress = "0.0.0.0";

        server_ = std::make_shared<rtc::WebSocketServer>(config);

        // libdatachannel calls these from its own threads: each one only
        // queues its work here, so sockets_ and clients_ have one owner
        server_->onClient([this](std::shared_ptr<rtc::WebSocket> ws) {
            rtc::WebSocket *key = ws.get();
            {
                std::lock_guard lock(acceptedMutex_);
                accepted_.insert(key, ws);
            }
            QMetaObject::invokeMethod(this, [this, key]() {
                std::lock_guard lock(acceptedMutex_);
                // Gone if the server was stopped in between
                if (auto accepted = accepted_.take(key)) {
                    sockets_.insert(key, Socket{accepted});
                }
            }, Qt::QueuedConnection);

            ws->onMessage([this, key](auto message) {
                if (std::holds_alternative<std::string>(message)) {
                    std::string msg = std::get<std::string>(message);
                    QMetaObject::invokeMethod(this, [this, key, msg]() {
                        onSocketMessage(key, msg);
                    }, Qt::QueuedConnection);
                }
            });

            ws->onError([](std::string error) {
                qWarning() << "LocalSignalingServer: Client error:" << QString::fromStdString(error);
            });

            // Until the close is handled the socket stays in sockets_, so
            // its address cannot be reused by a new one in the meantime
            ws->onClosed([this, key]() {
                QMetaObject::invokeMethod(this, [this, key]() {
                    onSocketClosed(key);
                }, Qt::QueuedConnection);
            });
        });

        port_ = server_->port();
        running_ = true;
        qDebug() << "LocalSignalingServer: Started on port" << port_;
        return true;

    } catch (const std::exception &e) {
        qWarning() << "LocalSignalingServer: Failed to start:" << e.what();
        emit errorOccurred(QString::fromStdString(e.what()));
        return false;
    }
}

void LocalSignalingServer::setSecret(const QString &secret)
{
    secret_ = secret;
}

void LocalSignalingServer::stop()
{
    if (server_) {
        // Waits for its thread, so no socket is accepted after this
        server_->stop();
        server_.reset();
    }
    {
        std::lock_guard lock(acceptedMutex_);
        for (auto it = accepted_.cbegin(); it != accepted_.cend(); ++it) {
            sockets_.insert(it.key(), Socket{it.value()});
        }
        accepted_.clear();
    }
    // Their callbacks hold a raw this; nothing may arrive after we are gone
    for (const Socket &socket : std::as_const(sockets_)) {
        socket.ws->resetCallbacks();
        socket.ws->close();
    }
    sockets_.clear();
    clients_.clear();
    running_ = false;
    port_ = 0;
}

bool LocalSignalingServer::isRunning() const
{
    return running_;
}

uint16_t LocalSignalingServer::port() const
{
    return port_;
}

QStringList LocalSignalingServer::clientIds() const
{
    return clients_.keys();
}

int LocalSignalingServer::openSocketCount() const
{
    return sockets_.size();
}

void LocalSignalingServer::onSocketMessage(rtc::WebSocket *key, const std::string &message)
{
    auto it = sockets_.find(key);
    if (it == sockets_.end() || it->refused) {
        return;
    }
    // The first message identifies the peer
    if (it->peerId.isEmpty() && !registerSocket(*it, message)) {
        return;
    }
    // Looked up again: registering emits, and a slot may change sockets_
    onClientMessage(sockets_.value(key).peerId, message);
}

void LocalSignalingServer::onSocketClosed(rtc::WebSocket *key)
{
    Socket socket = sockets_.take(key);
    // Only the socket that holds the id gives it back
    if (socket.peerId.isEmpty() || clients_.value(socket.peerId) != key) {
        return;
    }
    clients_.remove(socket.peerId);
    qDebug() << "LocalSignalingServer: Client" << socket.peerId << "closed";
    emit clientDisconnected(socket.peerId);
}

namespace {
// Takes as long whatever the first mismatching character
bool sameSecret(const QString &a, const QString &b)
{
    if (a.size() != b.size()) {
        return false;
    }
    char16_t diff = 0;
    for (qsizetype i = 0; i < a.size(); ++i) {
        diff |= a[i].unicode() ^ b[i].unicode();
    }
    return diff == 0;
}
}

bool LocalSignalingServer::registerSocket(Socket &socket, const std::string &message)
{
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(message));
    QJsonObject obj = doc.isObject() ? doc.object() : QJsonObject();

    // The LAN code carries a secret; a joiner that does not know it never
    // gets registered or relayed (#293)
    if (!secret_.isEmpty() && !sameSecret(obj["secret"].toString(), secret_)) {
        refuse(socket, "ERROR", "Wrong LAN code");
        qWarning() << "LocalSignalingServer: Rejected client with wrong secret";
        return false;
    }

    QString peerId = obj["id"].toString();
    if (peerId.isEmpty()) {
        peerId = QUuid::createUuid().toString(QUuid::Id128).left(16);
    }
    // An id belongs to the first socket that registered it, until that one
    // closes: whoever has the code must not take over HOST, or any joiner,
    // and receive the offers meant for it (#321)
    if (clients_.contains(peerId)) {
        refuse(socket, "ID-TAKEN", QString("ID \"%1\" is taken").arg(peerId));
        qWarning() << "LocalSignalingServer: Refused client claiming taken id" << peerId;
        return false;
    }

    // Send OPEN message to confirm registration
    QJsonObject openMsg;
    openMsg["type"] = "OPEN";
    openMsg["id"] = peerId;
    // Gone already, it takes no id
    if (!trySend(*socket.ws, QJsonDocument(openMsg).toJson(QJsonDocument::Compact))) {
        socket.refused = true;
        socket.ws->close();
        return false;
    }

    socket.peerId = peerId;
    clients_.insert(peerId, socket.ws.get());
    qDebug() << "LocalSignalingServer: Client registered as" << peerId;
    emit clientConnected(peerId);
    return true;
}

void LocalSignalingServer::refuse(Socket &socket, const QString &type, const QString &msg)
{
    socket.refused = true;
    QJsonObject err;
    err["type"] = type;
    err["payload"] = QJsonObject{{"msg", msg}};
    trySend(*socket.ws, QJsonDocument(err).toJson(QJsonDocument::Compact));
    socket.ws->close();
}

void LocalSignalingServer::onClientMessage(const QString &peerId, const std::string &message)
{
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(message));
    if (!doc.isObject()) {
        return;
    }

    QJsonObject obj = doc.object();
    QString type = obj["type"].toString();

    if (type == "HEARTBEAT") {
        // Respond to heartbeat
        sendToClient(peerId, QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
        return;
    }

    // Forward OFFER, ANSWER, CANDIDATE to target peer
    QString dst = obj["dst"].toString();
    if (dst.isEmpty()) {
        return;
    }

    // Add source ID and forward
    obj["src"] = peerId;
    QString forwardMsg = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    sendToClient(dst, forwardMsg);
}

void LocalSignalingServer::sendToClient(const QString &peerId, const QString &message)
{
    auto it = sockets_.find(clients_.value(peerId));
    if (it == sockets_.end()) {
        return;
    }

    if (it->ws->isOpen())
        trySend(*it->ws, message.toUtf8());
}

// ============================================================================
// LocalSignalingClient - Connects to LocalSignalingServer
// ============================================================================

LocalSignalingClient::LocalSignalingClient(QObject *parent)
    : QObject(parent)
{
}

LocalSignalingClient::~LocalSignalingClient()
{
    disconnect();
}

void LocalSignalingClient::connect(const QString &host, uint16_t port, const QString &peerId,
                                   const QString &secret)
{
    if (ws_) {
        disconnect();
    }

    peerId_ = peerId.isEmpty() ? QUuid::createUuid().toString(QUuid::Id128).left(16) : peerId;
    secret_ = secret;
    closedByUs_ = false;
    errorReported_ = false;

    // Connect to local signaling server
    QString url = QString("ws://%1:%2/peerjs?id=%3").arg(host).arg(port).arg(peerId_);
    qDebug() << "LocalSignalingClient: Connecting to" << url;

    rtc::WebSocket::Configuration config;
    ws_ = std::make_shared<rtc::WebSocket>(config);

    ws_->onOpen([this]() {
        QMetaObject::invokeMethod(this, [this]() { onWsOpen(); }, Qt::QueuedConnection);
    });

    ws_->onMessage([this](auto message) {
        if (std::holds_alternative<std::string>(message)) {
            std::string msg = std::get<std::string>(message);
            QMetaObject::invokeMethod(this, [this, msg]() { onWsMessage(msg); }, Qt::QueuedConnection);
        }
    });

    ws_->onError([this](std::string error) {
        QMetaObject::invokeMethod(this, [this, error]() { onWsError(error); }, Qt::QueuedConnection);
    });

    ws_->onClosed([this]() {
        CLAY_NETWORK_CLOSE_HOOK(this);
        QMetaObject::invokeMethod(this, [this]() { onWsClosed(); }, Qt::QueuedConnection);
    });

    ws_->open(url.toStdString());
}

void LocalSignalingClient::disconnect()
{
    closedByUs_ = true;
    if (ws_) {
        // Their callbacks hold a raw this, and the socket reports Closed on
        // libdatachannel's thread after close() returned. Dropping the last
        // rtc::WebSocket resets them too, but only if ws_ is the last one;
        // this does not rely on it. It waits for a callback running now (#359)
        ws_->resetCallbacks();
        ws_->close();
        ws_.reset();
    }
    connected_ = false;
    peerId_.clear();
}

bool LocalSignalingClient::isConnected() const
{
    return connected_;
}

QString LocalSignalingClient::peerId() const
{
    return peerId_;
}

void LocalSignalingClient::onWsOpen()
{
    qDebug() << "LocalSignalingClient: WebSocket opened, sending ID message";

    // Send identification message
    QJsonObject idMsg;
    idMsg["id"] = peerId_;
    if (!secret_.isEmpty())
        idMsg["secret"] = secret_;
    trySend(*ws_, QJsonDocument(idMsg).toJson(QJsonDocument::Compact));
}

void LocalSignalingClient::onWsMessage(const std::string &message)
{
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(message));
    if (!doc.isObject()) {
        return;
    }

    QJsonObject obj = doc.object();
    QString type = obj["type"].toString();

    if (type == "OPEN") {
        connected_ = true;
        QString assignedId = obj["id"].toString();
        if (!assignedId.isEmpty()) {
            peerId_ = assignedId;
        }
        qDebug() << "LocalSignalingClient: Connected as" << peerId_;
        emit connected(peerId_);
    }
    else if (type == "OFFER") {
        QString fromId = obj["src"].toString();
        QJsonObject payload = obj["payload"].toObject();
        QString connectionId = payload["connectionId"].toString();
        QString sdp = payload["sdp"].toObject()["sdp"].toString();
        if (sdp.isEmpty() && payload["sdp"].isString()) {
            sdp = payload["sdp"].toString();
        }
        emit offerReceived(fromId, sdp, connectionId);
    }
    else if (type == "ANSWER") {
        QString fromId = obj["src"].toString();
        QJsonObject payload = obj["payload"].toObject();
        QString sdp = payload["sdp"].toObject()["sdp"].toString();
        emit answerReceived(fromId, sdp);
    }
    else if (type == "CANDIDATE") {
        QString fromId = obj["src"].toString();
        QJsonObject payload = obj["payload"].toObject();
        QJsonObject candidate = payload["candidate"].toObject();
        QString candidateStr = candidate["candidate"].toString();
        QString mid = candidate["sdpMid"].toString();
        emit candidateReceived(fromId, candidateStr, mid);
    }
    else if (type == "REJECT") {
        QString reason = obj["payload"].toObject()["reason"].toString();
        emit rejected(reason.isEmpty() ? "Connection rejected" : reason);
    }
    else if (type == "ERROR" || type == "ID-TAKEN") {
        QString errorMsg = obj["payload"].toObject()["msg"].toString();
        errorReported_ = true;
        emit errorOccurred(errorMsg);
    }
}

void LocalSignalingClient::onWsError(const std::string &error)
{
    qWarning() << "LocalSignalingClient: WebSocket error:" << QString::fromStdString(error);
    emit errorOccurred(QString::fromStdString(error));
}

void LocalSignalingClient::onWsClosed()
{
    qDebug() << "LocalSignalingClient: WebSocket closed";
    bool wasRegistered = connected_;
    connected_ = false;
    // Closed before the server ever registered us (it turns away joiners
    // whose LAN code is wrong): report it instead of waiting for the timeout
    if (!wasRegistered && !closedByUs_ && !errorReported_)
        emit errorOccurred("Signaling server closed the connection (wrong LAN code?)");
    emit disconnected();
}

void LocalSignalingClient::sendMessage(const QString &type, const QString &targetId, const QVariantMap &payload)
{
    if (!ws_ || !ws_->isOpen()) {
        qWarning() << "LocalSignalingClient: Cannot send, WebSocket not open";
        return;
    }

    QJsonObject msg;
    msg["type"] = type;
    msg["dst"] = targetId;
    msg["payload"] = QJsonObject::fromVariantMap(payload);

    trySend(*ws_, QJsonDocument(msg).toJson(QJsonDocument::Compact));
}

void LocalSignalingClient::sendOffer(const QString &targetId, const QString &sdp)
{
    QVariantMap payload;
    QVariantMap sdpObj;
    sdpObj["type"] = "offer";
    sdpObj["sdp"] = sdp;
    payload["sdp"] = sdpObj;
    payload["type"] = "data";
    payload["connectionId"] = peerId_ + "_" + targetId;
    payload["label"] = peerId_ + "_" + targetId;
    payload["reliable"] = true;
    payload["serialization"] = "json";

    sendMessage("OFFER", targetId, payload);
}

void LocalSignalingClient::sendAnswer(const QString &targetId, const QString &sdp, const QString &connectionId)
{
    QVariantMap payload;
    QVariantMap sdpObj;
    sdpObj["type"] = "answer";
    sdpObj["sdp"] = sdp;
    payload["sdp"] = sdpObj;
    payload["type"] = "data";
    payload["connectionId"] = connectionId;

    sendMessage("ANSWER", targetId, payload);
}

void LocalSignalingClient::sendCandidate(const QString &targetId, const QString &candidate, const QString &mid)
{
    QVariantMap payload;
    QVariantMap candidateObj;
    candidateObj["candidate"] = candidate;
    candidateObj["sdpMid"] = mid;
    candidateObj["sdpMLineIndex"] = 0;
    payload["candidate"] = candidateObj;
    payload["type"] = "data";
    payload["connectionId"] = peerId_ + "_" + targetId;

    sendMessage("CANDIDATE", targetId, payload);
}

void LocalSignalingClient::sendReject(const QString &targetId, const QString &connectionId)
{
    QVariantMap payload;
    payload["type"] = "data";
    payload["connectionId"] = connectionId;
    payload["reason"] = "Network full";

    sendMessage("REJECT", targetId, payload);
}
