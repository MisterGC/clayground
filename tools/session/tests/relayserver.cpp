// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "relayserver.h"

#include <QCryptographicHash>
#include <QHostAddress>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QNetworkDatagram>
#include <QStringList>
#include <QtEndian>

namespace {
const QByteArray kRealm = "relay";
const QByteArray kNonce = "0123456789abcdef";
constexpr quint32 kCookie = 0x2112A442;
// As long as RFC 5766 has them, in ms
constexpr int kAllowedFor = 300'000;
constexpr int kBoundFor = 600'000;
constexpr int kGivenFor = 600'000;

enum Method : quint16 { Binding = 1, Allocate = 3, Refresh = 4, Send = 6, Data = 7, Permission = 8, Channel = 9 };
enum Class : quint16 { Request = 0, Indication = 0x10, Success = 0x100, Error = 0x110 };
enum Attribute : quint16 {
    Username = 0x06, Integrity = 0x08, ErrorCode = 0x09, ChannelNumber = 0x0C, Lifetime = 0x0D, Peer = 0x12,
    Payload = 0x13, Realm = 0x14, Nonce = 0x15, Relayed = 0x16, Mapped = 0x20
};

template <typename T> QByteArray big(T value)
{
    QByteArray out(sizeof(T), 0);
    qToBigEndian(value, out.data());
    return out;
}
template <typename T> T bigAt(const QByteArray& from, qsizetype at = 0)
{
    return from.size() >= at + qsizetype(sizeof(T)) ? qFromBigEndian<T>(from.constData() + at) : T(0);
}

// 127.0.0.1 with this port, as the messages have it
QByteArray place(quint16 port)
{
    return big<quint16>(1) + big<quint16>(port ^ quint16(kCookie >> 16))
         + big<quint32>(QHostAddress(QHostAddress::LocalHost).toIPv4Address() ^ kCookie);
}
quint16 portOf(const QByteArray& place)
{
    return bigAt<quint16>(place, 2) ^ quint16(kCookie >> 16);
}
QHostAddress hostOf(const QByteArray& place)
{
    return QHostAddress(bigAt<quint32>(place, 4) ^ kCookie);
}
} // namespace

RelayServer::RelayServer(const QByteArray& username, const QByteArray& password)
    : m_username(username)
    , m_key(QCryptographicHash::hash(username + ':' + kRealm + ':' + password, QCryptographicHash::Md5))
{
    if (!m_main.bind(QHostAddress::LocalHost))
        qFatal("the relay server cannot listen");
    connect(&m_main, &QUdpSocket::readyRead, this, &RelayServer::hear);
}

bool RelayServer::withoutHome(QJsonObject& message)
{
    const auto isHome = [](const QString& line) { return line.contains(QLatin1String(" typ host")); };
    QJsonObject payload = message["payload"].toObject();
    if (isHome(payload["candidate"].toObject()["candidate"].toString()))
        return false;
    QJsonObject about = payload["sdp"].toObject();
    if (about.isEmpty())
        return true;
    QStringList lines = about["sdp"].toString().split(QStringLiteral("\r\n"));
    lines.removeIf(isHome);
    about["sdp"] = lines.join(QStringLiteral("\r\n"));
    payload["sdp"] = about;
    message["payload"] = payload;
    return true;
}

quint16 RelayServer::doorOf(quint16 device, quint16 server)
{
    auto& door = m_doors[{device, server}];
    if (!door) {
        door = std::make_unique<QUdpSocket>();
        if (!door->bind(QHostAddress::LocalHost))
            qFatal("no port left");
        connect(door.get(), &QUdpSocket::readyRead, this, [this, one = door.get()] {
            while (one->hasPendingDatagrams()) {
                one->readDatagram(nullptr, 0);
                ++m_knocks;
            }
        });
    }
    return door->localPort();
}

RelayServer::Given* RelayServer::givenTo(quint16 device)
{
    const auto found = m_given.find(device);
    if (found == m_given.end() || found->second->refreshed.hasExpired(kGivenFor))
        return nullptr;
    return found->second.get();
}

void RelayServer::hear()
{
    while (m_main.hasPendingDatagrams()) {
        const auto datagram = m_main.receiveDatagram();
        const QByteArray all = datagram.data();
        const auto from = quint16(datagram.senderPort());
        const auto type = bigAt<quint16>(all);
        const auto size = bigAt<quint16>(all, 2);
        if (type & 0x4000) {
            // On a channel
            auto* given = givenTo(from);
            if (given && given->channels.contains(type) && !given->bound[type].hasExpired(kBoundFor))
                toDoor(*given, given->channels[type], all.mid(4, size));
            continue;
        }
        if (all.size() < 20 || bigAt<quint32>(all, 4) != kCookie)
            continue;
        Attributes what;
        qsizetype signedTo = -1;
        for (qsizetype at = 20; at + 4 <= all.size();) {
            const auto name = bigAt<quint16>(all, at);
            const auto length = bigAt<quint16>(all, at + 2);
            if (name == Integrity)
                signedTo = at;
            // Nothing after that one counts
            if (signedTo < 0 || name == Integrity)
                what.insert(name, all.mid(at + 4, length));
            at += 4 + (length + 3) / 4 * 4;
        }
        ask(from, type, all.mid(8, 12), what, all, signedTo);
    }
}

