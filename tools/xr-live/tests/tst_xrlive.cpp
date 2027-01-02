// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The app that shows a sandbox from the Mac (#676), without a headset: what it
// fetches, what it refuses, and which scene is on the stage when. The stage is
// a stand-in that writes down what is asked of it; the real one is tested in
// plugins/clay_xr, the real server in tools/quest-run.

#include "carrier.h"
#include "livescene.h"
#ifdef CLAY_MEETING_SERVER
#include "meetingserver.h"
#endif
#include "joining.h"
#include "livesource.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlListReference>
#include <QQuickItem>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QVector3D>
#include <memory>

namespace {

const char* kStage = R"(import QtQuick
QtObject {
    property var calls: []
    property string page: ""
    property string pageTitle: ""
    property string pageText: ""
    property string pageNotice: ""
    property string build: ""
    property string message: ""
    property bool tracking: false
    signal codeEntered(string code)
    signal agreed()
    signal leaveAsked()
    readonly property QtObject notes: QtObject { property string scene: "" }
    function takeOver(view, start) { calls.push((start ? "start " : "stay ") + view.objectName); }
    function letGo() { calls.push("let go"); }
    function place() { return "1 2 3"; }
}
)";

const char* kSandbox = R"(import QtQuick
import QtQuick3D
Item { View3D { objectName: "%1"; anchors.fill: parent } }
)";

const QByteArray kWord = "the-word-of-this-run";

QByteArray sha256(const QByteArray& content)
{
    return QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex();
}

// Answers as quest-run's server does, or worse
class Mac : public QTcpServer
{
public:
    QMap<QString, QByteArray> files;
    QString entry = QStringLiteral("room/Sandbox.qml");
    bool install = false;
    bool lies = false;              // sends other content than it says
    bool silent = false;            // breaks off every connection
    int breakAfter = -1;            // files to send before the connection breaks
    QStringList asked;
    QByteArray heard;               // all that was sent to it
    int refused = 0;                // questions without the right proof
    QByteArray turn = "turn-1";
    // Who answers from this path on: somebody without the word, with another
    // one, or with an answer to an older question
    QString strangerFrom;
    enum { NoProof, AnotherWord, AnOldAnswer } stranger = NoProof;

    Mac()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto* socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
    }

    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(serverPort())); }

    QJsonObject state() const
    {
        QJsonArray list;
        QByteArray all = entry.toUtf8();
        for (auto it = files.begin(); it != files.end(); ++it) {
            const QString hash = QString::fromLatin1(sha256(it.value()));
            list.append(QJsonObject{{"path", it.key()}, {"size", it.value().size()}, {"sha256", hash}});
            all += it.key().toUtf8() + hash.toUtf8();
        }
        const QString version = QString::fromLatin1(sha256(all));
        return {{"version", version}, {"stamp", version + (install ? "-1" : "-0")},
                {"install", install}, {"entry", entry}, {"files", list},
                {"scene", "room-Sandbox-1a2b3c4d"}};
    }

    // Something changed: whoever waits is told
    void tell()
    {
        const auto waiting = std::exchange(m_waiting, {});
        for (const auto& socket : waiting)
            if (socket)
                answer(socket, 200, QJsonDocument(state()).toJson());
    }

    // As after a lost connection
    void renew()
    {
        turn += "x";
        const auto waiting = std::exchange(m_waiting, {});
        for (const auto& socket : waiting)
            if (socket)
                socket->abort();
    }

private:
    void read(QTcpSocket* socket)
    {
        auto& text = m_read[socket];
        text += socket->readAll();
        const qsizetype end = text.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        const QByteArray head = std::exchange(text, {}).left(end);
        const QString path = QString::fromUtf8(head.split(' ').value(1));
        heard += head;
        asked << path;
        QByteArray nonce, shown;
        for (const QByteArray& line : head.split('\n')) {
            if (line.toLower().startsWith("clay-nonce:")) nonce = line.mid(11).trimmed();
            if (line.toLower().startsWith("clay-proof:")) shown = line.mid(11).trimmed();
        }
        m_question[socket] = {nonce, path.toUtf8()};
        if (silent) {
            socket->abort();
            return;
        }
        if (path == "/turn") {
            answer(socket, 200, QJsonDocument(QJsonObject{{"turn", QString::fromUtf8(turn)}}).toJson());
            return;
        }
        if (shown != LiveSource::proof(kWord, {"question", nonce, turn, path.toUtf8()})) {
            ++refused;
            answer(socket, 403, {});
            return;
        }
        if (path.startsWith("/state")) {
            if (path.endsWith("known=" + state().value("stamp").toString()))
                m_waiting << socket;
            else
                answer(socket, 200, QJsonDocument(state()).toJson());
            return;
        }
        for (const QByteArray& content : std::as_const(files)) {
            if (path != "/file/" + sha256(content))
                continue;
            if (breakAfter == 0) {
                socket->abort();
                return;
            }
            --breakAfter;
            answer(socket, 200, lies ? QByteArray("something else") : content);
            return;
        }
        answer(socket, 404, {});
    }

    void answer(QTcpSocket* socket, int code, const QByteArray& body)
    {
        const auto [nonce, target] = m_question.value(socket);
        QByteArray shown = LiveSource::proof(kWord, {"answer", nonce, target, body});
        if (!strangerFrom.isEmpty() && target.startsWith(strangerFrom.toUtf8())) {
            shown = stranger == NoProof ? QByteArray()
                : stranger == AnotherWord ? LiveSource::proof("another", {"answer", nonce, target, body})
                                          : LiveSource::proof(kWord, {"answer", "older", target, body});
        }
        socket->write("HTTP/1.1 " + QByteArray::number(code) + " X\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\n"
                      + (shown.isEmpty() ? QByteArray() : "Clay-Proof: " + shown + "\r\n") + "\r\n" + body);
    }

    QHash<QTcpSocket*, QByteArray> m_read;
    QHash<QTcpSocket*, std::pair<QByteArray, QByteArray>> m_question;
    QList<QPointer<QTcpSocket>> m_waiting;
};

} // namespace

