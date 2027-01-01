// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Native Cloud signaling against an in-process PeerJS server (#320): the
// server's certificate is checked unless the opt-out is set, a host keeps its
// signaling connection past the server's idle timeout, and a dropped
// connection reaches the backend as signalingLost. The network goes on
// meanwhile, and the node gets back on the server under the same id, also
// while the server still refuses it as taken (#299).
//
// The server speaks the PeerJS subset the native client uses: OPEN on
// connect, routing by "dst" with "src" stamped by the server, and - like the
// PeerJS server's alive timeout - it closes a client it has not had a
// HEARTBEAT from for idleTimeoutMs. An id it kicked it can hold on to for a
// while and refuse with ID-TAKEN, as a server does that has not noticed yet
// that the old connection is gone. A message for somebody who is not there it
// answers with EXPIRE, at once and not after the 5 s a real one waits.

#include "claynetwork_native.h"
#include "testcertificate.h"
#include "trustedcertificate.h"
#ifdef Q_OS_WIN
#include "failingwindowscall.h"
#endif

#include <rtc/rtc.hpp>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QUrlQuery>

#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

namespace {

class FakePeerJSServer
{
public:
    struct Options {
        bool tls = false;
        bool sendOpen = true;
        int idleTimeoutMs = 60000;
        // Signed by itself and otherwise valid, so the only reason for it to
        // fail verification is that nobody vouches for it
        const char *certificateNames = "DNS:localhost,IP:127.0.0.1";
        Validity certificateValidity = Validity::Now;
        const char *tlsHost = "localhost";
    };

    explicit FakePeerJSServer(Options opt) : opt_(opt)
    {
        rtc::WebSocketServer::Configuration config;
        config.port = 0;
        config.bindAddress = "127.0.0.1";
        if (opt.tls) {
            CertificateOptions certificate;
            certificate.names = opt.certificateNames;
            certificate.validity = opt.certificateValidity;
            const Identity id = makeCertificate(certificate);
            certificate_ = id.certPem();
            config.enableTls = true;
            config.certificatePemFile = certificate_;
            config.keyPemFile = id.keyPem();
        }
        server_ = std::make_unique<rtc::WebSocketServer>(config);
        server_->onClient([this](std::shared_ptr<rtc::WebSocket> ws) { accept(ws); });
        reaper_ = std::thread([this]() { reap(); });
    }

    ~FakePeerJSServer()
    {
        stopping_ = true;
        reaper_.join();
        server_->stop();
        std::vector<std::shared_ptr<rtc::WebSocket>> sockets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            sockets.swap(sockets_);
            clients_.clear();
        }
        for (auto &ws : sockets) {
            ws->resetCallbacks();
            ws->close();
        }
    }

    // What a device that trusts this server has among its certificates
    std::string certificate() const { return certificate_; }

    QString url() const
    {
        return QStringLiteral("%1://%2:%3/peerjs")
            .arg(opt_.tls ? "wss" : "ws", opt_.tls ? opt_.tlsHost : "127.0.0.1")
            .arg(server_->port());
    }

    int heartbeats(const QString &id)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = clients_.find(id.toStdString());
        return it == clients_.end() ? -1 : it->second.heartbeats;
    }

    int idleCloses() const { return idleCloses_; }
    int idTakenReplies() const { return idTaken_; }

    // How often the server registered id and said OPEN
    int opens(const QString &id)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = opens_.find(id.toStdString());
        return it == opens_.end() ? 0 : it->second;
    }

    bool registered(const QString &id)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return clients_.count(id.toStdString()) > 0;
    }

    // The server drops one client, as a restart or a network fault would,
    // and refuses its id as taken for holdIdMs after
    bool kick(const QString &id, int holdIdMs = 0)
    {
        std::shared_ptr<rtc::WebSocket> ws;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = clients_.find(id.toStdString());
            if (it == clients_.end())
                return false;
            ws = it->second.ws;
            clients_.erase(it);
            held_[id.toStdString()] = std::chrono::steady_clock::now()
                                      + std::chrono::milliseconds(holdIdMs);
        }
        ws->close();
        return true;
    }

    // Somebody else has this id
    void hold(const QString &id, int ms)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        held_[id.toStdString()] = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    }

    // What this server lets pass; for one that does not
    std::function<bool(const QJsonObject &)> passes = [](const QJsonObject &) { return true; };
    // A message of the server's own, in whosever name
    void say(const QString &to, const QJsonObject &message)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = clients_.find(to.toStdString());
        if (it != clients_.end())
            it->second.ws->send(QJsonDocument(message).toJson(QJsonDocument::Compact).toStdString());
    }

