// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QString>
#include <algorithm>
#include <array>

// Coming back after a dropout (#325), shared by the native and the WASM
// backend; delivery.js is the browser's twin of Delivery.
//
// A joiner whose connection is gone without a goodbye keeps its place at the
// host for Network.holdTime: its node id, its objects, its entry in the
// roster. Meanwhile it is away, and connects again by itself, with a new
// connection under a new id at the signaling server. Its hello says so:
//
//   {"t":"h","v":..,"app":..,"re":{"node":<id>,"got":<n>,"proof":<hex>}}
//   {"t":"H","v":..,"host":..,"hold":<ms>,"re":{"got":<n>,"proof":<hex>}}
//
// The first welcome brought a random key ("key") and the hold time ("hold").
// Each side proves that it has the key without sending it, together with the
// client token, for this one connection: the certificate fingerprints of both
// ends are part of the proof. A client token alone would let one of two that
// share it - two tabs of a browser - take the other's place.
//
// Nothing reliable is lost or comes twice. Each side counts the reliable
// messages it took from the other, "got", and says the number with its pings
// and pongs ("n"). The other one keeps what is not confirmed and sends it
// again after the hello and the welcome. The channel is ordered, so counting
// is enough and no message carries a number.
namespace clay::network::resume {

// How long a place is held unless Network.holdTime says otherwise
constexpr int kHoldMs = 30000;
// How much is kept for one node. What does not fit is gone, and a node that
// has missed some of it cannot come back.
constexpr qint64 kMostKept = 16 * 1024 * 1024;
// So much taken, and the other one is told without waiting for a ping
constexpr qint64 kTellAfter = 1024 * 1024;
// A joiner that is cut off tries this long after the last try ended, and gives
// each try longer than the one before
constexpr int kPauseMs = 1000;
inline int tryMs(int tries) { return std::min(5000 + 2500 * tries, 10000); }

inline QString makeKey()
{
    std::array<quint32, 8> words;
    QRandomGenerator::system()->fillRange(words.data(), words.size());
    return QString::fromLatin1(
        QByteArray(reinterpret_cast<const char *>(words.data()), sizeof(words)).toHex());
}

enum class Side { Joiner, Host };

// Empty without a key or a connection, which proves nothing
inline QString proof(const QString &key, Side side, const QString &nodeId,
                     const QString &clientToken, const QString &fingerprints)
{
    if (key.isEmpty() || fingerprints.isEmpty())
        return {};
    // As JSON, so that no two different lists read the same
    const QByteArray about = QJsonDocument(QJsonArray{
        side == Side::Host ? QStringLiteral("host") : QStringLiteral("joiner"),
        nodeId, clientToken, fingerprints}).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(QMessageAuthenticationCode::hash(
        about, key.toLatin1(), QCryptographicHash::Sha256).toHex());
}

inline QJsonObject about(qint64 got, const QString &proof, const QString &nodeId = {})
{
    QJsonObject re;
    re["got"] = got;
    re["proof"] = proof;
    if (!nodeId.isEmpty())
        re["node"] = nodeId;
    return re;
}

// Whether a message on the reliable channel is one of those both sides count.
// Not pings and the handshake, which belong to one connection; not a goodbye;
// and not a state that takes this way while there is no state channel: the
// next one replaces it.
inline bool counts(const QJsonObject &msg)
{
    const QString t = msg["t"].toString();
    for (const char *other : {"p", "P", "h", "H", "R", "s", "b"})
        if (t == QLatin1String(other))
            return false;
    const QString sys = msg["sys"].toString();
    return t != QLatin1String("y") || (sys != QLatin1String("bye") && sys != QLatin1String("out"));
}

// The reliable messages between this node and one other, over all the
// connections they have had
class Delivery
{
public:
    explicit Delivery(qint64 most = kMostKept) : most_(most) {}

    // One that counts goes out, or would if there were a connection
    void sent(const QByteArray &message)
    {
        ++sent_;
        kept_.append(message);
        bytes_ += message.size();
        while (bytes_ > most_)
            bytes_ -= kept_.takeFirst().size();
    }
    // The other one has taken so many. False for a number that cannot be.
    bool confirm(qint64 got)
    {
        if (!reaches(got))
            return false;
        for (qint64 i = sent_ - kept_.size(); i < got; ++i)
            bytes_ -= kept_.takeFirst().size();
        return true;
    }
    // Whether what it has not taken is all still here
    bool reaches(qint64 got) const { return got <= sent_ && got >= sent_ - kept_.size(); }
    const QList<QByteArray> &kept() const { return kept_; }

    // One that counts has come. True when it is time to tell the other one.
    bool took(qint64 bytes)
    {
        ++got_;
        untold_ += bytes;
        return untold_ >= kTellAfter;
    }
    // How many have come, on its way to the other one
    qint64 tell()
    {
        untold_ = 0;
        return got_;
    }

private:
    qint64 most_;
    qint64 sent_ = 0;
    qint64 got_ = 0;
    qint64 untold_ = 0;
    qint64 bytes_ = 0;
    QList<QByteArray> kept_;
};

} // namespace clay::network::resume
