// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Finding a network on the local network (#702): an open host answers who
// asks for its app, with a code that leads to the address it answered from,
// and is gone from the list when it stops. Host and seeker are in this
// process and meet at 127.0.0.1, so no broadcast has to get through.

#include "lanrooms.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QSignalSpy>
#include <QTest>
#include <QUdpSocket>

namespace {

const QString kApp = QStringLiteral("org.clayground.test");
const QString kRest = QStringLiteral("6Y4-K7QP2MXA");   // port and secret

QString codeFor(const QString &address)
{
    return "L" + QString::number(QHostAddress(address).toIPv4Address(), 36).toUpper() + "-" + kRest;
}

int freePort()
{
    QUdpSocket probe;
    probe.bind(QHostAddress::AnyIPv4, 0);
    return probe.localPort();
}

struct Pair
{
    Pair()
    {
        const int port = freePort();
        for (LanRooms *rooms : {&host, &seeker}) {
            rooms->setPort(port);
            rooms->setAppId(kApp);
        }
        host.setName("Blue room");
        host.setCode(codeFor("192.168.1.42"));
    }
    LanRooms host;
    LanRooms seeker;
};

} // namespace

class TestLanRooms : public QObject
{
    Q_OBJECT

private slots:
    void anOpenRoomIsFound()
    {
        Pair p;
        p.host.setOpen(true);
        p.seeker.setSearching(true);
        QTRY_COMPARE_WITH_TIMEOUT(p.seeker.found().size(), 1, 3000);
        const QVariantMap room = p.seeker.found().first().toMap();
        QCOMPARE(room["name"].toString(), QString("Blue room"));
        // Not the address in the host's own code, a VPN's say, but the one
        // that answered
        QCOMPARE(room["code"].toString(), codeFor(room["address"].toString()));
        QVERIFY(room["code"].toString().endsWith(kRest));

        // Answered on more than one address, it is still one room, and a
        // room that goes on answering is not reported again
        QSignalSpy changes(&p.seeker, &LanRooms::foundChanged);
        QTest::qWait(1500);
        QCOMPARE(p.seeker.found().size(), 1);
        QCOMPARE(changes.count(), 0);
    }

    void aRoomThatClosesIsForgotten()
    {
        Pair p;
        p.host.setOpen(true);
        p.seeker.setSearching(true);
        QTRY_COMPARE_WITH_TIMEOUT(p.seeker.found().size(), 1, 3000);
        p.host.setOpen(false);
        QTRY_COMPARE_WITH_TIMEOUT(p.seeker.found().size(), 0, 6000);

        p.host.setOpen(true);
        QTRY_COMPARE_WITH_TIMEOUT(p.seeker.found().size(), 1, 3000);
        p.seeker.setSearching(false);
        QCOMPARE(p.seeker.found().size(), 0);
    }

    void onlyAnOpenRoomOfThisAppAnswers_data()
    {
        QTest::addColumn<QString>("app");
        QTest::addColumn<QString>("code");
        QTest::addColumn<bool>("open");
        QTest::newRow("another app") << "org.other.app" << codeFor("192.168.1.42") << true;
        QTest::newRow("no network yet") << kApp << "" << true;
        QTest::newRow("a cloud network") << kApp << "ABC123" << true;
        QTest::newRow("not open") << kApp << codeFor("192.168.1.42") << false;
    }

    void onlyAnOpenRoomOfThisAppAnswers()
    {
        QFETCH(QString, app);
        QFETCH(QString, code);
        QFETCH(bool, open);
        Pair p;
        p.host.setAppId(app);
        p.host.setCode(code);
        p.host.setOpen(open);
        p.seeker.setSearching(true);
        QTest::qWait(1300);
        QCOMPARE(p.seeker.found().size(), 0);
    }