class TestXrLive : public QObject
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

    void onlyThisDevice_data();
    void onlyThisDevice();
    void namesStayInTheFolder_data();
    void namesStayInTheFolder();

    void bothSidesMakeTheSameProof();
    void onlyTheServerWithTheWordCounts_data();
    void onlyTheServerWithTheWordCounts();
    void anotherTurnIsAskedFor();

    void aVersionArrivesWhole();
    void onlyWhatIsNewIsFetched();
    void anEscapingNameWritesNothing();
    void contentThatIsAnotherIsNotTaken();
    void aBreakHalfwayIsNoVersion();
    void theMacGoesAndComesBack();
    void aNewInstallIsNoNewVersion();
    void whatAnEarlierRunLeftGoes();

    void aSaveKeepsThePersonThere();
    void notesAreKeptUnderTheNameOfTheSandbox();
    void aVersionThatDoesNotLoadTouchesNothing();
    void aSandboxWithoutAViewTouchesNothing();
    void theNewestOfTwoWins();
    void declaredStateComesBack();
    void resourcesAreFoundAsInTheDojo();
    void aCadFileShowsThatIsNotHere();
    void aModuleOfQmlComesAlong_data();
    void aModuleOfQmlComesAlong();
    void aPluginThatHasToBeBuiltIsNamed_data();
    void aPluginThatHasToBeBuiltIsNamed();

    void manySavesLeaveNothingBehind();

    void nothingListensBeforeACode();
    void theBoardSaysHowLongItIsTried();
    void somebodyJoinsADojo_data();
    void somebodyJoinsADojo();
    void oneInAHeadsetAndOneAtAWindow();
    void whoComesInAHeadsetPointsAtNothing();
    void theHostsNotesAndNotTheirOwn();

private:
    QString write(const QString& version, const QString& qml, const QString& name = "Sandbox.qml");
    QStringList calls() const
    {
        return m_stage->property("calls").value<QJSValue>().toVariant().toStringList();
    }
    std::unique_ptr<LiveSource> source() const
    {
        auto* carrier = new HttpCarrier(m_mac->url());
        auto live = std::make_unique<LiveSource>(carrier, kWord, copy());
        carrier->setParent(live.get());
        return live;
    }
    QString copy() const { return m_dir->filePath("copy"); }

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<Mac> m_mac;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QObject> m_stage;
};

void TestXrLive::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    m_mac = std::make_unique<Mac>();
    m_mac->files = {{"room/Sandbox.qml", QByteArray(kSandbox).replace("%1", "first")},
                    {"kits/Wall.qml", "import QtQuick\nItem {}\n"}};
    m_engine = std::make_unique<QQmlEngine>();
    QQmlComponent component(m_engine.get());
    component.setData(kStage, QUrl());
    m_stage.reset(component.create());
    QVERIFY(m_stage);
}

void TestXrLive::cleanup()
{
    // In no test, whoever answered
    const bool said = m_mac->heard.contains(kWord);
    m_stage.reset();
    m_engine.reset();
    m_mac.reset();
    QVERIFY2(!said, "the word itself was sent");
}

QString TestXrLive::write(const QString& version, const QString& qml, const QString& name)
{
    const QString folder = m_dir->filePath(version);
    QDir().mkpath(folder);
    QFile file(folder + '/' + name);
    if (!file.open(QIODevice::WriteOnly))
        qFatal("cannot write %s", qPrintable(file.fileName()));
    file.write(qml.toUtf8());
    return folder;
}

// ------------------------------------------------------------ what is refused

void TestXrLive::onlyThisDevice_data()
{
    QTest::addColumn<QString>("url");
    QTest::addColumn<bool>("allowed");
    QTest::newRow("adb's port") << "http://127.0.0.1:4711" << true;
    QTest::newRow("the network") << "http://192.168.1.20:4711" << false;
    QTest::newRow("a name") << "http://localhost:4711" << false;
    QTest::newRow("a name that begins so") << "http://127.0.0.1.example.org:4711" << false;
    QTest::newRow("a user that looks so") << "http://127.0.0.1:80@example.org:4711" << false;
    QTest::newRow("no port") << "http://127.0.0.1" << false;
    QTest::newRow("a file") << "file:///sdcard/Sandbox.qml" << false;
    QTest::newRow("nothing") << "" << false;
}

void TestXrLive::onlyThisDevice()
{
    QFETCH(QString, url);
    QFETCH(bool, allowed);
    QCOMPARE(HttpCarrier::isAllowed(QUrl(url)), allowed);
}

void TestXrLive::namesStayInTheFolder_data()
{
    QTest::addColumn<bool>("safe");
    QTest::newRow("room/Sandbox.qml") << true;
    QTest::newRow("room/..hidden/a b.qml") << true;
    QTest::newRow("../Sandbox.qml") << false;
    QTest::newRow("room/../../x") << false;
    QTest::newRow("room/..") << false;
    QTest::newRow("/etc/hosts") << false;
    QTest::newRow("room//x") << false;
    QTest::newRow("./x") << false;
    QTest::newRow("C:/x") << false;
    QTest::newRow("..\\x") << false;
    QTest::newRow("") << false;
}

void TestXrLive::namesStayInTheFolder()
{
    QFETCH(bool, safe);
    QCOMPARE(LiveSource::isSafePath(QString::fromUtf8(QTest::currentDataTag())), safe);
}

void TestXrLive::bothSidesMakeTheSameProof()
{
    // The same example is in tools/quest-run/tests/run_live_server_tests.py
    QCOMPARE(LiveSource::proof("the-word", {"question", "nonce", "turn", "/state?known="}),
             QByteArray("a2d741a99ddd14964c7a2ca92c52a8c04aff3fa23fe08e74c4ca7c3871f94a67"));
}

