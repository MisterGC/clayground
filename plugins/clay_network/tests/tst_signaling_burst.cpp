// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A joiner gets every message of its signaling server, however TLS and TCP cut
// them up, and also when they come after a silence (#869). A host sends its
// answer and all its addresses within a moment, so a server passes them on in
// one go. With Mbed TLS a joiner that had heard nothing for 10 s got none of
// them, and froze at its next heartbeat.
//
// The server here is made of OpenSSL and a TCP socket, because the test decides
// what is one TLS record and what is one packet.

#include "signaling_peerjs.h"
#include "testcertificate.h"

#include <openssl/ssl.h>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

#include <memory>
#include <vector>

namespace {

// Longer than libdatachannel waits for a byte before it sends a ping
constexpr int kSilenceMs = 10500;
constexpr int kCandidates = 6;

// Takes one WebSocket client and says OPEN to it
class TlsServer
{
public:
    TlsServer() : ctx_(SSL_CTX_new(TLS_server_method()), SSL_CTX_free)
    {
        const Identity id = makeCertificate({});
        SSL_CTX_use_certificate(ctx_.get(), id.cert.get());
        SSL_CTX_use_PrivateKey(ctx_.get(), id.key.get());
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this]() { accept(); });
        server_.listen(QHostAddress::LocalHost);
    }

    QString url() const
    {
        return QStringLiteral("wss://localhost:%1/peerjs").arg(server_.serverPort());
    }

    static QByteArray textFrame(const QByteArray &text) { return frame(0x1, text); }
    static QByteArray pingFrame() { return frame(0x9, "ping"); }

    // What TCP has to carry for one TLS record with this in it
    QByteArray record(const QByteArray &content)
    {
        SSL_write(ssl_.get(), content.constData(), int(content.size()));
        return encrypted();
    }

    void send(const QByteArray &packet)
    {
        socket_->write(packet);
        socket_->flush();
    }

    // How much the client has said
    qsizetype heard() const { return heard_; }

private:
    static QByteArray frame(int opcode, const QByteArray &content)
    {
        QByteArray out;
        out += char(0x80 | opcode);
        if (content.size() < 126) {
            out += char(content.size());
        } else {
            out += char(126);
            out += char(content.size() >> 8);
            out += char(content.size() & 0xff);
        }
        return out + content;
    }

    QByteArray encrypted()
    {
        QByteArray out;
        char buffer[4096];
        int n = 0;
        while ((n = BIO_read(SSL_get_wbio(ssl_.get()), buffer, sizeof(buffer))) > 0)
            out.append(buffer, n);
        return out;
    }

    void accept()
    {
        socket_ = server_.nextPendingConnection();
        socket_->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        ssl_.reset(SSL_new(ctx_.get()), SSL_free);
        SSL_set_bio(ssl_.get(), BIO_new(BIO_s_mem()), BIO_new(BIO_s_mem()));
        SSL_set_accept_state(ssl_.get());
        QObject::connect(socket_, &QTcpSocket::readyRead, socket_, [this]() { read(); });
    }

    void read()
    {
        const QByteArray in = socket_->readAll();
        BIO_write(SSL_get_rbio(ssl_.get()), in.constData(), int(in.size()));
        if (!SSL_is_init_finished(ssl_.get()))
            SSL_do_handshake(ssl_.get());
        char buffer[4096];
        int n = 0;
        while ((n = SSL_read(ssl_.get(), buffer, sizeof(buffer))) > 0) {
            heard_ += n;
            if (!open_)
                request_.append(buffer, n);
        }
        send(encrypted());
        if (open_ || !request_.contains("\r\n\r\n"))
            return;
        open_ = true;
        const QByteArray name("Sec-WebSocket-Key: ");
        const qsizetype at = request_.indexOf(name) + name.size();
        const QByteArray key = request_.mid(at, request_.indexOf("\r\n", at) - at);
        const QByteArray accepted =
            QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11",
                                     QCryptographicHash::Sha1).toBase64();
        send(record("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                    "Connection: Upgrade\r\nSec-WebSocket-Accept: " + accepted + "\r\n\r\n"));
        send(record(textFrame(R"({"type":"OPEN"})")));
    }

    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> ctx_;
    std::shared_ptr<SSL> ssl_;
    QTcpSocket *socket_ = nullptr;  // of server_
    QByteArray request_;
    bool open_ = false;
    qsizetype heard_ = 0;
    QTcpServer server_;
};

