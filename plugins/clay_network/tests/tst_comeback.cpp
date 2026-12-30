// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Coming back after a dropout (#325): a joiner whose connection is gone is
// away and not gone, connects again by itself, and is the node it was, with its
// objects and every reliable message of the time it was away. Once the hold
// time is over it has left. Backends in one process over Local signaling,
// links that the link conditioner makes dark; a timer pings, as Network.qml's.

#include "claynetwork_native.h"
#include "handshake.h"
#include "signaling_local.h"
#include <rtc/rtc.hpp>

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <memory>
#include <vector>

namespace {

// A dropout is noticed soon, or each test would take the 5 s of the default
constexpr int kGraceMs = 1000;

// A backend, and what it has said, in order
struct Node
{
    explicit Node(int hold = 20000)
    {
        net.setSignalingMode(ClayNetwork::Local);
        net.setGracePeriod(kGraceMs);
        net.setHoldTime(hold);
        QObject::connect(&net, &ClayNetwork::messageReceived, &net,
                         [this](const QString &from, const QVariant &data) {
            heard << from + ':' + data.toMap().value("text").toString();
        });
        const auto log = [this](const char *what) {
            return [this, what](const QString &id) { events << QLatin1String(what) + ' ' + id; };
        };
        QObject::connect(&net, &ClayNetwork::playerJoined, &net, log("joined"));
        QObject::connect(&net, &ClayNetwork::playerLeft, &net, log("left"));
        QObject::connect(&net, &ClayNetwork::playerAway, &net, log("away"));
        QObject::connect(&net, &ClayNetwork::playerBack, &net, log("back"));
        QObject::connect(&net, &ClayNetwork::hostLost, &net, log("lost"));
        QObject::connect(&net, &ClayNetwork::objectSpawned, &net, log("spawned"));
        QObject::connect(&net, &ClayNetwork::objectDespawned, &net, log("despawned"));
        QObject::connect(&net, &ClayNetwork::connectedChanged, &net, [this] {
            if (!net.connected())
                events << QStringLiteral("disconnected");
        });
    }
    void dark(bool on) { net.setLinkConditions({{"blackout", on}}); }
    void say(const QString &text) { net.broadcast(QVariantMap{{"text", text}}); }

    QStringList heard;
    QStringList events;
    ClayNetwork net;
};

} // namespace

class TestComeBack : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup() { m_joiners.clear(); m_host.reset(); }

    void aDropoutWithTheDefaults();
    void itComesBackAsItself();
    void theHostNoticesFirst();
    void theHostDropsOut();
    void nothingReliableIsLostOrComesTwice();
    void itsObjectsStay();
    void whatHappenedToObjectsMeanwhile();
    void theNewestStateIsSentAgain();
    void afterTheHoldTimeItHasLeft();
    void aJoinerGivesUpAfterTheHoldTime();
    void withoutAHoldTimeItLeavesAtOnce();
    void theProgramOfTheHostHasEnded();
    void aGoodbyeIsForGood();
    void whoeverIsPutOutDoesNotComeBack();
    void somebodyHeldApartHasNoPlace();
    void itsPlaceIsNobodyElses();
    void aFullNetworkTakesItBack();
    void nobodyElseTakesThePlace();
    void theSameClientTokenIsNotEnough();
    void anotherVersionIsRefused();
    void itDropsOutAgain();
    void whoHasMissedTooMuchHasLeft_data();
    void whoHasMissedTooMuchHasLeft();
    void whoeverJoinsMeanwhileHearsWhoIsAway();
    void itLeavesWhileItIsAway();
    void nobodyIsCalledLikeATry_data();
    void nobodyIsCalledLikeATry();