void TestXrLive::onlyTheServerWithTheWordCounts_data()
{
    QTest::addColumn<QString>("from");
    QTest::addColumn<int>("who");
    for (const char* from : {"/turn", "/state", "/file"}) {
        QTest::addRow("no proof, from %s", from) << from << int(Mac::NoProof);
        QTest::addRow("another word, from %s", from) << from << int(Mac::AnotherWord);
        QTest::addRow("an old answer, from %s", from) << from << int(Mac::AnOldAnswer);
    }
}

void TestXrLive::onlyTheServerWithTheWordCounts()
{
    QFETCH(QString, from);
    QFETCH(int, who);
    m_mac->strangerFrom = from;
    m_mac->stranger = decltype(m_mac->stranger)(who);
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    live->start();
    QVERIFY(!ready.wait(500));
    QVERIFY(!m_mac->asked.filter(from).isEmpty());
    QCOMPARE(QDir(copy()).entryList({"version-*"}, QDir::Dirs), QStringList());
    QCOMPARE(QDir(copy() + "/files").entryList(QDir::Files), QStringList());
    if (from == "/turn") {
        // Nothing is asked of a stranger that would be of use elsewhere
        QCOMPARE(m_mac->asked.filter("/turn"), m_mac->asked);
        QVERIFY(!live->connected());
    }
    m_mac->strangerFrom.clear();
    QVERIFY(ready.wait(5000));
}

void TestXrLive::anotherTurnIsAskedFor()
{
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    live->start();
    QVERIFY(ready.wait(5000));
    QTRY_VERIFY(m_mac->asked.filter("/state").size() == 2);
    m_mac->renew();
    m_mac->files["room/Sandbox.qml"] = "import QtQuick\nItem { width: 3 }\n";
    QVERIFY(ready.wait(5000));
    // Qt may send the broken question again by itself, with the turn it had.
    // That one is refused, and the next has the new one.
    QVERIFY2(m_mac->refused <= 1, qPrintable(QString::number(m_mac->refused)));
    QCOMPARE(m_mac->asked.filter("/turn").size(), 2);
}

// ------------------------------------------------------------------- the copy

void TestXrLive::aVersionArrivesWhole()
{
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    live->start();
    QVERIFY(ready.wait(5000));
    const QString folder = ready[0][0].toString();
    QCOMPARE(ready[0][1].toString(), folder + "/room/Sandbox.qml");
    for (auto it = m_mac->files.cbegin(); it != m_mac->files.cend(); ++it) {
        QFile file(folder + '/' + it.key());
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(it.key()));
        QCOMPARE(file.readAll(), it.value());
    }
    QVERIFY(live->connected());
}

void TestXrLive::onlyWhatIsNewIsFetched()
{
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    live->start();
    QVERIFY(ready.wait(5000));
    m_mac->asked.clear();
    m_mac->files["room/Sandbox.qml"] = "import QtQuick\nItem { width: 1 }\n";
    m_mac->tell();
    QVERIFY(ready.wait(5000));
    QCOMPARE(m_mac->asked.filter("/file/"),
             QStringList("/file/" + sha256(m_mac->files["room/Sandbox.qml"])));
    // Another folder, so that Qt compiles it anew
    QVERIFY(ready[0][0] != ready[1][0]);
}

void TestXrLive::anEscapingNameWritesNothing()
{
    m_mac->files["../../escaped.qml"] = "x";
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    QTest::ignoreMessage(QtWarningMsg, "live: refused a file named ../../escaped.qml");
    live->start();
    QVERIFY(!ready.wait(800));
    QCOMPARE(m_mac->asked.filter("/file/"), QStringList());
    QVERIFY(!QFile::exists(m_dir->filePath("escaped.qml")));
}

void TestXrLive::contentThatIsAnotherIsNotTaken()
{
    m_mac->lies = true;
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    live->start();
    QVERIFY(!ready.wait(800));
    QCOMPARE(QDir(copy() + "/files").entryList(QDir::Files), QStringList());
    m_mac->lies = false;
    QVERIFY(ready.wait(5000));
}

void TestXrLive::aBreakHalfwayIsNoVersion()
{
    m_mac->breakAfter = 1;
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    live->start();
    QTRY_VERIFY(m_mac->asked.filter("/file/").size() >= 2);
    QCOMPARE(ready.size(), 0);
    m_mac->breakAfter = -1;
    QVERIFY(ready.wait(5000));
    QVERIFY(QFile::exists(ready[0][0].toString() + "/kits/Wall.qml"));
}

void TestXrLive::theMacGoesAndComesBack()
{
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    live->start();
    QVERIFY(ready.wait(5000));
    // A warning says it, once
    int warnings = 0;
    static int* counter = nullptr;
    counter = &warnings;
    auto* before = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& text) {
        if (text.contains("does not answer")) ++*counter;
    });
    m_mac->silent = true;
    m_mac->install = true;      // wakes the one that waits
    m_mac->tell();
    QTRY_VERIFY_WITH_TIMEOUT(!live->connected(), 5000);
    QTest::qWait(1500);
    qInstallMessageHandler(before);
    QCOMPARE(warnings, 1);

    m_mac->silent = false;
    QTRY_VERIFY_WITH_TIMEOUT(live->connected(), 5000);
    QTest::qWait(200);
    QCOMPARE(ready.size(), 1);      // the same version is not loaded again
    m_mac->files["room/Sandbox.qml"] = "import QtQuick\nItem { width: 2 }\n";
    m_mac->tell();
    QVERIFY(ready.wait(5000));
}

void TestXrLive::aNewInstallIsNoNewVersion()
{
    auto live = source();
    QSignalSpy ready(live.get(), &LiveSource::ready);
    QSignalSpy install(live.get(), &LiveSource::needsInstallChanged);
    live->start();
    QVERIFY(ready.wait(5000));
    QTRY_VERIFY(m_mac->asked.filter("/state").size() == 2);
    m_mac->install = true;
    m_mac->tell();
    QVERIFY(install.wait(5000));
    QVERIFY(live->needsInstall());
    QCOMPARE(ready.size(), 1);
}

