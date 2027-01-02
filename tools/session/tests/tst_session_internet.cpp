// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A session over the internet (#796): both sides in this process, through a
// meeting server beside them that may cheat, and a real connection. What a
// session does once it has come about is shown by the tests of the loader and
// of Clayground Live, which run over the same server.

#include "meetingserver.h"
#include "relayserver.h"
#include "session.h"
#include "sessioncode.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaProperty>
#include <QPointer>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>
#include <memory>
#include <vector>

namespace {
const QString kFind = QStringLiteral("042517");
const QString kCode = QStringLiteral("482913706155");
const QString kOther = QStringLiteral("482913706156");

// A login for a relay server
const QString kUser = QStringLiteral("anna-at-the-relay");
const QString kPassword = QStringLiteral("nobody-reads-this");

// Somebody with a network and no session, who counts and keeps what they hear
const char* kStranger = R"(import QtQuick
import Clayground.Network
Network {
    property int count: 0
    property string heard: ""
    signalingMode: Network.SignalingMode.Cloud
    appId: "org.clayground.session"
    iceServers: [{ urls: "" }]
    onMessageReceived: (from, data) => { ++count; heard += JSON.stringify(data); passOn(data); }
    signal passOn(var data)
    function hostAt(code) { _hostAs(code); }
    function speak(node, data) { sendTo(node, data); }
})";

// Stands for the name the guest has at the meeting server
const QString kGuest = QStringLiteral("the guest");

// What an offer, an answer and a candidate carry, with this as their text
QJsonObject about(const QString& type, const QString& text)
{
    if (type == QLatin1String("CANDIDATE"))
        return {{"candidate", QJsonObject{{"candidate", text}, {"sdpMid", "0"}}}};
    return {{"connectionId", "one"}, {"sdp", QJsonObject{{"type", type.toLower()}, {"sdp", text}}}};
}

// Says one thing to a LAN host and is gone before the host has read it. Nothing
// in here lets the events of this process be handled.
bool hangUpAfter(quint16 port, const QByteArray& message)
{
    QTcpSocket socket;
    socket.connectToHost(QHostAddress(QHostAddress::LocalHost), port);
    if (!socket.waitForConnected(5000))
        return false;
    socket.write("GET /peerjs HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
    if (!socket.waitForReadyRead(5000) || !socket.readAll().contains(" 101 ") || message.size() > 125)
        return false;
    // One text frame, masked with zeros
    socket.write(QByteArray(1, char(0x81)) + char(0x80 | message.size()) + QByteArray(4, '\0') + message);
    if (!socket.waitForBytesWritten(5000))
        return false;
    // Read by the threads of the server, and then its end as well
    QTest::qSleep(200);
    socket.abort();
    QTest::qSleep(300);
    return true;
}

// The host is found, and the guest waits for its answer to the end
bool nothingFromTheHost(QJsonObject& message)
{
    const QString type = message["type"].toString();
    return type != "ANSWER" && !(type == "CANDIDATE" && message["src"] == SessionCode::meetingName(kFind));
}

// Two of them who pass on what each hears
const char* kBetween = R"(import QtQml
QtObject {
    id: between
    required property var toAnna
    required property var toBen
    property Connections a: Connections {
        target: between.toAnna
        function onPassOn(data) { between.toBen.speak(between.toBen.nodes[0], data); }
    }
    property Connections b: Connections {
        target: between.toBen
        function onPassOn(data) { between.toAnna.speak(between.toAnna.hostId, data); }
    }
})";
} // namespace

class TestSessionInternet : public QObject
{
    Q_OBJECT

private slots:
    // Under a rebase or a hook git names its own repository to all that runs, and
    // the "git init" here would write into that one (#799)
    void initTestCase()
    {
        for (const char* name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"})
            qunsetenv(name);
    }
    void init();
    void cleanup();

    void aSessionComesAbout();
    void anotherCodeOpensNothing();
    void oneTryOnEachConnection();
    void manyCodesInARow();
    void somebodyElseAnswersInItsPlace();
    void somebodyInBetweenGetsNothing();
    void aChangedConnectionIsNone();
    void theServerIsGoneAndBack();
    void theSessionGoesOnWithoutTheServer();
    void whatTheServerSaysLaterChangesNothing_data();
    void whatTheServerSaysLaterChangesNothing();
    void aBrokenMessageChangesNothing_data();
    void aBrokenMessageChangesNothing() { whatTheServerSaysLaterChangesNothing(); }
    void brokenOffersTakeNoPlaces();
    void aBrokenMessageOnTheWay_data();
    void aBrokenMessageOnTheWay();
    void whoHangsUpOnTheWiFiEndsNothing_data();
    void whoHangsUpOnTheWiFiEndsNothing();
    void nobodyIsThereYet();
    void theDigitsAreTaken();
    void aTryEndsAfterThirtySeconds();
    void whyItEnded_data();
    void whyItEnded();
    void whoIsConnectedIsNotSentAway();
    void aSceneThatLoadsLater_data();
    void aSceneThatLoadsLater();
    void aDropBeforeTheSceneIsHere();
    void whoStopsIsFreeAtOnce_data();
    void whoStopsIsFreeAtOnce();
    void anOldTryDoesNotReachTheNext();
    void theWiFiAsksNobodyOutside_data();
    void theWiFiAsksNobodyOutside();
    void settingsThatAreNone_data();
    void settingsThatAreNone();

    void aRelayGetsThemThrough();
    void aRelayThatGetsThroughFirst_data();
    void aRelayThatGetsThroughFirst();
    void nobodyGoesThroughARelayWithoutNeed();
    void theLoginStaysWithTheHost();
    void aRelayThatDoesNotAnswer_data();
    void aRelayThatDoesNotAnswer();
    void theFileOfARelay_data();
    void theFileOfARelay();

    void whoDropsOutComesBack_data();
    void whoDropsOutComesBack();
    void aBrokenMessageOnTheWayBack_data() { aBrokenMessageOnTheWay_data(); }
    void aBrokenMessageOnTheWayBack();

private:
    std::unique_ptr<HostSession> host(const QString& code = kCode, const RelaySettings& relay = {});
    // Two networks in between that let nothing through directly
    std::unique_ptr<RelayServer> blocked();
    static RelaySettings loginAt(const RelayServer& relay)
    {
        return {QStringLiteral("/home/anna/relay.json"), relay.address(), kUser, kPassword};
    }
    std::unique_ptr<GuestSession> guest(const QString& code = kFind + kCode, int tryMs = GuestSession::kTryMs);
    std::unique_ptr<QObject> stranger(const QString& url);
    static bool connected(const QObject* stranger) { return stranger->property("connected").toBool(); }
    static int count(const QObject* stranger) { return stranger->property("count").toInt(); }
    static void speak(QObject* stranger, const QVariantMap& message)
    {
        QMetaObject::invokeMethod(stranger, "speak", Q_ARG(QVariant, stranger->property("hostId")),
                                  Q_ARG(QVariant, message));
    }
    static QString name() { return SessionCode::meetingName(kFind); }
    // The next message of this kind arrives broken; true once it has
    std::shared_ptr<bool> breakOne(const QString& type, bool toTheHost);
    void write(const QByteArray& content)
    {
        QFile file(m_dir->filePath("room/Sandbox.qml"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<MeetingServer> m_server;
    int m_guests = 0;
};

void TestSessionInternet::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".store").toUtf8());
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->path()}), 0);
    QVERIFY(QDir(m_dir->path()).mkdir("room"));
    write("import QtQuick\nItem {}\n");
    m_engine = std::make_unique<QQmlEngine>();
    m_engine->addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    m_server = std::make_unique<MeetingServer>();
    m_server->use();
}

