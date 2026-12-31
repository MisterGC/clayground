// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What a node that dropped comes back with (#325): the count of the reliable
// messages, on both sides, and the proof that the place is its own. The
// browser's twin of the count is checked by delivery.test.js.

#include "resume.h"

#include <QTest>

namespace rs = clay::network::resume;

class TestResume : public QObject
{
    Q_OBJECT

private slots:
    void whatCounts_data()
    {
        QTest::addColumn<QJsonObject>("message");
        QTest::addColumn<bool>("counts");
        QTest::newRow("a message") << QJsonObject{{"t", "m"}} << true;
        QTest::newRow("an object") << QJsonObject{{"t", "o"}} << true;
        QTest::newRow("the roster") << QJsonObject{{"t", "y"}, {"sys", "roster"}} << true;
        QTest::newRow("one nobody knows") << QJsonObject{{"t", "x"}} << true;
        QTest::newRow("a goodbye") << QJsonObject{{"t", "y"}, {"sys", "bye"}} << false;
        QTest::newRow("put out") << QJsonObject{{"t", "y"}, {"sys", "out"}} << false;
        for (const char *t : {"p", "P", "h", "H", "R", "s", "b"})
            QTest::newRow(t) << QJsonObject{{"t", t}} << false;
    }
    void whatCounts()
    {
        QFETCH(QJsonObject, message);
        QFETCH(bool, counts);
        QCOMPARE(rs::counts(message), counts);
    }

    void onlyWhatIsNotConfirmedIsKept()
    {
        rs::Delivery d;
        QVERIFY(d.reaches(0));
        d.sent("a");
        d.sent("b");
        d.sent("c");
        QCOMPARE(d.kept(), QList<QByteArray>({"a", "b", "c"}));
        QVERIFY(d.confirm(2));
        QCOMPARE(d.kept(), QList<QByteArray>({"c"}));
        QVERIFY(d.confirm(2));
        QCOMPARE(d.kept(), QList<QByteArray>({"c"}));
        d.sent("d");
        QCOMPARE(d.kept(), QList<QByteArray>({"c", "d"}));
        // Fewer than it had said, and more than there were
        for (const qint64 never : {1, 0, -1, 5}) {
            QVERIFY(!d.confirm(never));
            QCOMPARE(d.kept().size(), 2);
        }
        QVERIFY(d.confirm(4));
        QVERIFY(d.kept().isEmpty());
    }

    void whatDoesNotFitCannotBeMadeUpFor()
    {
        rs::Delivery d(10);
        d.sent("1234");
        d.sent("1234");
        QVERIFY(d.reaches(0));
        d.sent("1234");
        QCOMPARE(d.kept().size(), 2);
        QVERIFY(!d.reaches(0));
        QVERIFY(d.reaches(1));
        // Once the other one has it, all is well again
        QVERIFY(d.confirm(3));
        d.sent("1234");
        QVERIFY(d.reaches(3));
        // A single one that is too large
        d.sent(QByteArray(11, 'x'));
        QVERIFY(d.kept().isEmpty());
        QVERIFY(!d.reaches(4));
        QVERIFY(d.reaches(5));
    }

    void theOtherOneIsToldInTime()
    {
        rs::Delivery d;
        QCOMPARE(d.tell(), 0);
        QVERIFY(!d.took(rs::kTellAfter - 1));
        QVERIFY(d.took(1));
        QCOMPARE(d.tell(), 2);
        QVERIFY(!d.took(1));
        QCOMPARE(d.tell(), 3);
    }

    void aProofIsForOneConnection()
    {
        const QString key = rs::makeKey();
        QCOMPARE(key.size(), 64);
        QVERIFY(key != rs::makeKey());
        const QString good = rs::proof(key, rs::Side::Joiner, "node", "token", "AA BB");
        QCOMPARE(good.size(), 64);
        QCOMPARE(rs::proof(key, rs::Side::Joiner, "node", "token", "AA BB"), good);
        const QStringList others{
            rs::proof(rs::makeKey(), rs::Side::Joiner, "node", "token", "AA BB"),
            rs::proof(key, rs::Side::Host, "node", "token", "AA BB"),
            rs::proof(key, rs::Side::Joiner, "other", "token", "AA BB"),
            rs::proof(key, rs::Side::Joiner, "node", "other", "AA BB"),
            rs::proof(key, rs::Side::Joiner, "node", "token", "AA BC"),
            rs::proof(key, rs::Side::Joiner, "nodetoken", "", "AA BB")};
        for (const QString &other : others)
            QVERIFY(other != good);
        QVERIFY(rs::proof({}, rs::Side::Joiner, "node", "token", "AA BB").isEmpty());
        QVERIFY(rs::proof(key, rs::Side::Joiner, "node", "token", {}).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestResume)
#include "tst_resume.moc"
