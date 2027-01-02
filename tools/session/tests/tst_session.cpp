// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Who gets an answer in a session, and what is taken from whom (#743). The two
// sides talk through this test instead of a network, so that it can listen,
// change what they say, and send it again.

#include "agentshare.h"
#include "agentvoice.h"
#include "cadfile.h"
#include "cadstore.h"
#include "cpace.h"
#include "livesource.h"
#include "notetalk.h"
#include "sandboxshare.h"
#include "scenelanguage.h"
#include "sessioncarrier.h"
#include "sessioncode.h"

#include <dxfreader.h>
#include <readyfile.h>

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
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <QtMath>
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
    // Under a rebase or a hook git names its own repository to all that runs, and
    // the "git init" here would write into that one (#799)
    void initTestCase()
    {
        for (const char* name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"})
            qunsetenv(name);
    }
    void init();

    void codes_data();
    void codes();
    void aCodeIsRandom();
    void theKeyNeedsTheCodeAndTheTag();
    void theNumbersOfTheDraft();
    void pointsNobodyHonestSends_data();
    void pointsNobodyHonestSends();
    void twoAgreeOnAKey();

    void onlyWhatIsForOthersGoes();
    void whatNoNameLetsGo_data();
    void whatNoNameLetsGo();
    void aModuleWithAPluginStaysHere_data();
    void aModuleWithAPluginStaysHere();
    void noBuiltCodeGoes();
    void gitIsNotTheOneInTheFolder();
    void whatIsRefused();
    void whatIsNewIsNamed();
    void importsFromOutsideAreNamed();

    void noCadFileGoes();
    void aCadFileComesReadyToDraw();
    void whatNobodyNeedsToSeeStaysHere();
    void aModelThatIsTooLargeStaysAlone();
    void aReadyFileThatCannotGoStaysAlone_data();
    void aReadyFileThatCannotGoStaysAlone();
    void aCadFileThatCannotBeReadIsReadOnce();
    void aModelThatIsStillReadFollows();
    void aSaveThatDoesNotLoadForgetsNoModel();
    void whyAModelIsMissingIsPlain();
    void whyAModelIsMissingNamesNoFolder();
    void aCadFileIsKnownByHowItBegins_data();
    void aCadFileIsKnownByHowItBegins();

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
    void whatIsNoPoseIsNotShown_data();
    void whatIsNoPoseIsNotShown();
    void everybodyHearsOfTheCharacter();
    void aQuestionIsKnownBeforeItIsThere();
    void theMouthFollowsTheVoice();
    void itPointsWithTheSentence();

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
    QTest::addColumn<QString>("find");
    QTest::newRow("as read out") << "482 913 706 155" << kCode << 0 << "";
    QTest::newRow("in one") << kCode << kCode << 0 << "";
    QTest::newRow("with lines") << " 482-913-706-155 " << kCode << 0 << "";
    QTest::newRow("with the number") << "482 913 706 155 43" << kCode << 43 << "";
    QTest::newRow("over the internet") << "042 517 482 913 706 155" << kCode << 0 << "042517";
    QTest::newRow("too few") << "482 913 706 15" << "" << 0 << "";
    QTest::newRow("too many") << "482 913 706 155 4343" << "" << 0 << "";
    QTest::newRow("seventeen") << "42 517 482 913 706 155" << "" << 0 << "";
    QTest::newRow("nineteen") << "0042 517 482 913 706 155" << "" << 0 << "";
    QTest::newRow("no such number") << "482 913 706 155 255" << "" << 0 << "";
    QTest::newRow("letters") << "482 913 706 15O" << "" << 0 << "";
    QTest::newRow("nothing") << "" << "" << 0 << "";
}