void TestSessionInternet::cleanup()
{
    QVERIFY2(!m_server->knows(kCode), "the meeting server was told the secret digits");
    m_engine.reset();
    m_server.reset();
}

std::unique_ptr<HostSession> TestSessionInternet::host(const QString& code, const RelaySettings& relay)
{
    auto made = std::make_unique<HostSession>(code);
    made->shareOverInternet(kFind);
    if (relay.isValid())
        made->goThrough(relay);
    made->setName("Anna");
    made->share(m_dir->filePath("room/Sandbox.qml"));
    made->open(m_engine.get());
    return made;
}

std::unique_ptr<GuestSession> TestSessionInternet::guest(const QString& code, int tryMs)
{
    auto made = std::make_unique<GuestSession>(m_dir->filePath(QStringLiteral(".came%1").arg(++m_guests)));
    made->setName("Ben");
    auto* one = made.get();
    connect(&one->source(), &LiveSource::ready, one, [one](const QString& folder) { one->shown(folder); });
    one->setTryMs(tryMs);
    one->enter(m_engine.get(), code);
    return made;
}

std::unique_ptr<QObject> TestSessionInternet::stranger(const QString& url)
{
    QQmlComponent component(m_engine.get());
    component.setData(kStranger, QUrl());
    std::unique_ptr<QObject> made(component.create());
    if (!made)
        qFatal("%s", qPrintable(component.errorString()));
    made->setProperty("signalingUrl", url);
    return made;
}

void TestSessionInternet::aSessionComesAbout()
{
    // What the log says of it, for whoever tries it between two networks
    for (const char* who : {"Anna", "Ben"})
        QTest::ignoreMessage(QtInfoMsg, QRegularExpression(
            QStringLiteral("^Session: the connection to %1 is direct, in the same network, \\d+ ms there and back")
                .arg(QLatin1String(who))));
    const auto anna = host();
    QVERIFY(anna->line().contains("Session over the internet, code 042 517 482 913 706 155"));
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    QTRY_VERIFY(!anna->line().contains("meeting server"));
    const auto ben = guest("042 517 482 913 706 155");
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    QVERIFY(ben->question().contains("Anna's session: room/Sandbox.qml"));
    QVERIFY(ben->question().contains("microphone without asking again"));
    ben->agree();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Inside, 15000);
    QTRY_VERIFY(anna->line().contains("Here: Ben"));
    // Who they are and what they do there goes past the server
    for (const char* theirs : {"Ben", "Anna", "Sandbox"})
        QVERIFY(!m_server->heard().contains(theirs));
    // The STUN server as well, beside the two who came
    QVERIFY(m_server->asked() > 2);
    // And the server passed on every address (#869): here the two find each
    // other also without, in two networks they do not
    QCOMPARE(m_server->strays(), 0);
    // Both have had three answers to a ping by then
    QTest::qWait(8000);
}

void TestSessionInternet::anotherCodeOpensNothing()
{
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest(kFind + kOther);
    QTRY_VERIFY_WITH_TIMEOUT(ben->notice().contains("another code: check the last twelve digits"), 15000);
    QCOMPARE(ben->phase(), GuestSession::Entering);
    QVERIFY(!ben->isOpen());
    QCOMPARE(ben->hostName(), QString());
    QTRY_VERIFY_WITH_TIMEOUT(anna->line().contains("does not prove the code was turned away"), 10000);
    QVERIFY(!anna->line().contains("Ben"));
    // The right one is let in after that
    QVERIFY(ben->enter(m_engine.get(), kFind + kCode));
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
}

void TestSessionInternet::oneTryOnEachConnection()
{
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto node = stranger(m_server->url());
    QMetaObject::invokeMethod(node.get(), "join", Q_ARG(QVariant, name()));
    QTRY_VERIFY_WITH_TIMEOUT(connected(node.get()), 15000);
    QVariant ends;
    QMetaObject::invokeMethod(node.get(), "connectionFingerprints", Q_RETURN_ARG(QVariant, ends),
                              Q_ARG(QVariant, node->property("hostId")));
    for (const QString& code : {kOther, QStringLiteral("482913706157"), kCode}) {
        const SessionCode::Agreement own(SessionCode::Agreement::Guest, code, ends.toString());
        speak(node.get(), {{"key", QString::fromLatin1(own.own())}});
    }
    QTRY_COMPARE_WITH_TIMEOUT(count(node.get()), 1, 5000);
    QElapsedTimer since;
    since.start();
    // Not proven, it is put out, and has heard nothing more
    QTRY_VERIFY_WITH_TIMEOUT(!connected(node.get()), HostSession::kProveMs + 3000);
    qInfo() << "put out after" << since.elapsed() << "ms";
    QCOMPARE(count(node.get()), 1);
}

// Somebody tries as fast as this computer makes connections: some are answered
// at once, and then one a second
void TestSessionInternet::manyCodesInARow()
{
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    QElapsedTimer since;
    since.start();
    int came = 0, answered = 0;
    for (int round = 0; round < 10; ++round) {
        std::vector<std::unique_ptr<QObject>> crowd;
        for (int i = 0; i < 6; ++i) {
            crowd.push_back(stranger(m_server->url()));
            QMetaObject::invokeMethod(crowd.back().get(), "join", Q_ARG(QVariant, name()));
        }
        // Six at a time, as a session has no more places. One that found none
        // had no try.
        QTest::qWaitFor([&] {
            return std::all_of(crowd.cbegin(), crowd.cend(), [](const auto& one) { return connected(one.get()); });
        }, 5000);
        for (const auto& one : crowd) {
            if (!connected(one.get()))
                continue;
            ++came;
            // A point like any other
            speak(one.get(), {{"key", QString(64, u'7')}});
        }
        QTest::qWaitFor([&] {
            return std::all_of(crowd.cbegin(), crowd.cend(),
                               [](const auto& one) { return count(one.get()) > 0 || !connected(one.get()); });
        }, 3000);
        for (const auto& one : crowd) {
            answered += count(one.get()) > 0;
            QMetaObject::invokeMethod(one.get(), "leave");
        }
        // Their places are free again
        QTest::qWait(100);
    }
    qInfo() << came << "tries in" << since.elapsed() << "ms, answered:" << answered;
    QVERIFY(came > 40);
    QVERIFY(answered >= HostSession::kTriesAtOnce);
    QVERIFY(answered <= HostSession::kTriesAtOnce + since.elapsed() / 1000 + 1);

    // Whoever has the code still comes in
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 30000);
}

// The server gives the six digits to somebody else, who does not know the rest
void TestSessionInternet::somebodyElseAnswersInItsPlace()
{
    const auto other = host("000000000000");
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    QTRY_VERIFY_WITH_TIMEOUT(ben->notice().contains("something answered in its place"), 15000);
    QCOMPARE(ben->phase(), GuestSession::Entering);
    QVERIFY(!ben->isOpen());
    QCOMPARE(ben->hostName(), QString());
    QVERIFY(!ben->source().hasVersion());
    // It does not learn who wanted to join, and gets no second try by itself
    QTest::qWait(4000);
    QVERIFY(!other->line().contains("Ben"));
    QVERIFY(!ben->isOpen());
}

