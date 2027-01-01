// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QUdpSocket>
#include <QWebSocketServer>
#include <functional>
#include <memory>

class QWebSocket;

// What a session over the internet meets at (#796), on this computer: as much of
// a PeerJS server as Clayground.Network speaks to, and a STUN server that hears
// who asks and says nothing. It writes down all that anybody tells it, and can
// be one that cheats.
class MeetingServer : public QObject
{
public:
    MeetingServer();
    ~MeetingServer() override { stop(); }

    // For the sessions of this process and of those it starts from now on
    void use() const;
    // With another server that says how a device is seen from outside
    void use(const QByteArray& stun) const;

    QString url() const;
    // As if it were gone, or back at the same address
    void stop();
    bool start();

    bool has(const QString& id) const { return m_clients.contains(id); }
    // Somebody else has this one
    void take(const QString& id) { m_taken.insert(id); }
    void giveBack(const QString& id) { m_taken.remove(id); }
    // A message of its own to everybody who is connected to it
    void sayToAll(const QJsonObject& message);

    // How often anybody has asked it anything, or the STUN server
    int asked();
    // Everything it was told, the addresses it was called at included
    const QByteArray& heard() const { return m_heard; }
    // Whether it was told eight digits of this in a row
    bool knows(const QString& code) const;

    // How many addresses it dropped because they belong to no offer, as the
    // public one does without a word (#869)
    int strays() const { return m_strays; }

    // Before a message goes on: false holds it back
    std::function<bool(QJsonObject&)> cheat = [](QJsonObject&) { return true; };
    // To the one it is for, also one that was held back; false when they are
    // not here
    bool pass(const QJsonObject& message);

private:
    void came();
    void route(const QString& from, const QString& text);

    std::unique_ptr<QWebSocketServer> m_server;
    QUdpSocket m_stun;
    quint16 m_port = 0;
    QHash<QString, QWebSocket*> m_clients;
    QSet<QString> m_taken;
    QSet<QString> m_offers;
    QByteArray m_heard;
    int m_asked = 0;
    int m_strays = 0;
};
