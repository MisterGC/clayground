// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Who gets an answer in a session, and what is taken from whom (#743). The two
// sides talk through this test instead of a network, so that it can listen,
// change what they say, and send it again.

#include "agentshare.h"
#include "livesource.h"
#include "notetalk.h"
#include "sandboxshare.h"
#include "scenelanguage.h"
#include "sessioncarrier.h"
#include "sessioncode.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

namespace {
const QString kCode = QStringLiteral("482913706155");
const QString kTag = QStringLiteral("0123456789abcdef0123456789abcdef");
const QString kEnds = QStringLiteral("AA:11 BB:22");

// Slow to make, so once
const QByteArray& key()
{
    static const QByteArray made = SessionCode::key(kCode, kTag);
    return made;
}

QStringList filesBelow(const QString& folder)
{
    QStringList out;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        out << QDir(folder).relativeFilePath(it.next());
    out.sort();
    return out;
}
} // namespace

class TestSession : public QObject
{
    Q_OBJECT

private slots:
    void init();

    void codes_data();
    void codes();
    void aCodeIsRandom();
    void theKeyNeedsTheCodeAndTheTag();

    void onlyWhatIsForOthersGoes();
    void whatIsRefused();
    void whatIsNewIsNamed();
    void importsFromOutsideAreNamed();

    void theSandboxArrives();
    void aLargeFileArrivesInPieces();
    void nothingIsFetchedBeforeItIsAgreedTo();
    void aSaveArrives();
    void interruptedDownloadsLeaveNothingBehind();
    void aWrongWordGetsNothing();
    void somebodyInBetweenGetsNothing();
    void whatWasHeardOnceIsWorthNothingInAnotherSession();
    void whatWasHeardOnceIsWorthNothingAfterANewStart();
    void anAnswerIsNotTakenForAnotherOne();

    void aNotesTextIsPlain_data();
    void aNotesTextIsPlain();
    void onlyWholeNotesAreTaken_data();
    void onlyWholeNotesAreTaken();
    void onlyWhatIsKnownIsAskedFor();
    void nobodyAsksWithoutEnd();
    void aSoundInPiecesIsWholeAgain();
    void piecesThatDoNotFitAreNoSound_data();
    void piecesThatDoNotFitAreNoSound();
    void aSessionWithoutAnAgentSaysNothingOfOne();
    void onlyTheHostsHeadsetIsHeard();
    void aSceneSaysItsLanguage();
    void aHeadsetThatComesBackIsStillTheHosts();

    void namesOfAHostThatMeansHarm_data();
    void namesOfAHostThatMeansHarm();

private:
    void put(const QString& path, const QByteArray& content = "x");
    QString entry() const { return m_dir->filePath("games/room/Sandbox.qml"); }
    QString came() const { return m_dir->filePath("came"); }
    QStringList stored() const
    {
        QStringList out = filesBelow(came());
        out.removeIf([](const QString& path) { return path.startsWith("files/"); });
        return out;
    }
    // One friend's side, with the word it goes by
    struct Friend
    {
        SessionCarrier carrier;
        std::unique_ptr<LiveSource> source;
    };
    std::unique_ptr<Friend> aFriend(const QByteArray& word);
    // Everything either says reaches the other, a moment later as in a network
    void connectBoth(SandboxShare& share, Friend& one, const QString& peer = "one");

    std::unique_ptr<QTemporaryDir> m_dir;
    QList<QVariantMap> m_heard;     // what the friend said
};

void TestSession::init()
{
    m_heard.clear();
    m_dir = std::make_unique<QTemporaryDir>();
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->filePath("games")}), 0);
    put("games/room/Sandbox.qml", "import QtQuick\nBlock {}\n");
    put("games/room/Block.qml", "import QtQuick\nItem {}\n");
}

void TestSession::put(const QString& path, const QByteArray& content)
{
    const QString full = m_dir->filePath(path);
    QDir().mkpath(QFileInfo(full).absolutePath());
    QFile file(full);
    QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(full));
    file.write(content);
}

std::unique_ptr<TestSession::Friend> TestSession::aFriend(const QByteArray& word)
{
    auto one = std::make_unique<Friend>();
    one->source = std::make_unique<LiveSource>(&one->carrier, word, came());
    one->source->setRefuses(&SandboxShare::staysHere);
    return one;
}

void TestSession::connectBoth(SandboxShare& share, Friend& one, const QString& peer)
{
    connect(&one.carrier, &SessionCarrier::say, &share, [&share, this, peer](const QVariantMap& m) {
        m_heard << m;
        share.hear(peer, m);
    }, Qt::QueuedConnection);
    connect(&share, &SandboxShare::say, &one.carrier, [&one, peer](const QString& to, const QVariantMap& m) {
        if (to == peer)
            one.carrier.hear(m);
    }, Qt::QueuedConnection);
}

// ---------------------------------------------------------------------------