private:
    Node &host() { return *m_host; }
    Node &joiner(int i = 0) { return *m_joiners[i]; }
    bool open(int hold = 20000, int maxNodes = 8);
    Node &join();
    bool isBack(const Node &one)
    {
        return QTest::qWaitFor([&] {
            return one.net.awayNodes().isEmpty() && host().net.awayNodes().isEmpty();
        }, 20000);
    }
    // Longer than the grace period, so that both ends have noticed
    void dropout(Node &one, int ms = kGraceMs + 1500)
    {
        one.dark(true);
        QTest::qWait(ms);
        one.dark(false);
    }

    std::unique_ptr<Node> m_host;
    std::vector<std::unique_ptr<Node>> m_joiners;
    QTimer m_pinger;
};

void TestComeBack::init()
{
    m_pinger.disconnect();
    connect(&m_pinger, &QTimer::timeout, this, [this] {
        if (m_host)
            m_host->net.ping();
        for (const auto &one : m_joiners)
            one->net.ping();
    });
    m_pinger.start(500);
}

bool TestComeBack::open(int hold, int maxNodes)
{
    m_host = std::make_unique<Node>(hold);
    m_host->net.setMaxNodes(maxNodes);
    QSignalSpy created(&m_host->net, &ClayNetwork::roomCreated);
    m_host->net.createRoom();
    return created.wait(10000);
}

Node &TestComeBack::join()
{
    m_joiners.push_back(std::make_unique<Node>());
    Node &one = *m_joiners.back();
    one.net.joinRoom(m_host->net.networkId());
    const qsizetype all = qsizetype(m_joiners.size());
    if (!QTest::qWaitFor([&] {
            return one.net.connected() && one.net.nodes().size() == all && m_host->net.nodes().size() == all;
        }, 20000))
        qWarning() << "did not join:" << one.net.nodes() << m_host->net.nodes();
    return one;
}

// The first point of the issue as it stands there: five seconds, and nothing
// set. With the grace period as long as the dropout it may not be noticed at
// all, and then nobody was away.
void TestComeBack::aDropoutWithTheDefaults()
{
    QCOMPARE(ClayNetwork().holdTime(), 30000);
    QCOMPARE(ClayNetwork().gracePeriod(), 5000);
    QVERIFY(open(30000));
    host().net.setGracePeriod(5000);
    Node &one = join();
    one.net.setGracePeriod(5000);
    const QString id = one.net.nodeId();
    const QString object = one.net.spawnObject("avatar", {}, {}, "despawn");
    QTRY_VERIFY(!host().net.objectInfo(object).isEmpty());
    dropout(one, 5000);
    one.say("here");
    QTRY_COMPARE_WITH_TIMEOUT(host().heard, QStringList{id + ":here"}, 15000);
    QVERIFY(isBack(one));
    QCOMPARE(one.net.nodeId(), id);
    QCOMPARE(host().net.nodes(), QStringList{id});
    QCOMPARE(host().net.objectInfo(object).value("owner").toString(), id);
}