void TestXrLive::whatAnEarlierRunLeftGoes()
{
    QDir().mkpath(copy() + "/version-7/room");
    QFile old(copy() + "/version-7/room/Private.qml");
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.close();
    auto live = source();
    QVERIFY(!QFile::exists(old.fileName()));
}

// ------------------------------------------------------------------ the scene

void TestXrLive::aSaveKeepsThePersonThere()
{
    LiveScene scene(m_stage.get());
    QSignalSpy shown(&scene, &LiveScene::shown);
    const QString one = write("1", QString(kSandbox).arg("first"));
    scene.load(one, one + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    const QString two = write("2", QString(kSandbox).arg("second"));
    scene.load(two, two + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    QCOMPARE(calls(), QStringList({"let go", "start first", "let go", "stay second"}));
    QCOMPARE(shown[1][0].toString(), two);
    // Never in a window: a view that was drawn once cannot be handed over
    QVERIFY(!scene.root()->window());
}

// Every version lies in a folder of its own, so the folder cannot tell (#735)
void TestXrLive::notesAreKeptUnderTheNameOfTheSandbox()
{
    m_mac->files["room/Sandbox.qml"] = QString(kSandbox).arg("first").toUtf8();
    auto live = source();
    LiveScene scene(m_stage.get());
    QStringList folders;
    connect(live.get(), &LiveSource::ready, &scene, [&](const QString& folder, const QString& entry) {
        folders << folder;
        scene.setName(live->scene());
        scene.load(folder, entry);
    });
    QSignalSpy shown(&scene, &LiveScene::shown);
    const auto name = [this] {
        return m_stage->property("notes").value<QObject*>()->property("scene").toString();
    };
    live->start();
    QVERIFY(shown.wait(5000));
    QCOMPARE(name(), "room-Sandbox-1a2b3c4d");
    m_mac->files["room/Sandbox.qml"] = QString(kSandbox).arg("second").toUtf8();
    m_mac->tell();
    QVERIFY(shown.wait(5000));
    QCOMPARE(name(), "room-Sandbox-1a2b3c4d");
    QVERIFY(folders.size() == 2 && folders[0] != folders[1]);
}

void TestXrLive::aVersionThatDoesNotLoadTouchesNothing()
{
    LiveScene scene(m_stage.get());
    QSignalSpy shown(&scene, &LiveScene::shown), failed(&scene, &LiveScene::failed);
    const QString one = write("1", QString(kSandbox).arg("first"));
    scene.load(one, one + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    auto* root = scene.root();
    const QString two = write("2", "import QtQuick\nItem {\n  nonsense: 1\n}\n");
    scene.load(two, two + "/Sandbox.qml");
    QVERIFY(failed.wait(5000));
    // File and line, without the folder on the device
    QVERIFY2(failed[0][0].toString().startsWith("Sandbox.qml:3"), qPrintable(failed[0][0].toString()));
    QCOMPARE(scene.root(), root);
    QCOMPARE(calls(), QStringList({"let go", "start first"}));
    const QString three = write("3", QString(kSandbox).arg("third"));
    scene.load(three, three + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    QCOMPARE(calls().last(), "stay third");
}

void TestXrLive::aSandboxWithoutAViewTouchesNothing()
{
    LiveScene scene(m_stage.get());
    QSignalSpy failed(&scene, &LiveScene::failed);
    const QString one = write("1", "import QtQuick\nItem {}\n");
    scene.load(one, one + "/Sandbox.qml");
    QVERIFY(failed.wait(5000));
    QVERIFY(failed[0][0].toString().contains("no View3D"));
    QCOMPARE(calls(), QStringList());
}

void TestXrLive::theNewestOfTwoWins()
{
    LiveScene scene(m_stage.get());
    QSignalSpy shown(&scene, &LiveScene::shown);
    const QString one = write("1", QString(kSandbox).arg("first"));
    const QString two = write("2", QString(kSandbox).arg("second"));
    scene.load(one, one + "/Sandbox.qml");
    scene.load(two, two + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    QTest::qWait(200);
    QCOMPARE(shown.size(), 1);
    QCOMPARE(calls(), QStringList({"let go", "start second"}));
}

void TestXrLive::declaredStateComesBack()
{
    const QString qml = R"(import QtQuick
import QtQuick3D
import Clayground.Common
Item {
    property int points: 0
    property int version: %1
    View3D { objectName: "v%1" }
    SceneState { name: "game"; save: () => ({ points: points }); load: (s) => { points = s.points; } }
}
)";
    LiveScene scene(m_stage.get());
    QSignalSpy shown(&scene, &LiveScene::shown);
    const QString one = write("1", qml.arg(1));
    scene.load(one, one + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    scene.root()->setProperty("points", 42);
    const QString two = write("2", qml.arg(2));
    scene.load(two, two + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    QCOMPARE(scene.root()->property("version").toInt(), 2);
    QTRY_COMPARE(scene.root()->property("points").toInt(), 42);
}

void TestXrLive::resourcesAreFoundAsInTheDojo()
{
    LiveScene scene(m_stage.get());
    QSignalSpy shown(&scene, &LiveScene::shown);
    const QString one = write("1", R"(import QtQuick
import QtQuick3D
import Clayground.Common
Item { property string map: Clayground.resource("map.svg"); View3D {} }
)");
    scene.load(one, one + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    QCOMPARE(scene.root()->property("map").toString(), one + "/map.svg");
}

// In a headset as well a model comes ready to draw, and not the CAD file (#856)
void TestXrLive::aCadFileShowsThatIsNotHere()
{
    write("theirs", "0\nSECTION\n2\nENTITIES\n0\nLINE\n8\n0\n11\n5\n0\nENDSEC\n0\nEOF\n", "plan.dxf");
    write("theirs", "0\nSECTION\n2\nENTITIES\n0\nLINE\n8\n0\n11\n5\n0\nENDSEC\n0\nEOF\n", "large.dxf");
    CadStore host;
    host.keepFor(m_dir->filePath("theirs"));
    const auto all = host.kept({m_dir->filePath("theirs/plan.dxf"), m_dir->filePath("theirs/large.dxf")});
    QCOMPARE(all.size(), 2);
    const QString one = write("1", R"(import QtQuick
import QtQuick3D
import Clayground.Cad
Item {
    readonly property int lines: plan.polylineCount
    readonly property string why: large.errorString
    CadFile { id: plan; source: "plan.dxf" }
    CadFile { id: large; source: "large.dxf" }
    View3D {}
}
)");
    QVERIFY(QDir(one).mkpath(CadStore::FOLDER));
    for (const auto& kept : all) {
        QVERIFY(QFile::exists(kept.file));
        const QString to = one + '/' + kept.names.first();
        if (kept.label == "plan.dxf") {
            QVERIFY(QFile::copy(kept.file, to + ".claycad"));
        } else {
            QFile file(to + ".why");
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(CadStore::whyFile(kept.label, "it is too large"));
        }
    }
    LiveScene scene(m_stage.get());
    QSignalSpy shown(&scene, &LiveScene::shown);
    scene.load(one, one + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
    QCOMPARE(scene.root()->property("lines").toInt(), 1);
    QCOMPARE(scene.root()->property("why").toString(), QString("large.dxf is not in this session: it is too large"));
    QCOMPARE(scene.missing(), QStringList("large.dxf is not in this session: it is too large"));
}

void TestXrLive::aModuleOfQmlComesAlong_data()
{
    QTest::addColumn<QString>("import");
    QTest::newRow("by its folder") << "\"MyKit\"";
    QTest::newRow("by its name") << "MyKit";
}

void TestXrLive::aModuleOfQmlComesAlong()
{
    QFETCH(QString, import);
    LiveScene scene(m_stage.get());
    QSignalSpy shown(&scene, &LiveScene::shown);
    const QString one = write("1", "import QtQuick\nimport QtQuick3D\nimport " + import
                                       + "\nItem { Wheel {} View3D {} }\n");
    write("1/MyKit", "module MyKit\nWheel 1.0 Wheel.qml\n", "qmldir");
    write("1/MyKit", "import QtQuick\nItem {}\n", "Wheel.qml");
    scene.load(one, one + "/Sandbox.qml");
    QVERIFY(shown.wait(5000));
}

void TestXrLive::aPluginThatHasToBeBuiltIsNamed_data()
{
    QTest::addColumn<QString>("import");
    QTest::addColumn<QString>("says");
    QTest::newRow("from elsewhere") << "MyPhysics" << "MyPhysics is not in this app";
    QTest::newRow("in the sandbox's folder") << "MyBuilt" << "MyBuilt is not in this app";
    QTest::newRow("in the folder, by path") << "\"MyBuilt\"" << "MyBuilt is not in this app";
    QTest::newRow("a Qt module") << "QtNoSuchThing" << "not one of the Qt modules in this app";
}

void TestXrLive::aPluginThatHasToBeBuiltIsNamed()
{
    QFETCH(QString, import);
    QFETCH(QString, says);
    LiveScene scene(m_stage.get());
    QSignalSpy failed(&scene, &LiveScene::failed);
    const QString one = write("1", "import QtQuick\nimport QtQuick3D\nimport " + import
                                       + "\nItem { Wheel {} View3D {} }\n");
    write("1/MyBuilt", "module MyBuilt\nplugin mybuilt\nclassname MyBuiltPlugin\n", "qmldir");
    scene.load(one, one + "/Sandbox.qml");
    QVERIFY(failed.wait(5000));
    const QString why = failed[0][0].toString();
    QVERIFY2(why.startsWith("Sandbox.qml:3") && why.contains(says), qPrintable(why));
    QCOMPARE(why.contains("has to be built"), !import.startsWith("Qt"));
    // The Mac has this one, the Quest does not
    QVERIFY(LiveScene::whyMissing("module \"Clayground.Ai\" is not installed")
                .contains("not part of Clayground's builds for the Quest"));
    QCOMPARE(LiveScene::whyMissing("Sandbox.qml:3: Wheel is not a type"), QString());
}

// ----------------------------------------------------------------------- both

void TestXrLive::manySavesLeaveNothingBehind()
{
    auto live = source();
    LiveScene scene(m_stage.get());
    connect(live.get(), &LiveSource::ready, &scene, &LiveScene::load);
    connect(&scene, &LiveScene::shown, live.get(), &LiveSource::keepOnly);
    QSignalSpy shown(&scene, &LiveScene::shown);
    live->start();
    QVERIFY(shown.wait(5000));

    int gone = 0;
    for (int i = 1; i <= 50; ++i) {
        connect(scene.root(), &QObject::destroyed, this, [&gone] { ++gone; });
        m_mac->files["room/Sandbox.qml"] = QByteArray(kSandbox).replace("%1", "save " + QByteArray::number(i));
        m_mac->tell();
        QTRY_COMPARE_WITH_TIMEOUT(shown.size(), i + 1, 5000);
    }
    QCOMPARE(gone, 50);
    QCOMPARE(calls().last(), "stay save 50");
    QCOMPARE(QDir(copy()).entryList({"version-*"}, QDir::Dirs).size(), 1);
    int files = 0;
    for (QDirIterator it(copy(), QDir::Files, QDirIterator::Subdirectories); it.hasNext(); it.next())
        ++files;
    QCOMPARE(files, 4);     // two of the sandbox, each stored and in the version
}

// ---------------------------------------------------------------------------
// A session (#743)
// ---------------------------------------------------------------------------

namespace {
// The sockets of this process that somebody else could reach or hear
QString sockets()
{
    QProcess lsof;
    lsof.start("lsof", {"-nP", "-a", "-i", "-p", QString::number(QCoreApplication::applicationPid())});
    if (!lsof.waitForStarted() || !lsof.waitForFinished(20000))
        return QStringLiteral("no lsof");
    return QString::fromUtf8(lsof.readAllStandardOutput());
}
} // namespace

void TestXrLive::nothingListensBeforeACode()
{
#ifndef Q_OS_MACOS
    QSKIP("looks for sockets with lsof");
#endif
    m_mac->close();         // listens itself
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    LiveScene scene(m_stage.get());
    Joining joining(m_stage.get(), m_engine.get(), &scene, copy());
    // What comes is somebody else's, and is not written as a CAD file (#857)
    QVERIFY(qApp->property("clayCadWriteRefused").toString().contains("somebody else's"));
    QCOMPARE(m_stage->property("page").toString(), QString("code"));
    QCOMPARE(m_stage->property("build").toString(), "Clayground " + Session::build());
    QTest::qWait(500);
    QVERIFY(!joining.guest().isOpen());
    QCOMPARE(sockets(), QString());

    // Not for half a code either
    QMetaObject::invokeMethod(m_stage.get(), "codeEntered", Q_ARG(QString, "4829"));
    QCOMPARE(sockets(), QString());
    QVERIFY(m_stage->property("pageNotice").toString().contains("twelve"));

    QMetaObject::invokeMethod(m_stage.get(), "codeEntered", Q_ARG(QString, "482913706155"));
    QVERIFY(sockets().contains("UDP"));
    QCOMPARE(m_stage->property("page").toString(), QString("busy"));
    QMetaObject::invokeMethod(m_stage.get(), "leaveAsked");
    QTRY_COMPARE(sockets(), QString());
    QCOMPARE(m_stage->property("page").toString(), QString("code"));
}

void TestXrLive::theBoardSaysHowLongItIsTried()
{
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    LiveScene scene(m_stage.get());
    Joining joining(m_stage.get(), m_engine.get(), &scene, copy());
    const auto on = [this](const char* what) { return m_stage->property(what).toString(); };
    QVERIFY(on("pageText").startsWith("Type the code"));
    QMetaObject::invokeMethod(m_stage.get(), "codeEntered", Q_ARG(QString, "482913706155"));
    QCOMPARE(on("page"), QString("busy"));
    QCOMPARE(on("pageTitle"), QString("Looking for the session"));
    for (const char* second : {"0", "1", "2"})
        QTRY_COMPARE(on("pageText"), QStringLiteral("Looking on this Wi-Fi.\n%1 of at most 30 seconds").arg(second));
    QMetaObject::invokeMethod(m_stage.get(), "leaveAsked");
    QCOMPARE(on("page"), QString("code"));
    QCOMPARE(on("pageNotice"), QString());

    joining.guest().setTryMs(2000);
    QMetaObject::invokeMethod(m_stage.get(), "codeEntered", Q_ARG(QString, "482913706155"));
    QCOMPARE(on("page"), QString("busy"));
    QTRY_COMPARE(on("page"), QString("code"));
    const QString why = on("pageNotice");
    QVERIFY2(why.startsWith("No session was found on this Wi-Fi.") && why.endsWith("Tried for 2 seconds."), qPrintable(why));
    // In place of what to do there, or the two would not fit above the keys
    QCOMPARE(on("pageText"), QString());
    // The button hit just when it ended takes nothing away from it
    QMetaObject::invokeMethod(m_stage.get(), "leaveAsked");
    QCOMPARE(on("pageNotice"), why);
}

void TestXrLive::somebodyJoinsADojo_data()
{
    QTest::addColumn<QString>("find");
    QTest::newRow("on the Wi-Fi") << "";
#ifdef CLAY_MEETING_SERVER
    QTest::newRow("over the internet") << "042517";
#endif
}

void TestXrLive::somebodyJoinsADojo()
{
    QFETCH(QString, find);
#ifdef CLAY_MEETING_SERVER
    MeetingServer server;
    server.use();
#endif
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->path()}), 0);
    const QString folder = write("room", QString::fromLatin1(kSandbox).arg("first"));
    HostSession host("482913706155");
    if (!find.isEmpty())
        host.shareOverInternet(find);
    host.setName("Anna");
    host.share(folder + "/Sandbox.qml");
    QVERIFY(host.open(m_engine.get()));

    LiveScene scene(m_stage.get());
    Joining joining(m_stage.get(), m_engine.get(), &scene, copy());
    const auto page = [this] { return m_stage->property("page").toString(); };
    QMetaObject::invokeMethod(m_stage.get(), "codeEntered", Q_ARG(QString, find + "482913706155"));
    QTRY_COMPARE_WITH_TIMEOUT(page(), QString("ask"), 20000);
    QVERIFY(m_stage->property("pageText").toString().contains("Anna's session: room/Sandbox.qml"));
    QTest::qWait(500);
    QCOMPARE(calls(), QStringList());

    QMetaObject::invokeMethod(m_stage.get(), "agreed");
    QTRY_COMPARE_WITH_TIMEOUT(page(), QString("inside"), 20000);
    QCOMPARE(calls(), QStringList({"let go", "start first"}));
    QTRY_VERIFY(host.line().contains("Here: "));

    // A save, and nobody is moved
    write("room", QString::fromLatin1(kSandbox).arg("second"));
    host.share(folder + "/Sandbox.qml");
    QTRY_COMPARE_WITH_TIMEOUT(calls(), QStringList({"let go", "start first", "let go", "stay second"}), 10000);
    QCOMPARE(m_stage->property("message").toString(), QString());

    // One that loads there and not here: the scene stays, and it is said
    write("room", "import Nothing.Here\nItem {}\n");
    host.share(folder + "/Sandbox.qml");
    QTRY_VERIFY_WITH_TIMEOUT(m_stage->property("message").toString().contains("last scene that worked"), 10000);
    QCOMPARE(calls().size(), 4);

    QMetaObject::invokeMethod(m_stage.get(), "leaveAsked");
    QCOMPARE(page(), QString("code"));
    QVERIFY(!scene.root());
    QCOMPARE(calls().last(), QString("let go"));
    QTRY_VERIFY(!host.line().contains("Here: "));
    host.close();
#ifdef CLAY_MEETING_SERVER
    QCOMPARE(server.asked() > 0, !find.isEmpty());
    QVERIFY(!server.knows("482913706155"));
#endif
}

// The real stage, with a head that is made up, and a real window's camera: each
// is shown to the other where they are and as what they are
void TestXrLive::oneInAHeadsetAndOneAtAWindow()
{
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->path()}), 0);
    const QString folder = write("room", QString::fromLatin1(kSandbox).arg("first"));

    // Without a session Qt 6.10 crashes on a ray into the view
    QQmlComponent stageComponent(m_engine.get());
    stageComponent.setData("import Clayground.Xr\nXrStage { comfort.storeName: \"\"; askAtFirstStart: false; "
                           "locomotion.castRay: () => ({ hit: false }) }", QUrl());
    std::unique_ptr<QObject> stage(stageComponent.create());
    QVERIFY2(stage, qPrintable(stageComponent.errorString()));
    stage->setProperty("_tracking", true);
    auto* walker = stage->property("locomotion").value<QObject*>();
    walker->setProperty("headPosition", QVector3D(0, 160, 0));
    walker->property("origin").value<QObject*>()->setProperty("position", QVector3D(100, 0, 50));

    QQmlEngine windowEngine;
    QQmlComponent windowComponent(&windowEngine);
    windowComponent.setData("import QtQuick\nimport QtQuick3D\nItem { property alias view: view\n"
                            "View3D { id: view; camera: eye; PerspectiveCamera { id: eye; position: Qt.vector3d(7, 150, 400) } } }",
                            QUrl());
    std::unique_ptr<QObject> window(windowComponent.create());
    QVERIFY2(window, qPrintable(windowComponent.errorString()));

    // Whoever is made last goes first, before the stage and the window
    HostSession host("482913706155");
    host.share(folder + "/Sandbox.qml");
    QVERIFY(host.open(m_engine.get()));
    host.enterStage(stage.get());
    QQmlEngine guestEngine;
    GuestSession guest(copy());
    connect(&guest.source(), &LiveSource::ready, &guest, [&](const QString& version) { guest.shown(version); });
    QVERIFY(guest.enter(&guestEngine, "482913706155"));
    guest.enterView(window->property("view").value<QObject*>());
    QTRY_COMPARE_WITH_TIMEOUT(guest.phase(), GuestSession::Asking, 20000);
    // Nobody looks on before the answer
    QTest::qWait(300);
    QCOMPARE(host.peopleShown(), 0);
    guest.agree();

    const auto other = [](const Session& session) {
        auto* people = session.room()->property("people").value<QObject*>();
        QQmlListReference all(people, "children");
        return all.count() == 1 ? all.at(0) : nullptr;
    };
    const auto partOf = [](QObject* person, int index) { return QQmlListReference(person, "children").at(index); };
    QTRY_VERIFY_WITH_TIMEOUT(other(host) && other(guest), 10000);
    QCOMPARE(host.room()->property("people").value<QObject*>()->property("parent").value<QObject*>(), stage.get());

    QObject* atWindow = other(host);
    QVERIFY(atWindow->property("atWindow").toBool());
    QTRY_COMPARE(partOf(atWindow, 0)->property("position").value<QVector3D>(), QVector3D(7, 150, 400));
    QVERIFY(!partOf(atWindow, 1)->property("visible").toBool());
    QVERIFY(!partOf(atWindow, 2)->property("visible").toBool());

    QObject* inHeadset = other(guest);
    QVERIFY(!inHeadset->property("atWindow").toBool());
    QTRY_COMPARE(partOf(inHeadset, 0)->property("position").value<QVector3D>(), QVector3D(100, 160, 50));
    // They walk, and are seen to
    walker->property("origin").value<QObject*>()->setProperty("position", QVector3D(130, 0, 50));
    QTRY_COMPARE(partOf(inHeadset, 0)->property("position").value<QVector3D>(), QVector3D(130, 160, 50));

    guest.leave();
    QTRY_COMPARE(host.peopleShown(), 0);
    host.close();
}

// A laser pointer that was on before is off for a guest once they are in, and
// after the host was lost (#746): others see it only once it was switched on in
// the session
void TestXrLive::whoComesInAHeadsetPointsAtNothing()
{
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->path()}), 0);
    const QString folder = write("room", QString::fromLatin1(kSandbox).arg("first"));
    QQmlComponent stageComponent(m_engine.get());
    stageComponent.setData("import Clayground.Xr\nXrStage { comfort.storeName: \"\"; askAtFirstStart: false; "
                           "locomotion.castRay: () => ({ hit: false }) }", QUrl());
    std::unique_ptr<QObject> stage(stageComponent.create());
    QVERIFY2(stage, qPrintable(stageComponent.errorString()));
    auto* laser = stage->property("laser").value<QObject*>();
    QVERIFY(laser);

    HostSession host("482913706155");
    host.share(folder + "/Sandbox.qml");
    QVERIFY(host.open(m_engine.get()));
    GuestSession guest(copy());
    connect(&guest.source(), &LiveSource::ready, &guest, [&](const QString& version) { guest.shown(version); });
    laser->setProperty("on", true);
    QVERIFY(guest.enter(m_engine.get(), "482913706155"));
    guest.enterStage(stage.get());
    QTRY_COMPARE_WITH_TIMEOUT(guest.phase(), GuestSession::Asking, 20000);
    // Nobody sees it yet, and it is still theirs to use
    QVERIFY(laser->property("on").toBool());
    guest.agree();
    QTRY_COMPARE_WITH_TIMEOUT(guest.phase(), GuestSession::Inside, 20000);
    QVERIFY(!laser->property("on").toBool());

    // Switched on there it stays on, also over a save
    laser->setProperty("on", true);
    write("room", QString::fromLatin1(kSandbox).arg("second"));
    const QString before = guest.source().state().value("version").toString();
    host.share(folder + "/Sandbox.qml");
    QTRY_VERIFY_WITH_TIMEOUT(guest.source().state().value("version").toString() != before
                                 && guest.phase() == GuestSession::Inside, 10000);
    QTest::qWait(200);
    QVERIFY(laser->property("on").toBool());

    host.close();
    QTRY_COMPARE_WITH_TIMEOUT(guest.phase(), GuestSession::Searching, 10000);
    QVERIFY(!laser->property("on").toBool());
    guest.leave();
}