private:
    struct Client {
        std::shared_ptr<rtc::WebSocket> ws;
        std::chrono::steady_clock::time_point lastBeat;
        int heartbeats = 0;
    };

    void accept(std::shared_ptr<rtc::WebSocket> ws)
    {
        std::weak_ptr<rtc::WebSocket> weak = ws;
        ws->onOpen([this, weak]() {
            auto ws = weak.lock();
            if (!ws)
                return;
            if (!opt_.sendOpen) {
                ws->close();
                return;
            }
            const QUrlQuery query(QUrl(QString::fromStdString(ws->path().value_or(""))).query());
            const std::string id = query.queryItemValue("id").toStdString();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                auto held = held_.find(id);
                if (held != held_.end() && std::chrono::steady_clock::now() < held->second) {
                    ++idTaken_;
                    ws->send(std::string("{\"type\":\"ID-TAKEN\",\"payload\":"
                                         "{\"msg\":\"ID is taken\"}}"));
                    ws->close();
                    return;
                }
                clients_[id] = {ws, std::chrono::steady_clock::now(), 0};
                ++opens_[id];
            }
            ws->onMessage([this, id](auto message) {
                if (std::holds_alternative<std::string>(message))
                    route(id, std::get<std::string>(message));
            });
            ws->send(std::string("{\"type\":\"OPEN\"}"));
        });
        std::lock_guard<std::mutex> lock(mutex_);
        sockets_.push_back(ws);  // every socket lives as long as the server
    }

    void route(const std::string &src, const std::string &text)
    {
        QJsonObject msg = QJsonDocument::fromJson(QByteArray::fromStdString(text)).object();
        std::shared_ptr<rtc::WebSocket> target;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (msg["type"].toString() == "HEARTBEAT") {
                auto it = clients_.find(src);
                if (it != clients_.end()) {
                    it->second.lastBeat = std::chrono::steady_clock::now();
                    ++it->second.heartbeats;
                }
                return;
            }
            msg["src"] = QString::fromStdString(src);
            if (!passes(msg))
                return;
            auto it = clients_.find(msg["dst"].toString().toStdString());
            if (it == clients_.end()) {
                it = clients_.find(src);
                if (it == clients_.end())
                    return;
                msg = {{"type", "EXPIRE"}, {"src", msg["dst"]}, {"dst", msg["src"]}};
            }
            target = it->second.ws;
        }
        target->send(QJsonDocument(msg).toJson(QJsonDocument::Compact).toStdString());
    }

    void reap()
    {
        while (!stopping_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            std::vector<std::shared_ptr<rtc::WebSocket>> idle;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                const auto now = std::chrono::steady_clock::now();
                for (auto it = clients_.begin(); it != clients_.end();) {
                    if (now - it->second.lastBeat > std::chrono::milliseconds(opt_.idleTimeoutMs)) {
                        idle.push_back(it->second.ws);
                        it = clients_.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
            for (auto &ws : idle) {
                ++idleCloses_;
                ws->close();
            }
        }
    }

    Options opt_;
    std::unique_ptr<rtc::WebSocketServer> server_;
    std::string certificate_;
    std::mutex mutex_;
    std::map<std::string, Client> clients_;
    std::map<std::string, std::chrono::steady_clock::time_point> held_;
    std::map<std::string, int> opens_;
    std::vector<std::shared_ptr<rtc::WebSocket>> sockets_;
    std::thread reaper_;
    std::atomic<bool> stopping_{false};
    std::atomic<int> idleCloses_{0};
    std::atomic<int> idTaken_{0};
};

// Takes a TLS connection up to the end of the handshake, which the client
// ends only once it has accepted the certificate. It sends an intermediate
// certificate along, as servers on the internet do and rtc::WebSocketServer
// cannot.
class TlsChainServer
{
public:
    TlsChainServer(const Identity &id, const Identity *intermediate)
        : ctx_(SSL_CTX_new(TLS_server_method()), SSL_CTX_free)
    {
        SSL_CTX_use_certificate(ctx_.get(), id.cert.get());
        SSL_CTX_use_PrivateKey(ctx_.get(), id.key.get());
        if (intermediate)
            SSL_CTX_add1_chain_cert(ctx_.get(), intermediate->cert.get());
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this]() { accept(); });
        server_.listen(QHostAddress::LocalHost);
    }

    QString url() const
    {
        return QStringLiteral("wss://localhost:%1/peerjs").arg(server_.serverPort());
    }
    int accepted() const { return accepted_; }

