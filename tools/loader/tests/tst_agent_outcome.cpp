// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What the agent's service is told after a change (#799): the loader's own window
// with a sandbox that is really loaded again, a service that follows a script, and
// Qt's messages on the way they take in the Dojo.

#include "agentmode.h"
#include "agentoutcome.h"
#include "clayinspector.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"
#include "mainwindow.h"
#include "scriptedservices.h"

#include <agentshare.h>

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>
#include <memory>

namespace {
QtMessageHandler s_before = nullptr;
void toTheInspector(QtMsgType type, const QMessageLogContext& context, const QString& text)
{
    s_before(type, context, text);
    ClayInspector::take(type, context, HotReloadContainer::withoutReloadMarker(text));
}

// The room's folder has a space and an umlaut in its name, as somebody's may
const char* kRoom = "my r\u00f6om";

QList<QJsonObject> mistakesOf(const QJsonObject& outcome)
{
    QList<QJsonObject> out;
    const auto all = outcome["mistakes"].toArray();
    for (const auto& one : all)
        out << one.toObject();
    return out;
}

int rateOf(const QJsonObject& outcome, const char* where)
{
    return outcome["rate"].toObject()[QLatin1String(where)].toInt();
}
} // namespace

class TestAgentOutcome : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { s_before = qInstallMessageHandler(toTheInspector); }
    void cleanupTestCase() { qInstallMessageHandler(s_before); }
    void init();
    void cleanup();

    void aMessageIsRead_data();
    void aMessageIsRead();
    void whoseMessageItIs_data();
    void whoseMessageItIs();
    void whatIsOld();

    void loadedOrNot();
    void whatShowsWhileItRuns();
    void whatWasThereBefore();
    void theSceneBeforeIsNotHeard();
    void rightAfterItIsLoaded_data();
    void rightAfterItIsLoaded();
    void whatShowsLater();
    void aSceneThatIsNeverQuiet();
    void aFolderWithASpace();
    void whatQtSaysWhileItReads();
    void whatQtSaysOfOneThatDoesNotLoad();
    void whatQtSaysOfTheSceneBefore();
    void whatQtSaysOfAPartThatComesLater_data();
    void whatQtSaysOfAPartThatComesLater();
    void severalChangesHaveOneOutcome();
    void aNewFileHidesNothing_data();
    void aNewFileHidesNothing();
    void saidWhenItIsLoadedAlready();
    void aSaveOfTheirOwn();
    void anotherSandbox();
    void aServiceThatKnowsNothingOfIt();
    void howManyPictures();
    void howManyPicturesInAHeadset();
    void onlyTheHostsHeadsetIsAsked();
    void theEmptyRoom_data();
    void theEmptyRoom();

private:
    void start(const QByteArray& sandbox);
    void write(const QString& name, const QByteArray& content)
    {
        const QString path = m_dir->filePath(QString::fromUtf8(kRoom)) + u'/' + name;
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size())
            qFatal("cannot write %s", qPrintable(path));
    }
    // As the service does it
    void change(const QString& name, const QByteArray& content)
    {
        write(name, content);
        m_agent->changed(name);
    }
    QList<QJsonObject> outcomes() const { return m_agent->heardOf("outcome"); }
    // The next one; empty when none comes
    QJsonObject next(int ms = 10000)
    {
        const auto had = m_had++;
        return QTest::qWaitFor([&] { return outcomes().size() > had; }, ms) ? outcomes()[had] : QJsonObject();
    }
    static QByteArray scene(const QByteArray& body)
    {
        return "import QtQuick\nItem {\n    id: root\n    property bool go: false\n" + body + "\n}\n";
    }
    QObject* root() { return m_window->findChild<HotReloadContainer*>()->rootObject(); }

    qsizetype m_had = 0;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<ScriptedAgent> m_agent;
    std::unique_ptr<ScriptedSpeech> m_speech;
    std::unique_ptr<ClayLiveLoader> m_loader;
    std::unique_ptr<MainWindow> m_window;
};

void TestAgentOutcome::init()
{
    m_had = 0;
    m_dir = std::make_unique<QTemporaryDir>();
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath("store").toUtf8());
    m_agent = std::make_unique<ScriptedAgent>();
    m_agent->hearsOutcomes = true;
    m_speech = std::make_unique<ScriptedSpeech>();
}

void TestAgentOutcome::cleanup()
{
    m_window.reset();
    m_loader.reset();
    m_agent.reset();
    m_speech.reset();
}