void TestSession::codes_data()
{
    QTest::addColumn<QString>("typed");
    QTest::addColumn<QString>("code");
    QTest::addColumn<int>("number");
    QTest::newRow("as read out") << "482 913 706 155" << kCode << 0;
    QTest::newRow("in one") << kCode << kCode << 0;
    QTest::newRow("with lines") << " 482-913-706-155 " << kCode << 0;
    QTest::newRow("with the number") << "482 913 706 155 43" << kCode << 43;
    QTest::newRow("too few") << "482 913 706 15" << "" << 0;
    QTest::newRow("too many") << "482 913 706 155 4343" << "" << 0;
    QTest::newRow("no such number") << "482 913 706 155 255" << "" << 0;
    QTest::newRow("letters") << "482 913 706 15O" << "" << 0;
    QTest::newRow("nothing") << "" << "" << 0;
}

void TestSession::codes()
{
    QFETCH(QString, typed);
    const auto read = SessionCode::read(typed);
    QTEST(read.code, "code");
    QTEST(read.number, "number");
    if (!read.code.isEmpty())
        QCOMPARE(SessionCode::read(SessionCode::spoken(read.code)).code, read.code);
}

void TestSession::aCodeIsRandom()
{
    QSet<QString> seen;
    for (int i = 0; i < 200; ++i) {
        const QString code = SessionCode::make();
        QCOMPARE(SessionCode::read(code).code, code);
        seen << code;
    }
    QCOMPARE(seen.size(), 200);
    QVERIFY(SessionCode::isTag(SessionCode::makeTag()));
    QVERIFY(SessionCode::makeTag() != SessionCode::makeTag());
    QVERIFY(!SessionCode::isTag("Anna's room"));
}

void TestSession::theKeyNeedsTheCodeAndTheTag()
{
    QCOMPARE(key().size(), 32);
    QVERIFY(SessionCode::key("482913706156", kTag) != key());
    QVERIFY(SessionCode::key(kCode, SessionCode::makeTag()) != key());
    // What is shown at the door says nothing about the word
    QVERIFY(SessionCode::door(key()).toLatin1() != SessionCode::word(key(), kEnds));
    QVERIFY(SessionCode::word(key(), kEnds) != SessionCode::word(key(), "AA:11 CC:33"));
    // A connection without fingerprints has no word, and not an empty one
    QVERIFY(SessionCode::word(key(), "").isEmpty());
    SandboxShare share;
    QSignalSpy said(&share, &SandboxShare::say);
    share.admit("one", {});
    share.hear("one", {{"q", 1}, {"g", "/turn"}, {"n", "n"}});
    QCOMPARE(said.count(), 0);
}

// ---------------------------------------------------------------------------

void TestSession::onlyWhatIsForOthersGoes()
{
    put("games/room/assets/map.svg");
    put("games/room/.env", "password");
    put("games/room/.clay/crew/annotations/index.json", "password");
    put("games/room/deep/.hidden/key", "password");
    put("games/room/private.txt", "password");
    put("games/room/drafts/letter.txt", "password");
    put("games/.gitignore", "private.txt\ndrafts/\n*.qsb\n");
    put("games/room/wall.frag");
    put("games/room/wall.frag.qsb");
    put("games/room/other.qsb", "password");
    put("games/room/libthing.dylib", "password");
    put("games/room/libthing.so.1", "password");
    put("games/room/thing.DLL", "password");
    put("games/kits/Wall.qml", "password");
    put("outside/key", "password");
#ifdef Q_OS_WIN
    // QFile::link() makes a shortcut there, which is a file like any other
    put("games/room/Same.qml");
#else
    QVERIFY(QFile::link(m_dir->filePath("outside/key"), m_dir->filePath("games/room/linked.txt")));
    QVERIFY(QFile::link(m_dir->filePath("outside"), m_dir->filePath("games/room/linked")));
    QVERIFY(QFile::link(m_dir->filePath("games/kits/Wall.qml"), m_dir->filePath("games/room/Wall.qml")));
    QVERIFY(QFile::link("Block.qml", m_dir->filePath("games/room/Same.qml")));
    QVERIFY(QFile::link(".env", m_dir->filePath("games/room/settings.txt")));
    QVERIFY(QFile::link("private.txt", m_dir->filePath("games/room/public.txt")));
#endif

    SandboxShare share;
    QString why;
    QVERIFY2(share.take(entry(), &why), qPrintable(why));
    QCOMPARE(share.paths(), QStringList({"Block.qml", "Same.qml", "Sandbox.qml", "assets/map.svg",
                                         "wall.frag", "wall.frag.qsb"}));
    QCOMPARE(share.folder(), QFileInfo(entry()).absolutePath());
}