void TestComeBack::itComesBackAsItself()
{
    QVERIFY(open());
    join();
    join();
    Node &one = joiner(0);
    Node &two = joiner(1);
    const QString id = one.net.nodeId();
    const QString before = one.net.connectionFingerprints(one.net.hostId());
    const QVariant token = host().net.clientTokens().value(id);
    for (Node *node : {&host(), &one, &two})
        node->events.clear();

    one.dark(true);
    QTRY_COMPARE_WITH_TIMEOUT(host().net.awayNodes(), QStringList{id}, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(two.net.awayNodes(), QStringList{id}, 1000);
    QTRY_COMPARE_WITH_TIMEOUT(one.net.awayNodes(), QStringList{"HOST"}, 5000);
    // Away and not gone, and it has not lost anybody either
    QVERIFY(host().net.nodes().contains(id) && two.net.nodes().contains(id));
    QVERIFY(one.net.connected());
    QCOMPARE(one.net.status(), ClayNetwork::Connected);
    QCOMPARE(one.net.nodes().size(), 2);

    QElapsedTimer since;
    since.start();
    one.dark(false);
    QVERIFY(isBack(one));
    qInfo() << "back" << since.elapsed() << "ms after the link was";
    QTRY_VERIFY(two.net.awayNodes().isEmpty());
    QCOMPARE(one.net.nodeId(), id);
    QCOMPARE(host().net.clientTokens().value(id), token);
    // It is another connection
    QVERIFY(one.net.connectionFingerprints(one.net.hostId()) != before);
    QCOMPARE(host().net.connectionFingerprints(id), one.net.connectionFingerprints(one.net.hostId()));
    QCOMPARE(host().events, (QStringList{"away " + id, "back " + id}));
    QCOMPARE(two.events, (QStringList{"away " + id, "back " + id}));
    QCOMPARE(one.events, (QStringList{"away HOST", "back HOST"}));
    // State goes both ways again, on numbers that ran on
    QSignalSpy there(&host().net, &ClayNetwork::stateReceived);
    QSignalSpy here(&one.net, &ClayNetwork::stateReceived);
    one.net.broadcastState(QVariantMap{{"x", 1}});
    host().net.broadcastState(QVariantMap{{"x", 2}});
    QTRY_VERIFY(!there.isEmpty() && !here.isEmpty());
    QTRY_COMPARE(host().net.peerStats().value(id).toMap().value("stateChannel").toString(),
                 QString("unreliable"));
}

// It sees the connection close and nothing else
void TestComeBack::theHostNoticesFirst()
{
    QVERIFY(open());
    Node &one = join();
    one.net.setGracePeriod(60000);
    const QString id = one.net.nodeId();
    dropout(one);
    QVERIFY(isBack(one));
    QCOMPARE(one.net.nodeId(), id);
    QVERIFY(host().events.contains("back " + id));
    QVERIFY(!host().events.contains("left " + id));
}

void TestComeBack::theHostDropsOut()
{
    QVERIFY(open());
    join();
    join();
    const QStringList ids{joiner(0).net.nodeId(), joiner(1).net.nodeId()};
    host().dark(true);
    QTRY_COMPARE_WITH_TIMEOUT(host().net.awayNodes().size(), 2, 5000);
    host().dark(false);
    QVERIFY(isBack(joiner(0)) && isBack(joiner(1)));
    QTRY_VERIFY(joiner(0).net.awayNodes().isEmpty() && joiner(1).net.awayNodes().isEmpty());
    for (int i : {0, 1}) {
        QCOMPARE(joiner(i).net.nodeId(), ids[i]);
        QVERIFY(joiner(i).events.filter("left").isEmpty() && joiner(i).events.filter("lost").isEmpty());
    }
    joiner(0).say("hello");
    QTRY_COMPARE(joiner(1).heard, QStringList{ids[0] + ":hello"});
}

// Said before, during and after a dropout, both ways and through the host
void TestComeBack::nothingReliableIsLostOrComesTwice()
{
    QVERIFY(open());
    join();
    join();
    Node &one = joiner(0);
    Node &two = joiner(1);
    int said = 0;
    QTimer often;
    connect(&often, &QTimer::timeout, this, [&] {
        const QString n = QString::number(said++);
        host().say(n);
        one.say(n);
        two.say(n);
    });
    often.start(7);
    QTest::qWait(300);
    for (int i = 0; i < 2; ++i) {
        dropout(one);
        QVERIFY(isBack(one));
        QTest::qWait(200);
    }
    often.stop();
    const auto from = [](const Node &node, const QString &id) {
        QStringList out;
        for (const QString &line : node.heard)
            if (line.startsWith(id + ':'))
                out << line.mid(id.size() + 1);
        return out;
    };
    QStringList all;
    for (int i = 0; i < said; ++i)
        all << QString::number(i);
    // Fewer on a busy machine; enough for the dropouts to fall among them
    QVERIFY(said > 100);
    const QString a = one.net.nodeId(), b = two.net.nodeId();
    QTRY_COMPARE_WITH_TIMEOUT(from(two, a).size(), said, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(from(one, b).size(), said, 5000);
    QTest::qWait(300);
    QCOMPARE(from(host(), a), all);
    QCOMPARE(from(host(), b), all);
    QCOMPARE(from(one, "HOST"), all);
    QCOMPARE(from(one, b), all);
    QCOMPARE(from(two, a), all);
    QCOMPARE(from(two, "HOST"), all);
    qInfo() << said << "messages each way";
}

void TestComeBack::itsObjectsStay()
{
    QVERIFY(open());
    join();
    join();
    Node &one = joiner(0);
    Node &two = joiner(1);
    const QString id = one.net.nodeId();
    const QString object = one.net.spawnObject("avatar", {{"color", "red"}}, {}, "despawn");
    QTRY_VERIFY(!two.net.objectInfo(object).isEmpty());
    for (Node *node : {&host(), &one, &two})
        node->events.clear();
    dropout(one);
    QVERIFY(isBack(one));
    for (Node *node : {&host(), &one, &two}) {
        QCOMPARE(node->net.objectInfo(object).value("owner").toString(), id);
        QVERIFY2(node->events.filter("spawned").isEmpty(), qPrintable(node->events.join(',')));
    }
    // And still its own
    QSignalSpy seen(&two.net, &ClayNetwork::objectStateReceived);
    one.net.sendObjectState(object, QVariantMap{{"x", 5}});
    QTRY_VERIFY(!seen.isEmpty());
}

void TestComeBack::whatHappenedToObjectsMeanwhile()
{
    QVERIFY(open());
    join();
    join();
    Node &one = joiner(0);
    Node &two = joiner(1);
    const QString gone = two.net.spawnObject("shot", {}, {}, "despawn");
    const QString own = one.net.spawnObject("shot", {}, {}, "despawn");
    const QString taken = one.net.spawnObject("ball", {}, {}, "despawn");
    QTRY_COMPARE(one.net.objects().size(), 3);
    QTRY_COMPARE(two.net.objects().size(), 3);
    // Sent before anybody has noticed, and after
    one.dark(true);
    const QString early = one.net.spawnObject("shot", {{"n", 1}}, {}, "despawn");
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.awayNodes().isEmpty() && !one.net.awayNodes().isEmpty(), 5000);
    const QString late = one.net.spawnObject("shot", {{"n", 2}}, {}, "despawn");
    QVERIFY(one.net.despawnObject(own));
    QVERIFY(two.net.despawnObject(gone));
    const QString hosts = host().net.spawnObject("enemy", {}, {}, "despawn");
    QVERIFY(host().net.setObjectOwner(taken, two.net.nodeId()));
    QVERIFY(host().net.setSessionProperty("level", 7));
    one.dark(false);
    QVERIFY(isBack(one));
    for (Node *node : {&host(), &one, &two}) {
        // Exactly these: on the way there it can be four others
        const auto ids = [node] {
            QStringList out;
            for (const QVariant &object : node->net.objects())
                out << object.toMap().value("id").toString();
            out.sort();
            return out;
        };
        QStringList all{early, late, hosts, taken};
        all.sort();
        QTRY_COMPARE_WITH_TIMEOUT(ids(), all, 5000);
        QCOMPARE(node->net.objectInfo(taken).value("owner").toString(), two.net.nodeId());
        QTRY_COMPARE(node->net.sessionProperties().value("level").toInt(), 7);
    }
    QCOMPARE(host().events.filter("spawned " + early).size(), 1);
}

// Lossy states are gone with the connection, and the object may not move again
void TestComeBack::theNewestStateIsSentAgain()
{
    QVERIFY(open());
    join();
    join();
    Node &one = joiner(0);
    Node &two = joiner(1);
    const QString own = one.net.spawnObject("avatar", {}, {}, "despawn");
    const QString other = two.net.spawnObject("avatar", {}, {}, "despawn");
    const QString hosts = host().net.spawnObject("enemy", {}, {}, "despawn");
    QTRY_COMPARE(one.net.objects().size(), 3);
    QTRY_COMPARE(two.net.objects().size(), 3);
    one.dark(true);
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.awayNodes().isEmpty() && !one.net.awayNodes().isEmpty(), 5000);
    one.net.sendObjectState(own, QVariantMap{{"x", 1}});
    two.net.sendObjectState(other, QVariantMap{{"x", 2}});
    host().net.sendObjectState(hosts, QVariantMap{{"x", 3}});
    QTest::qWait(300);
    one.dark(false);
    const auto x = [](const Node &node, const QString &id) {
        return node.net.objectInfo(id).value("state").toMap().value("x").toInt();
    };
    QTRY_COMPARE_WITH_TIMEOUT(x(host(), own), 1, 15000);
    QTRY_COMPARE(x(two, own), 1);
    QTRY_COMPARE(x(one, other), 2);
    QTRY_COMPARE(x(one, hosts), 3);
}