// The server has two connections of its own, one to each, and passes on what
// they say. Both have the right code.
void TestSessionInternet::somebodyInBetweenGetsNothing()
{
    MeetingServer forTheGuest;
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto toAnna = stranger(m_server->url());
    const auto toBen = stranger(forTheGuest.url());
    QMetaObject::invokeMethod(toBen.get(), "hostAt", Q_ARG(QVariant, name()));
    QTRY_VERIFY_WITH_TIMEOUT(forTheGuest.has(name()), 10000);
    QMetaObject::invokeMethod(toAnna.get(), "join", Q_ARG(QVariant, name()));
    QTRY_VERIFY_WITH_TIMEOUT(connected(toAnna.get()), 15000);
    QQmlComponent component(m_engine.get());
    component.setData(kBetween, QUrl());
    const std::unique_ptr<QObject> between(component.createWithInitialProperties(
        {{"toAnna", QVariant::fromValue(toAnna.get())}, {"toBen", QVariant::fromValue(toBen.get())}}));
    QVERIFY2(between, qPrintable(component.errorString()));

    forTheGuest.use();
    const auto ben = guest();
    // Before the host has put the one in between out
    QTRY_VERIFY2_WITH_TIMEOUT(ben->notice().contains("something answered in its place"), qPrintable(ben->notice()),
                              HostSession::kProveMs);
    QVERIFY(!ben->isOpen());
    // Each has said its half of a key, and nothing else
    QCOMPARE(count(toBen.get()), 1);
    QCOMPARE(count(toAnna.get()), 1);
    const QString all = toBen->property("heard").toString() + toAnna->property("heard").toString();
    for (const QString& theirs : {QStringLiteral("Ben"), QStringLiteral("Anna"), QStringLiteral("Sandbox"), kCode})
        QVERIFY2(!all.contains(theirs), qPrintable(all));
    QTRY_VERIFY_WITH_TIMEOUT(anna->line().contains("does not prove the code was turned away"), 10000);
    QVERIFY(!forTheGuest.knows(kCode));
}

// The server puts another certificate into what the two tell each other
void TestSessionInternet::aChangedConnectionIsNone()
{
    m_server->cheat = [](QJsonObject& message) {
        static const QRegularExpression print(QStringLiteral("(a=fingerprint:sha-256 )[0-9A-Fa-f:]+"));
        QJsonObject payload = message["payload"].toObject();
        QJsonObject about = payload["sdp"].toObject();
        QString text = about["sdp"].toString();
        if (!text.contains(print))
            return true;
        about["sdp"] = text.replace(print, QStringLiteral("\\1") + QStringList(32, QStringLiteral("AB")).join(u':'));
        payload["sdp"] = about;
        message["payload"] = payload;
        return true;
    };
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    // Longer than usual: the host says what it has seen after the guest has
    const auto ben = guest(kFind + kCode, 90000);
    QTRY_VERIFY2_WITH_TIMEOUT(ben->notice().contains("no direct connection comes about"),
                              qPrintable(ben->notice()), 20000);
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("Somebody has found the session, and no direct connection"),
                              qPrintable(anna->line()), 25000);
    // Once it stops, the next try gets through
    m_server->cheat = [](QJsonObject&) { return true; };
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 40000);
}

void TestSessionInternet::theServerIsGoneAndBack()
{
    m_server->stop();
    const auto anna = host();
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("the meeting server does not answer"),
                              qPrintable(anna->line()), 15000);
    const auto ben = guest();
    QTRY_VERIFY2_WITH_TIMEOUT(ben->notice().contains("The meeting server does not answer"),
                              qPrintable(ben->notice()), 15000);
    QCOMPARE(ben->phase(), GuestSession::Searching);
    QVERIFY(m_server->start());
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 15000);
    QTRY_VERIFY(!anna->line().contains("meeting server"));
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 30000);
    QCOMPARE(ben->notice(), QString());
}

void TestSessionInternet::theSessionGoesOnWithoutTheServer()
{
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    ben->agree();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Inside, 15000);
    m_server->stop();
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("nobody new can join until it is back"),
                              qPrintable(anna->line()), 10000);
    const QString before = ben->source().state().value("version").toString();
    write("import QtQuick\nItem { width: 5 }\n");
    anna->share(m_dir->filePath("room/Sandbox.qml"));
    QTRY_VERIFY_WITH_TIMEOUT(ben->source().state().value("version").toString() != before, 15000);
    QCOMPARE(ben->phase(), GuestSession::Inside);
    QVERIFY(m_server->start());
    QTRY_VERIFY_WITH_TIMEOUT(!anna->line().contains("meeting server"), 20000);
    anna->close();
    QTRY_VERIFY2_WITH_TIMEOUT(ben->notice().contains("has ended the session"), qPrintable(ben->notice()), 10000);
    QCOMPARE(ben->phase(), GuestSession::Searching);
}

// It has brought the two together, and has no more say in it
void TestSessionInternet::whatTheServerSaysLaterChangesNothing_data()
{
    QTest::addColumn<QJsonObject>("message");
    QTest::newRow("ERROR") << QJsonObject{{"type", "ERROR"}, {"payload", QJsonObject{{"msg", "no"}}}};
    QTest::newRow("ID-TAKEN") << QJsonObject{{"type", "ID-TAKEN"}, {"payload", QJsonObject{{"msg", "no"}}}};
    QTest::newRow("OPEN") << QJsonObject{{"type", "OPEN"}};
    QTest::newRow("EXPIRE") << QJsonObject{{"type", "EXPIRE"}, {"src", name()}};
    QTest::newRow("REJECT") << QJsonObject{{"type", "REJECT"}, {"payload", QJsonObject{{"reason", "no"}}}};
}

// Nor has whoever else reaches the server, with something that is no offer, no
// answer and no candidate, or one that nobody waits for (#833)
void TestSessionInternet::aBrokenMessageChangesNothing_data()
{
    QTest::addColumn<QJsonObject>("message");
    const auto row = [](const char* tag, const QString& type, const QString& from, const QString& text) {
        QTest::newRow(tag) << QJsonObject{{"type", type}, {"src", from}, {"payload", about(type, text)}};
    };
    const QString half = QStringLiteral("v=0\r\na=ice-ufrag:abcd\r\na=ice-pwd:abcdefghijklmnopqrstuv\r\n");
    row("OFFER of a stranger", "OFFER", "nobody", "nonsense");
    row("OFFER of a stranger, a half one", "OFFER", "nobody", half);
    QTest::newRow("OFFER with nothing in it") << QJsonObject{{"type", "OFFER"}};
    row("OFFER as the guest", "OFFER", kGuest, "nonsense");
    row("ANSWER as the host", "ANSWER", name(), "nonsense");
    row("ANSWER as the host, a half one", "ANSWER", name(), half);
    row("ANSWER as the guest", "ANSWER", kGuest, "nonsense");
    row("CANDIDATE as the host", "CANDIDATE", name(), "nonsense");
    row("CANDIDATE as the guest", "CANDIDATE", kGuest, "nonsense");
}