void TestSession::codes()
{
    QFETCH(QString, typed);
    const auto read = SessionCode::read(typed);
    QTEST(read.code, "code");
    QTEST(read.number, "number");
    QTEST(read.find, "find");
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

// Appendix B.1 of draft-irtf-cfrg-cpace-20, CPACE-X25519-SHA512 with a first
// and a second speaker
void TestSession::theNumbersOfTheDraft()
{
    const auto hex = [](const char* text) { return QByteArray::fromHex(text); };
    const QByteArray run = hex("7e4b4791d6a8ef019b936c79fb7f2c57");
    const QByteArray g = CPace::generator("Password", "\x0b" "A_initiator" "\x0b" "B_responder", run);
    QCOMPARE(g.toHex(), QByteArray("d04bf6d41f6a289632a2e929fa29bebd51092512a7829fdde7d314b62f05a73f"));
    const QByteArray a = hex("21b4f4bd9e64ed355c3eb676a28ebedaf6d8f17bdc365995b319097153044080");
    const QByteArray b = hex("848b0779ff415f0af4ea14df9dd1d3c29ac41d836c7808896c4eba19c51ac40a");
    const QByteArray first = CPace::multiply(a, g), second = CPace::multiply(b, g);
    QCOMPARE(first.toHex(), QByteArray("1d13c89278cdadd826f6d8d7f887701430f8380ddc17611cdd6dc989ce0c9f32"));
    QCOMPARE(second.toHex(), QByteArray("248cccf6d5cdc3646f0ad593f9e6cef4e69d4945f8372e623512ecea32185623"));
    const QByteArray shared = CPace::multiply(a, second);
    QCOMPARE(shared.toHex(), QByteArray("5b067effbdc0b2a0e1d907b21ebb25cfedb96a852179a847c37e43ee71322c6b"));
    QCOMPARE(CPace::multiply(b, first), shared);
    QCOMPARE(CPace::key(run, shared, first, "ADa", second, "ADb").toHex(),
             QByteArray("6e19b875f7a561d6b3ca3dbb9ef42ac55de3e717881018204b8922b4d5e53bb2"
                        "aa82c300bea7b65d2b671da71922ddf6472301b79bc270adfa8bf413285f2263"));
}

// Appendix B.1.10 of the same
void TestSession::pointsNobodyHonestSends_data()
{
    QTest::addColumn<QByteArray>("point");
    QTest::addColumn<QByteArray>("product");
    const char* all[][2] = {
        {"0000000000000000000000000000000000000000000000000000000000000000", ""},
        {"0100000000000000000000000000000000000000000000000000000000000000", ""},
        {"ecffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f", ""},
        {"e0eb7a7c3b41b8ae1656e3faf19fc46ada098deb9c32b1fd866205165f49b800", ""},
        {"5f9c95bca3508c24b1d0b1559c83ef5b04445cc4581c8e86d8224eddd09f1157", ""},
        {"edffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f", ""},
        {"daffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
         "d8e2c776bbacd510d09fd9278b7edcd25fc5ae9adfba3b6e040e8d3b71b21806"},
        {"eeffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f", ""},
        {"dbffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
         "c85c655ebe8be44ba9c0ffde69f2fe10194458d137f09bbff725ce58803cdb38"},
        {"d9ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
         "db64dafa9b8fdd136914e61461935fe92aa372cb056314e1231bc4ec12417456"},
        {"cdeb7a7c3b41b8ae1656e3faf19fc46ada098deb9c32b1fd866205165f49b880",
         "e062dcd5376d58297be2618c7498f55baa07d7e03184e8aada20bca28888bf7a"},
        {"4c9c95bca3508c24b1d0b1559c83ef5b04445cc4581c8e86d8224eddd09f11d7",
         "993c6ad11c4c29da9a56f7691fd0ff8d732e49de6250b6c2e80003ff4629a175"}};
    int i = 0;
    for (const auto& one : all)
        QTest::addRow("u%x", i++) << QByteArray(one[0]) << QByteArray(one[1]);
}

void TestSession::pointsNobodyHonestSends()
{
    QFETCH(QByteArray, point);
    QFETCH(QByteArray, product);
    const auto s = QByteArray::fromHex("af46e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449aff");
    QCOMPARE(CPace::multiply(s, QByteArray::fromHex(point)).toHex(), product);
}

void TestSession::twoAgreeOnAKey()
{
    using SessionCode::Agreement;
    const Agreement guest(Agreement::Guest, kCode, kEnds), host(Agreement::Host, kCode, kEnds);
    const QByteArray made = guest.key(host.own());
    QCOMPARE(made.size(), 64);
    QCOMPARE(host.key(guest.own()), made);
    // Nobody says the same twice, and it is another key each time
    const Agreement later(Agreement::Guest, kCode, kEnds);
    QVERIFY(later.own() != guest.own());
    QVERIFY(later.key(host.own()) != made);

    // Another code; each sees another connection, as with somebody in between;
    // and two who both came to join, one of them sent back what it said
    const Agreement other(Agreement::Host, "482913706156", kEnds);
    QVERIFY(guest.key(other.own()) != other.key(guest.own()));
    const Agreement elsewhere(Agreement::Host, kCode, "AA:11 CC:33");
    QVERIFY(guest.key(elsewhere.own()) != elsewhere.key(guest.own()));
    QVERIFY(guest.key(later.own()) != later.key(guest.own()));

    // Nothing to make a key of
    QVERIFY(guest.key("").isEmpty());
    QVERIFY(guest.key("Anna").isEmpty());
    QVERIFY(guest.key(host.own() + "00").isEmpty());
    QVERIFY(guest.key(QByteArray(64, '0')).isEmpty());
    const Agreement unseen(Agreement::Host, kCode, "");
    QVERIFY(unseen.key(guest.own()).isEmpty());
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

void TestSession::whatNoNameLetsGo_data()
{
    QTest::addColumn<bool>("stays");
    for (const char* name : {"thing.bundle", "parts/Thing.BUNDLE", "thing.bundle/Contents/MacOS/thing",
                             "parts/thing.Bundle/Info.plist", "thing.dylib.", "Part.qml ", "parts./Part.qml",
                             "parts /Part.qml", "con", "NUL", "aux.qml", "parts/Prn.js", "Com1.txt", "lpt9",
                             "com\u00b9.svg", "LPT\u00b3", "nul.tar.gz", "con .txt", "CONIN$", "conout$.txt",
                             "aux/Part.qml"})
        QTest::newRow(name) << true;
    for (const char* name : {"bundle.qml", "parts/thing.bundles", "bundle/Part.qml", "Console.qml", "con-1.svg",
                             "auxiliary/Part.qml", "Null.qml", "com.qml", "com10.qml", "Falcon.qml", "my.con",
                             "a b.qml", "a..qml", "qmldir"})
        QTest::newRow(name) << false;
}

void TestSession::whatNoNameLetsGo()
{
    QFETCH(bool, stays);
    QCOMPARE(SandboxShare::staysHere(QString::fromUtf8(QTest::currentDataTag())), stays);
}

void TestSession::aModuleWithAPluginStaysHere_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<bool>("stays");
    const QByteArray module = "module Parts\nWall 1.0 Wall.qml\n";
    QTest::newRow("none") << "parts/qmldir" << module << false;
    QTest::newRow("empty") << "qmldir" << QByteArray("") << false;
    QTest::newRow("one") << "parts/qmldir" << module + "plugin thing\n" << true;
    QTest::newRow("with its folder") << "qmldir" << module + "plugin thing ../lib" << true;
    QTest::newRow("optional") << "qmldir" << module + "optional plugin thing\n" << true;
    QTest::newRow("spaces and tabs") << "qmldir" << module + " \toptional \t plugin\tthing\n" << true;
    QTest::newRow("lines of Windows") << "qmldir" << QByteArray("module Parts\r\nplugin thing\r\n") << true;
    QTest::newRow("in quotes") << "qmldir" << module + "\"plugin\" \"thing\"\n" << true;
    QTest::newRow("another spelling") << "parts/QMLDIR" << module + "plugin thing\n" << true;
    QTest::newRow("a remark") << "qmldir" << module + "# plugin thing\n" << false;
    QTest::newRow("names like it") << "qmldir"
        << QByteArray("module my.plugin\nPlugin 1.0 Plugin.qml\ndepends plugins 1.0\n") << false;
    QTest::newRow("another file") << "parts/readme.txt" << QByteArray("plugin thing\n") << false;
}

void TestSession::aModuleWithAPluginStaysHere()
{
    QFETCH(QString, name);
    QFETCH(QByteArray, content);
    put("stored", content);
    QTEST(SandboxShare::staysHere(name, m_dir->filePath("stored")), "stays");
    // What nobody can read is not taken for harmless
    if (name.endsWith("qmldir"))
        QVERIFY(SandboxShare::staysHere(name, m_dir->filePath("nothing")));
}

// Both ends: what stays here, and that the rest arrives all the same
void TestSession::noBuiltCodeGoes()
{
    put("games/room/thing.bundle", "password");
    put("games/room/Other.BUNDLE/Contents/MacOS/Other", "password");
    put("games/room/plain/qmldir", "module Plain\nWall 1.0 Wall.qml\n");
    put("games/room/plain/Wall.qml");
    put("games/room/built/qmldir", "module Built\nplugin thing\n");
    put("games/room/built/Wall.qml");
#ifndef Q_OS_WIN
    // No file can have such a name there
    put("games/room/aux.qml", "password");
    put("games/room/Nul/Wall.qml", "password");
    put("games/room/Wall.qml.", "password");
    put("games/room/end /Wall.qml", "password");
    QVERIFY(QFile::link("thing.bundle", m_dir->filePath("games/room/thing.txt")));
#endif
    SandboxShare share;
    QString why;
    QVERIFY2(share.take(entry(), &why), qPrintable(why));
    const QStringList goes{"Block.qml", "Sandbox.qml", "built/Wall.qml", "plain/Wall.qml", "plain/qmldir"};
    QCOMPARE(share.paths(), goes);

    const QByteArray word = SessionCode::word(key(), kEnds);
    share.admit("one", word);
    auto one = aFriend(word);
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    QCOMPARE(filesBelow(ready.at(0).at(0).toString()), goes);
}

// A program of that name in the shared folder is not run, also when the Dojo was
// started there and the PATH says to look where one is
void TestSession::gitIsNotTheOneInTheFolder()
{
    const QString room = m_dir->filePath("games/room");
#ifdef Q_OS_WIN
    // Any program will do: this one does not know what git is asked
    QVERIFY(QFile::copy(qEnvironmentVariable("SystemRoot") + "/System32/where.exe", room + "/git.exe"));
#else
    put("games/room/git", "#!/bin/sh\ntouch \"" + m_dir->filePath("ran").toUtf8() + "\"\nexit 1\n");
    QVERIFY(QFile::setPermissions(room + "/git", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
#endif
    const QString folder = QDir::currentPath();
    const QByteArray path = qgetenv("PATH");
    QVERIFY(QDir::setCurrent(room));
    qputenv("PATH", "." + QByteArray(1, QDir::listSeparator().toLatin1()) + path);
    SandboxShare share;
    QString why;
    const bool taken = share.take(entry(), &why);
    // And one that is only there is none
    qputenv("PATH", ".");
    SandboxShare other;
    const bool otherTaken = other.take(entry());
    qputenv("PATH", path);
    QDir::setCurrent(folder);
    QVERIFY(!QFileInfo::exists(m_dir->filePath("ran")));
    QVERIFY2(taken, qPrintable(why));
    QVERIFY(share.paths().contains("Sandbox.qml"));
    QVERIFY(!otherTaken);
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

namespace {
// A square on a layer
const QByteArray kDxf = "0\nSECTION\n2\nENTITIES\n0\n3DFACE\n8\nSecretLayer\n10\n0\n20\n0\n30\n0\n11\n4\n21\n0\n31\n0\n"
                        "12\n4\n22\n4\n32\n0\n13\n0\n23\n4\n33\n0\n0\nENDSEC\n0\nEOF\n";
const QByteArray kDwg = QByteArray("AC1032") + QByteArray(40, '\0');

// As CadFile does it when a scene opens one
void open(CadStore& store, const QString& path, double tolerance = 0)
{
    const QString to = store.ready(path, tolerance).value("file").toString();
    QVERIFY(!to.isEmpty());
    Clayground::Cad::ReadOptions options;
    options.tolerance = tolerance;
    const auto read = Clayground::Cad::readDxfFile(path, options);
    QString why = read.error;
    if (read.ok)
        Clayground::Cad::writeReadyFile(to, read.drawing, Clayground::Cad::madeFrom(path, tolerance), &why);
    store.settled(path, tolerance, why);
}
} // namespace

// Neither the file nor what a converter made of it, whatever it is called (#856)
void TestSession::noCadFileGoes()
{
    put("games/room/plant.dxf", kDxf);
    put("games/room/deep/PLANT.DXF", "999\nfrom somewhere\n" + kDxf);
    put("games/room/house.dwg", kDwg);
    put("games/room/house.bak", kDwg);
    put("games/room/plan.txt", kDxf);
    put("games/room/plan.dat", "AutoCAD Binary DXF\r\n\x1a");
    put("games/room/empty.dxf", "");
    put("games/room/odd.cad", "whatever a CadFile was told to read");
    put("games/room/.clay/cad/house-1a2b3c4d.dxf", kDxf);
    put("games/room/notes.txt", "0\nno section\n");
    put("games/room/clay-ready/mine.txt", "not from the store");
#ifndef Q_OS_WIN
    QVERIFY(QFile::link("plant.dxf", m_dir->filePath("games/room/linked.txt")));
#endif
    // Without anything that makes them ready they are missing, and do not go
    SandboxShare bare;
    QVERIFY(bare.take(entry()));
    QVERIFY(!bare.paths().join(u' ').contains("dxf", Qt::CaseInsensitive));
    QVERIFY(!bare.paths().contains("plan.txt"));

    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    open(store, m_dir->filePath("games/room/odd.cad"));
    SandboxShare share;
    share.setReady([&store](const QStringList& also) { return store.kept(also); });
    QVERIFY(share.take(entry()));
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    const QString folder = ready.at(0).at(0).toString();
    QStringList plain;
    int drawings = 0;
    const QStringList all = filesBelow(came());
    for (const QString& path : all) {
        QFile file(came() + u'/' + path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray content = file.readAll();
        QVERIFY2(!Clayground::Cad::isCadFile(file.fileName()), qPrintable(path));
        QVERIFY2(!content.contains("SECTION") && !content.contains("3DFACE\n") && !content.startsWith("AC10"),
                 qPrintable(path));
        drawings += content.startsWith("CLAYCAD") && !path.startsWith("files/");
    }
    for (const QString& path : filesBelow(folder))
        if (!path.startsWith("clay-ready/"))
            plain << path;
    QCOMPARE(plain, QStringList({"Block.qml", "Sandbox.qml", "notes.txt"}));
    // plant.dxf, PLANT.DXF and plan.txt, and where it makes a link that as well
#ifdef Q_OS_WIN
    QCOMPARE(drawings, 3);
#else
    QCOMPARE(drawings, 4);
#endif
    // Nor do the names of the files that stay
    QVERIFY(!filesBelow(folder).join(u' ').contains("plant", Qt::CaseInsensitive));
}

void TestSession::aCadFileComesReadyToDraw()
{
    put("games/room/plant.dxf", kDxf);
    put("games/drawings/house.dxf", kDxf);
    put("far/away.dxf", kDxf);
    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    open(store, m_dir->filePath("games/room/plant.dxf"), 0.25);
    // One from beside the sandbox, which the scene names by "../drawings"
    open(store, m_dir->filePath("games/drawings/house.dxf"));
    open(store, m_dir->filePath("far/away.dxf"));
    SandboxShare share;
    share.setReady([&store](const QStringList& also) { return store.kept(also); });
    QVERIFY(share.take(entry()));
    QCOMPARE(share.left(), QStringList());
    QCOMPARE(share.readyCount(), 3);
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    const QString folder = ready.at(0).at(0).toString();

    CadStore theirs;
    theirs.givenIn(folder);
    const auto given = [&](const QString& path, double tolerance) {
        const QVariantMap answer = theirs.ready(path, tolerance);
        return answer.value("given").toBool() ? answer.value("file").toString() : answer.value("error").toString();
    };
    for (const QString& path : {folder + "/plant.dxf", folder + "/../drawings/house.dxf"}) {
        const auto read = Clayground::Cad::readReadyFile(given(path, 0.25));
        QVERIFY2(read.ok, qPrintable(read.error));
        QCOMPARE(read.drawing.triangleCount(), 2);
        QCOMPARE(read.drawing.layers.back().name, QString("SecretLayer"));
    }
    // Asked for with another tolerance it is still the same plant
    QVERIFY(Clayground::Cad::readReadyFile(given(folder + "/plant.dxf", 0)).ok);
    QVERIFY(given(folder + "/other.dxf", 0).contains("other.dxf is not in this session"));
    QCOMPARE(theirs.missing(), QStringList());
    // By its whole path, which is not there at a friend's
    QFile::remove(m_dir->filePath("far/away.dxf"));
    QVERIFY(Clayground::Cad::readReadyFile(given(m_dir->filePath("far/away.dxf"), 0)).ok);
    // What a cable brought is read as it is
    put("came/plain.dxf", kDxf);
    QCOMPARE(theirs.ready(came() + "/plain.dxf", 0), QVariantMap());

    // Saved again, it is another version, and the old drawing is not sent for it
    const QString before = share.version();
    QVERIFY(share.take(entry()));
    QCOMPARE(share.version(), before);
    put("games/room/plant.dxf", QByteArray(kDxf).replace("SecretLayer", "OtherLayer!"));
    store.begin();
    open(store, m_dir->filePath("games/room/plant.dxf"), 0.25);
    QVERIFY(share.take(entry()));
    QVERIFY(share.version() != before);
}

namespace {
// What is in a ready file, unpacked: in the packed bytes nobody would find a word
QByteArray inside(const QByteArray& file)
{
    QByteArray out;
    qsizetype at = 16 + qFromLittleEndian<quint32>(file.constData() + 12);
    while (at + 4 <= file.size()) {
        const quint32 size = qFromLittleEndian<quint32>(file.constData() + at);
        at += 4;
        if (size == 0)
            break;
        out += qUncompress(file.mid(at, size));
        at += size;
    }
    return out;
}
} // namespace

// The model may belong to somebody else: the attributes of its parts, its numbers
// in the CAD file and its blocks are not sent, and the host keeps them
void TestSession::whatNobodyNeedsToSeeStaysHere()
{
    QVERIFY(QFile::copy(CAD_DATA_DIR "/plant-small.dxf", m_dir->filePath("games/room/plant.dxf")));
    const QString path = m_dir->filePath("games/room/plant.dxf");
    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    open(store, path);
    const QString own = store.ready(path, 0).value("file").toString();
    store.settled(path, 0, {});
    // One that lies in the folder itself, as an app ships it
    QVERIFY(QFile::copy(own, m_dir->filePath("games/room/shipped.claycad")));

    const auto read = Clayground::Cad::readReadyFile(own);
    QVERIFY(read.ok);
    QSet<QByteArray> secrets;
    for (const auto& part : read.drawing.parts)
        for (const auto& [tag, value] : part.attributes)
            secrets << tag.toUtf8() << value.toUtf8();
    QVERIFY(secrets.contains("TAG") && secrets.contains("T-100") && secrets.contains("CONTENT"));
    // A tag that is also the kind of a drawn line, which does go. Its values are looked
    // for. And none that is too short to say anything when it is found.
    QVERIFY(secrets.contains("L-101"));
    secrets.removeIf([](const QByteArray& secret) { return secret == "LINE" || secret.size() < 3; });
    const auto found = [&](const QByteArray& bytes) {
        QByteArrayList out;
        for (const QByteArray& secret : secrets)
            if (bytes.contains(secret))
                out << secret;
        return out;
    };
    QFile kept(own);
    QVERIFY(kept.open(QIODevice::ReadOnly));
    QCOMPARE(found(inside(kept.readAll())).size(), secrets.size());

    SandboxShare share;
    share.setReady([&store](const QStringList& also) { return store.kept(also); });
    QVERIFY(share.take(entry()));
    QCOMPARE(share.left(), QStringList());
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    int drawings = 0;
    for (const QString& name : filesBelow(came())) {
        QFile file(came() + u'/' + name);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray bytes = file.readAll();
        QCOMPARE(found(bytes), QByteArrayList());
        if (!bytes.startsWith("CLAYCAD"))
            continue;
        ++drawings;
        // Not even what it was made from
        QCOMPARE(qFromLittleEndian<quint32>(bytes.constData() + 12), 0u);
        const auto theirs = Clayground::Cad::readReady(bytes);
        QVERIFY(theirs.ok);
        bytes = inside(bytes);
        QVERIFY2(found(bytes).isEmpty(), found(bytes).join(", ").constData());
        QVERIFY(!bytes.contains(m_dir->path().toUtf8()) && !bytes.contains("plant.dxf"));
        QVERIFY(theirs.drawing.blocks.empty());
        QCOMPARE(theirs.drawing.parts.size(), read.drawing.parts.size());
        QVERIFY(bytes.contains("Valve DN100"));
    }
    // Two in the store of what came, and where each of them belongs
    QCOMPARE(drawings, 3);
    // And everything the two said to each other
    for (const QVariantMap& m : std::as_const(m_heard))
        QCOMPARE(found(QJsonDocument::fromVariant(m).toJson()), QByteArrayList());
}

namespace {
// More than 50 MB, for real: numbers that do not pack
Clayground::Cad::Drawing huge()
{
    Clayground::Cad::Drawing d;
    d.layers.resize(1);
    Clayground::Cad::Mesh m;
    m.positions.resize(17'000'000);
    auto* numbers = reinterpret_cast<quint32*>(m.positions.data());
    QRandomGenerator random(1);
    for (size_t i = 0; i < m.positions.size(); ++i)
        // Whatever bits, as long as it is a number
        numbers[i] = random.generate() & 0xbfffffff;
    m.positions.resize(m.positions.size() / 3 * 3);
    m.indices = {0, 1, 2};
    d.meshes.push_back(std::move(m));
    // What stands nowhere would not go at all
    Clayground::Cad::Placed placed;
    placed.mesh = 0;
    d.placed.push_back(placed);
    return d;
}

// What a CadFile of the scene says at a friend's, whose store is asked as in the dojo
QString saidByCadFile(CadStore& store, const QString& path, int* parts = nullptr)
{
    qApp->setProperty(CadStore::APP_PROPERTY, QVariant::fromValue<QObject*>(&store));
    CadFile file;
    file.componentComplete();
    file.setSource(QUrl::fromLocalFile(path));
    [&] { QTRY_VERIFY_WITH_TIMEOUT(file.status() != CadFile::Loading, 30000); }();
    qApp->setProperty(CadStore::APP_PROPERTY, QVariant());
    if (parts)
        *parts = file.partCount();
    return file.status() == CadFile::Ready ? QString() : file.errorString();
}
} // namespace

void TestSession::aModelThatIsTooLargeStaysAlone()
{
    put("games/room/small.dxf", kDxf);
    put("games/room/huge.dxf", kDxf);
    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    const QString large = m_dir->filePath("games/room/huge.dxf");
    const QString to = store.ready(large, 0).value("file").toString();
    QVERIFY(Clayground::Cad::writeReadyFile(to, huge(), Clayground::Cad::madeFrom(large, 0)));
    QVERIFY2(QFileInfo(to).size() > SandboxShare::kMaxBytes, qPrintable(QString::number(QFileInfo(to).size())));
    store.settled(large, 0, {});
    SandboxShare share;
    share.setReady([&store](const QStringList& also) { return store.kept(also); });
    QString why;
    QSignalSpy changed(&store, &CadStore::changed);
    QVERIFY2(share.take(entry(), &why), qPrintable(why));
    QCOMPARE(share.readyCount(), 1);
    QCOMPARE(share.left().size(), 1);
    // What goes of a large one is made beside everything else
    QVERIFY(share.left().first().contains("follows"));
    QVERIFY(changed.wait(30000));
    share.takeReady();
    QCOMPARE(share.readyCount(), 1);
    QCOMPARE(share.left().size(), 1);
    QVERIFY2(share.left().first().startsWith("huge.dxf - it has ") && share.left().first().contains("50 MB"),
             qPrintable(share.left().first()));
    QVERIFY(share.bytes() < 10000);
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    const QString folder = ready.at(0).at(0).toString();
    QVERIFY(QFileInfo::exists(folder + "/Sandbox.qml"));
    CadStore theirs;
    theirs.givenIn(folder);
    QVERIFY(theirs.ready(folder + "/small.dxf", 0).value("given").toBool());
    // The same words where the scene shows them and in the line under it
    const QString error = theirs.ready(folder + "/huge.dxf", 0).value("error").toString();
    QVERIFY2(error.startsWith("huge.dxf is not in this session: it has ") && error.contains("50 MB"), qPrintable(error));
    QCOMPARE(theirs.missing(), QStringList{error});
}

// The same for one that is ready to draw and lies in the folder itself, as an app
// ships it: the rest goes, and both sides read why the model does not
void TestSession::aReadyFileThatCannotGoStaysAlone_data()
{
    QTest::addColumn<QString>("kind");
    QTest::addColumn<QString>("why");
    QTest::newRow("too large") << "large" << "50 MB in all";
    QTest::newRow("half of it") << "half" << "damaged";
    QTest::newRow("another thing") << "other" << "no file that is ready to draw";
}

void TestSession::aReadyFileThatCannotGoStaysAlone()
{
    QFETCH(QString, kind);
    QFETCH(QString, why);
    const auto read = Clayground::Cad::readDxfFile(QStringLiteral(CAD_DATA_DIR "/plant-small.dxf"));
    QVERIFY(read.ok);
    const QByteArray good = Clayground::Cad::writeReady(read.drawing, {});
    put("games/room/good.claycad", good);
    put("games/room/model.claycad", kind == "large" ? Clayground::Cad::writeReady(huge(), {})
                                    : kind == "half" ? good.left(good.size() / 2) : QByteArray("something else"));
    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    SandboxShare share;
    share.setReady([&store](const QStringList& also) { return store.kept(also); });
    QSignalSpy changed(&store, &CadStore::changed);
    QString refused;
    QVERIFY2(share.take(entry(), &refused), qPrintable(refused));
    if (kind == "large") {
        QVERIFY(changed.wait(30000));
        share.takeReady();
    }
    QCOMPARE(share.readyCount(), 1);
    QCOMPARE(share.left().size(), 1);
    QVERIFY2(share.left().first().startsWith("model.claycad - ") && share.left().first().contains(why),
             qPrintable(share.left().first()));
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    const QString folder = ready.at(0).at(0).toString();
    QVERIFY(QFileInfo::exists(folder + "/Sandbox.qml") && QFileInfo::exists(folder + "/Block.qml"));

    CadStore theirs;
    theirs.givenIn(folder);
    int parts = 0;
    QCOMPARE(saidByCadFile(theirs, folder + "/good.claycad", &parts), QString());
    QCOMPARE(parts, int(read.drawing.parts.size()));
    const QString said = saidByCadFile(theirs, folder + "/model.claycad");
    QCOMPARE(said, "model.claycad is not in this session: " + share.left().first().section(" - ", 1));
    QCOMPARE(theirs.missing(), QStringList{said});

    // Put right, it goes
    put("games/room/model.claycad", good + QByteArray());
    QVERIFY(share.take(entry()));
    QCOMPARE(share.left(), QStringList());
    QCOMPARE(share.readyCount(), 2);
}

// A large one, which is read beside everything else: what comes of it is told, the
// session asks for it once more, and that begins nothing anew
void TestSession::aCadFileThatCannotBeReadIsReadOnce()
{
    const QByteArray binary = "AutoCAD Binary DXF\r\n\x1a" + QByteArray(2'000'000, '\0');
    put("games/room/plant.dxf", binary);
    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    SandboxShare share;
    share.setReady([&store](const QStringList& also) { return store.kept(also); });
    int told = 0;
    connect(&store, &CadStore::changed, &share, [&] {
        ++told;
        share.takeReady();
    });
    QVERIFY(share.take(entry()));
    QVERIFY(share.left().value(0).contains("still being read"));
    QTRY_VERIFY(told > 0);
    QTest::qWait(500);
    QCOMPARE(told, 1);
    QCOMPARE(share.left().size(), 1);
    QVERIFY2(share.left().first().contains("a binary DXF is not read"), qPrintable(share.left().first()));
    // A save of the scene is none of the model
    QVERIFY(share.take(entry()));
    QTest::qWait(200);
    QCOMPARE(told, 1);
    QVERIFY(share.left().value(0).contains("a binary DXF is not read"));

    // Saved again, it is read again: first as bad as before, and then right
    put("games/room/plant.dxf", binary + "more");
    QVERIFY(share.take(entry()));
    QTRY_COMPARE(told, 2);
    QTest::qWait(200);
    QCOMPARE(told, 2);
    put("games/room/plant.dxf", kDxf);
    QVERIFY(share.take(entry()));
    QCOMPARE(share.left(), QStringList());
    QCOMPARE(share.readyCount(), 1);
}

void TestSession::aModelThatIsStillReadFollows()
{
    put("games/room/plant.dxf", kDxf);
    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    const QString path = m_dir->filePath("games/room/plant.dxf");
    store.ready(path, 0);       // a CadFile begins
    SandboxShare share;
    share.setReady([&store](const QStringList& also) { return store.kept(also); });
    QVERIFY(share.take(entry()));
    QVERIFY(share.left().value(0).contains("still being read"));
    const QString before = share.version();
    // A save that has not loaded at the host meanwhile does not go with it
    put("games/room/Block.qml", "not finished");
    QSignalSpy changed(&store, &CadStore::changed);
    open(store, path);
    QCOMPARE(changed.size(), 1);
    share.takeReady();
    QCOMPARE(share.left(), QStringList());
    QCOMPARE(share.readyCount(), 1);
    QVERIFY(share.version() != before);
    share.admit("one", "word");
    auto one = aFriend("word");
    connectBoth(share, *one);
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    one->source->start();
    QVERIFY(ready.wait(5000));
    QFile block(ready.at(0).at(0).toString() + "/Block.qml");
    QVERIFY(block.open(QIODevice::ReadOnly));
    QCOMPARE(block.readAll(), QByteArray("import QtQuick\nItem {}\n"));
    // One that cannot be read says so to everybody
    put("games/room/bad.dxf", "0\nSECTION\nthis is no group code\nx\n");
    QVERIFY(share.take(entry()));
    QVERIFY2(share.left().value(0).startsWith("bad.dxf - "), qPrintable(share.left().value(0)));
}

// While a model is read for the first time somebody saves a mistake. The scene that
// stands goes on, and so does its model.
void TestSession::aSaveThatDoesNotLoadForgetsNoModel()
{
    put("games/room/plant.dxf", kDxf);
    const QString path = m_dir->filePath("games/room/plant.dxf");
    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    store.begin();
    store.ready(path, 0.5);
    store.ended(true);
    QVERIFY(store.kept({}).value(0).waits);
    QSignalSpy changed(&store, &CadStore::changed);
    store.begin();
    open(store, path, 0.5);
    store.begin();
    store.ended(false);
    QTRY_VERIFY(changed.size() >= 2);
    const auto kept = store.kept({});
    QCOMPARE(kept.size(), 1);
    QVERIFY(!kept.first().waits && kept.first().why.isEmpty() && QFile::exists(kept.first().file));
    // And when the next one loads that has none, none is left
    store.begin();
    store.ended(true);
    QCOMPARE(store.kept({}).size(), 0);
}

void TestSession::whyAModelIsMissingIsPlain()
{
    CadStore theirs;
    theirs.givenIn(came());
    put("came/clay-ready/0123.why", "a\n\x1b[31mred\x07 " + QByteArray(5000, 'x'));
    put("came/clay-ready/4567.why", "");
    const QStringList said = theirs.missing();
    QCOMPARE(said.size(), 2);
    for (const QString& line : said) {
        QVERIFY(!line.isEmpty() && line.size() <= 400);
        for (const QChar c : line)
            QVERIFY(c.isPrint());
    }
}

// An error of this computer can say where a file is, and a converter anything
void TestSession::whyAModelIsMissingNamesNoFolder()
{
    CadStore store;
    store.keepFor(m_dir->filePath("games/room"));
    const QString dxf = m_dir->filePath("private/plant.dxf"), dwg = m_dir->filePath("private/house.dwg");
    for (const QString& path : {dxf, dwg}) {
        store.ready(path, 0);
        store.settled(path, 0, QStringLiteral("cannot open %1: no right to; %2/other; %3").arg(path, QDir::homePath(), m_dir->path()));
    }
    put("games/room/unopened.dwg", kDwg);
    const auto all = store.kept({m_dir->filePath("games/room/unopened.dwg")});
    QCOMPARE(all.size(), 3);
    for (const auto& kept : all) {
        QVERIFY(!kept.why.isEmpty());
        QVERIFY2(!kept.why.contains(QDir::homePath()) && !kept.why.contains("private"), qPrintable(kept.why));
        if (kept.label == "plant.dxf")
            QVERIFY2(kept.why.startsWith("cannot open plant.dxf: no right to"), qPrintable(kept.why));
        else if (kept.label == "house.dwg")
            QCOMPARE(kept.why, QString("it could not be converted there"));
    }
}

void TestSession::aCadFileIsKnownByHowItBegins_data()
{
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<bool>("isCad");
    QTest::newRow("dxf") << kDxf << true;
    QTest::newRow("dxf with spaces and returns") << QByteArray("  0\r\nSECTION\r\n  2\r\nHEADER\r\n") << true;
    QTest::newRow("dxf with a mark of its letters") << "\xef\xbb\xbf" + kDxf << true;
    QTest::newRow("many comments") << QByteArray("999\nnothing\n").repeated(20000) + kDxf << true;
    QTest::newRow("binary") << QByteArray("AutoCAD Binary DXF\r\n") << true;
    QTest::newRow("dwg") << kDwg << true;
    QTest::newRow("nothing") << QByteArray() << false;
    QTest::newRow("numbers") << QByteArray("0\n1\n2\n3\n") << false;
    QTest::newRow("words") << QByteArray("ACTION\n") << false;
    QTest::newRow("qml") << QByteArray("import QtQuick\n") << false;
}

void TestSession::aCadFileIsKnownByHowItBegins()
{
    QFETCH(QByteArray, content);
    QFETCH(bool, isCad);
    put("file", content);
    QCOMPARE(Clayground::Cad::isCadFile(m_dir->filePath("file")), isCad);
}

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
    QTest::addColumn<QByteArray>("content");
    // Refused by its name, so nothing of it is fetched
    const auto row = [](const char* what, const char* path) {
        QTest::newRow(what) << QString::fromUtf8(path) << QByteArray("harm");
    };
    row("out of the folder", "../../escaped.qml");
    row("out of it later", "parts/../../../escaped.qml");
    row("from the root", "/escaped.qml");
    row("hidden", ".clay/inspect/request.json");
    row("hidden deeper", "parts/.ssh/config");
    row("built code", "parts/libthing.dylib");
    row("a CAD file", "parts/plant.DXF");
    row("a drawing", "house.dwg");
    row("a bundle", "parts/thing.Bundle");
    row("in a bundle", "thing.bundle/Contents/MacOS/thing");
    row("a dot at the end", "parts/libthing.dll.");
    row("a space at the end", "parts/Wall.qml ");
    row("a folder with one", "parts./Wall.qml");
    row("a device", "parts/NUL");
    row("a device with an ending", "aux.qml");
    row("a folder like a device", "Com1/Wall.qml");
    // Only what is in it tells
    QTest::newRow("a module with built code") << "parts/qmldir" << QByteArray("module Parts\nplugin thing\n");
    QTest::newRow("one in another spelling") << "parts/QmlDir" << QByteArray("optional plugin thing\n");
}

// It knows the word, so all it says is proven. That is no reason to write
// where it wants.
void TestSession::namesOfAHostThatMeansHarm()
{
    QFETCH(QString, path);
    QFETCH(QByteArray, content);
    if (QDir::isAbsolutePath(path))
        path = m_dir->filePath("escaped.qml");
    const bool byName = content == "harm";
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
    // What is not in use yet has its checksum for a name
    const auto named = [this] {
        QStringList all = filesBelow(m_dir->path());
        all.removeIf([](const QString& file) { return file.startsWith("came/files/"); });
        return all;
    };
    const QStringList before = named();
    QSignalSpy ready(one->source.get(), &LiveSource::ready);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("live: refused a file named"));
    one->source->start();
    QVERIFY(!ready.wait(700));
    QCOMPARE(files, byName ? 0 : 1);
    QCOMPARE(named(), before);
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

void TestSession::whatIsNoPoseIsNotShown_data()
{
    QTest::addColumn<QVariantMap>("change");
    QTest::addColumn<bool>("shown");
    const QVariantList far{1e12, 0., 0.}, two{1., 2.}, text{"a", 2., 3.}, nan{qQNaN(), 0., 0.};
    QTest::newRow("whole") << QVariantMap() << true;
    QTest::newRow("not shown") << QVariantMap{{"shown", false}} << false;
    QTest::newRow("a long way off") << QVariantMap{{"at", QVariant(far)}} << false;
    QTest::newRow("a place of two") << QVariantMap{{"at", QVariant(two)}} << false;
    QTest::newRow("a place of letters") << QVariantMap{{"at", QVariant(text)}} << false;
    QTest::newRow("nowhere") << QVariantMap{{"at", QVariant(nan)}} << false;
    QTest::newRow("no size") << QVariantMap{{"size", 0}} << false;
    QTest::newRow("a mountain") << QVariantMap{{"size", 1e9}} << false;
    QTest::newRow("turned to nothing") << QVariantMap{{"yaw", qInf()}} << false;
    // These are left out, and the rest holds
    QTest::newRow("does what nobody knows") << QVariantMap{{"doing", 77}} << true;
    QTest::newRow("looks nowhere") << QVariantMap{{"sees", QVariant(two)}} << true;
}

void TestSession::whatIsNoPoseIsNotShown()
{
    QFETCH(QVariantMap, change);
    AgentPose pose;
    pose.shown = true;
    pose.at = {1, 2, 3};
    pose.yaw = 40;
    pose.size = 12;
    pose.doing = AgentPose::Thinking;
    pose.sees = QVector3D(4, 5, 6);
    QVariantMap map = pose.toMap();
    QVERIFY(AgentPose::fromMap(map) == pose);
    map.insert(change);
    const auto read = AgentPose::fromMap(map);
    QTEST(read.shown, "shown");
    if (change.contains("doing"))
        QCOMPARE(read.doing, AgentPose::Resting);
    if (change.contains("sees"))
        QVERIFY(!read.sees);
}

void TestSession::everybodyHearsOfTheCharacter()
{
    AgentShare share;
    QList<std::pair<QString, QVariantMap>> said;
    connect(&share, &AgentShare::say, this, [&](const QString& node, const QVariantMap& message) {
        if (message["agent"] == "figure")
            said.emplaceBack(node, message);
    });
    share.come("a", "Quest 3", "id-a", true);
    share.come("b", "Ben", "id-b", false);
    share.hear("a", {{"agent", "who"}});
    AgentPose pose;
    share.showFigure(pose);
    QVERIFY(said.isEmpty());
    pose.shown = true;
    pose.at = {10, 0, -20};
    share.showFigure(pose);
    share.showFigure(pose);
    QCOMPARE(said.size(), 1);
    QCOMPARE(said[0].first, "a");
    QVERIFY(AgentPose::fromMap(said[0].second) == pose);
    // Who comes later finds it where it is
    share.hear("b", {{"agent", "who"}});
    QCOMPARE(said.size(), 2);
    QCOMPARE(said[1].first, "b");
    QVERIFY(AgentPose::fromMap(said[1].second) == pose);
    share.showFigure({});
    QCOMPARE(said.size(), 4);
    QVERIFY(!AgentPose::fromMap(said[3].second).shown);
}

void TestSession::aQuestionIsKnownBeforeItIsThere()
{
    AgentShare share;
    QList<int> asks;
    QList<QJsonValue> on;
    connect(&share, &AgentShare::asksChanged, this, [&] { asks << share.asks(); });
    connect(&share, &AgentShare::asked, this, [&](const QByteArray&, const QJsonValue& at) { on << at; });
    share.setAgent(true);
    share.come("a", "Quest 3", "id-a", true);
    share.come("b", "Quest 3", "id-b", true);
    // Nobody's words count but those of the host's headset
    share.hear("a", {{"agent", "speaks"}, {"on", true}});
    QVERIFY(asks.isEmpty());
    share.setMine("a");
    share.hear("b", {{"agent", "speaks"}, {"on", true}});
    QVERIFY(asks.isEmpty());

    share.hear("a", {{"agent", "speaks"}, {"on", true}});
    auto pieces = AgentPieces::cut("voice", 1, wavOf(70'000));
    pieces.first()["on"] = QVariantMap{{"name", "pump_2"}, {"at", QVariantList{1., 2., 3.}}};
    for (const auto& piece : std::as_const(pieces))
        share.hear("a", piece);
    QCOMPARE(asks, QList<int>({AgentShare::Speaks, AgentShare::Sent, AgentShare::Nothing}));
    QCOMPARE(on.first(), QJsonValue(QJsonObject{{"name", "pump_2"}, {"at", QJsonArray{1, 2, 3}}}));

    // One that is never whole, and one of a headset that goes
    asks.clear();
    share.hear("a", pieces[0]);
    share.hear("a", pieces[2]);
    QCOMPARE(asks, QList<int>({AgentShare::Sent, AgentShare::Nothing}));
    share.hear("a", {{"agent", "speaks"}, {"on", true}});
    share.go("a");
    QCOMPARE(share.asks(), AgentShare::Nothing);
}

// A second of silence, one of a tone and one of a hiss, at 16 kHz
static QByteArray toneFile(qsizetype bytes)
{
    // The header of 16 bit, one channel, 16 kHz
    QByteArray wav = wavOf(44 + bytes);
    const auto put = [&](int at, auto value) { qToLittleEndian(value, wav.data() + at); };
    put(24, quint32(16000));
    put(28, quint32(32000));
    put(32, quint16(2));
    put(34, quint16(16));
    return wav;
}
static QByteArray threeParts()
{
    QByteArray wav = toneFile(3 * 32000);
    auto* at = reinterpret_cast<qint16*>(wav.data() + 44);
    for (int i = 0; i < 3 * 16000; ++i)
        at[i] = i < 16000 ? 0 : i < 32000 ? qint16(9000 * std::sin(2 * M_PI * 200 * i / 16000)) : qint16(i % 2 ? 9000 : -9000);
    return wav;
}

void TestSession::theMouthFollowsTheVoice()
{
    const QByteArray wav = threeParts();
    QCOMPARE(AgentVoice::lengthMs(wav), 3000);
    const auto mouths = AgentVoice::mouthsOf(wav);
    QCOMPARE(mouths.size(), 3000 / AgentVoice::kStepMs);
    QCOMPARE(mouths[10].open, 0.);
    const auto tone = mouths[mouths.size() / 2], hiss = mouths[mouths.size() - 5];
    QVERIFY(tone.open > 0.8 && tone.round > 0.4 && tone.wide < 0.1);
    QVERIFY(hiss.open < 0.4 && hiss.wide > 0.7 && hiss.round < 0.1);
    // What is no sound of this kind has no length either
    QVERIFY(AgentVoice::mouthsOf("no sound").isEmpty());
    QCOMPARE(AgentVoice::lengthMs(QByteArray(200, 'x')), 0);
    // Whatever a header says, there is no more than its samples
    QByteArray large = toneFile(8'000'000);
    const qsizetype samples = (large.size() - 44) / 2;
    for (const quint32 perSecond : {0u, 1u, 4u, 3999u, 4000u, 32000u, 0xffffffffu}) {
        qToLittleEndian(perSecond, large.data() + 28);
        QVERIFY2(AgentVoice::lengthMs(large) >= 0, qPrintable(QString::number(perSecond)));
        const auto entries = AgentVoice::mouthsOf(large).size();
        QVERIFY2(entries <= samples / 40, qPrintable(QStringLiteral("%1: %2").arg(perSecond).arg(entries)));
        QCOMPARE(entries > 0, perSecond >= 4000 && perSecond <= 32000);
    }
}

void TestSession::itPointsWithTheSentence()
{
    AgentVoice voice;
    const auto sentence = [](int ms) { return threeParts().left(44 + ms * 32); };
    const QVector3D pump(1, 2, 3), door(4, 5, 6);
    voice.say(sentence(150));
    voice.say(sentence(150), pump);
    voice.say(sentence(150));
    voice.say(sentence(150), door);
    QVERIFY(voice.speaks() && !voice.pointsTo());
    // It knows what is to come, so that it need not turn away for a moment
    QVERIFY(voice.pointsAgainIn() > 50 && voice.pointsAgainIn() <= 150);
    // Not before it is spoken about
    QTRY_VERIFY(voice.pointsTo() == pump);
    QVERIFY(voice.pointsAgainIn() > 200 && voice.pointsAgainIn() <= 300);
    QTRY_VERIFY(voice.pointsTo() == door);
    QVERIFY(voice.speaks());
    QCOMPARE(voice.pointsAgainIn(), -1);
    QTRY_VERIFY(!voice.speaks());
    // A moment longer
    QVERIFY(voice.pointsTo() == door);
    QTRY_VERIFY(!voice.pointsTo());
    voice.say(sentence(1000), pump);
    voice.say(sentence(1000), door);
    voice.hush();
    QVERIFY(!voice.speaks() && !voice.pointsTo());
    QCOMPARE(voice.mouth().open, 0.);
}

QTEST_GUILESS_MAIN(TestSession)
#include "tst_session.moc"