// A guest in a headset who has notes of their own, even for a scene of that name:
// they see the host's, and theirs are neither sent nor touched (#747)
void TestXrLive::theHostsNotesAndNotTheirOwn()
{
    const QByteArray store = qgetenv("CLAY_STORAGE_DIR");
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".store").toUtf8());
    const auto restore = qScopeGuard([&] {
        if (store.isNull())
            qunsetenv("CLAY_STORAGE_DIR");
        else
            qputenv("CLAY_STORAGE_DIR", store);
    });
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->path()}), 0);
    const QString folder = write("room", QString::fromLatin1(kSandbox).arg("first"));
    QQmlComponent stageComponent(m_engine.get());
    // With what the app's own stage has for joining
    stageComponent.setData("import Clayground.Xr\nXrStage { comfort.storeName: \"\"; askAtFirstStart: false; "
                           "locomotion.castRay: () => ({ hit: false })\n"
                           "property string page; property string pageTitle; property string pageText\n"
                           "property string pageNotice; property string message; property string build\n"
                           "signal codeEntered(string code); signal agreed(); signal leaveAsked() }", QUrl());
    std::unique_ptr<QObject> stage(stageComponent.create());
    QVERIFY2(stage, qPrintable(stageComponent.errorString()));
    auto* notes = stage->property("notes").value<QObject*>();
    const auto texts = [](QObject* of) {
        QVariant list = of->property("_list");
        if (list.metaType() == QMetaType::fromType<QJSValue>())
            list = list.value<QJSValue>().toVariant();
        QStringList out;
        const auto all = list.toList();
        for (const QVariant& one : all)
            out << one.toMap()["text"].toString();
        return out;
    };
    const auto leave = [](QObject* in, const char* text) {
        QVariant id;
        QMetaObject::invokeMethod(in, "add", Q_RETURN_ARG(QVariant, id), Q_ARG(QVariant, QVector3D(1, 2, 3)),
                                  Q_ARG(QVariant, QString::fromLatin1(text)), Q_ARG(QVariant, QVector3D(0, 1, 0)),
                                  Q_ARG(QVariant, QString()));
    };

    HostSession host("482913706155");
    host.setName("Anna");
    host.share(folder + "/Sandbox.qml");
    QVERIFY(host.open(m_engine.get()));
    // Their own, and what the host hears of anybody
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".guest").toUtf8());
    notes->setProperty("scene", host.scene());
    leave(notes, "private");
    const QString file = notes->property("file").toString();
    QVERIFY(file.startsWith(m_dir->filePath(".guest")));
    const auto content = [&] {
        QFile in(file);
        return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
    };
    const QByteArray before = content();
    QVERIFY(before.contains("private"));
    notes->setProperty("scene", QString());
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".store").toUtf8());
    leave(host.notes(), "of the host");
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".guest").toUtf8());

    LiveScene scene(stage.get());
    Joining joining(stage.get(), m_engine.get(), &scene, copy());
    QMetaObject::invokeMethod(stage.get(), "codeEntered", Q_ARG(QString, "482913706155"));
    QTRY_COMPARE_WITH_TIMEOUT(joining.guest().phase(), GuestSession::Asking, 20000);
    QCOMPARE(texts(notes), QStringList());
    QMetaObject::invokeMethod(stage.get(), "agreed");
    QTRY_COMPARE_WITH_TIMEOUT(texts(notes), QStringList{"of the host"}, 20000);
    QCOMPARE(notes->property("scene").toString(), host.scene());
    QCOMPARE(notes->property("file").toString(), QString());
    QVERIFY2(!notes->property("active").toBool() && notes->property("_drawn").toBool(), "seen without the mode");

    notes->setProperty("on", true);
    leave(notes, "of the guest");
    QTRY_COMPARE(texts(host.notes()), (QStringList{"of the host", "of the guest"}));
    QTRY_COMPARE(texts(notes), texts(host.notes()));
    // A save, for somebody with a page open
    QMetaObject::invokeMethod(notes, "_begin", Q_ARG(QVariant, QVector3D(4, 5, 6)), Q_ARG(QVariant, QVector3D(0, 1, 0)),
                              Q_ARG(QVariant, QString()));
    notes->setProperty("_draftText", "half a");
    write("room", QString::fromLatin1(kSandbox).arg("second"));
    const QString version = joining.guest().source().state().value("version").toString();
    host.share(folder + "/Sandbox.qml");
    QTRY_VERIFY_WITH_TIMEOUT(joining.guest().source().state().value("version").toString() != version, 10000);
    QTest::qWait(500);
    QVERIFY(notes->property("writing").toBool());
    QCOMPARE(notes->property("_draftText").toString(), QString("half a"));
    QCOMPARE(texts(notes).size(), 2);

    QMetaObject::invokeMethod(stage.get(), "leaveAsked");
    QCOMPARE(texts(notes), QStringList());
    QVERIFY(!notes->property("on").toBool() && !notes->property("writing").toBool());
    QCOMPARE(content(), before);
    QCOMPARE(QDir(QFileInfo(file).path()).entryList(QDir::Files).size(), 1);
    QCOMPARE(texts(host.notes()), (QStringList{"of the host", "of the guest"}));
    host.close();
}

QTEST_MAIN(TestXrLive)
#include "tst_xrlive.moc"