void TestSessionInternet::whatTheServerSaysLaterChangesNothing()
{
    QFETCH(QJsonObject, message);
    QString guestsName;
    m_server->cheat = [&guestsName](QJsonObject& passing) {
        if (passing["type"].toString() == QLatin1String("OFFER"))
            guestsName = passing["src"].toString();
        return true;
    };
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    ben->agree();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Inside, 15000);
    const auto stands = [](const Session& session) {
        const auto* net = session.room()->property("net").value<QObject*>();
        // Connected, and not in an error either
        return net->property("connected").toBool() && net->property("status").toInt() == 2;
    };
    QVERIFY(stands(*anna) && stands(*ben));
    // Another one after each connection, so nobody was out for a moment either
    const auto connection = [&ben] {
        auto* net = ben->room()->property("net").value<QObject*>();
        QVariant ends;
        QMetaObject::invokeMethod(net, "connectionFingerprints", Q_RETURN_ARG(QVariant, ends),
                                  Q_ARG(QVariant, net->property("hostId")));
        return ends.toString();
    };
    const QString first = connection();
    QVERIFY(!first.isEmpty());

    QVERIFY(!guestsName.isEmpty());
    if (message["src"].toString() == kGuest)
        message["src"] = guestsName;
    m_server->sayToAll(message);
    // Longer than a host waits before it asks the server again
    QTest::qWait(HostSession::kAgainMs + 1500);
    QVERIFY(stands(*anna));
    QVERIFY(stands(*ben));
    QCOMPARE(connection(), first);
    QCOMPARE(ben->phase(), GuestSession::Inside);
    QCOMPARE(ben->notice(), QString());
    QVERIFY2(anna->line().contains("Here: Ben") && !anna->line().contains("meeting server"), qPrintable(anna->line()));
    const QString before = ben->source().state().value("version").toString();
    write("import QtQuick\nItem { width: 5 }\n");
    anna->share(m_dir->filePath("room/Sandbox.qml"));
    QTRY_VERIFY_WITH_TIMEOUT(ben->source().state().value("version").toString() != before, 15000);
}

// Whoever sends one is dropped, or a handful of them would fill the session
void TestSessionInternet::brokenOffersTakeNoPlaces()
{
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const int places = anna->room()->property("net").value<QObject*>()->property("maxNodes").toInt();
    QVERIFY(places > 1);
    for (int i = 0; i < 2 * places; ++i)
        QVERIFY(m_server->pass({{"type", "OFFER"}, {"src", QStringLiteral("stranger-%1").arg(i)}, {"dst", name()},
                                {"payload", about("OFFER", "nonsense")}}));
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
}

std::shared_ptr<bool> TestSessionInternet::breakOne(const QString& type, bool toTheHost)
{
    const auto broken = std::make_shared<bool>(false);
    m_server->cheat = [=](QJsonObject& message) {
        if (!*broken && message["type"].toString() == type && (message["dst"].toString() == name()) == toTheHost) {
            message["payload"] = about(type, QStringLiteral("nonsense"));
            *broken = true;
        }
        return true;
    };
    return broken;
}

void TestSessionInternet::aBrokenMessageOnTheWay_data()
{
    QTest::addColumn<QString>("type");
    QTest::addColumn<bool>("toTheHost");
    QTest::newRow("OFFER") << "OFFER" << true;
    QTest::newRow("ANSWER") << "ANSWER" << false;
    QTest::newRow("CANDIDATE to the host") << "CANDIDATE" << true;
    QTest::newRow("CANDIDATE to the guest") << "CANDIDATE" << false;
}

// This try is over, or gets through without it, and the guest is in all the same
void TestSessionInternet::aBrokenMessageOnTheWay()
{
    QFETCH(QString, type);
    QFETCH(bool, toTheHost);
    const auto broken = breakOne(type, toTheHost);
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 40000);
    QVERIFY(*broken);
}

void TestSessionInternet::whoHangsUpOnTheWiFiEndsNothing_data()
{
    QTest::addColumn<QString>("message");
    QTest::newRow("without the code") << R"({"id":"x","secret":"nonsense"})";
    QTest::newRow("no message at all") << "nonsense";
    QTest::newRow("with the code") << R"({"id":"x","secret":"%1"})";
    QTest::newRow("under the host's name") << R"({"id":"HOST","secret":"%1"})";
}

void TestSessionInternet::whoHangsUpOnTheWiFiEndsNothing()
{
    QFETCH(QString, message);
    HostSession anna(kCode);
    anna.setName("Anna");
    anna.share(m_dir->filePath("room/Sandbox.qml"));
    QVERIFY(anna.open(m_engine.get()));
    const auto ben = guest(kCode);
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    ben->agree();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Inside, 15000);

    // Its port and its secret are in the code of the network
    const QStringList code = anna.room()->property("net").value<QObject*>()->property("networkId").toString().split('-');
    QCOMPARE(code.size(), 3);
    if (message.contains("%1"))
        message = message.arg(code[2]);
    QVERIFY(hangUpAfter(quint16(code[1].toUInt(nullptr, 36)), message.toUtf8()));
    QTest::qWait(500);

    QCOMPARE(ben->phase(), GuestSession::Inside);
    QVERIFY2(anna.line().contains("Here: Ben"), qPrintable(anna.line()));
    const QString before = ben->source().state().value("version").toString();
    write("import QtQuick\nItem { width: 5 }\n");
    anna.share(m_dir->filePath("room/Sandbox.qml"));
    QTRY_VERIFY_WITH_TIMEOUT(ben->source().state().value("version").toString() != before, 15000);
}

void TestSessionInternet::nobodyIsThereYet()
{
    const auto ben = guest();
    QTRY_VERIFY2_WITH_TIMEOUT(ben->notice().contains("no session with these first six digits now"),
                              qPrintable(ben->notice()), 15000);
    // Nor is it looked for on the Wi-Fi meanwhile
    QVERIFY(!ben->searching());
    const auto anna = host();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 30000);
}

void TestSessionInternet::theDigitsAreTaken()
{
    m_server->take(name());
    const auto anna = host();
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("another session has the same first six digits"),
                              qPrintable(anna->line()), 15000);
    m_server->giveBack(name());
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 15000);
    QTRY_VERIFY(!anna->line().contains("meeting server"));
}

// Nobody shares anything: each second is said, and with the thirtieth it is over
void TestSessionInternet::aTryEndsAfterThirtySeconds()
{
    QCOMPARE(GuestSession::kTryMs, 30000);
    GuestSession ben(m_dir->filePath(".came"));
    QStringList said;
    connect(&ben, &GuestSession::waited, &ben, [&] { said << ben.progress().section(u'\n', -1); });
    QElapsedTimer since;
    since.start();
    QVERIFY(ben.enter(m_engine.get(), kFind + kCode));
    QCOMPARE(ben.doing(), QStringLiteral("Looking for the session"));
    QCOMPARE(ben.progress(), QStringLiteral("Asking the meeting server for it.\n0 of at most 30 seconds"));
    QTRY_VERIFY2_WITH_TIMEOUT(ben.notice().endsWith("still runs. Trying again."), qPrintable(ben.notice()), 10000);
    QVERIFY2(ben.progress().startsWith("Waiting a moment before the next try.\n"), qPrintable(ben.progress()));
    QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Entering, 32000);
    const qint64 took = since.elapsed();
    QVERIFY2(took > 29000 && took < 31000, qPrintable(QString::number(took)));
    QVERIFY2(ben.notice().contains("no session with these first six digits now")
                 && ben.notice().endsWith(" Tried for 30 seconds."), qPrintable(ben.notice()));
    for (int second = 1; second < 30; ++second)
        QCOMPARE(said.value(second - 1), QStringLiteral("%1 of at most 30 seconds").arg(second));
    // By itself it does not begin again
    QVERIFY(!ben.isOpen());
    const int asked = m_server->asked();
    const int count = int(said.size());
    QTest::qWait(7000);
    QCOMPARE(m_server->asked(), asked);
    QCOMPARE(said.size(), count);
    QCOMPARE(ben.phase(), GuestSession::Entering);
}