void TestAgentOutcome::start(const QByteArray& sandbox)
{
    QVERIFY(m_agent->listen());
    QVERIFY(m_speech->listen());
    if (!sandbox.isEmpty())
        write("Sandbox.qml", sandbox);
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->addSandboxes({m_dir->filePath(QString::fromUtf8(kRoom)) + "/Sandbox.qml"});
    m_loader->setSbxIndex(0);
    QString error;
    m_loader->setAgent(AgentSettings::read(settingsFile(*m_dir, m_agent->port(), m_speech->port()), &error));
    QCOMPARE(error, "");
    m_window = std::make_unique<MainWindow>(m_loader.get());
    m_window->resize(500, 400);
    m_window->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
    QTRY_VERIFY(m_window->findChild<QLabel*>("agentLine")->text().startsWith("Hold "));
    m_window->agent()->askAbout(toneWav(400), {});
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
}

#define COMPARE_MISTAKE(mistake, theFile, theLine, theText) \
    QVERIFY2(mistake["text"].toString().contains(theText), qPrintable(mistake["text"].toString())); \
    QCOMPARE(mistake["file"].toString(), theFile); \
    QCOMPARE(mistake["line"].toInt(), theLine)

// ---------------------------------------------------------------------------

void TestAgentOutcome::aMessageIsRead_data()
{
    QTest::addColumn<QString>("said");
    QTest::addColumn<QString>("file");
    QTest::addColumn<int>("line");
    QTest::addColumn<QString>("text");
    QTest::newRow("while it runs") << "file:///home/ada/room/parts/Ball.qml:14: TypeError: x is null" << "parts/Ball.qml" << 14 << "TypeError: x is null";
    QTest::newRow("with a column") << "file:///home/ada/room/parts.js:9:5: Expected token `,'" << "parts.js" << 9 << "Expected token `,'";
    QTest::newRow("a part of the empty room") << "empty-room: Ball is left out - Ball.qml:7 Expected token `}'" << "Ball.qml" << 7
                                              << "empty-room: Ball is left out - Ball.qml:7 Expected token `}'";
    QTest::newRow("one needs another") << "empty-room: A is left out - A.qml:3 Type B unavailable \nB.qml:12 Expected token" << "B.qml" << 12
                                       << "empty-room: A is left out - A.qml:3 Type B unavailable \nB.qml:12 Expected token";
    QTest::newRow("a space in its path") << "file:///home/ada/room/my parts/Ball.qml:3: ReferenceError: no" << "my parts/Ball.qml" << 3 << "ReferenceError: no";
    QTest::newRow("a space, within a text") << "no wheel: file:///home/ada/room/my parts/Ball.qml:3 no such type" << "my parts/Ball.qml" << 3
                                            << "no wheel: my parts/Ball.qml:3 no such type";
    QTest::newRow("a file in the line of the file") << "file:///home/ada/room/Car.qml:6:9: Expected token `;' \n import \"parts.js\" \n  ^" << "Car.qml" << 6
                                                    << "Expected token `;'";
    QTest::newRow("with the line of the file") << "file:///home/ada/room/Car.qml:6:9: Expected token `;' \n      color: } \n             ^" << "Car.qml" << 6
                                               << "Expected token `;'";
    QTest::newRow("a file without a line") << "empty-room: Ball is left out - Ball.qml: its root has to be a Node" << "Ball.qml" << 0
                                           << "empty-room: Ball is left out - Ball.qml: its root has to be a Node";
    QTest::newRow("one that is not there") << "file:///home/ada/room/parts/Ball.qml:-1 No such file or directory" << "parts/Ball.qml" << 0
                                           << "No such file or directory";
    QTest::newRow("no place") << "no wheels" << "Car.qml" << 3 << "no wheels";
    QTest::newRow("a type of Clayground") << "file:///opt/clay/bin/qml/Clayground/Canvas3D/Box3D.qml:80: TypeError: no" << "Clayground/Canvas3D/Box3D.qml" << 80
                                          << "TypeError: no";
}

void TestAgentOutcome::aMessageIsRead()
{
    QFETCH(QString, said);
    const auto read = SceneMistake::read("/home/ada/room", said, "file:///home/ada/room/Car.qml", 3);
    QTEST(read.file, "file");
    QTEST(read.line, "line");
    QTEST(read.text, "text");
}