void TestSession::whatIsRefused()
{
    SandboxShare share;
    QString why;
    put("loose/Sandbox.qml", "Item {}");
    put("loose/taxes.pdf", "password");
    QVERIFY(!share.take(m_dir->filePath("loose/Sandbox.qml"), &why));
    QVERIFY2(why.contains("in no git checkout"), qPrintable(why));
    QVERIFY(share.paths().isEmpty());

    QVERIFY(share.take(entry()));
    put("games/room/large.bin", QByteArray(SandboxShare::kMaxBytes, 'x'));
    QVERIFY(!share.take(entry(), &why));
    QVERIFY2(why.contains("50 MB"), qPrintable(why));
    // Nor is what went before given any more
    QVERIFY(share.paths().isEmpty());
    QFile::remove(m_dir->filePath("games/room/large.bin"));

    for (int i = 0; i < SandboxShare::kMaxFiles; ++i)
        put(QStringLiteral("games/room/many/%1").arg(i), "");
    QVERIFY(!share.take(entry(), &why));
    QVERIFY2(why.contains("more than 500"), qPrintable(why));

    put("games/.gitignore", "Sandbox.qml\nmany\n");
    QVERIFY(!share.take(entry(), &why));
    QVERIFY2(why.contains("git ignores"), qPrintable(why));
}

void TestSession::whatIsNewIsNamed()
{
    SandboxShare share;
    QVERIFY(share.take(entry()));
    QCOMPARE(share.added(), QStringList());
    put("games/room/letter.txt");
    QVERIFY(share.take(entry()));
    QCOMPARE(share.added(), QStringList({"letter.txt"}));
    QVERIFY(share.take(entry()));
    QCOMPARE(share.added(), QStringList());
}

void TestSession::importsFromOutsideAreNamed()
{
    put("games/room/Sandbox.qml", "import QtQuick\nimport \"../kits\"\nimport \"parts\"\nItem {}\n");
    put("games/room/parts/calc.js", ".import \"../../shared/more.js\" as More\n.import \"../own.js\" as Own\n");
    SandboxShare share;
    QVERIFY(share.take(entry()));
    QCOMPARE(share.outside(), QStringList({"Sandbox.qml imports ../kits",
                                           "parts/calc.js imports ../../shared/more.js"}));
}

// ---------------------------------------------------------------------------

void TestSession::theSandboxArrives()
{
    put("games/room/assets/empty.txt", "");
    SandboxShare share;
    share.setAbout({{"host", "Anna"}});
    QVERIFY(share.take(entry()));
    const QByteArray word = SessionCode::word(key(), kEnds);
    share.admit("one", word);
    auto one = aFriend(word);
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    QSignalSpy proven(&share, &SandboxShare::proven);
    one->source->setIntroduction("&as=B%26n");
    one->source->start();
    QVERIFY(ready.wait(5000));
    const QString folder = ready.at(0).at(0).toString();
    QCOMPARE(filesBelow(folder), QStringList({"Block.qml", "Sandbox.qml", "assets/empty.txt"}));
    QCOMPARE(ready.at(0).at(1).toString(), folder + "/Sandbox.qml");
    QCOMPARE(one->source->state().value("session").toObject().value("host").toString(), QString("Anna"));
    QVERIFY(share.isProven("one"));
    QCOMPARE(proven.at(0).at(1).value<QUrlQuery>().queryItemValue("as", QUrl::FullyDecoded), QString("B&n"));
}

void TestSession::aLargeFileArrivesInPieces()
{
    QByteArray large;
    for (int i = 0; large.size() < 5 * SandboxShare::kAhead * SandboxShare::kPiece + 77; ++i)
        large += QByteArray::number(i * 7919);
    put("games/room/large.bin", large);
    // Exactly at the edge of what is sent before the friend asks for more
    put("games/room/edge.bin", large.left(SandboxShare::kAhead * SandboxShare::kPiece));
    SandboxShare share;
    QVERIFY(share.take(entry()));
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    int longest = 0;
    connect(&share, &SandboxShare::say, this, [&](const QString&, const QVariantMap& m) {
        longest = qMax(longest, int(m.value("d").toString().size()));
    });
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(10000));
    QFile file(ready.at(0).at(0).toString() + "/large.bin");
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll() == large);
    // A message has to get through any data channel
    QVERIFY(longest < 60000);
}

void TestSession::nothingIsFetchedBeforeItIsAgreedTo()
{
    SandboxShare share;
    QVERIFY(share.take(entry()));
    share.admit("one", "word");
    auto one = aFriend("word");
    one->source->setAsksFirst(true);
    connectBoth(share, *one);
    QSignalSpy offered(one->source.get(), &LiveSource::offered);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(offered.wait(5000));
    QVERIFY(!ready.wait(300));
    for (const auto& said : std::as_const(m_heard))
        QVERIFY(!said.value("g").toString().startsWith("/file"));
    QCOMPARE(filesBelow(came()), QStringList());
    one->source->accept();
    QVERIFY(ready.wait(5000));

    // Somebody else's needs another answer
    one->source->forget();
    QCOMPARE(filesBelow(came()), QStringList());
    one->source->start();
    QVERIFY(offered.wait(5000));
    QVERIFY(!ready.wait(300));
}