void TestSessionInternet::whyItEnded_data()
{
    QTest::addColumn<QString>("typed");
    QTest::addColumn<QString>("trouble");
    QTest::addColumn<int>("tryMs");
    QTest::addColumn<QString>("why");
    QTest::newRow("no meeting server") << kFind + kCode << "server" << 4000
                                       << "The meeting server does not answer, so the session cannot be found.";
    QTest::newRow("no way") << kFind + kCode << "way" << 17000
                            << "The session is there, and no direct connection comes about: one of the two networks";
    QTest::newRow("nobody on the Wi-Fi") << kCode << "" << 4000 << "No session was found on this Wi-Fi.";
    // A try that has not come to its end
    QTest::newRow("no answer") << kFind + kCode << "way" << 3000 << "The session did not answer.";
}

void TestSessionInternet::whyItEnded()
{
    QFETCH(QString, typed);
    QFETCH(QString, trouble);
    QFETCH(int, tryMs);
    QFETCH(QString, why);
    std::unique_ptr<HostSession> anna;
    if (trouble == "way") {
        anna = host();
        QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
        m_server->cheat = &nothingFromTheHost;
    } else if (trouble == "server") {
        m_server->stop();
    }
    const auto ben = guest(typed, tryMs);
    if (trouble == "way")
        QTRY_VERIFY2(ben->progress().startsWith("Connecting to the other one's Dojo.\n"), qPrintable(ben->progress()));
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Entering, tryMs + 1000);
    QVERIFY2(ben->notice().startsWith(why), qPrintable(ben->notice()));
    QVERIFY2(ben->notice().endsWith(QStringLiteral(" Tried for %1 seconds.").arg(tryMs / 1000)), qPrintable(ben->notice()));
    QVERIFY(!ben->notice().contains("again"));
    QVERIFY(!ben->isOpen());
}

// To read the question and to fetch a large scene takes as long as it takes. A
// host that goes before the scene is here is waited for as at the beginning.
void TestSessionInternet::whoIsConnectedIsNotSentAway()
{
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    GuestSession ben(m_dir->filePath(".came"));
    ben.setTryMs(5000);
    QVERIFY(ben.enter(m_engine.get(), kFind + kCode));
    QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Asking, 5000);
    QTest::qWait(5500);
    QCOMPARE(ben.phase(), GuestSession::Asking);
    ben.agree();
    QCOMPARE(ben.doing(), QStringLiteral("Fetching the scene"));
    QVERIFY2(ben.progress().startsWith("From Anna: room/Sandbox.qml, 1 file") && ben.progress().endsWith("\n0 seconds"),
             qPrintable(ben.progress()));
    // Nobody here shows what has come
    QTest::qWait(5500);
    QCOMPARE(ben.phase(), GuestSession::Arriving);
    QVERIFY2(ben.progress().endsWith("\n5 seconds"), qPrintable(ben.progress()));
    anna->close();
    QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Searching, 3000);
    QCOMPARE(ben.notice(), QStringLiteral("Anna has ended the session. Trying again."));
    QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Entering, 6000);
    QVERIFY2(ben.notice().endsWith(" Tried for 5 seconds."), qPrintable(ben.notice()));
}

void TestSessionInternet::aSceneThatLoadsLater_data()
{
    QTest::addColumn<bool>("changes");
    QTest::newRow("the first one") << false;
    QTest::newRow("the host changes to another one") << true;
}

// The host is there before its scene is. What was said of that is over with it.
void TestSessionInternet::aSceneThatLoadsLater()
{
    QFETCH(bool, changes);
    HostSession anna(kCode);
    anna.shareOverInternet(kFind);
    anna.setName("Anna");
    if (changes)
        anna.share(m_dir->filePath("room/Sandbox.qml"));
    QVERIFY(anna.open(m_engine.get()));
    if (changes)
        anna.shareNothing();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    GuestSession ben(m_dir->filePath(".came"));
    QVERIFY(ben.enter(m_engine.get(), kFind + kCode));
    QTRY_COMPARE_WITH_TIMEOUT(ben.doing(), QStringLiteral("Waiting for the scene"), 10000);
    QVERIFY2(ben.notice().endsWith("Its scene has not loaded there yet."), qPrintable(ben.notice()));
    anna.share(m_dir->filePath("room/Sandbox.qml"));
    QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Asking, 10000);
    QCOMPARE(ben.notice(), QString());
    ben.agree();
    QCOMPARE(ben.phase(), GuestSession::Arriving);
    QCOMPARE(ben.notice(), QString());
    QVERIFY2(ben.progress().startsWith("From Anna: room/Sandbox.qml, 1 file") && ben.progress().endsWith("\n0 seconds"),
             qPrintable(ben.progress()));
    // One that did not load here is another matter
    ben.setNotice("The scene did not load here: Sandbox.qml:3 wrong");
    QCOMPARE(ben.progress(), QStringLiteral("The next save over there is tried by itself."));
}

// The time runs from the drop on. Back in time the scene goes on coming, and else
// it ends with what happened.
void TestSessionInternet::aDropBeforeTheSceneIsHere()
{
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    GuestSession ben(m_dir->filePath(".came"));
    ben.setTryMs(8000);
    QVERIFY(ben.enter(m_engine.get(), kFind + kCode));
    QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Asking, 8000);
    ben.agree();
    // Nobody here shows what has come
    QCOMPARE(ben.phase(), GuestSession::Arriving);
    const auto net = [](const Session& session) { return session.room()->property("net").value<QObject*>(); };
    for (auto* one : {net(*anna), net(ben)})
        one->setProperty("gracePeriod", 1000);
    const auto drop = [&](bool dropped) {
        net(ben)->setProperty("linkConditions", dropped ? QVariantMap{{"blackout", true}} : QVariantMap());
    };

    drop(true);
    QTRY_VERIFY_WITH_TIMEOUT(ben.isAway(), 5000);
    QCOMPARE(ben.phase(), GuestSession::Arriving);
    QCOMPARE(ben.notice(), QStringLiteral("The connection to Anna was lost. Trying to get it back."));
    QCOMPARE(ben.progress(), QStringLiteral("Connecting again.\n0 of at most 8 seconds"));
    drop(false);
    QTRY_VERIFY_WITH_TIMEOUT(!ben.isAway(), 7000);
    QCOMPARE(ben.phase(), GuestSession::Arriving);
    QCOMPARE(ben.notice(), QString());
    QVERIFY2(ben.progress().startsWith("From Anna: ") && !ben.progress().contains("at most"), qPrintable(ben.progress()));
    QTest::qWait(8500);
    QCOMPARE(ben.phase(), GuestSession::Arriving);

    drop(true);
    QTRY_VERIFY_WITH_TIMEOUT(ben.isAway(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Entering, 9000);
    QCOMPARE(ben.notice(), QStringLiteral("The connection to Anna was lost. Tried for 8 seconds."));
    QVERIFY(!ben.isOpen());
}