void RelayServer::ask(quint16 from, quint16 type, const QByteArray& id, const Attributes& what,
                      const QByteArray& whole, qsizetype signedTo)
{
    if (type == Binding) {
        answer(from, Binding | Success, id, {{Mapped, place(doorOf(from, m_main.localPort()))}}, false);
        return;
    }
    auto* given = givenTo(from);
    if (type == (Send | Indication)) {
        if (given)
            toDoor(*given, portOf(what[Peer]), what[Payload]);
        return;
    }
    if (type != Allocate && type != Refresh && type != Permission && type != Channel)
        return;

    // The login: signed with what only the two of them know
    QByteArray before = whole.left(qMax<qsizetype>(signedTo, 0));
    if (signedTo > 0)
        qToBigEndian(quint16(signedTo - 20 + 24), before.data() + 2);
    if (signedTo < 0 || what[Username] != m_username || what[Nonce] != kNonce
        || QMessageAuthenticationCode::hash(before, m_key, QCryptographicHash::Sha1) != what[Integrity]) {
        // The first question is always without one
        m_refused += signedTo > 0;
        answer(from, type | Error, id,
               {{ErrorCode, QByteArray("\0\0\4\1", 4) + "Unauthorized"}, {Realm, kRealm}, {Nonce, kNonce}}, false);
        return;
    }
    if (type == Allocate) {
        if (!given) {
            auto made = std::make_unique<Given>();
            given = made.get();
            given->owner = from;
            if (!given->socket.bind(QHostAddress::LocalHost))
                qFatal("no port left");
            connect(&given->socket, &QUdpSocket::readyRead, this, [this, given] { fromOutside(*given); });
            m_given[from] = std::move(made);
        }
        given->refreshed.start();
        answer(from, Allocate | Success, id,
               {{Relayed, place(given->socket.localPort())},
                {Mapped, place(doorOf(from, m_main.localPort()))},
                {Lifetime, big<quint32>(kGivenFor / 1000)}}, true);
        return;
    }
    if (!given) {
        answer(from, type | Error, id, {{ErrorCode, QByteArray("\0\0\4\45", 4) + "Allocation Mismatch"}}, true);
        return;
    }
    if (type == Refresh) {
        given->refreshed.start();
        answer(from, Refresh | Success, id, {{Lifetime, big<quint32>(kGivenFor / 1000)}}, true);
        return;
    }
    given->allowed[hostOf(what[Peer])].start();
    if (type == Channel) {
        const auto channel = bigAt<quint16>(what[ChannelNumber]);
        given->channels[channel] = portOf(what[Peer]);
        given->bound[channel].start();
    }
    answer(from, type | Success, id, {}, true);
}

void RelayServer::answer(quint16 to, quint16 type, const QByteArray& id,
                         const QList<QPair<quint16, QByteArray>>& what, bool sign)
{
    QByteArray body;
    for (const auto& [name, value] : what)
        body += big(name) + big(quint16(value.size())) + value + QByteArray((4 - value.size() % 4) % 4, 0);
    const auto head = [&](qsizetype size) { return big(type) + big(quint16(size)) + big(kCookie) + id; };
    if (sign)
        body += big<quint16>(Integrity) + big<quint16>(20)
              + QMessageAuthenticationCode::hash(head(body.size() + 24) + body, m_key, QCryptographicHash::Sha1);
    m_main.writeDatagram(head(body.size()) + body, QHostAddress::LocalHost, to);
}

// What somebody with an address here has to say to somebody outside
void RelayServer::toDoor(Given& given, quint16 door, const QByteArray& data)
{
    const quint16 own = given.socket.localPort();
    for (const auto& [ends, socket] : m_doors) {
        if (socket->localPort() != door || (ends.second != own && !letsIn))
            continue;
        m_passed += data;
        given.socket.writeDatagram(data, QHostAddress::LocalHost, ends.first);
        return;
    }
    ++m_knocks;
}

void RelayServer::fromOutside(Given& given)
{
    while (given.socket.hasPendingDatagrams()) {
        const auto datagram = given.socket.receiveDatagram();
        const quint16 door = doorOf(quint16(datagram.senderPort()), given.socket.localPort());
        ++m_replies;
        const auto allowed = given.allowed.constFind(QHostAddress(QHostAddress::LocalHost));
        if (allowed == given.allowed.cend() || allowed->hasExpired(kAllowedFor))
            continue;
        const QByteArray data = datagram.data();
        m_passed += data;
        const quint16 channel = given.channels.key(door, 0);
        if (channel != 0 && !given.bound[channel].hasExpired(kBoundFor))
            m_main.writeDatagram(big(channel) + big(quint16(data.size())) + data, QHostAddress::LocalHost, given.owner);
        else
            answer(given.owner, Data | Indication, QByteArray(12, 'd'), {{Peer, place(door)}, {Payload, data}}, false);
    }
}