void TestSession::aSaveArrives()
{
    SandboxShare share;
    QVERIFY(share.take(entry()));
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    // The snapshot counts and not the disk: a save that has not loaded at the
    // host goes nowhere
    put("games/room/Block.qml", "import QtQuick\nItem { width: 1 }\n");
    QVERIFY(!ready.wait(300));
    QVERIFY(share.take(entry()));
    QVERIFY(ready.wait(5000));
    QFile block(ready.at(1).at(0).toString() + "/Block.qml");
    QVERIFY(block.open(QIODevice::ReadOnly));
    QVERIFY(block.readAll().contains("width: 1"));
    // Loaded again without a change is no news
    QVERIFY(share.take(entry()));
    QVERIFY(!ready.wait(300));
}

// A friend who starts over does not say so, and asks for the rest of nothing
void TestSession::interruptedDownloadsLeaveNothingBehind()
{
    const auto large = [](int round, int file) {
        return QByteArray(2 * SandboxShare::kAhead * SandboxShare::kPiece, 'x')
               + QByteArray::number(round * 100 + file);
    };
    const auto save = [&](int round) {
        for (int i = 0; i < 4; ++i)
            put(QStringLiteral("games/room/%1.bin").arg(i), large(round, i));
    };
    save(0);
    SandboxShare share;
    QVERIFY(share.take(entry()));
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    // Broken off in the second large file of a round, so in all more of them
    // are left halfway than the host sends at a time
    const int rounds = 12;
    int round = 1, pieces = 0;
    bool stopped = false;
    connect(&share, &SandboxShare::say, this, [&](const QString&, const QVariantMap& m) {
        if (round > rounds || stopped || m.value("d").toString().size() < SandboxShare::kPiece)
            return;
        if (++pieces > SandboxShare::kAhead) {
            stopped = true;
            one->source->stop();
        }
    });
    one->source->start();
    for (; round <= rounds;) {
        QTRY_VERIFY_WITH_TIMEOUT(stopped, 3000);
        QCOMPARE(ready.count(), 0);
        save(round);
        QVERIFY(share.take(entry()));
        ++round;
        pieces = 0;
        stopped = false;
        one->source->start();
    }
    QVERIFY(ready.wait(5000));
    QFile last(ready.last().at(0).toString() + "/3.bin");
    QVERIFY(last.open(QIODevice::ReadOnly));
    QVERIFY(last.readAll() == large(rounds, 3));
}

void TestSession::aWrongWordGetsNothing()
{
    SandboxShare share;
    QVERIFY(share.take(entry()));
    share.admit("one", SessionCode::word(key(), kEnds));
    QSignalSpy wrong(&share, &SandboxShare::wrongProof);
    QSignalSpy said(&share, &SandboxShare::say);
    // Straight to the files, without a proof and with one of another word
    const QString file = "/file/" + QString::fromLatin1(
        QCryptographicHash::hash("import QtQuick\nItem {}\n", QCryptographicHash::Sha256).toHex());
    for (const QString& target : {QStringLiteral("/state?known="), file}) {
        share.hear("one", {{"q", 1}, {"g", target}, {"n", "n"}});
        share.hear("one", {{"q", 1}, {"g", target}, {"n", "n"},
                           {"p", QString::fromLatin1(LiveSource::proof("other", {"question", "n", "", target.toUtf8()}))}});
    }
    QCOMPARE(wrong.count(), 4);
    for (const auto& answer : std::as_const(said)) {
        const QVariantMap message = answer.at(1).toMap();
        QCOMPARE(message.value("c").toInt(), 403);
        QVERIFY(!message.contains("d") && !message.contains("p"));
    }
    QVERIFY(!share.isProven("one"));
    // And somebody nobody let in is not even answered
    said.clear();
    share.hear("two", {{"q", 1}, {"g", "/turn"}, {"n", "n"}});
    QCOMPARE(said.count(), 0);
}

// All that is said reaches the other side, but the two are not on one
// connection: the fingerprints differ
void TestSession::somebodyInBetweenGetsNothing()
{
    SandboxShare share;
    QVERIFY(share.take(entry()));
    share.admit("one", SessionCode::word(key(), "AA:11 EE:55"));
    auto one = aFriend(SessionCode::word(key(), "BB:22 EE:55"));
    connectBoth(share, *one);
    QSignalSpy unanswered(one->source.get(), &LiveSource::unanswered);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(unanswered.wait(5000));
    QVERIFY(!ready.wait(1500));
    QVERIFY(!one->source->connected());
    QVERIFY(one->source->state().isEmpty());
    QCOMPARE(filesBelow(came()), QStringList());
    QVERIFY(!share.isProven("one"));
}