void TestSessionInternet::whoStopsIsFreeAtOnce_data()
{
    QTest::addColumn<QString>("begins");
    QTest::newRow("asking the server") << "Asking the meeting server";
    QTest::newRow("connecting") << "Connecting to the other";
    QTest::newRow("between two tries") << "Waiting a moment";
}

// And the next one, with the same code, comes about as if it was the first
void TestSessionInternet::whoStopsIsFreeAtOnce()
{
    QFETCH(QString, begins);
    std::unique_ptr<HostSession> anna;
    if (!begins.startsWith("Waiting")) {
        anna = host();
        QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
        m_server->cheat = &nothingFromTheHost;
    }
    const auto ben = guest();
    QTRY_VERIFY2_WITH_TIMEOUT(ben->progress().startsWith(begins), qPrintable(ben->progress()), 10000);
    ben->leave();
    QCOMPARE(ben->phase(), GuestSession::Entering);
    QCOMPARE(ben->notice(), QString());
    QVERIFY(!ben->isOpen());
    m_server->cheat = [](QJsonObject&) { return true; };
    if (!anna) {
        anna = host();
        QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    }
    QVERIFY(ben->enter(m_engine.get(), kFind + kCode));
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 10000);
    QCOMPARE(ben->notice(), QString());
}

// Stopped while it was ending by itself: what was put off is not done to the
// next one, and nothing the old network still says is taken for its news
void TestSessionInternet::anOldTryDoesNotReachTheNext()
{
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    const QPointer<QObject> old = ben->room();
    QVERIFY(old);
    ben->failed("incompatible-version", "another one");
    ben->leave();
    QVERIFY(ben->enter(m_engine.get(), kFind + kCode));
    QVERIFY(old && ben->room() != old);
    QMetaObject::invokeMethod(old->property("net").value<QObject*>(), "_attemptFailed",
                              Q_ARG(QString, "nobody-there"), Q_ARG(QString, "late"));
    QCOMPARE(ben->notice(), QString());
    QStringList notices;
    connect(ben.get(), &Session::changed, this, [&] { notices << ben->notice(); });
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 10000);
    notices.removeAll(QString());
    QCOMPARE(notices, QStringList());
    QVERIFY(!old);
}

// The servers of this test are set, and whoever is on the Wi-Fi does not ask them
void TestSessionInternet::theWiFiAsksNobodyOutside_data()
{
    QTest::addColumn<QString>("typed");
    QTest::addColumn<bool>("isCode");
    QTest::newRow("its code") << kCode << true;
    QTest::newRow("a digit is wrong") << kOther << true;
    QTest::newRow("with the number") << kCode + "1" << true;
    QTest::newRow("a digit too few") << kCode.left(11) << false;
    QTest::newRow("sixteen") << kCode + "1234" << false;
    QTest::newRow("seventeen") << kCode + "12345" << false;
    QTest::newRow("nineteen") << kCode + "1234567" << false;
}

void TestSessionInternet::theWiFiAsksNobodyOutside()
{
    QFETCH(QString, typed);
    QFETCH(bool, isCode);
    HostSession anna(kCode);
    anna.share(m_dir->filePath("room/Sandbox.qml"));
    QVERIFY(anna.open(m_engine.get()));
    QVERIFY(!anna.overInternet());
    GuestSession ben(m_dir->filePath(".came"));
    QCOMPARE(ben.enter(m_engine.get(), typed), isCode);
    QCOMPARE(ben.isOpen(), isCode);
    QVERIFY(!ben.overInternet());
    if (typed == kCode)
        QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Asking, 15000);
    else if (typed == kOther)
        QTRY_VERIFY_WITH_TIMEOUT(ben.notice().contains("another code"), 15000);
    else
        QTest::qWait(1000);
    QCOMPARE(m_server->asked(), 0);
    QCOMPARE(m_server->heard(), QByteArray());
}

void TestSessionInternet::settingsThatAreNone_data()
{
    QTest::addColumn<QByteArray>("meeting");
    QTest::addColumn<QByteArray>("stun");
    QTest::addColumn<QByteArray>("hold");
    QTest::addColumn<QString>("said");
    QTest::newRow("no address") << QByteArray("my server") << QByteArray("none") << QByteArray() << "CLAY_SESSION_MEETING";
    QTest::newRow("a web page") << QByteArray("https://example.org") << QByteArray("none") << QByteArray() << "CLAY_SESSION_MEETING";
    QTest::newRow("no STUN server") << QByteArray("ws://127.0.0.1:1/p") << QByteArray("example") << QByteArray()
                                   << "CLAY_SESSION_STUN";
    for (const char* hold : {"soon", "-1", "3601"})
        QTest::newRow(hold) << QByteArray("ws://127.0.0.1:1/p") << QByteArray("none") << QByteArray(hold)
                            << "CLAY_SESSION_HOLD";
}

// Said, and the usual servers are not asked instead
void TestSessionInternet::settingsThatAreNone()
{
    QFETCH(QByteArray, meeting);
    QFETCH(QByteArray, stun);
    QFETCH(QByteArray, hold);
    QFETCH(QString, said);
    qputenv("CLAY_SESSION_MEETING", meeting);
    qputenv("CLAY_SESSION_STUN", stun);
    qputenv("CLAY_SESSION_HOLD", hold);
    const auto restore = qScopeGuard([] { qunsetenv("CLAY_SESSION_HOLD"); });
    const auto anna = host();
    QVERIFY(!anna->isOpen());
    QVERIFY2(anna->line().contains(said), qPrintable(anna->line()));
    const auto ben = guest();
    QVERIFY(!ben->isOpen());
    QCOMPARE(ben->phase(), GuestSession::Entering);
    QVERIFY2(ben->notice().contains(said), qPrintable(ben->notice()));
}

// ------------------------------------------------------ a dropout (#325)

void TestSessionInternet::whoDropsOutComesBack_data()
{
    QTest::addColumn<bool>("throughARelay");
    QTest::addColumn<bool>("serverToo");
    QTest::newRow("directly") << false << false;
    QTest::newRow("through a relay") << true << false;
    // As with a Wi-Fi that is gone: nothing at all is reached
    QTest::newRow("the server is gone as well") << false << true;
}

