// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "meetingserver.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QTimer>
#include <QUrlQuery>
#include <QWebSocket>
#include <utility>

MeetingServer::MeetingServer()
{
    if (!start() || !m_stun.bind(QHostAddress::LocalHost))
        qFatal("the meeting server cannot listen");
}

bool MeetingServer::start()
{
    m_server = std::make_unique<QWebSocketServer>(QStringLiteral("meeting"), QWebSocketServer::NonSecureMode);
    connect(m_server.get(), &QWebSocketServer::newConnection, this, &MeetingServer::came);
    if (!m_server->listen(QHostAddress::LocalHost, m_port))
        return false;
    m_port = m_server->serverPort();
    return true;
}

void MeetingServer::stop()
{
    const auto clients = std::exchange(m_clients, {});
    for (auto* client : clients) {
        client->disconnect(this);
        client->abort();
        client->deleteLater();
    }
    m_server.reset();
}

void MeetingServer::use() const
{
    use("stun:127.0.0.1:" + QByteArray::number(m_stun.localPort()));
}

void MeetingServer::use(const QByteArray& stun) const
{
    qputenv("CLAY_SESSION_MEETING", url().toLatin1());
    qputenv("CLAY_SESSION_STUN", stun);
}

QString MeetingServer::url() const
{
    return QStringLiteral("ws://127.0.0.1:%1/peerjs").arg(m_port);
}

int MeetingServer::asked()
{
    while (m_stun.hasPendingDatagrams()) {
        m_stun.readDatagram(nullptr, 0);
        ++m_asked;
    }
    return m_asked;
}

void MeetingServer::sayToAll(const QJsonObject& message)
{
    for (auto* client : std::as_const(m_clients))
        client->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

bool MeetingServer::knows(const QString& code) const
{
    for (int i = 0; i + 8 <= code.size(); ++i)
        if (m_heard.contains(code.mid(i, 8).toLatin1()))
            return true;
    return false;
}

void MeetingServer::came()
{
    while (auto* socket = m_server->nextPendingConnection()) {
        ++m_asked;
        socket->setParent(this);
        m_heard += socket->requestUrl().toEncoded() + '\n';
        const QString id = QUrlQuery(socket->requestUrl()).queryItemValue("id");
        if (m_taken.contains(id) || m_clients.contains(id)) {
            socket->sendTextMessage(R"({"type":"ID-TAKEN","payload":{"msg":"ID is taken"}})");
            socket->close();
            socket->deleteLater();
            continue;
        }
        m_clients.insert(id, socket);
        connect(socket, &QWebSocket::textMessageReceived, this, [this, id](const QString& text) { route(id, text); });
        connect(socket, &QWebSocket::disconnected, this, [this, id, socket] {
            if (m_clients.value(id) == socket)
                m_clients.remove(id);
            socket->deleteLater();
        });
        socket->sendTextMessage(R"({"type":"OPEN"})");
    }
}

bool MeetingServer::pass(const QJsonObject& message)
{
    auto* to = m_clients.value(message["dst"].toString());
    if (to)
        to->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
    return to != nullptr;
}

void MeetingServer::route(const QString& from, const QString& text)
{
    m_heard += text.toUtf8() + '\n';
    QJsonObject message = QJsonDocument::fromJson(text.toUtf8()).object();
    if (message["type"].toString() == QLatin1String("HEARTBEAT"))
        return;
    message["src"] = from;
    const QString id = message["payload"].toObject()["connectionId"].toString();
    const QString type = message["type"].toString();
    if (type == QLatin1String("OFFER"))
        m_offers.insert(id);
    if (type == QLatin1String("CANDIDATE") && !m_offers.contains(id)) {
        ++m_strays;
        return;
    }
    if (!cheat(message))
        return;
    if (pass(message))
        return;
    // A real one waits 5 s for them to come
    QTimer::singleShot(100, this, [this, message] {
        pass({{"type", "EXPIRE"}, {"src", message["dst"]}, {"dst", message["src"]}});
    });
}