private:
    void accept()
    {
        QTcpSocket *socket = server_.nextPendingConnection();
        std::shared_ptr<SSL> ssl(SSL_new(ctx_.get()), SSL_free);
        SSL_set_bio(ssl.get(), BIO_new(BIO_s_mem()), BIO_new(BIO_s_mem()));
        SSL_set_accept_state(ssl.get());
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket, ssl]() {
            if (SSL_is_init_finished(ssl.get()))
                return;
            const QByteArray in = socket->readAll();
            BIO_write(SSL_get_rbio(ssl.get()), in.constData(), int(in.size()));
            const int result = SSL_do_handshake(ssl.get());
            if (result == 1)
                ++accepted_;
            const bool failed = SSL_get_error(ssl.get(), result) == SSL_ERROR_SSL;
            char out[4096];
            int n = 0;
            while ((n = BIO_read(SSL_get_wbio(ssl.get()), out, sizeof(out))) > 0)
                socket->write(out, n);
            // The client has refused the certificate
            if (failed)
                socket->abort();
        });
    }

    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> ctx_;
    int accepted_ = 0;
    QTcpServer server_;
};

FakePeerJSServer::Options tlsServer()
{
    FakePeerJSServer::Options o;
    o.tls = true;
    return o;
}

FakePeerJSServer::Options silentServer()
{
    FakePeerJSServer::Options o;
    o.sendOpen = false;
    return o;
}

FakePeerJSServer::Options idleTimeout(int ms)
{
    FakePeerJSServer::Options o;
    o.idleTimeoutMs = ms;
    return o;
}

const QString kUnknownIssuer =
    QStringLiteral("it is self-signed or from an authority this device does not trust");

// What a refused certificate reads like, and the way out for a server of
// one's own (#860)
QString refused(const QString &reason)
{
    return QStringLiteral("The signaling server's certificate was refused: %1. If the server is "
                          "your own, verifySignalingCertificate: false allows it.")
        .arg(reason);
}

int envInt(const char *name, int fallback)
{
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(name, &ok);
    return ok ? v : fallback;
}

} // namespace