void TestComeBack::afterTheHoldTimeItHasLeft()
{
    QVERIFY(open(2000));
    join();
    join();
    Node &one = joiner(0);
    Node &two = joiner(1);
    const QString id = one.net.nodeId();
    const QString object = one.net.spawnObject("avatar", {}, {}, "despawn");
    QTRY_VERIFY(!two.net.objectInfo(object).isEmpty());
    host().events.clear();
    two.events.clear();
    one.dark(true);
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.awayNodes().isEmpty(), 5000);
    QElapsedTimer since;
    since.start();
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.nodes().contains(id), 5000);
    qInfo() << "left after" << since.elapsed() << "ms, hold time 2000 ms";
    QVERIFY(since.elapsed() > 1800 && since.elapsed() < 2500);
    QVERIFY(host().net.awayNodes().isEmpty());
    QVERIFY(!host().net.clientTokens().contains(id));
    QTRY_VERIFY(!two.net.nodes().contains(id));
    QVERIFY(two.net.awayNodes().isEmpty());
    QTRY_VERIFY(two.net.objectInfo(object).isEmpty());
    QCOMPARE(two.events, (QStringList{"away " + id, "despawned " + object, "left " + id}));

    // What comes after it is another node
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.connected(), 5000);
    one.dark(false);
    one.net.joinRoom(host().net.networkId());
    QTRY_VERIFY_WITH_TIMEOUT(one.net.connected(), 15000);
    QVERIFY(one.net.nodeId() != id);
}

