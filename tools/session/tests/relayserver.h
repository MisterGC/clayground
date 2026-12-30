// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QUdpSocket>
#include <functional>
#include <map>
#include <memory>
#include <vector>

// What a session over the internet goes through where a network lets no direct
// connection come about (#797), on this computer: as much of a TURN server
// (RFC 5766) as Clayground.Network speaks to, with a login, and a STUN server.
//
// It is the networks in between as well. On one computer everybody reaches
// everybody, and two who meet through a relay find the direct way a moment
// later. So whoever asks from outside is told that a device is at a door, a port
// that is open and answers nobody, and another one for each server it speaks to,
// as behind the routers that do not let two devices through to each other. What
// a relay sends to such a door gets in only when it is the one that was made for
// that relay.
class RelayServer : public QObject
{
public:
    RelayServer(const QByteArray& username, const QByteArray& password);

    QString address() const { return QStringLiteral("turn:127.0.0.1:%1").arg(m_main.localPort()); }
    QByteArray stun() const { return "stun:127.0.0.1:" + QByteArray::number(m_main.localPort()); }

    // The other half of what a network between them does: a message of the
    // meeting server without the addresses the two have at home. False when
    // nothing is left of it.
    static bool withoutHome(QJsonObject& message);

    // The devices let in whoever knocks at their door, as some routers do
    bool letsIn = false;

    // Addresses given, and asked for with another login
    int given() const { return int(m_given.size()); }
    int refused() const { return m_refused; }
    // Everything passed on between two devices
    const QByteArray& passed() const { return m_passed; }
    // How often somebody outside has sent something to an address here
    int replies() const { return m_replies; }
    // How often somebody tried a door
    int knocks() const { return m_knocks; }

private:
    using Attributes = QHash<quint16, QByteArray>;
    struct Given
    {
        QUdpSocket socket;
        quint16 owner = 0;
        QElapsedTimer refreshed;
        QHash<QHostAddress, QElapsedTimer> allowed;
        QHash<quint16, quint16> channels;           // to the door
        QHash<quint16, QElapsedTimer> bound;
    };

    void hear();
    void ask(quint16 from, quint16 type, const QByteArray& id, const Attributes& what, const QByteArray& whole,
             qsizetype signedTo);
    void answer(quint16 to, quint16 type, const QByteArray& id, const QList<QPair<quint16, QByteArray>>& what,
                bool sign);
    void toDoor(Given& given, quint16 door, const QByteArray& data);
    void fromOutside(Given& given);
    quint16 doorOf(quint16 device, quint16 server);
    Given* givenTo(quint16 device);

    QUdpSocket m_main;
    QByteArray m_username;
    QByteArray m_key;
    std::map<quint16, std::unique_ptr<Given>> m_given;      // by whom
    std::map<std::pair<quint16, quint16>, std::unique_ptr<QUdpSocket>> m_doors;
    QByteArray m_passed;
    int m_refused = 0;
    int m_replies = 0;
    int m_knocks = 0;
};