    // Anybody on the network can send an answer: nothing but a room of this
    // app with a well-formed code gets into the list
    void aMalformedAnswerIsIgnored()
    {
        QUdpSocket stranger;
        QVERIFY(stranger.bind(QHostAddress::LocalHost, 0));
        LanRooms seeker;
        seeker.setPort(stranger.localPort());
        seeker.setAppId(kApp);
        seeker.setSearching(true);
        QTRY_VERIFY_WITH_TIMEOUT(stranger.hasPendingDatagrams(), 3000);
        const QNetworkDatagram question = stranger.receiveDatagram();

        const QJsonObject good{{"clay", "room"}, {"v", 1}, {"app", kApp},
                               {"name", QString(60, 'n')}, {"code", codeFor("10.0.0.1")}};
        const auto with = [&good](const QString &key, const QJsonValue &value) {
            QJsonObject o = good;
            o[key] = value;
            return QJsonDocument(o).toJson(QJsonDocument::Compact);
        };
        for (const QByteArray &answer : {QByteArray("not json"), QByteArray("[1]"),
                                         with("v", 2), with("app", "org.clayground.tesT"),
                                         with("clay", "rooms?"), with("code", "L1-1-SHORT"),
                                         with("code", QJsonValue()),
                                         with("v", 1) + QByteArray(2000, ' ')})
            stranger.writeDatagram(question.makeReply(answer));
        QTest::qWait(300);
        QCOMPARE(seeker.found().size(), 0);

        // The control: the same path takes the good one, its name cut
        stranger.writeDatagram(question.makeReply(with("v", 1)));
        QTRY_COMPARE_WITH_TIMEOUT(seeker.found().size(), 1, 2000);
        QCOMPARE(seeker.found().first().toMap()["name"].toString().size(), 40);
        QCOMPARE(seeker.found().first().toMap()["address"].toString(), QString("127.0.0.1"));
    }

    // A program that keeps the port to itself: the host can say so, and is
    // found once the port is free and it opens again
    void aTakenPortIsSaid()
    {
        Pair p;
        QUdpSocket other;
        QVERIFY(other.bind(QHostAddress::AnyIPv4, quint16(p.host.port()),
                           QUdpSocket::DontShareAddress));
        QSignalSpy said(&p.host, &LanRooms::troubleChanged);
        p.host.setOpen(true);
        QCOMPARE(p.host.trouble(), LanRooms::PortTaken);
        QCOMPARE(said.count(), 1);
        p.host.setOpen(false);
        QCOMPARE(p.host.trouble(), LanRooms::NoTrouble);

        other.close();
        p.host.setOpen(true);
        QCOMPARE(p.host.trouble(), LanRooms::NoTrouble);
        p.seeker.setSearching(true);
        QTRY_COMPARE_WITH_TIMEOUT(p.seeker.found().size(), 1, 3000);
    }

    void oneDeviceIsAskedDirectly()
    {
        // Found at 127.0.0.1 first; a host with a second address is found
        // under the one it was asked at
        Pair p;
        if (p.seeker.ownNumber() != 0) {
            p.host.setOpen(true);
            p.seeker.setSearching(true);
            QTRY_COMPARE_WITH_TIMEOUT(p.seeker.found().size(), 1, 3000);
            const QString own = QString::number(p.seeker.ownNumber());
            QVERIFY(p.seeker.ask(own));
            QTRY_VERIFY_WITH_TIMEOUT(p.seeker.found().first().toMap()["address"].toString()
                                         .endsWith("." + own), 3000);
            QCOMPARE(p.seeker.found().size(), 1);
        }

        LanRooms rooms;
        QVERIFY(!rooms.ask("0"));
        QVERIFY(!rooms.ask("255"));
        QVERIFY(!rooms.ask("300"));
        QVERIFY(!rooms.ask("somebody"));
        QVERIFY(!rooms.ask("::1"));
        QVERIFY(rooms.ask("127.0.0.2"));
        // A number stands for a device beside this one, if there is a network
        QCOMPARE(rooms.ask("42"), rooms.ownNumber() != 0);
    }
};

QTEST_GUILESS_MAIN(TestLanRooms)
#include "tst_lan_rooms.moc"