void TestAgentOutcome::whoseMessageItIs_data()
{
    QTest::addColumn<QString>("said");
    QTest::addColumn<QString>("category");
    QTest::addColumn<QString>("file");
    QTest::addColumn<bool>("scenes");
    QTest::newRow("a mistake") << "file:///a/Sandbox.qml:3: TypeError" << "default" << "file:///a/Sandbox.qml" << true;
    QTest::newRow("console.warn") << "Session: no" << "qml" << "file:///a/Sandbox.qml" << true;
    QTest::newRow("a plugin") << "SfxPlayer: unknown bus" << "default" << "" << true;
    QTest::newRow("a shader") << "Failed to compile" << "qt.quick3d.shader" << "" << true;
    QTest::newRow("the Dojo") << "ClayInspector: cannot create" << "default" << "" << false;
    QTest::newRow("its session") << "Session: put out one" << "default" << "" << false;
    QTest::newRow("its network") << "ClayNetwork: Unknown peer" << "default" << "" << false;
    QTest::newRow("its windows") << "qrc:/clayground/MessageView.qml:3: TypeError" << "default" << "qrc:/clayground/MessageView.qml" << false;
    QTest::newRow("the system") << "no font" << "qt.qpa.fonts" << "" << false;
}

void TestAgentOutcome::whoseMessageItIs()
{
    QFETCH(QString, said);
    QFETCH(QString, category);
    QFETCH(QString, file);
    QTEST(SceneMistake::isOne(said, category, file), "scenes");
}

void TestAgentOutcome::whatIsOld()
{
    const auto at = [](int line, const char* text, const char* file = "A.qml") {
        return SceneMistake::read({}, QStringLiteral("%1:%2: %3").arg(file).arg(line).arg(text));
    };
    const QList<SceneMistake> before{at(5, "no x"), at(9, "no y 17")};
    // An edit moved them, and a number in one is another
    QCOMPARE(SceneMistake::old({at(7, "no x"), at(11, "no y 18")}, before), QList<bool>({true, true}));
    // The same mistake a second time is a new one, whichever comes first
    QCOMPARE(SceneMistake::old({at(2, "no x"), at(5, "no x")}, before), QList<bool>({false, true}));
    QCOMPARE(SceneMistake::old({at(5, "no x", "B.qml")}, before), QList<bool>({false}));
    QCOMPARE(SceneMistake::old({at(5, "no z")}, before), QList<bool>({false}));
}

// ---------------------------------------------------------------------------

void TestAgentOutcome::loadedOrNot()
{
    start(scene(""));
    QVERIFY(m_agent->heardOf("start").first()["instructions"].toString().contains("what comes of your changes"));
    change("Sandbox.qml", scene("Rectangle { color: \"red\" }"));
    auto one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QCOMPARE(one["id"].toString(), m_agent->id());
    QCOMPARE(one["files"].toArray(), QJsonArray{"Sandbox.qml"});
    QCOMPARE(one["mistakes"].toArray(), QJsonArray());
    // It stands still, and is drawn all the same while it is counted
    QVERIFY(rateOf(one, "window") > 10);
    QVERIFY(!one["rate"].toObject().contains("headset"));

    change("Sandbox.qml", scene("Rectangle {\n color: }"));
    one = next();
    QCOMPARE(one["result"], QJsonValue("failed"));
    QCOMPARE(mistakesOf(one).size(), 1);
    const auto mistake = mistakesOf(one)[0];
    COMPARE_MISTAKE(mistake, "Sandbox.qml", 6, "Expected token");
    QVERIFY(!mistake.contains("old"));
    QVERIFY(!one.contains("rate"));

    // The repair did not work, and it is the same mistake
    change("Sandbox.qml", scene("\nRectangle {\n color: }"));
    one = next();
    QCOMPARE(one["result"], QJsonValue("failed"));
    QCOMPARE(mistakesOf(one)[0]["old"], QJsonValue(true));
    QCOMPARE(mistakesOf(one)[0]["line"].toInt(), 7);

    // One in a file that this one needs
    write("Wheel.qml", "import QtQuick\nItem {\n    Teapot {}\n}\n");
    change("Sandbox.qml", scene("Wheel {}"));
    one = next();
    QCOMPARE(one["result"], QJsonValue("failed"));
    bool found = false;
    const auto mistakes = mistakesOf(one);
    for (const auto& each : mistakes)
        found = found || (each["file"] == QJsonValue("Wheel.qml") && each["line"].toInt() == 3
                          && each["text"].toString().contains("Teapot"));
    QVERIFY(found);

    change("Sandbox.qml", scene(""));
    one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QCOMPARE(one["mistakes"].toArray(), QJsonArray());

    // Nothing loads this one, and it does not wait for ever
    change("New.qml", scene(""));
    one = next();
    QCOMPARE(one["result"], QJsonValue("unchanged"));
    QCOMPARE(one["files"].toArray(), QJsonArray{"New.qml"});
    QVERIFY(!one.contains("rate"));
    QCOMPARE(outcomes().size(), m_had);
}