void TestSession::whatWasHeardOnceIsWorthNothingInAnotherSession()
{
    SandboxShare share;
    QVERIFY(share.take(entry()));
    const QByteArray word = SessionCode::word(key(), kEnds);
    share.admit("one", word);
    auto one = aFriend(word);
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));

    // The same host and code, another connection
    SandboxShare next;
    QVERIFY(next.take(entry()));
    next.admit("one", SessionCode::word(key(), "AA:11 CC:33"));
    QSignalSpy said(&next, &SandboxShare::say);
    for (const auto& message : std::as_const(m_heard))
        next.hear("one", message);
    QVERIFY(said.count() > 2);
    for (const auto& answer : std::as_const(said))
        QVERIFY(answer.at(1).toMap().value("c").toInt() == 403
                || QByteArray::fromBase64(answer.at(1).toMap().value("d").toByteArray()).startsWith("{\"turn\""));
    QVERIFY(!next.isProven("one"));
}

void TestSession::whatWasHeardOnceIsWorthNothingAfterANewStart()
{
    SandboxShare share;
    QVERIFY(share.take(entry()));
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    // Even the same word: each start has a turn of its own
    one->source->stop();
    share.dismiss("one");
    share.admit("one", "word");
    QSignalSpy wrong(&share, &SandboxShare::wrongProof);
    const auto heard = m_heard;
    for (const auto& message : heard)
        if (message.value("g").toString() != "/turn" && message.contains("g"))
            share.hear("one", message);
    QVERIFY(wrong.count() > 1);
    QVERIFY(!share.isProven("one"));
}

// An answer that is right for one question, given to another
void TestSession::anAnswerIsNotTakenForAnotherOne()
{
    auto one = aFriend("word");
    QHash<QString, QVariantMap> asked;
    connect(&one->carrier, &SessionCarrier::say, this, [&](const QVariantMap& m) {
        asked.insert(m.value("g").toString().section('?', 0, 0), m);
    });
    QSignalSpy unanswered(one->source.get(), &LiveSource::unanswered);
    one->source->start();
    QVERIFY(asked.contains("/turn"));
    const QByteArray body = "{\"turn\":\"t\"}";
    const QVariantMap question = asked.value("/turn");
    one->carrier.hear({{"a", question.value("q")}, {"c", 200}, {"z", body.size()}, {"at", 0},
                       {"d", QString::fromLatin1(body.toBase64())},
                       {"p", QString::fromLatin1(LiveSource::proof("word", {"answer", "older", "/turn", body}))}});
    QCOMPARE(unanswered.count(), 1);
    QVERIFY(!asked.contains("/state"));
}

void TestSession::namesOfAHostThatMeansHarm_data()
{
    QTest::addColumn<QString>("path");
    QTest::newRow("out of the folder") << "../../escaped.qml";
    QTest::newRow("out of it later") << "parts/../../../escaped.qml";
    QTest::newRow("from the root") << "/escaped.qml";
    QTest::newRow("hidden") << ".clay/inspect/request.json";
    QTest::newRow("hidden deeper") << "parts/.ssh/config";
    QTest::newRow("built code") << "parts/libthing.dylib";
}

// It knows the word, so all it says is proven. That is no reason to write
// where it wants.
void TestSession::namesOfAHostThatMeansHarm()
{
    QFETCH(QString, path);
    if (QDir::isAbsolutePath(path))
        path = m_dir->filePath("escaped.qml");
    const QByteArray content = "harm";
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());
    const QJsonObject state{{"version", "1"}, {"stamp", "1"}, {"entry", "Sandbox.qml"},
                            {"files", QJsonArray{QJsonObject{{"path", "Sandbox.qml"}, {"size", 4}, {"sha256", hash}},
                                                 QJsonObject{{"path", path}, {"size", 4}, {"sha256", hash}}}}};
    auto one = aFriend("word");
    int files = 0;
    connect(&one->carrier, &SessionCarrier::say, this, [&](const QVariantMap& m) {
        const QByteArray target = m.value("g").toByteArray();
        const QByteArray body = target == "/turn" ? QByteArray("{\"turn\":\"t\"}")
            : target.startsWith("/state") ? QJsonDocument(state).toJson() : content;
        files += target.startsWith("/file");
        one->carrier.hear({{"a", m.value("q")}, {"c", 200}, {"z", body.size()}, {"at", 0},
                           {"d", QString::fromLatin1(body.toBase64())},
                           {"p", QString::fromLatin1(LiveSource::proof(
                               "word", {"answer", m.value("n").toByteArray(), target, body}))}});
    }, Qt::QueuedConnection);
    const QStringList before = filesBelow(m_dir->path());
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("live: refused a file named"));
    one->source->start();
    QVERIFY(!ready.wait(700));
    QCOMPARE(files, 0);
    QCOMPARE(filesBelow(m_dir->path()), before);
}