// Without the meeting server's help it could not: the two have to find each
// other anew. What it learns is no more than the first time.
void TestSessionInternet::whoDropsOutComesBack()
{
    QFETCH(bool, throughARelay);
    QFETCH(bool, serverToo);
    std::unique_ptr<RelayServer> relay;
    if (throughARelay)
        relay = blocked();
    const auto anna = relay ? host(kCode, loginAt(*relay)) : host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    ben->agree();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Inside, 15000);
    const QString way = QLatin1String(throughARelay ? "Here: Ben (through the relay)" : "Here: Ben (direct)");
    QTRY_VERIFY2(anna->line().contains(way), qPrintable(anna->line()));
    const auto net = [](const Session& session) { return session.room()->property("net").value<QObject*>(); };
    const auto connection = [&] {
        QVariant ends;
        QMetaObject::invokeMethod(net(*ben), "connectionFingerprints", Q_RETURN_ARG(QVariant, ends),
                                  Q_ARG(QVariant, net(*ben)->property("hostId")));
        return ends.toString();
    };
    const QString node = net(*ben)->property("nodeId").toString();
    const QString first = connection();
    QVERIFY(!first.isEmpty());

    for (const auto& one : {net(*anna), net(*ben)})
        one->setProperty("gracePeriod", 1000);
    if (serverToo)
        m_server->stop();
    net(*ben)->setProperty("linkConditions", QVariantMap{{"blackout", true}});
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("Here: Ben (away)"), qPrintable(anna->line()), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(ben->isAway(), 5000);
    // Saved while nothing gets through
    const QString before = ben->source().state().value("version").toString();
    write("import QtQuick\nItem { width: 7 }\n");
    anna->share(m_dir->filePath("room/Sandbox.qml"));
    QTest::qWait(1000);
    QCOMPARE(ben->phase(), GuestSession::Inside);

    // Tries that failed are nobody new who found no way
    QVERIFY2(!anna->line().contains("Somebody has found"), qPrintable(anna->line()));

    if (serverToo)
        QVERIFY(m_server->start());
    net(*ben)->setProperty("linkConditions", QVariantMap());
    QTRY_VERIFY_WITH_TIMEOUT(!ben->isAway(), 20000);
    QCOMPARE(ben->phase(), GuestSession::Inside);
    QCOMPARE(net(*ben)->property("nodeId").toString(), node);
    QVERIFY(!connection().isEmpty() && connection() != first);
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains(way), qPrintable(anna->line()), 10000);
    QTRY_COMPARE_WITH_TIMEOUT(ben->route(), QLatin1String(throughARelay ? "relay" : "local"), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(ben->source().state().value("version").toString() != before, 15000);
    QCOMPARE(ben->notice(), QString());
    for (const char* theirs : {"Ben", "Anna", "Sandbox"})
        QVERIFY(!m_server->heard().contains(theirs));
}

// Each of its tries sends an offer anew, and a broken message ends one try
void TestSessionInternet::aBrokenMessageOnTheWayBack()
{
    QFETCH(QString, type);
    QFETCH(bool, toTheHost);
    const auto anna = host();
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    ben->agree();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Inside, 15000);
    const auto net = [](const Session& session) { return session.room()->property("net").value<QObject*>(); };
    const QString node = net(*ben)->property("nodeId").toString();
    for (const auto& one : {net(*anna), net(*ben)})
        one->setProperty("gracePeriod", 1000);
    const auto broken = breakOne(type, toTheHost);
    net(*ben)->setProperty("linkConditions", QVariantMap{{"blackout", true}});
    QTRY_VERIFY_WITH_TIMEOUT(ben->isAway(), 5000);
    // The server is not in the blackout
    QTRY_VERIFY_WITH_TIMEOUT(*broken, 5000);
    net(*ben)->setProperty("linkConditions", QVariantMap());
    QTRY_VERIFY_WITH_TIMEOUT(!ben->isAway(), 25000);
    QCOMPARE(ben->phase(), GuestSession::Inside);
    QCOMPARE(net(*ben)->property("nodeId").toString(), node);
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("Here: Ben (direct)"), qPrintable(anna->line()), 10000);
}

// ------------------------------------------------ through a relay server (#797)

std::unique_ptr<RelayServer> TestSessionInternet::blocked()
{
    auto made = std::make_unique<RelayServer>(kUser.toUtf8(), kPassword.toUtf8());
    m_server->use(made->stun());
    m_server->cheat = &RelayServer::withoutHome;
    return made;
}

void TestSessionInternet::aRelayGetsThemThrough()
{
    const auto relay = blocked();
    {
        // Without one there is no way: that is what the relay is for here
        const auto anna = host();
        QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
        const auto ben = guest();
        QTRY_VERIFY2_WITH_TIMEOUT(ben->notice().contains("no direct connection comes about"),
                                  qPrintable(ben->notice()), 25000);
        QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("So can a relay server"), qPrintable(anna->line()), 25000);
        QVERIFY(relay->knocks() > 0);
        QCOMPARE(relay->given(), 0);
    }
    QTRY_VERIFY(!m_server->has(name()));

    for (const char* who : {"Anna", "Ben"})
        QTest::ignoreMessage(QtInfoMsg, QRegularExpression(
            QStringLiteral("^Session: the connection to %1 goes through a relay server, \\d+ ms there and back")
                .arg(QLatin1String(who))));
    const auto anna = host(kCode, loginAt(*relay));
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    // Whoever joins has a code and nothing else
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    ben->agree();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Inside, 15000);
    QTRY_VERIFY2(anna->line().contains("Here: Ben (through the relay)"), qPrintable(anna->line()));
    QTRY_COMPARE(ben->route(), QStringLiteral("relay"));

    const QString before = ben->source().state().value("version").toString();
    write("import QtQuick\nItem { width: 5 }\n");
    anna->share(m_dir->filePath("room/Sandbox.qml"));
    QTRY_VERIFY_WITH_TIMEOUT(ben->source().state().value("version").toString() != before, 15000);
    // It has passed on all of that and can read none of it, and the meeting
    // server has not heard of the login
    QVERIFY(relay->passed().size() > 1000);
    for (const char* theirs : {"Ben", "Anna", "Sandbox", "QtQuick"})
        QVERIFY(!relay->passed().contains(theirs));
    QVERIFY(!m_server->heard().contains(kUser.toUtf8()) && !m_server->heard().contains(kPassword.toUtf8()));

    // Still that way after the seconds in which another could be found
    QTest::qWait(8000);
    QCOMPARE(ben->phase(), GuestSession::Inside);
    QCOMPARE(ben->route(), QStringLiteral("relay"));
    QVERIFY2(anna->line().contains("Here: Ben (through the relay)"), qPrintable(anna->line()));
    anna->close();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Searching, 10000);
    QCOMPARE(ben->route(), QString());
}

void TestSessionInternet::aRelayThatGetsThroughFirst_data()
{
    QTest::addColumn<bool>("beforeTheAnswer");
    QTest::newRow("before its address") << false;
    QTest::newRow("before the answer") << true;
}

// The host is through before the guest has heard of the relay's address, or of
// anything from the host. Which of the two it is depends on who is faster.
void TestSessionInternet::aRelayThatGetsThroughFirst()
{
    QFETCH(bool, beforeTheAnswer);
    const auto relay = blocked();
    relay->letsIn = true;
    QList<QJsonObject> held, answers;
    bool answered = !beforeTheAnswer;
    m_server->cheat = [&](QJsonObject& message) {
        if (!RelayServer::withoutHome(message))
            return false;
        const bool late = message["payload"].toObject()["candidate"].toObject()["candidate"].toString()
                              .contains(QLatin1String(" typ relay"));
        if (late)
            held << message;
        else if (!answered && message["src"].toString() == name())
            answers << message;
        else
            return true;
        return false;
    };
    const auto anna = host(kCode, loginAt(*relay));
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    if (beforeTheAnswer) {
        // A check of the host has come to the guest, and its reply is back
        QTRY_VERIFY_WITH_TIMEOUT(relay->replies() > 0, 10000);
        QVERIFY(!answers.isEmpty());
        answered = true;
        for (const QJsonObject& message : std::as_const(answers))
            QVERIFY(m_server->pass(message));
    }
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    QCOMPARE(held.size(), 1);
    QVERIFY(m_server->pass(held.first()));
    QTRY_COMPARE_WITH_TIMEOUT(ben->route(), QStringLiteral("relay"), 5000);
}