void TestAgentOutcome::whatShowsWhileItRuns()
{
    start(scene(""));
    change("Sandbox.qml", scene(R"(
    Timer { interval: 400; running: true; onTriggered: root.nothing.here = 1 }
    Timer { interval: 16; running: true; repeat: true; onTriggered: nowhere() }
    Component.onCompleted: {
        console.warn("no wheels");
        console.log("all is well");
    })"));
    const auto one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    const auto mistakes = mistakesOf(one);
    QCOMPARE(mistakes.size(), 3);
    const auto with = [&](const char* text) {
        for (const auto& each : mistakes)
            if (each["text"].toString().contains(text))
                return each;
        return QJsonObject();
    };
    COMPARE_MISTAKE(with("TypeError"), "Sandbox.qml", 6, "TypeError");
    // With every picture, and told once
    COMPARE_MISTAKE(with("nowhere"), "Sandbox.qml", 7, "ReferenceError");
    COMPARE_MISTAKE(with("wheels"), "Sandbox.qml", 9, "no wheels");
}

void TestAgentOutcome::whatWasThereBefore()
{
    start(scene("    Component.onCompleted: console.warn(\"an old one\")"));
    change("Sandbox.qml", scene("\n    Component.onCompleted: { console.warn(\"an old one\"); nowhere() }"));
    auto one = next();
    QCOMPARE(mistakesOf(one).size(), 2);
    // What is new comes first
    COMPARE_MISTAKE(mistakesOf(one)[0], "Sandbox.qml", 6, "nowhere");
    QVERIFY(!mistakesOf(one)[0].contains("old"));
    QCOMPARE(mistakesOf(one)[1]["text"], QJsonValue("an old one"));
    QCOMPARE(mistakesOf(one)[1]["old"], QJsonValue(true));

    // Through a save that does not load as well: the scene of before goes on
    change("Sandbox.qml", "import QtQuick\nItem {");
    QCOMPARE(next()["result"], QJsonValue("failed"));
    change("Sandbox.qml", scene("    Component.onCompleted: { console.warn(\"an old one\"); elsewhere() }"));
    one = next();
    QCOMPARE(mistakesOf(one).size(), 2);
    COMPARE_MISTAKE(mistakesOf(one)[0], "Sandbox.qml", 5, "elsewhere");
    QCOMPARE(mistakesOf(one)[1]["old"], QJsonValue(true));

    // One that was repaired and is there again is new
    change("Sandbox.qml", scene(""));
    QCOMPARE(next()["mistakes"].toArray(), QJsonArray());
    change("Sandbox.qml", scene("    Component.onCompleted: elsewhere()"));
    one = next();
    QCOMPARE(mistakesOf(one).size(), 1);
    QVERIFY(!mistakesOf(one)[0].contains("old"));
}

// It goes wrong with every picture until the repaired one is in its place, and
// once more at its end
void TestAgentOutcome::theSceneBeforeIsNotHeard()
{
    start(scene("    Timer { interval: 1; running: true; repeat: true; onTriggered: nowhere() }\n"
                "    Component.onDestruction: nobody()"));
    QTest::qWait(300);
    change("Sandbox.qml", scene("    property int repaired: 1"));
    const auto one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QCOMPARE(one["mistakes"].toArray(), QJsonArray());
}

void TestAgentOutcome::rightAfterItIsLoaded_data()
{
    QTest::addColumn<QByteArray>("use");
    QTest::addColumn<QByteArray>("ball");
    QTest::newRow("Qt.callLater") << QByteArray("Ball {}") << QByteArray("Component.onCompleted: Qt.callLater(() => nowhere())");
    QTest::newRow("a timer that runs at once") << QByteArray("Ball {}")
                                               << QByteArray("Timer { interval: 0; running: true; onTriggered: nowhere() }");
    QTest::newRow("an asynchronous Loader") << QByteArray("Loader { asynchronous: true; source: \"Ball.qml\" }")
                                            << QByteArray("Component.onCompleted: nowhere()");
}

// In the moment in which the scene before is still there, too, and goes wrong
// as often as it can (#859)
void TestAgentOutcome::rightAfterItIsLoaded()
{
    QFETCH(QByteArray, use);
    QFETCH(QByteArray, ball);
    write("Ball.qml", "import QtQuick\nItem {\n    " + ball + "\n}\n");
    start(scene("    function again() { Qt.callLater(again); nobody() }\n"
                "    Timer { interval: 1; running: true; repeat: true; onTriggered: nobody() }\n"
                "    Component.onCompleted: again()\n"
                "    Component.onDestruction: nobody()"));
    // More than once: what runs first in that moment is not the same each time
    for (int i = 0; i < 3; ++i) {
        change("Sandbox.qml", scene(use + "\n    property int turn: " + QByteArray::number(i)));
        const auto one = next();
        const QByteArray said = QJsonDocument(one).toJson();
        QCOMPARE(one["result"], QJsonValue("loaded"));
        QVERIFY2(mistakesOf(one).size() == 1, said);
        COMPARE_MISTAKE(mistakesOf(one)[0], "Ball.qml", 3, "nowhere");
    }
}

void TestAgentOutcome::whatShowsLater()
{
    start(scene(""));
    change("Sandbox.qml", scene("    property int count: 0\n"
                                "    onCountChanged: if (count < 3) nowhere(); else elsewhere()"));
    auto one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QCOMPARE(one["mistakes"].toArray(), QJsonArray());
    QVERIFY(!one.contains("later"));
    const QString id = m_agent->id();
    // The question is over, and somebody uses the thing
    m_agent->end();
    QTest::qWait(300);
    root()->setProperty("count", 1);
    one = next();
    QCOMPARE(one["later"], QJsonValue(true));
    QCOMPARE(one["id"].toString(), id);
    QCOMPARE(mistakesOf(one).size(), 1);
    COMPARE_MISTAKE(mistakesOf(one)[0], "Sandbox.qml", 6, "nowhere");
    // The same one is no news
    root()->setProperty("count", 2);
    QTest::qWait(1000);
    QCOMPARE(outcomes().size(), m_had);
    root()->setProperty("count", 3);
    one = next();
    QCOMPARE(mistakesOf(one).size(), 1);
    QVERIFY(mistakesOf(one)[0]["text"].toString().contains("elsewhere"));
    // Nothing of it after a change that nobody loads, either
    m_window->agent()->askAbout(toneWav(400), {});
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    change("notes.txt", "nothing");
    QCOMPARE(next()["result"], QJsonValue("unchanged"));
    QTest::qWait(1000);
    QCOMPARE(outcomes().size(), m_had);
}

void TestAgentOutcome::aSceneThatIsNeverQuiet()
{
    start(scene(""));
    QElapsedTimer since;
    since.start();
    change("Sandbox.qml", scene("    property string more: \"\"\n"
                                "    Timer { interval: 40; running: true; repeat: true; onTriggered: { more += \"x\"; console.warn(\"no \" + more) } }"));
    const auto one = next(20000);
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QVERIFY2(since.elapsed() < AgentOutcomes::kMostMs + 4000, qPrintable(QString::number(since.elapsed())));
    QCOMPARE(mistakesOf(one).size(), AgentOutcomes::kMostMistakes);
    QVERIFY(one["more"].toInt() > 0);
}

void TestAgentOutcome::aFolderWithASpace()
{
    const auto ball = [](const char* line) { return QByteArray("import QtQuick\nItem {\n    ") + line + "\n}\n"; };
    write("my parts/Ball.qml", ball(""));
    start("import QtQuick\nimport \"my parts\"\nItem { Ball {} }\n");
    change("my parts/Ball.qml", ball("Component.onCompleted: { console.warn('no tyre'); nowhere() }"));
    auto one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QCOMPARE(mistakesOf(one).size(), 2);
    COMPARE_MISTAKE(mistakesOf(one)[0], "my parts/Ball.qml", 3, "no tyre");
    COMPARE_MISTAKE(mistakesOf(one)[1], "my parts/Ball.qml", 3, "ReferenceError");

    change("my parts/Ball.qml", ball("width: }"));
    one = next();
    QCOMPARE(one["result"], QJsonValue("failed"));
    int told = 0;
    const auto mistakes = mistakesOf(one);
    for (const auto& each : mistakes)
        told += each["file"].toString() == "my parts/Ball.qml" && each["line"].toInt() == 3;
    QVERIFY2(told == 1, QJsonDocument(one).toJson());
}

// On a thread of its own, from where it comes a moment later
void TestAgentOutcome::whatQtSaysWhileItReads()
{
    start(scene(""));
    change("Sandbox.qml", scene("    function go2() { console.log(a); let a = 1 }"));
    const auto one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QVERIFY2(mistakesOf(one).size() == 1, QJsonDocument(one).toJson());
    COMPARE_MISTAKE(mistakesOf(one)[0], "Sandbox.qml", 5, "used before its declaration");
    QVERIFY(!mistakesOf(one)[0].contains("old"));
}

// It comes when the load has ended already, and is no mistake of the scene that goes on
void TestAgentOutcome::whatQtSaysOfOneThatDoesNotLoad()
{
    write("Wheel.qml", "import QtQuick\nItem {\n    function go2() { console.log(a); let a = 0 }\n}\n");
    write("Bad.qml", "import QtQuick\nItem {\n    Teapot {}\n}\n");
    start(scene(""));
    change("Sandbox.qml", scene("Wheel {}\nBad {}"));
    auto one = next();
    QCOMPARE(one["result"], QJsonValue("failed"));
    int told = 0;
    auto mistakes = mistakesOf(one);
    for (const auto& each : mistakes)
        told += each["file"].toString() == "Wheel.qml" && each["line"].toInt() == 3
                && each["text"].toString().contains("used before its declaration") && !each.contains("old");
    QVERIFY2(told == 1, QJsonDocument(one).toJson());

    change("Sandbox.qml", scene("\n"));
    one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QVERIFY2(mistakesOf(one).isEmpty(), QJsonDocument(one).toJson());
}

// Logged while it was there, and here when the next one is
void TestAgentOutcome::whatQtSaysOfTheSceneBefore()
{
    start(scene("    function make() { Qt.createQmlObject("
                "\"import QtQuick; Item { function f() { console.log(a); let a = 1 } }\", root) }\n"
                "    Timer { interval: 1; running: true; repeat: true; onTriggered: root.make() }\n"
                "    Component.onDestruction: make()"));
    QTest::qWait(300);
    change("Sandbox.qml", scene("    property int repaired: 1"));
    const auto one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QVERIFY2(mistakesOf(one).isEmpty(), QJsonDocument(one).toJson());
}

void TestAgentOutcome::whatQtSaysOfAPartThatComesLater_data()
{
    QTest::addColumn<int>("functions");
    QTest::newRow("a small one") << 0;
    QTest::newRow("one that takes longer to read") << 200;
}

// Qt reads it while the scene before is taken down
void TestAgentOutcome::whatQtSaysOfAPartThatComesLater()
{
    QFETCH(int, functions);
    start(scene(""));
    for (int i = 0; i < 3; ++i) {
        // Another one each time: Qt does not compile one again that is the same
        QByteArray more = "    property int turn: " + QByteArray::number(i) + "\n";
        for (int f = 0; f < functions; ++f)
            more += "    function f" + QByteArray::number(f) + "(x) { return x + turn }\n";
        write("Ball.qml", "import QtQuick\nItem {\n    function go2() { console.log(a); let a = 0 }\n" + more + "}\n");
        change("Sandbox.qml", scene("    Loader { asynchronous: true; source: \"Ball.qml\" }\n    property int turn: " + QByteArray::number(i)));
        const auto one = next();
        const QByteArray said = QJsonDocument(one).toJson();
        QCOMPARE(one["result"], QJsonValue("loaded"));
        QVERIFY2(mistakesOf(one).size() == 1, said);
        COMPARE_MISTAKE(mistakesOf(one)[0], "Ball.qml", 3, "used before its declaration");
    }
}

void TestAgentOutcome::severalChangesHaveOneOutcome()
{
    write("Wheel.qml", "import QtQuick\nItem {}\n");
    start(scene("Wheel {}"));
    change("Wheel.qml", "import QtQuick\nItem { Component.onCompleted: console.warn('no tyre') }\n");
    // Loaded by now, and not told yet
    QTRY_VERIFY(m_loader->numRestarts() == 1);
    QTest::qWait(300);
    change("Sandbox.qml", scene("\nWheel {}"));
    const auto one = next();
    QCOMPARE(one["files"].toArray(), QJsonArray({"Wheel.qml", "Sandbox.qml"}));
    // It came with the first of them, so it is new
    QCOMPARE(mistakesOf(one).size(), 1);
    QVERIFY(!mistakesOf(one)[0].contains("old"));
    QTest::qWait(1000);
    QCOMPARE(outcomes().size(), m_had);
}

void TestAgentOutcome::aNewFileHidesNothing_data()
{
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<QString>("result");
    QTest::newRow("one that goes wrong") << scene("    Component.onCompleted: console.warn('no tyre')") << "loaded";
    QTest::newRow("one that does not load") << QByteArray("import QtQuick\nItem {\n") << "failed";
}

// Which nobody loads, while there is still something to tell about the change before
void TestAgentOutcome::aNewFileHidesNothing()
{
    QFETCH(QByteArray, content);
    start(scene(""));
    change("Sandbox.qml", content);
    QTRY_VERIFY(m_loader->numRestarts() == 1);
    QTest::qWait(100);
    change("New.qml", scene(""));
    const auto one = next();
    QTEST(one["result"].toString(), "result");
    QCOMPARE(one["files"].toArray(), QJsonArray({"Sandbox.qml", "New.qml"}));
    QCOMPARE(mistakesOf(one).size(), 1);
    QVERIFY(!mistakesOf(one)[0].contains("old"));
    QTest::qWait(1000);
    QCOMPARE(outcomes().size(), m_had);
}

void TestAgentOutcome::saidWhenItIsLoadedAlready()
{
    start(scene(""));
    write("Sandbox.qml", scene("    Component.onCompleted: nowhere()"));
    QTRY_VERIFY(m_loader->numRestarts() == 1);
    QTest::qWait(1000);
    m_agent->changed("Sandbox.qml");
    const auto one = next();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QCOMPARE(mistakesOf(one).size(), 1);
    QVERIFY(!mistakesOf(one)[0].contains("old"));
}

void TestAgentOutcome::aSaveOfTheirOwn()
{
    start(scene(""));
    write("Sandbox.qml", scene("    onGoChanged: elsewhere()\n    Component.onCompleted: nowhere()"));
    QTRY_VERIFY(m_loader->numRestarts() == 1);
    QTest::qWait(1000);
    root()->setProperty("go", true);
    QTest::qWait(1500);
    QCOMPARE(outcomes().size(), 0);
}

void TestAgentOutcome::anotherSandbox()
{
    write("two/Sandbox.qml", scene("    Component.onCompleted: nowhere()"));
    start(scene(""));
    m_loader->addSandboxes({m_dir->filePath(QString::fromUtf8(kRoom)) + "/two/Sandbox.qml"});
    change("Sandbox.qml", scene("    property int more: 1"));
    QTRY_VERIFY(m_loader->numRestarts() == 1);
    // What was to be told of the one before is told to nobody
    m_loader->setSbxIndex(1);
    QTRY_COMPARE(m_agent->heardOf("start").size(), 2);
    QTest::qWait(2500);
    QCOMPARE(outcomes().size(), 0);
}

void TestAgentOutcome::aServiceThatKnowsNothingOfIt()
{
    m_agent->hearsOutcomes.reset();
    start(scene(""));
    QVERIFY(!m_agent->heardOf("start").first()["instructions"].toString().contains("what comes of your changes"));
    const auto heard = m_agent->heard.size();
    change("Sandbox.qml", scene("    Component.onCompleted: nowhere()"));
    QTRY_VERIFY(m_loader->numRestarts() == 1);
    QTest::qWait(3000);
    QCOMPARE(m_agent->heard.size(), heard);
}

void TestAgentOutcome::howManyPictures()
{
    start(scene(""));
    // One that takes a tenth of a second for each
    change("Sandbox.qml", scene("    property int turn: 0\n"
                                "    Rectangle { width: 9; height: 9; rotation: { root.turn; const end = Date.now() + 100; while (Date.now() < end); return root.turn } }\n"
                                "    FrameAnimation { running: true; onTriggered: ++root.turn }"));
    const int rate = rateOf(next(), "window");
    QVERIFY2(rate >= 3 && rate <= 10, qPrintable(QString::number(rate)));
}

void TestAgentOutcome::howManyPicturesInAHeadset()
{
    QQmlEngine engine;
    PictureRate rate;
    int counted = -1;
    const auto done = [&](int pictures) { counted = pictures; };
    rate.ofHeadset(&engine, done);
    QTRY_VERIFY(counted >= 0);
    QVERIFY2(counted > 20 && counted < 250, qPrintable(QString::number(counted)));
    counted = -1;
    rate.ofWindow(nullptr, done);
    QTRY_COMPARE(counted, 0);
    counted = -1;
    rate.ofHeadset(&engine, done);
    rate.stop();
    QTest::qWait(PictureRate::kCountMs + 200);
    QCOMPARE(counted, -1);
}

void TestAgentOutcome::onlyTheHostsHeadsetIsAsked()
{
    AgentShare share;
    QSignalSpy said(&share, &AgentShare::say);
    QSignalSpy drawn(&share, &AgentShare::drawn);
    share.come("a", "Quest 3", "one", true);
    share.come("b", "Quest 3", "two", true);
    share.count("v1");
    QCOMPARE(said.size(), 0);
    share.setMine("a");
    said.clear();
    share.count("v1");
    QCOMPARE(said.size(), 1);
    QCOMPARE(said[0][0].toString(), "a");
    const auto asked = said[0][1].toMap();
    QCOMPARE(asked["v"].toString(), "v1");
    const auto answer = [&](const char* node, int id) {
        share.hear(node, {{"agent", "drawn"}, {"id", id}, {"rate", 1e9}, {"why", "no\n\x07 " + QString(9000, 'x')}});
    };
    const int id = asked["id"].toInt();
    answer("b", id);
    answer("a", id - 1);
    QCOMPARE(drawn.size(), 0);
    answer("a", id);
    answer("a", id);
    QCOMPARE(drawn.size(), 1);
    // It comes from a device that may run another program
    QVERIFY(drawn[0][0].toInt() <= 1000);
    const QString why = drawn[0][1].toString();
    QVERIFY(why.startsWith("no x") && why.size() <= 300);
}

// ---------------------------------------------------------------------------

void TestAgentOutcome::theEmptyRoom_data()
{
    QTest::addColumn<QByteArray>("parts");
    QTest::addColumn<QByteArray>("ball");
    QTest::addColumn<QString>("result");
    QTest::addColumn<QString>("file");
    QTest::addColumn<int>("line");
    QTest::addColumn<QString>("text");
    const QByteArray list = ".pragma library\nvar shown = [\n    \"Ball\"\n];\n";
    const QByteArray ball = "import QtQuick\nimport QtQuick3D\nNode {\n    Model { source: \"#Sphere\" }\n}\n";
    QTest::newRow("all is well") << list << ball << "loaded" << "" << 0 << "";
    // The whole scene does not load with these
    QTest::newRow("a list that is cut off") << QByteArray(".pragma library\nvar shown = [\n    \"Ball\"\n;\n") << ball
                                            << "failed" << "parts.js" << 4 << "token";
    QTest::newRow("a list without a comma") << QByteArray(".pragma library\nvar shown = [\n    \"Ball\"\n    \"Table\"\n];\n") << ball
                                            << "failed" << "parts.js" << 4 << "token";
    // It is no mistake for Qt before it runs
    QTest::newRow("a name without its marks") << QByteArray(".pragma library\nvar shown = [\n    Ball\n];\n") << ball
                                              << "" << "parts.js" << 3 << "Ball is not defined";
    QTest::newRow("a part that is cut off") << list << QByteArray("import QtQuick\nimport QtQuick3D\nNode {\n    Model {\n")
                                            << "loaded" << "parts/Ball.qml" << 5 << "Ball is left out";
    QTest::newRow("a part of nothing") << list << QByteArray("import QtQuick\nimport QtQuick3D\nNode {\n    Teapot3D {}\n}\n")
                                       << "loaded" << "parts/Ball.qml" << 4 << "Teapot3D";
    QTest::newRow("a part that goes wrong") << list
        << QByteArray("import QtQuick\nimport QtQuick3D\nNode {\n    Timer { running: true; interval: 200\n        onTriggered: ball.roll() }\n}\n")
        << "loaded" << "parts/Ball.qml" << 5 << "ball is not defined";
}

void TestAgentOutcome::theEmptyRoom()
{
    QFETCH(QByteArray, parts);
    QFETCH(QByteArray, ball);
    QFETCH(QString, result);
    QFETCH(QString, file);
    QFETCH(int, line);
    const QString from = QStringLiteral(ROOM_DIR);
    for (QDirIterator all(from, QDir::Files, QDirIterator::Subdirectories); all.hasNext();) {
        const QString path = QDir(from).relativeFilePath(all.next());
        if (path.startsWith("tests"))
            continue;
        QFile content(all.filePath());
        QVERIFY(content.open(QIODevice::ReadOnly));
        write(path, content.readAll());
    }
    start({});
    // As agent.md has it: the part first, then the list
    change("parts/Ball.qml", ball);
    change("parts.js", parts);
    const auto one = next(15000);
    const auto mistakes = mistakesOf(one);
    if (!result.isEmpty())
        QCOMPARE(one["result"].toString(), result);
    QCOMPARE(one["files"].toArray(), QJsonArray({"parts/Ball.qml", "parts.js"}));
    QJsonObject found;
    for (const auto& each : mistakes)
        if (!each.contains("old") && each["file"].toString() == file && each["line"].toInt() == line)
            found = each;
    const QByteArray said = QJsonDocument(one).toJson();
    if (file.isEmpty())
        QVERIFY2(std::all_of(mistakes.begin(), mistakes.end(), [](const auto& each) { return each["old"].toBool(); }), said);
    else {
        QVERIFY2(!found.isEmpty(), said);
        QFETCH(QString, text);
        QVERIFY2(found["text"].toString().contains(text), said);
    }
}

int main(int argc, char** argv)
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && qEnvironmentVariableIsEmpty("DISPLAY")
        && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QApplication app(argc, argv);
    TestAgentOutcome test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_agent_outcome.moc"