// How the answer and the addresses travel
struct Way {
    const char *name;
    bool oneRecord = false;     // all in one TLS record, otherwise one for each
    bool pingBetween = false;
    int packet = 0;             // bytes TCP carries at once; 0: everything
};

QByteArray message(const QString &type, const QJsonObject &payload)
{
    return TlsServer::textFrame(QJsonDocument(QJsonObject{{"type", type},
                                                          {"src", "host"},
                                                          {"dst", "guest"},
                                                          {"payload", payload}})
                                    .toJson(QJsonDocument::Compact));
}

struct Joiner {
    explicit Joiner(const Way &w) : way(w)
    {
        signaling.setServerUrl(server.url());
        signaling.setVerifyCertificate(false);
        QObject::connect(&signaling, &PeerJSSignaling::candidateReceived, &signaling,
                         [this](const QString &, const QString &candidate) { candidates << candidate; });
        signaling.connect("guest");
    }

    void answerInOneGo()
    {
        QList<QByteArray> frames{message("ANSWER", {{"sdp", QJsonObject{{"sdp", QString(900, 's')}}}})};
        if (way.pingBetween)
            frames << TlsServer::pingFrame();
        for (int i = 0; i < kCandidates; ++i)
            frames << message("CANDIDATE", {{"candidate", QJsonObject{{"candidate", address(i)}}}});
        QByteArray all;
        if (way.oneRecord)
            all = server.record(frames.join());
        else
            for (const QByteArray &frame : std::as_const(frames))
                all += server.record(frame);
        const qsizetype step = way.packet ? way.packet : all.size();
        for (qsizetype at = 0; at < all.size(); at += step) {
            server.send(all.mid(at, step));
            // The next one is a packet of its own
            if (way.packet)
                QTest::qWait(1);
        }
    }

    // Different ones, so their order shows
    static QString address(int i) { return QString::number(i) + QString(150, 'c'); }

    Way way;
    TlsServer server;
    QStringList candidates;
    PeerJSSignaling signaling;
    QSignalSpy connected{&signaling, &PeerJSSignaling::connected};
    QSignalSpy answers{&signaling, &PeerJSSignaling::answerReceived};
    QSignalSpy lost{&signaling, &PeerJSSignaling::disconnected};
};

} // namespace

class TestSignalingBurst : public QObject
{
    Q_OBJECT

private slots:
    void everythingArrives_data()
    {
        QTest::addColumn<int>("silenceMs");
        QTest::newRow("at once") << 0;
        QTest::newRow("after a silence") << kSilenceMs;
    }

    // All ways side by side, so the silence is waited for once
    void everythingArrives()
    {
        QFETCH(int, silenceMs);
        std::vector<std::unique_ptr<Joiner>> joiners;
        for (const Way &way : {Way{"one record", true}, Way{"one packet"},
                               Way{"a ping between", false, true}, Way{"packets of 100", false, false, 100},
                               Way{"packets of a phone network", false, false, 1380}})
            joiners.push_back(std::make_unique<Joiner>(way));
        for (const auto &joiner : joiners)
            QTRY_COMPARE_WITH_TIMEOUT(joiner->connected.count(), 1, 10000);
        if (silenceMs)
            QTest::qWait(silenceMs);

        for (const auto &joiner : joiners)
            joiner->answerInOneGo();

        QStringList expected;
        for (int i = 0; i < kCandidates; ++i)
            expected << Joiner::address(i);
        for (const auto &joiner : joiners) {
            const char *way = joiner->way.name;
            QTRY_VERIFY2_WITH_TIMEOUT(joiner->candidates.size() == kCandidates, way, 5000);
            QVERIFY2(joiner->candidates == expected, way);
            QVERIFY2(joiner->answers.count() == 1, way);
            QVERIFY2(joiner->lost.isEmpty(), way);
            // And it can still speak
            const qsizetype before = joiner->server.heard();
            joiner->signaling.sendCandidate("host", "mine", "0");
            QTRY_VERIFY2_WITH_TIMEOUT(joiner->server.heard() > before, way, 5000);
        }
    }
};

int main(int argc, char *argv[])
{
    // A joiner that hangs takes this thread with it
    qputenv("QTEST_FUNCTION_TIMEOUT", "60000");
    QCoreApplication app(argc, argv);
    TestSignalingBurst test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_signaling_burst.moc"