class TestCloudSignaling : public QObject
{
    Q_OBJECT

private slots:
    void selfSignedCertificateIsAnError()
    {
        FakePeerJSServer server(tlsServer());
        ClayNetwork net;
        net.setSignalingUrl(server.url());
        QSignalSpy errors(&net, &ClayNetwork::errorOccurred);
        QSignalSpy created(&net, &ClayNetwork::roomCreated);

        net.createRoom();

        QVERIFY(errors.wait(10000));
        QCOMPARE(net.status(), ClayNetwork::Error);
        QCOMPARE(created.count(), 0);
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.first().first().toString(), refused(kUnknownIssuer));
    }

    void optOutAcceptsSelfSignedCertificate()
    {
        FakePeerJSServer server(tlsServer());
        ClayNetwork net;
        net.setSignalingUrl(server.url());
        net.setVerifySignalingCertificate(false);
        QSignalSpy errors(&net, &ClayNetwork::errorOccurred);
        QSignalSpy created(&net, &ClayNetwork::roomCreated);

        net.createRoom();

        QVERIFY(created.wait(10000));
        QCOMPARE(net.status(), ClayNetwork::Connected);
        QCOMPARE(errors.count(), 0);
    }

    // The check lets a server through that the machine trusts, and only for
    // the host its certificate names and as long as that is valid
    void trustedCertificateIsAccepted_data()
    {
        QTest::addColumn<QByteArray>("host");
        QTest::addColumn<QByteArray>("names");
        QTest::addColumn<Validity>("validity");
        QTest::addColumn<QString>("reason"); // none: it is accepted
        const QByteArray localhost("localhost");
        const QByteArray address("127.0.0.1");
        QTest::newRow("for this host")
            << localhost << QByteArray("DNS:localhost") << Validity::Now << QString();
        QTest::newRow("for another host")
            << localhost << QByteArray("DNS:elsewhere.example") << Validity::Now
            << "it is for another host than localhost";
        QTest::newRow("for this address")
            << address << QByteArray("IP:127.0.0.1") << Validity::Now << QString();
        QTest::newRow("for another address")
            << address << QByteArray("IP:127.0.0.2") << Validity::Now
            << "it is for another host than 127.0.0.1";
        QTest::newRow("expired")
            << localhost << QByteArray("DNS:localhost") << Validity::Over << "it has expired";
        QTest::newRow("not valid yet")
            << localhost << QByteArray("DNS:localhost") << Validity::NotYet << "it is not valid yet";
    }

    void trustedCertificateIsAccepted()
    {
        if (!TrustedCertificate::allowed())
            QSKIP("needs a certificate in the machine's root store: CLAY_TEST_MACHINE_CERT_STORE=1");
        QFETCH(QByteArray, host);
        QFETCH(QByteArray, names);
        QFETCH(Validity, validity);
        QFETCH(QString, reason);
        const bool accepted = reason.isEmpty();
        FakePeerJSServer::Options opt = tlsServer();
        opt.tlsHost = host.constData();
        opt.certificateNames = names.constData();
        opt.certificateValidity = validity;
        FakePeerJSServer server(opt);
        const TrustedCertificate trusted(server.certificate());
        QVERIFY2(trusted.error().isEmpty(), qPrintable(trusted.error()));

        ClayNetwork net;
        net.setSignalingUrl(server.url());
        QSignalSpy errors(&net, &ClayNetwork::errorOccurred);
        QSignalSpy created(&net, &ClayNetwork::roomCreated);
        net.createRoom();

        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !created.isEmpty(), 10000);
        QCOMPARE(created.count(), accepted ? 1 : 0);
        QCOMPARE(net.status(), accepted ? ClayNetwork::Connected : ClayNetwork::Error);
        if (!accepted)
            QCOMPARE(errors.first().first().toString(), refused(reason));
    }

    // A server on the internet has its certificate from an intermediate
    // authority and sends that one's along; the machine knows only the root
    void certificateChainIsFollowed_data()
    {
        QTest::addColumn<bool>("rootTrusted");
        QTest::addColumn<bool>("intermediateSent");
        QTest::addColumn<bool>("accepted");
        QTest::newRow("whole") << true << true << true;
        QTest::newRow("without the intermediate certificate") << true << false << false;
        QTest::newRow("from an unknown root") << false << true << false;
    }

    void certificateChainIsFollowed()
    {
        QFETCH(bool, rootTrusted);
        QFETCH(bool, intermediateSent);
        QFETCH(bool, accepted);
        if (rootTrusted && !TrustedCertificate::allowed())
            QSKIP("needs a certificate in the machine's root store: CLAY_TEST_MACHINE_CERT_STORE=1");

        CertificateOptions opt;
        opt.subject = "Clayground test root";
        opt.authority = true;
        const Identity root = makeCertificate(opt);
        opt.subject = "Clayground test intermediate";
        opt.issuer = &root;
        const Identity intermediate = makeCertificate(opt);
        opt = {};
        opt.names = "DNS:localhost";
        opt.issuer = &intermediate;
        TlsChainServer server(makeCertificate(opt), intermediateSent ? &intermediate : nullptr);

        std::unique_ptr<TrustedCertificate> trusted;
        if (rootTrusted) {
            trusted = std::make_unique<TrustedCertificate>(root.certPem());
            QVERIFY2(trusted->error().isEmpty(), qPrintable(trusted->error()));
        }

        ClayNetwork net;
        net.setSignalingUrl(server.url());
        QSignalSpy errors(&net, &ClayNetwork::errorOccurred);
        net.createRoom();

        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || server.accepted() > 0, 10000);
        QCOMPARE(server.accepted(), accepted ? 1 : 0);
        QCOMPARE(errors.count(), accepted ? 0 : 1);
        if (!accepted)
            QCOMPARE(errors.first().first().toString(), refused(kUnknownIssuer));
    }

    // A server hangs up as soon as it hears that its certificate was refused.
    // That could get ahead of the reason, and the error read as if the server
    // had closed the connection by itself (#860). The library logs the failure
    // before it reports it; waiting there lets the server always be first.
    void theReasonSurvivesAServerThatHangsUp()
    {
        static std::atomic<int> waits{0};
        waits = 0;
        rtc::InitLogger(rtc::LogLevel::Error, [](rtc::LogLevel, std::string message) {
            if (message.find("Handshake failed") == std::string::npos)
                return;
            ++waits;
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        });
        const auto quiet = qScopeGuard([]() { rtc::InitLogger(rtc::LogLevel::None); });
        CertificateOptions opt;
        opt.names = "DNS:localhost";
        TlsChainServer server(makeCertificate(opt), nullptr);

        ClayNetwork net;
        net.setSignalingUrl(server.url());
        QSignalSpy errors(&net, &ClayNetwork::errorOccurred);
        net.createRoom();

        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(), 10000);
        QCOMPARE(errors.first().first().toString(), refused(kUnknownIssuer));
        QTest::qWait(600);
        QVERIFY(waits > 0);
        QCOMPARE(errors.count(), 1);
    }

    // The library's own lines name addresses and keys, so they are in the log
    // of a program only when it was started for that (#869)
    void theLibraryIsSilentUnlessAsked()
    {
        QVERIFY(!qEnvironmentVariableIsSet("CLAY_NETWORK_LOG"));
        static std::atomic<int> lines{0};
        lines = 0;
        static QtMessageHandler before;
        before = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &at, const QString &text) {
            if (text.startsWith(QLatin1String("RTC ")))
                ++lines;
            else
                before(type, at, text);
        });
        const auto quiet = qScopeGuard([]() {
            qunsetenv("CLAY_NETWORK_LOG");
            rtc::InitLogger(rtc::LogLevel::None);
            qInstallMessageHandler(before);
        });
        FakePeerJSServer server(FakePeerJSServer::Options{});
        const auto host = [&server]() {
            ClayNetwork net;
            net.setSignalingUrl(server.url());
            QSignalSpy created(&net, &ClayNetwork::roomCreated);
            net.createRoom();
            return created.wait(10000);
        };

        QVERIFY(host());
        QCOMPARE(lines.load(), 0);
        qputenv("CLAY_NETWORK_LOG", "0");
        QVERIFY(host());
        QCOMPARE(lines.load(), 0);
        qputenv("CLAY_NETWORK_LOG", "1");
        QVERIFY(host());
        QVERIFY(lines > 0);
    }

    // Windows names no reason for some failures; that is no certificate it
    // trusts (#860)
    void aCheckWithoutResultRefusesTheServer_data()
    {
        QTest::addColumn<QByteArray>("function");
        for (const char *function :
             {"CertOpenStore", "CertGetCertificateChain", "CertVerifyCertificateChainPolicy"})
            QTest::newRow(function) << QByteArray(function);
    }

    void aCheckWithoutResultRefusesTheServer()
    {
#ifdef Q_OS_WIN
        QFETCH(QByteArray, function);
        FakePeerJSServer server(tlsServer());
        const FailingWindowsCall failing(function.constData());
        QVERIFY(failing.installed());

        ClayNetwork net;
        net.setSignalingUrl(server.url());
        QSignalSpy errors(&net, &ClayNetwork::errorOccurred);
        QSignalSpy created(&net, &ClayNetwork::roomCreated);
        net.createRoom();

        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !created.isEmpty(), 10000);
        QVERIFY(failing.calls() > 0);
        QCOMPARE(created.count(), 0);
        QCOMPARE(net.status(), ClayNetwork::Error);