void TestComeBack::aJoinerGivesUpAfterTheHoldTime()
{
    QVERIFY(open(2000));
    Node &one = join();
    QCOMPARE(one.net.holdTime(), 20000);
    one.events.clear();
    one.dark(true);
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.awayNodes().isEmpty(), 5000);
    QElapsedTimer since;
    since.start();
    QVERIFY(one.net.hostLostReason().isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.connected(), 5000);
    // The host's setting counts, not its own
    QVERIFY(since.elapsed() < 2500);
    QCOMPARE(one.events, (QStringList{"away HOST", "disconnected", "left HOST",
                                      "lost " + one.net.hostLostReason()}));
    QVERIFY(QStringList({"host-timeout", "connection-lost"}).contains(one.net.hostLostReason()));
    QVERIFY(one.net.awayNodes().isEmpty());
}

void TestComeBack::withoutAHoldTimeItLeavesAtOnce()
{
    QVERIFY(open(0));
    Node &one = join();
    const QString id = one.net.nodeId();
    host().events.clear();
    one.events.clear();
    one.dark(true);
    QTRY_COMPARE_WITH_TIMEOUT(host().events, QStringList{"left " + id}, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.connected(), 5000);
    QVERIFY(one.events.filter("away").isEmpty());
}

// Its computer is there and refuses: nobody waits half a minute for that one
void TestComeBack::theProgramOfTheHostHasEnded()
{
    QVERIFY(open());
    Node &one = join();
    one.events.clear();
    // Gone without a goodbye: what it says at the end does not arrive
    one.dark(true);
    m_host.reset();
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.connected(), kGraceMs + 5000);
    QVERIFY2(one.events.filter("lost").size() == 1, qPrintable(one.events.join(',')));
    QVERIFY(one.net.hostLostReason() != "host-left");
}