// ---------------------------------------------------------------- notes (#747)

void TestSession::aNotesTextIsPlain_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("taken");
    QTest::newRow("as it is") << QStringLiteral("Größe: 3 €, \U0001F642") << QStringLiteral("Größe: 3 €, \U0001F642");
    QTest::newRow("markup is letters") << "<b>x</b> & <img src=\"a\">" << "<b>x</b> & <img src=\"a\">";
    QTest::newRow("lines") << " one\r\n\n two\tthree \n" << "one two three";
    QTest::newRow("control characters") << QString(QStringLiteral("a") + QChar(0) + QChar(27) + "[31mb") << "a [31mb";
    QTest::newRow("a line turned around") << QStringLiteral("a\u202egnp.exe\u2066b\u200f") << "agnp.exeb";
    QTest::newRow("half a letter") << QString(QStringLiteral("a") + QChar(0xd83d) + "b" + QChar(0xde42)) << "ab";
    QTest::newRow("nothing to see") << " \n\t " << "";
    QTest::newRow("too long") << QString(5000, u'x') << QString(200, u'x');
    QTest::newRow("cut before a letter of two") << QString(199, u'x') + QStringLiteral("\U0001F642") << QString(199, u'x');
}

void TestSession::aNotesTextIsPlain()
{
    QFETCH(QString, text);
    QFETCH(QString, taken);
    QCOMPARE(NoteTalk::words(text, NoteTalk::kMostLetters), taken);
}

void TestSession::onlyWholeNotesAreTaken_data()
{
    QTest::addColumn<QString>("key");
    QTest::addColumn<QVariant>("value");
    QTest::addColumn<bool>("taken");
    QTest::newRow("whole") << "object" << QVariant("wall") << true;
    QTest::newRow("no id") << "id" << QVariant() << false;
    QTest::newRow("an id of a half") << "id" << QVariant(1.5) << false;
    QTest::newRow("a huge id") << "id" << QVariant(1e18) << false;
    QTest::newRow("no text") << "text" << QVariant(" ") << false;
    QTest::newRow("no place") << "position" << QVariant() << false;
    QTest::newRow("two numbers") << "position" << QVariant(QVariantList{1, 2}) << false;
    QTest::newRow("words for numbers") << "position" << QVariant(QVariantList{1, 2, "3"}) << false;
    QTest::newRow("not a number") << "position" << QVariant(QVariantList{1, 2, qQNaN()}) << false;
    QTest::newRow("too far") << "position" << QVariant(QVariantList{1, 1e9, 2}) << false;
    QTest::newRow("a way up is made") << "normal" << QVariant(QVariantList{0, 0, 0}) << true;
}

void TestSession::onlyWholeNotesAreTaken()
{
    QFETCH(QString, key);
    QFETCH(QVariant, value);
    QFETCH(bool, taken);
    QVariantMap one{{"id", 3}, {"text", "too low"}, {"position", QVariantList{1, 2.5, 3}},
                    {"normal", QVariantList{0, 0, 1}}, {"by", "Anna\n" + QString(100, u'x')}};
    one[key] = value;
    const auto note = NoteTalk::note(one);
    QCOMPARE(note.has_value(), taken);
    if (!taken)
        return;
    QCOMPARE(note->value("position").toList(), (QVariantList{1., 2.5, 3.}));
    QCOMPARE(note->value("by").toString().size(), 40);
    if (key == "normal")
        QCOMPARE(note->value("normal").toList(), (QVariantList{0., 1., 0.}));
}

void TestSession::onlyWhatIsKnownIsAskedFor()
{
    const QVariantMap whole{{"id", 3}, {"text", "x"}, {"position", QVariantList{1, 2, 3}},
                            {"normal", QVariantList{0, 1, 0}}, {"object", "wall"}, {"by", "somebody else"},
                            {"file", "/etc/passwd"}};
    const auto asked = [&](const char* what, const char* without = nullptr) {
        QVariantMap message = whole;
        message["note"] = what;
        if (without)
            message.remove(QLatin1String(without));
        return NoteTalk::request(message);
    };
    // Nothing goes along that is not asked for, a name least of all
    QCOMPARE(asked("add")->keys(), (QStringList{"normal", "note", "object", "position", "text"}));
    QCOMPARE(asked("change")->keys(), (QStringList{"id", "note", "text"}));
    QCOMPARE(asked("remove")->keys(), (QStringList{"id", "note"}));
    QCOMPARE(asked("none")->keys(), (QStringList{"note"}));
    QVERIFY(!asked("add", "position") && !asked("add", "text") && !asked("change", "id") && !asked("remove", "id"));
    for (const char* other : {"", "all", "set", "gone", "done", "ADD", "write"})
        QVERIFY2(!asked(other), other);
    QVERIFY(!NoteTalk::request(QVariantMap{{"note", QVariant(QVariantMap())}}));
}