#else
        QSKIP("only Windows checks certificates through Windows");
#endif
    }

    void closeBeforeOpenIsAnError()
    {
        FakePeerJSServer server(silentServer());
        ClayNetwork net;
        net.setSignalingUrl(server.url());
        QSignalSpy errors(&net, &ClayNetwork::errorOccurred);

        net.createRoom();

        QVERIFY(errors.wait(10000));
        QCOMPARE(errors.count(), 1);
        QCOMPARE(net.status(), ClayNetwork::Error);
    }

    // The hold spans two of the server's idle timeouts, so a host that
    // stopped beating (every 5 s) would be closed at least once. 20 s does
    // that against a 10 s timeout; the 120 s it used to hold proved nothing
    // more and was most of the suite's time (#384). CLAY_NET_HOLD_MS sets a
    // longer hold - the PeerJS server's own 60 s timeout is 120000.
    void hostJoinableAfterServerIdleTimeout()
    {
        const int holdMs = envInt("CLAY_NET_HOLD_MS", 20000);
        FakePeerJSServer server(idleTimeout(holdMs / 2));
        ClayNetwork host;
        host.setSignalingUrl(server.url());
        QSignalSpy created(&host, &ClayNetwork::roomCreated);
        QSignalSpy lost(&host, &ClayNetwork::signalingLost);
        QSignalSpy joined(&host, &ClayNetwork::playerJoined);

        host.createRoom();
        QVERIFY(created.wait(10000));
        const QString code = host.networkId();

        QTest::qWait(holdMs);
        QCOMPARE(lost.count(), 0);
        QCOMPARE(server.idleCloses(), 0);
        const int beats = server.heartbeats(code);
        qInfo() << "held" << holdMs << "ms, heartbeats seen by the server:" << beats;
        QVERIFY(beats >= holdMs / 5000 - 2);

        ClayNetwork joiner;
        joiner.setSignalingUrl(server.url());
        joiner.joinRoom(code);

        QTRY_VERIFY_WITH_TIMEOUT(joined.count() == 1, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(joiner.connected(), 20000);
        QCOMPARE(joined.first().first().toString(), joiner.nodeId());
    }

    void droppedSignalingReachesNetwork()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        ClayNetwork host;
        host.setSignalingUrl(server.url());
        QSignalSpy created(&host, &ClayNetwork::roomCreated);
        QSignalSpy lost(&host, &ClayNetwork::signalingLost);
        QSignalSpy errors(&host, &ClayNetwork::errorOccurred);

        host.createRoom();
        QVERIFY(created.wait(10000));
        QVERIFY(server.kick(host.networkId()));

        QVERIFY(lost.wait(5000));
        QCOMPARE(lost.count(), 1);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(host.status(), ClayNetwork::Connected);
    }

    // The host's signaling drops while a joiner is in (#299): the network
    // goes on, the host takes no joiners meanwhile, and it gets back on the
    // server under its code - after ID-TAKEN refusals for the id the server
    // still holds - where the next joiner finds it
    void signalingDropKeepsTheNetwork()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        ClayNetwork host;
        host.setSignalingUrl(server.url());
        QSignalSpy created(&host, &ClayNetwork::roomCreated);
        host.createRoom();
        QVERIFY(created.wait(10000));
        const QString code = host.networkId();
        QVERIFY(host.acceptingJoins());

        ClayNetwork joiner;
        joiner.setSignalingUrl(server.url());
        QSignalSpy got(&joiner, &ClayNetwork::messageReceived);
        joiner.joinRoom(code);
        QTRY_VERIFY_WITH_TIMEOUT(joiner.connected() && host.nodes().size() == 1, 20000);
        QVERIFY(!joiner.acceptingJoins());

        QSignalSpy lost(&host, &ClayNetwork::signalingLost);
        QSignalSpy errors(&host, &ClayNetwork::errorOccurred);
        QSignalSpy left(&host, &ClayNetwork::playerLeft);
        QSignalSpy roomCreatedAgain(&host, &ClayNetwork::roomCreated);
        QVERIFY(server.kick(code, 2500));

        QVERIFY(lost.wait(5000));
        QVERIFY(!host.acceptingJoins());
        QCOMPARE(host.status(), ClayNetwork::Connected);
        QVERIFY(host.connected());
        QCOMPARE(host.nodes().size(), 1);

        host.broadcast(QVariantMap{{"probe", "while the server is gone"}});
        QVERIFY(got.wait(5000));

        QElapsedTimer t;
        t.start();
        QTRY_VERIFY_WITH_TIMEOUT(host.acceptingJoins(), 15000);
        qInfo() << "host back on the server" << t.elapsed() << "ms after the drop was seen,"
                << server.idTakenReplies() << "ID-TAKEN refusals on the way";
        QVERIFY(server.idTakenReplies() >= 1);
        QVERIFY(server.registered(code));
        QCOMPARE(host.networkId(), code);
        QCOMPARE(lost.count(), 1);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(left.count(), 0);
        QCOMPARE(roomCreatedAgain.count(), 0);
        QCOMPARE(host.status(), ClayNetwork::Connected);

        ClayNetwork late;
        late.setSignalingUrl(server.url());
        late.joinRoom(code);
        QTRY_VERIFY_WITH_TIMEOUT(late.connected() && host.nodes().size() == 2, 20000);
    }

    // A joiner's signaling drops: it stays in the network and gets back on
    // the server under its own id
    void joinerSignalingDropKeepsTheNetwork()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        ClayNetwork host;
        host.setSignalingUrl(server.url());
        QSignalSpy created(&host, &ClayNetwork::roomCreated);
        host.createRoom();
        QVERIFY(created.wait(10000));

        ClayNetwork joiner;
        joiner.setSignalingUrl(server.url());
        joiner.joinRoom(host.networkId());
        QTRY_VERIFY_WITH_TIMEOUT(joiner.connected(), 20000);
        const QString id = joiner.nodeId();

        QSignalSpy lost(&joiner, &ClayNetwork::signalingLost);
        QSignalSpy errors(&joiner, &ClayNetwork::errorOccurred);
        QVERIFY(server.kick(id));
        QVERIFY(lost.wait(5000));
        QTRY_VERIFY_WITH_TIMEOUT(server.registered(id), 10000);
        QCOMPARE(joiner.nodeId(), id);
        QCOMPARE(joiner.status(), ClayNetwork::Connected);
        QCOMPARE(errors.count(), 0);
        QVERIFY(!joiner.acceptingJoins());
    }

    // linkConditions.dropSignaling (#301) cuts a live connection the way a
    // server drop does, and an attempt made while it is set does not get out
    void conditionerDropsSignaling()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        ClayNetwork host;
        host.setSignalingUrl(server.url());
        QSignalSpy created(&host, &ClayNetwork::roomCreated);
        QSignalSpy lost(&host, &ClayNetwork::signalingLost);
        QSignalSpy errors(&host, &ClayNetwork::errorOccurred);

        host.createRoom();
        QVERIFY(created.wait(10000));
        host.setLinkConditions({{"dropSignaling", true}});

        QVERIFY(lost.wait(5000));
        QCOMPARE(lost.count(), 1);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(host.status(), ClayNetwork::Connected);
        QVERIFY(!host.acceptingJoins());

        // No reconnect gets through while the server is unreachable (#299)
        QTest::qWait(3000);
        QVERIFY(!host.acceptingJoins());
        QCOMPARE(server.opens(host.networkId()), 1);

        ClayNetwork joiner;
        joiner.setSignalingUrl(server.url());
        joiner.setLinkConditions({{"dropSignaling", true}});
        QSignalSpy joinErrors(&joiner, &ClayNetwork::errorOccurred);
        joiner.joinRoom(host.networkId());
        QCOMPARE(joinErrors.count(), 1);
        QVERIFY(joinErrors.first().first().toString().contains("unreachable"));
        QCOMPARE(joiner.status(), ClayNetwork::Error);

        // Once it can be reached again, the host is back on it
        host.setLinkConditions({});
        QTRY_VERIFY_WITH_TIMEOUT(host.acceptingJoins(), 10000);
        QCOMPARE(server.opens(host.networkId()), 2);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(lost.count(), 1);
    }

    void leaveIsNotALoss()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        ClayNetwork host;
        host.setSignalingUrl(server.url());
        QSignalSpy created(&host, &ClayNetwork::roomCreated);
        QSignalSpy lost(&host, &ClayNetwork::signalingLost);

        host.createRoom();
        QVERIFY(created.wait(10000));
        host.leave();

        QTest::qWait(1000);
        QCOMPARE(lost.count(), 0);
    }

    // The public PeerJS server passes a message on only under the connection id
    // of an offer between the two. The host's candidates had another one, so a
    // joiner never got any (#869). On one computer they connect all the same,
    // as the host tries the joiner's; so what passes is counted.
    void whatTheHostSaysBelongsToTheOffer()
    {
        // Before the server, whose threads use them until it is gone
        std::mutex mutex;
        QStringList offers;
        int answers = 0, hostsCandidates = 0, joinersCandidates = 0;
        QStringList strays;
        QString code;
        FakePeerJSServer server(FakePeerJSServer::Options{});
        server.passes = [&](const QJsonObject &message) {
            std::lock_guard<std::mutex> lock(mutex);
            const QString type = message["type"].toString();
            const QString id = message["payload"].toObject()["connectionId"].toString();
            if (type == "OFFER") {
                offers << id;
                return true;
            }
            if (!offers.contains(id)) {
                strays << type + " under " + id;
                return false;
            }
            const bool fromHost = message["src"].toString() == code;
            if (type == "ANSWER")
                ++answers;
            else if (type == "CANDIDATE")
                ++(fromHost ? hostsCandidates : joinersCandidates);
            return true;
        };
        ClayNetwork host;
        host.setSignalingUrl(server.url());
        QSignalSpy created(&host, &ClayNetwork::roomCreated);
        host.createRoom();
        QVERIFY(created.wait(10000));
        {
            std::lock_guard<std::mutex> lock(mutex);
            code = host.networkId();
        }
        ClayNetwork joiner;
        joiner.setSignalingUrl(server.url());
        joiner.joinRoom(code);
        QTRY_VERIFY_WITH_TIMEOUT(joiner.connected(), 20000);

        std::lock_guard<std::mutex> lock(mutex);
        QCOMPARE(strays, QStringList());
        QCOMPARE(answers, 1);
        QVERIFY(hostsCandidates > 0);
        QVERIFY(joinersCandidates > 0);
    }

    // A host under a code of the app's choice (#796), and how the connection
    // to it goes
    void aHostIsFoundUnderItsOwnCode()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        ClayNetwork host, joiner;
        host.setSignalingUrl(server.url());
        host.setHostCode("some-app-482913");
        host.createRoom();
        QTRY_VERIFY_WITH_TIMEOUT(host.connected(), 10000);
        QCOMPARE(host.networkId(), QString("some-app-482913"));
        QVERIFY(server.registered("some-app-482913"));

        joiner.setSignalingUrl(server.url());
        joiner.joinRoom("some-app-482913");
        QTRY_VERIFY_WITH_TIMEOUT(joiner.connected() && host.nodes().size() == 1, 20000);
        QCOMPARE(joiner.routeTo(joiner.hostId()), QString("local"));
        QCOMPARE(host.routeTo(joiner.nodeId()), QString("local"));
        QCOMPARE(host.routeTo("nobody"), QString());
    }

    void whyNoNetworkCameAbout()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        server.hold("some-app-1", 60000);
        ClayNetwork host;
        host.setSignalingUrl(server.url());
        host.setHostCode("some-app-1");
        QSignalSpy hostFailed(&host, &ClayNetwork::attemptFailed);
        host.createRoom();
        QTRY_COMPARE_WITH_TIMEOUT(hostFailed.count(), 1, 10000);
        QCOMPARE(hostFailed.first().first().toString(), QString("code-taken"));

        ClayNetwork joiner;
        joiner.setSignalingUrl(server.url());
        QSignalSpy failed(&joiner, &ClayNetwork::attemptFailed);
        QSignalSpy errors(&joiner, &ClayNetwork::errorOccurred);
        joiner.joinRoom("some-app-2");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 10000);
        QCOMPARE(failed.first().first().toString(), QString("nobody-there"));
        QCOMPARE(errors.count(), 1);
        QCOMPARE(joiner.status(), ClayNetwork::Error);
        QVERIFY(joiner.networkId().isEmpty());

        joiner.setSignalingUrl("ws://127.0.0.1:1/peerjs");
        joiner.joinRoom("some-app-2");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 10000);
        QCOMPARE(failed.last().first().toString(), QString("no-server"));
    }

    // Somebody finds the host and never gets through to it: their place is
    // free again, and the host hears of it
    void whoNeverConnectsKeepsNoPlace()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        const QString hostId = QStringLiteral("some-app-3");
        std::atomic<bool> blocked{true};
        server.passes = [&](const QJsonObject &message) {
            return !blocked || message["src"].toString() != hostId;
        };
        ClayNetwork host, lost, joiner;
        host.setSignalingUrl(server.url());
        host.setHostCode(hostId);
        host.setMaxNodes(2);
        QSignalSpy missed(&host, &ClayNetwork::joinerFailed);
        QSignalSpy joined(&host, &ClayNetwork::playerJoined);
        host.createRoom();
        QTRY_VERIFY_WITH_TIMEOUT(host.connected(), 10000);
        lost.setSignalingUrl(server.url());
        lost.joinRoom(host.networkId());
        QTRY_VERIFY_WITH_TIMEOUT(!lost.nodeId().isEmpty(), 10000);
        const QString id = lost.nodeId();
        QTRY_COMPARE_WITH_TIMEOUT(missed.count(), 1, 40000);
        QCOMPARE(missed.first().first().toString(), id);
        QCOMPARE(joined.count(), 0);
        lost.leave();

        blocked = false;
        joiner.setSignalingUrl(server.url());
        joiner.joinRoom(host.networkId());
        QTRY_VERIFY_WITH_TIMEOUT(joiner.connected(), 20000);
    }

    // The server says that somebody who is in wants to join again
    void nobodyTakesThePlaceOfANode()
    {
        FakePeerJSServer server(FakePeerJSServer::Options{});
        QJsonObject offer;
        std::mutex offerMutex;
        server.passes = [&](const QJsonObject &message) {
            std::lock_guard<std::mutex> lock(offerMutex);
            if (message["type"].toString() == "OFFER")
                offer = message;
            return true;
        };
        ClayNetwork host, joiner;
        host.setSignalingUrl(server.url());
        QSignalSpy got(&joiner, &ClayNetwork::messageReceived);
        QSignalSpy joined(&host, &ClayNetwork::playerJoined);
        host.createRoom();
        QTRY_VERIFY_WITH_TIMEOUT(host.connected(), 10000);
        joiner.setSignalingUrl(server.url());
        joiner.joinRoom(host.networkId());
        QTRY_VERIFY_WITH_TIMEOUT(joiner.connected() && host.nodes().size() == 1, 20000);
        const QString before = host.connectionFingerprints(joiner.nodeId());
        {
            std::lock_guard<std::mutex> lock(offerMutex);
            server.say(host.networkId(), offer);
        }
        QTest::qWait(1000);
        QCOMPARE(host.connectionFingerprints(joiner.nodeId()), before);
        host.broadcast(QVariantMap{{"still", "there"}});
        QTRY_COMPARE_WITH_TIMEOUT(got.count(), 1, 5000);
        QCOMPARE(joined.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestCloudSignaling)
#include "tst_cloud_signaling.moc"