void TestComeBack::aGoodbyeIsForGood()
{
    QVERIFY(open());
    join();
    join();
    Node &one = joiner(0);
    Node &two = joiner(1);
    const QString id = one.net.nodeId();
    host().events.clear();
    two.events.clear();
    one.net.leave();
    QTRY_COMPARE_WITH_TIMEOUT(host().events, QStringList{"left " + id}, 2000);
    QTRY_COMPARE_WITH_TIMEOUT(two.events, QStringList{"left " + id}, 2000);
    host().net.leave();
    QTRY_VERIFY_WITH_TIMEOUT(!two.net.connected(), 2000);
    QCOMPARE(two.net.hostLostReason(), QString("host-left"));
    QVERIFY(two.events.filter("away").isEmpty());
}

void TestComeBack::whoeverIsPutOutDoesNotComeBack()
{
    QVERIFY(open());
    Node &one = join();
    one.events.clear();
    host().net.removeNode(one.net.nodeId());
    QVERIFY(host().net.nodes().isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.connected(), 2000);
    QCOMPARE(one.net.hostLostReason(), QString("connection-lost"));
    QVERIFY(one.events.filter("away").isEmpty());
    QTest::qWait(1500);
    QVERIFY(host().net.nodes().isEmpty());
}

void TestComeBack::somebodyHeldApartHasNoPlace()
{
    QVERIFY(open());
    connect(&host().net, &ClayNetwork::playerJoined, &host().net,
            [this](const QString &id) { host().net.holdNode(id); });
    Node &one = join();
    const QString id = one.net.nodeId();
    host().events.clear();
    one.dark(true);
    QTRY_COMPARE_WITH_TIMEOUT(host().events, QStringList{"left " + id}, 5000);
    one.dark(false);
    // Its own try is told so
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.connected(), 10000);
    QVERIFY(host().net.nodes().isEmpty());
}

void TestComeBack::itsPlaceIsNobodyElses()
{
    QVERIFY(open(20000, 2));
    Node &one = join();
    // Without a try of its own, which would be the one more that is heard
    one.net.setLinkConditions({{"blackout", true}, {"dropSignaling", true}});
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.awayNodes().isEmpty(), 5000);
    Node third;
    QSignalSpy refused(&third.net, &ClayNetwork::joinRefused);
    third.net.joinRoom(host().net.networkId());
    QTRY_COMPARE_WITH_TIMEOUT(refused.size(), 1, 15000);
    QCOMPARE(refused.first().at(0).toString(), QString("refused"));
    QCOMPARE(refused.first().at(1).toString(), QString("Network full"));
    QCOMPARE(host().net.nodes(), QStringList{one.net.nodeId()});
}

void TestComeBack::aFullNetworkTakesItBack()
{
    QVERIFY(open(20000, 3));
    join();
    join();
    Node &one = joiner(0);
    const QString id = one.net.nodeId();
    dropout(one);
    QVERIFY(isBack(one));
    QCOMPARE(one.net.nodeId(), id);
    QCOMPARE(host().net.nodes().size(), 2);
}