void TestSessionInternet::nobodyGoesThroughARelayWithoutNeed()
{
    const auto relay = blocked();
    m_server->cheat = [](QJsonObject&) { return true; };
    const auto anna = host(kCode, loginAt(*relay));
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    ben->agree();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Inside, 15000);
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("Here: Ben (direct)"), qPrintable(anna->line()), 10000);
    QTRY_COMPARE_WITH_TIMEOUT(ben->route(), QStringLiteral("local"), 10000);
    QVERIFY(relay->given() > 0);
}

// The shape of somebody who is there stands in the sandbox's scene, and from it
// a sandbox gets to the network and all that can be read there
void TestSessionInternet::theLoginStaysWithTheHost()
{
    const auto relay = blocked();
    const auto anna = host(kCode, loginAt(*relay));
    QTRY_VERIFY_WITH_TIMEOUT(m_server->has(name()), 10000);
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    ben->agree();
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("Here: Ben (through the relay)"), qPrintable(anna->line()), 15000);

    QList<QObject*> all{anna.get(), anna->room()};
    QSet<QObject*> seen;
    int read = 0;
    while (!all.isEmpty()) {
        QObject* one = all.takeLast();
        if (!one || seen.contains(one))
            continue;
        seen.insert(one);
        all << one->children();
        const auto* meta = one->metaObject();
        for (int i = 0; i < meta->propertyCount(); ++i) {
            QVariant value = meta->property(i).read(one);
            if (value.metaType() == QMetaType::fromType<QJSValue>())
                value = value.value<QJSValue>().toVariant();
            if (auto* object = value.value<QObject*>())
                all << object;
            ++read;
            const QByteArray text = QJsonDocument(QJsonArray{QJsonValue::fromVariant(value)}).toJson()
                                  + value.toString().toUtf8();
            for (const QString& secret : {kUser, kPassword, relay->address()})
                QVERIFY2(!text.contains(secret.toUtf8()), meta->property(i).name());
        }
    }
    // The network was among them, with what a sandbox would look at first
    auto* net = anna->room()->property("net").value<QObject*>();
    QVERIFY(seen.contains(net) && read > 100);
    QVERIFY(net->property("iceServers").isValid());
}

void TestSessionInternet::aRelayThatDoesNotAnswer_data()
{
    QTest::addColumn<QString>("password");
    QTest::addColumn<bool>("gone");
    QTest::newRow("another login") << QStringLiteral("the-one-from-before") << false;
    QTest::newRow("not there") << kPassword << true;
}

void TestSessionInternet::aRelayThatDoesNotAnswer()
{
    QFETCH(QString, password);
    QFETCH(bool, gone);
    RelayServer relay(kUser.toUtf8(), kPassword.toUtf8());
    RelaySettings settings = loginAt(relay);
    settings.password = password;
    // Bound and silent
    QUdpSocket nobody;
    QVERIFY(nobody.bind(QHostAddress::LocalHost));
    if (gone)
        settings.address = QStringLiteral("turn:127.0.0.1:%1").arg(nobody.localPort());
    // Said before anybody has tried to join, and it is in nobody's way
    const auto anna = host(kCode, settings);
    QTRY_VERIFY2_WITH_TIMEOUT(anna->line().contains("does not answer, or not to the login in relay.json"),
                              qPrintable(anna->line()), 15000);
    QCOMPARE(relay.refused() > 0, !gone);
    QVERIFY(!anna->line().contains(password));
    const auto ben = guest();
    QTRY_COMPARE_WITH_TIMEOUT(ben->phase(), GuestSession::Asking, 15000);
    QTRY_COMPARE_WITH_TIMEOUT(ben->route(), QStringLiteral("local"), 5000);
}

void TestSessionInternet::theFileOfARelay_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<QString>("said");
    const QByteArray login = R"("username": "anna", "password": "secret-1")";
    const auto with = [&](const QByteArray& address) { return "{\"address\": \"" + address + "\", " + login + "}"; };
    const QByteArray good = with("turn:relay.example.org:3478");
    QTest::newRow("a name") << "relay.json" << good << "";
    QTest::newRow("no port") << "relay.json" << with("turn:relay.example.org") << "";
    QTest::newRow("an address") << "relay.json" << with("turn:192.0.2.1:443?transport=udp") << "";
    QTest::newRow("one of IPv6") << "relay.json" << with("turn:[2001:db8::1]:3478") << "";
    QTest::newRow("by TLS") << "relay.json" << with("turns:relay.example.org:5349") << "only be reached by UDP";
    QTest::newRow("by TCP") << "relay.json" << with("turn:relay.example.org?transport=tcp") << "only be reached by UDP";
    QTest::newRow("a STUN server") << "relay.json" << with("stun:relay.example.org") << "such as turn:";
    QTest::newRow("no such port") << "relay.json" << with("turn:relay.example.org:70000") << "such as turn:";
    QTest::newRow("a login in the address") << "relay.json" << with("turn:anna:x@relay.example.org") << "such as turn:";
    QTest::newRow("one by TLS") << "relay.json" << with("turns:anna:secret-1@relay.example.org") << "by UDP";
    QTest::newRow("no login") << "relay.json" << QByteArray(R"({"address": "turn:a.example"})") << "\"username\" and";
    QTest::newRow("another key") << "relay.json" << QByteArray(R"({"adress": "turn:a.example"})") << "know \"adress\"";
    QTest::newRow("no JSON") << "relay.json" << QByteArray("turn:a.example") << "is no JSON object";
    QTest::newRow("not there") << "other.json" << QByteArray() << "cannot be read";
    QTest::newRow("beside the sandbox") << "room/relay.json" << good << "goes to whoever joins";
    QTest::newRow("below it") << "room/more/relay.json" << good << "goes to whoever joins";
    QTest::newRow("beside its folder") << "room-of-anna.json" << good << "";
#ifdef Q_OS_UNIX
    QTest::newRow("a link to one there") << "link.json" << good << "goes to whoever joins";
#endif
}

void TestSessionInternet::theFileOfARelay()
{
    QFETCH(QString, name);
    QFETCH(QByteArray, content);
    QFETCH(QString, said);
    const QString path = m_dir->filePath(name);
    QString target = path;
    if (name == QLatin1String("link.json")) {
        target = m_dir->filePath("room/there.json");
        QVERIFY(QFile::link(target, path));
    }
    if (!content.isEmpty()) {
        QVERIFY(QDir().mkpath(QFileInfo(target).absolutePath()));
        QFile file(target);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }
    QString error;
    const auto read = RelaySettings::read(path, {m_dir->filePath("room/Sandbox.qml")}, &error);
    QVERIFY2(!error.contains("secret-1"), qPrintable(error));
    QCOMPARE(read.isValid(), said.isEmpty());
    if (said.isEmpty()) {
        QCOMPARE(error, QString());
        QCOMPARE(read.username, QStringLiteral("anna"));
        QCOMPARE(read.password, QStringLiteral("secret-1"));
        QCOMPARE(read.file, path);
        return;
    }
    QVERIFY2(error.startsWith("--relay: " + path) && error.contains(said), qPrintable(error));
}

QTEST_MAIN(TestSessionInternet)
#include "tst_session_internet.moc"