void TestSession::nobodyAsksWithoutEnd()
{
    NoteTalk::Budget budget;
    int taken = 0;
    for (int i = 0; i < 1000; ++i)
        taken += budget.take();
    QVERIFY2(taken >= 20 && taken <= 22, qPrintable(QString::number(taken)));
    budget.pass(1);
    QVERIFY(budget.take(5));
    QVERIFY(!budget.take(5));
    budget.pass(1000);
    QVERIFY(budget.take(20));
    QVERIFY(!budget.take());
}

// ---------------------------------------------------------------- the agent (#762)

namespace {
QByteArray wavOf(qsizetype size)
{
    QByteArray out = "RIFF....WAVE";
    for (qsizetype i = out.size(); i < size; ++i)
        out += char(i * 31);
    return out;
}
} // namespace

void TestSession::aSoundInPiecesIsWholeAgain()
{
    for (const qsizetype size : {qsizetype(1), qsizetype(AgentPieces::kPiece), qsizetype(AgentPieces::kPiece + 1), qsizetype(330'000)}) {
        const QByteArray sound = wavOf(320'000 + 12).left(size) + QByteArray(qMax<qsizetype>(0, size - 320'012), 'x');
        const auto pieces = AgentPieces::cut("sound", 7, sound);
        QCOMPARE(pieces.size(), (sound.size() + AgentPieces::kPiece - 1) / AgentPieces::kPiece);
        AgentPieces::Joiner joiner(AgentPieces::kMostSound);
        for (qsizetype i = 0; i < pieces.size(); ++i)
            QCOMPARE(joiner.take(pieces[i]), i == pieces.size() - 1);
        QCOMPARE(joiner.whole, sound);
    }
}

void TestSession::piecesThatDoNotFitAreNoSound_data()
{
    QTest::addColumn<QString>("key");
    QTest::addColumn<QVariant>("value");
    QTest::newRow("of another one") << "id" << QVariant(8);
    QTest::newRow("a gap") << "at" << QVariant(AgentPieces::kPiece + 5);
    QTest::newRow("nothing in it") << "d" << QVariant("");
    QTest::newRow("more than there is") << "d" << QVariant(QString::fromLatin1(QByteArray(90'000, 'x').toBase64()));
}

void TestSession::piecesThatDoNotFitAreNoSound()
{
    QFETCH(QString, key);
    QFETCH(QVariant, value);
    auto pieces = AgentPieces::cut("sound", 7, wavOf(70'000));
    QCOMPARE(pieces.size(), 3);
    pieces[1][key] = value;
    AgentPieces::Joiner joiner(AgentPieces::kMostSound);
    for (const auto& piece : std::as_const(pieces))
        QVERIFY(!joiner.take(piece));
    // And the next one is
    for (const auto& piece : AgentPieces::cut("sound", 9, wavOf(70'000)))
        joiner.take(piece);
    QCOMPARE(joiner.whole, wavOf(70'000));
    // Longer than any is
    AgentPieces::Joiner small(1000);
    QVERIFY(!small.take(AgentPieces::cut("voice", 1, wavOf(1001)).first()));
}

void TestSession::aSessionWithoutAnAgentSaysNothingOfOne()
{
    AgentShare share;
    int said = 0, asked = 0;
    connect(&share, &AgentShare::say, this, [&] { ++said; });
    connect(&share, &AgentShare::asked, this, [&] { ++asked; });
    share.come("a", "Quest 3", "id-a", true);
    share.hear("a", {{"agent", "who"}});
    share.setAgent(false, "The agent's service is not there");
    share.hear("a", AgentPieces::cut("voice", 1, wavOf(1000)).first());
    share.hear("a", {{"agent", "tap"}});
    QTest::qWait(150);
    QCOMPARE(said, 0);
    QCOMPARE(asked, 0);
}

void TestSession::onlyTheHostsHeadsetIsHeard()
{
    AgentShare share;
    QStringList said;
    QList<QByteArray> asked;
    QList<QJsonValue> on;
    int taps = 0;
    connect(&share, &AgentShare::say, this, [&](const QString& node, const QVariantMap& message) {
        said << node + ' ' + message["agent"].toString() + (message["mine"].toBool() ? " mine" : "");
    });
    connect(&share, &AgentShare::asked, this, [&](const QByteArray& wav, const QJsonValue& at) { asked << wav; on << at; });
    connect(&share, &AgentShare::tapped, this, [&] { ++taps; });
    QStringList languages;
    connect(&share, &AgentShare::sceneSaid, this, [&](const QString& language, bool switched) {
        languages << language + (switched ? " switched" : "");
    });
    const QByteArray wav = wavOf(70'000);
    const auto speak = [&](const char* node, const QByteArray& what, const QVariant& at = {}) {
        auto pieces = AgentPieces::cut("voice", 1, what);
        if (at.isValid())
            pieces.first()["on"] = at;
        for (const auto& piece : std::as_const(pieces))
            share.hear(QLatin1String(node), piece);
    };

    share.setAgent(true);
    share.come("a", "Quest 3", "id-a", true);
    share.come("b", "Quest 3", "id-b", true);
    share.come("w", "Ben", "id-w", false);
    for (const char* node : {"a", "b", "w"})
        share.hear(node, {{"agent", "who"}});
    QCOMPARE(said, QStringList({"a is", "b is", "w is"}));
    const auto all = share.headsets();
    QCOMPARE(all.size(), 2);
    QCOMPARE(all[1].name, "Quest 3 (2)");

    // One that cannot ask is no headset, and an unknown one neither
    share.setMine("w");
    QVERIFY(!share.hasMine());
    share.setMine("nobody");
    QVERIFY(!share.hasMine());
    said.clear();
    share.setMine("b");
    QCOMPARE(said, QStringList({"a is", "b is mine", "w is"}));

    said.clear();
    speak("a", wav);
    share.hear("w", {{"agent", "tap"}});
    speak("nobody", wav);
    // One word for a whole recording
    QCOMPARE(said, QStringList({"a no", "w no"}));
    QVERIFY(asked.isEmpty() && !taps);

    speak("b", wav, QVariantMap{{"name", "pump_2\n\u202e"}, {"kind", 5}, {"file", "/etc/passwd"}});
    QCOMPARE(asked, QList<QByteArray>{wav});
    QCOMPARE(on.last(), QJsonValue(QJsonObject{{"name", "pump_2"}, {"kind", "5"}}));
    speak("b", wav, QVariantMap());
    QCOMPARE(on.last(), QJsonValue(QJsonObject()));
    speak("b", wav);
    QVERIFY(on.last().isNull());
    share.hear("b", {{"agent", "tap"}});
    QCOMPARE(taps, 1);
    // The language of its scene, too, and of nobody else's (#768)
    for (const char* node : {"a", "b", "w"})
        share.hear(node, {{"agent", "scene"}, {"l", QLatin1String(node)}, {"s", true}});
    share.hear("b", {{"agent", "scene"}, {"l", QString(1000, 'x')}});
    share.hear("b", {{"agent", "scene"}});
    QCOMPARE(languages, QStringList({"b switched", QString(40, 'x'), ""}));
    // What is no recording goes no further
    speak("b", QByteArray(5000, 'x'));
    speak("b", wavOf(AgentPieces::kMostVoice + 1));
    QCOMPARE(asked.size(), 3);

    // Half a recording of one that is not marked any more
    share.hear("b", AgentPieces::cut("voice", 2, wav).first());
    share.setMine("a");
    const auto rest = AgentPieces::cut("voice", 2, wav);
    share.hear("a", rest[1]);
    share.hear("a", rest[2]);
    QCOMPARE(asked.size(), 3);
}

void TestSession::aSceneSaysItsLanguage()
{
    QQmlEngine engine;
    const auto scene = [&](const QByteArray& property) {
        QQmlComponent component(&engine);
        component.setData("import QtQml\nQtObject { " + property + " }", {});
        return std::unique_ptr<QObject>(component.create());
    };
    SceneLanguage language;
    QStringList said;
    connect(&language, &SceneLanguage::said, this, [&](const QString& one, bool switched) {
        said << one + (switched ? " switched" : "");
    });
    language.of(nullptr);
    QCOMPARE(said, QStringList());
    auto one = scene("property bool german: true; property string agentLanguage: german ? 'de' : 'en'");
    QVERIFY(one);
    language.of(one.get());
    one->setProperty("german", false);
    QCOMPARE(said, QStringList({"de", "en switched"}));
    // The one before is not heard any more
    const auto two = scene("readonly property string agentLanguage: 'nl'");
    language.of(two.get());
    one->setProperty("german", true);
    one.reset();
    QCOMPARE(said, QStringList({"de", "en switched", "nl"}));
    const auto silent = scene("");
    language.of(silent.get());
    QCOMPARE(said, QStringList({"de", "en switched", "nl", ""}));
}

void TestSession::aHeadsetThatComesBackIsStillTheHosts()
{
    AgentShare share;
    share.setAgent(true);
    share.come("a", "Quest 3", "id-a", true);
    share.setMine("a");
    share.go("a");
    QVERIFY(!share.hasMine());
    // By what the host gave it, and not by its name
    share.come("b", "Quest 3", "id-b", true);
    QVERIFY(!share.hasMine());
    share.come("c", "Quest 3", "id-a", true);
    QVERIFY(share.hasMine());
    QVERIFY(share.headsets()[1].mine);
    share.close();
    QVERIFY(!share.hasMine() && share.headsets().isEmpty());
}

QTEST_GUILESS_MAIN(TestSession)
#include "tst_session.moc"