// Somebody who says they are it, and has the client token but not the key
void TestComeBack::nobodyElseTakesThePlace()
{
    namespace hs = clay::network::handshake;
    namespace rs = clay::network::resume;
    QVERIFY(open());
    Node &one = join();
    const QString id = one.net.nodeId();
    one.dark(true);
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.awayNodes().isEmpty(), 5000);
    Node other;
    QSignalSpy refused(&other.net, &ClayNetwork::joinRefused);
    // Ahead of its own hello
    QObject::connect(&other.net, &ClayNetwork::connectionPhaseChanged, &other.net, [&] {
        if (other.net.connectionPhase() != "handshake")
            return;
        QJsonObject hello = hs::hello(hs::kWireVersion, {}, {}, {});
        hello["re"] = rs::about(0, rs::proof(rs::makeKey(), rs::Side::Joiner, id, one.net.clientToken(),
                                             other.net.connectionFingerprints(other.net.hostId())), id);
        other.net.sendRaw(other.net.hostId(),
                          QString::fromUtf8(QJsonDocument(hello).toJson(QJsonDocument::Compact)));
    });
    other.net.joinRoom(host().net.networkId());
    QTRY_COMPARE_WITH_TIMEOUT(refused.size(), 1, 15000);
    QCOMPARE(refused.first().first().toString(), QString("place-gone"));
    QCOMPARE(host().net.awayNodes(), QStringList{id});
    // And the one it is still comes back
    one.dark(false);
    QVERIFY(isBack(one));
    QCOMPARE(one.net.nodeId(), id);
}

// Two tabs of one browser: the second is another node
void TestComeBack::theSameClientTokenIsNotEnough()
{
    QVERIFY(open());
    Node &one = join();
    one.dark(true);
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.awayNodes().isEmpty(), 5000);
    Node other;
    other.net.setClientToken(one.net.clientToken());
    other.net.joinRoom(host().net.networkId());
    QTRY_VERIFY_WITH_TIMEOUT(other.net.connected(), 15000);
    QVERIFY(other.net.nodeId() != one.net.nodeId());
    QCOMPARE(host().net.nodes().size(), 2);
    one.dark(false);
    QVERIFY(isBack(one));
    QCOMPARE(host().net.nodes().size(), 2);
}

void TestComeBack::anotherVersionIsRefused()
{
    QCOMPARE(ClayNetwork().wireVersion(), 6);
    QVERIFY(open());
    Node old;
    old.net.setWireVersion(5);
    QSignalSpy refused(&old.net, &ClayNetwork::joinRefused);
    old.net.joinRoom(host().net.networkId());
    QTRY_COMPARE_WITH_TIMEOUT(refused.size(), 1, 15000);
    QCOMPARE(refused.first().at(0).toString(), QString("incompatible-version"));
    QCOMPARE(refused.first().at(1).toString(),
             QString("Incompatible version: the joiner speaks wire version 5, the host 6"));
    QVERIFY(host().net.nodes().isEmpty());
}

void TestComeBack::itDropsOutAgain()
{
    QVERIFY(open());
    Node &one = join();
    const QString id = one.net.nodeId();
    for (int i = 0; i < 3; ++i) {
        dropout(one);
        QVERIFY(isBack(one));
        one.say(QString::number(i));
        QTRY_COMPARE(host().heard.size(), i + 1);
    }
    QCOMPARE(one.net.nodeId(), id);
    QCOMPARE(host().net.nodes(), QStringList{id});
    QCOMPARE(host().events.filter("away").size(), 3);
}

void TestComeBack::whoHasMissedTooMuchHasLeft_data()
{
    QTest::addColumn<bool>("hostSpeaks");
    QTest::newRow("the joiner has") << true;
    QTest::newRow("the host has") << false;
}

// More than is kept for a node. Whichever of the two has missed it, both know
// at once that it is over, and nobody waits for the end of the hold time.
void TestComeBack::whoHasMissedTooMuchHasLeft()
{
    QFETCH(bool, hostSpeaks);
    QVERIFY(open(20000));
    Node &one = join();
    const QString id = one.net.nodeId();
    host().events.clear();
    one.events.clear();
    one.dark(true);
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.awayNodes().isEmpty() && !one.net.awayNodes().isEmpty(), 5000);
    const QString large(1024 * 1024, 'x');
    for (int i = 0; i < 17; ++i)
        (hostSpeaks ? host() : one).say(large);
    QElapsedTimer since;
    since.start();
    one.dark(false);
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.connected() && host().net.nodes().isEmpty(), 15000);
    qInfo() << "over" << since.elapsed() << "ms after the link was there again";
    QVERIFY(since.elapsed() < 5000);
    QCOMPARE(host().events, hostSpeaks ? (QStringList{"away " + id, "left " + id})
                                       : (QStringList{"away " + id, "back " + id, "left " + id}));
    QVERIFY(host().net.awayNodes().isEmpty());
    QCOMPARE(one.events, (QStringList{"away HOST", "disconnected", "left HOST",
                                      "lost " + one.net.hostLostReason()}));
    QVERIFY(one.net.hostLostReason() != "host-left");
}

void TestComeBack::whoeverJoinsMeanwhileHearsWhoIsAway()
{
    QVERIFY(open());
    join();
    Node &one = joiner(0);
    const QString id = one.net.nodeId();
    one.dark(true);
    QTRY_VERIFY_WITH_TIMEOUT(!host().net.awayNodes().isEmpty(), 5000);
    Node &two = join();
    QCOMPARE(two.net.awayNodes(), QStringList{id});
    one.dark(false);
    QVERIFY(isBack(one));
    QTRY_VERIFY(two.net.awayNodes().isEmpty());
    QTRY_VERIFY(one.net.nodes().contains(two.net.nodeId()));
}

void TestComeBack::itLeavesWhileItIsAway()
{
    QVERIFY(open(3000));
    Node &one = join();
    one.dark(true);
    QTRY_VERIFY_WITH_TIMEOUT(!one.net.awayNodes().isEmpty(), 5000);
    // In the middle of a try, which has got as far as its hello in the dark
    QTest::qWait(1000);
    QVERIFY(!one.net.awayNodes().isEmpty());
    one.net.leave();
    QVERIFY(!one.net.connected() && one.net.awayNodes().isEmpty());
    QCOMPARE(one.net.hostLostReason(), QString());
    // And joins again, with nothing left of its tries
    one.dark(false);
    one.net.joinRoom(host().net.networkId());
    QTRY_VERIFY_WITH_TIMEOUT(one.net.connected(), 15000);
    QTRY_COMPARE_WITH_TIMEOUT(host().net.nodes(), QStringList{one.net.nodeId()}, 6000);
}

// A joiner chooses its id at a LAN's signaling server. The one a try has here is
// not to be had: the host would not clear up after it.
void TestComeBack::nobodyIsCalledLikeATry_data()
{
    QTest::addColumn<QString>("id");
    QTest::addColumn<bool>("answered");
    QTest::newRow("another name") << "somebody" << true;
    QTest::newRow("a try's") << "#try" << false;
}

void TestComeBack::nobodyIsCalledLikeATry()
{
    QFETCH(QString, id);
    QFETCH(bool, answered);
    QVERIFY(open());
    const QStringList code = host().net.networkId().mid(1).split('-');
    LocalSignalingClient client;
    QSignalSpy connected(&client, &LocalSignalingClient::connected);
    QSignalSpy answers(&client, &LocalSignalingClient::answerReceived);
    client.connect("127.0.0.1", uint16_t(code[1].toUInt(nullptr, 36)), id, code[2]);
    QVERIFY(connected.wait(5000));
    rtc::PeerConnection pc;
    pc.createDataChannel("data");
    QTRY_VERIFY(pc.localDescription().has_value());
    client.sendOffer("HOST", QString::fromStdString(std::string(*pc.localDescription())));
    QTest::qWait(1500);
    QCOMPARE(answers.size() > 0, answered);
    pc.close();
}

QTEST_GUILESS_MAIN(TestComeBack)
#include "tst_comeback.moc"
