// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Talking to an agent at the loader's window (#761): the real window with a
// sandbox that is really loaded again, the key pressed as the system presses
// it, services that follow a script, a file in place of the microphone and
// playback at volume 0. Nobody is recorded, nothing is heard, no model runs.

#include "agentmode.h"
#include "agentview.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"
#include "mainwindow.h"
#include "scriptedservices.h"

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QQuickItem>
#include <QQuickWidget>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

namespace {
// Tells what reaches it
const char* kSandbox = R"(import QtQuick
Item {
    id: root
    property int version: %1
    property var keys: []
    property int clicks: 0
    focus: true
    Keys.onPressed: (event) => keys.push("+" + event.key + ":" + (event.modifiers & Qt.AltModifier ? "alt" : ""))
    Keys.onReleased: (event) => keys.push("-" + event.key)
    function told() { return keys.join(" ") }
    MouseArea { anchors.fill: parent; onPressed: root.clicks++ }
}
)";

void write(const QString& path, const QByteArray& content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size())
        qFatal("cannot write %s", qPrintable(path));
}
} // namespace

class TestAgentMode : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void aQuestionAndItsAnswer();
    void theQuestionSaysWhatTheMouseIsOn();
    void anotherKeyWithItIsNoQuestion();
    void aMouseButtonWithItIsNoQuestion();
    void theKeyDuringADragIsNoQuestion();
    void theKeyWhileALetterIsHeldIsNoQuestion();
    void aKeyWhoseReleaseNeverComesIsNotHeldForEver();
    void anotherProgramInFrontIsNoQuestion();
    void aTapEndsTheAnswerAndThenItsText();
    void aTapEndsTheAnswerWhenTheAgentHasGone();
    void aTapLeavesWhatIsSaidAboutTheMicrophone();
    void aNewQuestionEndsTheOldAnswer();
    void aSaveTouchesNeitherSoundNorText();
    void anotherSandboxIsAnotherConversation();
    void theSwitchForFiles();
    void theSwitchForTheWeb();
    void theChoiceOfTheLanguage();
    void theChoiceFollowsTheScene();
    void theLanguageOfAnotherSandbox();
    void aVoiceIsChangedWithoutANewStart();
    void aServiceThatIsNotThere();
    void silenceIsNotAsked();
    void withoutTheOptionNothingIsThere();

private:
    void start(bool agent = true);
    void press(int key, Qt::KeyboardModifiers modifiers = {});
    void release(int key, Qt::KeyboardModifiers modifiers = {});
    void holdAndLetGo();
    QString line() { return m_window->findChild<QLabel*>("agentLine")->text(); }
    QString shown(const char* label)
    {
        auto* found = m_window->findChild<QLabel*>(label);
        return found->isVisible() ? found->text() : QString();
    }
    // What the list of the languages has, and which one is chosen
    QStringList languages()
    {
        QStringList out;
        const auto actions = button("agentLanguage")->menu()->actions();
        for (const auto* action : actions)
            out << (action->isChecked() ? "*" : "") + action->text();
        return out;
    }
    void choose(const QString& language)
    {
        const auto actions = button("agentLanguage")->menu()->actions();
        for (auto* action : actions)
            if (action->text() == language)
                return action->trigger();
        QFAIL(qPrintable("no " + language));
    }
    QPushButton* button(const char* name) { return m_window->findChild<QPushButton*>(name); }
    QObject* root() { return m_window->findChild<HotReloadContainer*>()->rootObject(); }
    QString told()
    {
        QVariant out;
        QMetaObject::invokeMethod(root(), "told", Q_RETURN_ARG(QVariant, out));
        return out.toString();
    }
    AgentSound* sound() { return m_window->agent()->sound(); }

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<ScriptedAgent> m_agent;
    std::unique_ptr<ScriptedSpeech> m_speech;
    std::unique_ptr<ClayLiveLoader> m_loader;
    std::unique_ptr<MainWindow> m_window;
};

void TestAgentMode::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    write(m_dir->filePath("spoken.wav"), toneWav(3000));
    qputenv("CLAY_MICROPHONE_FILE", m_dir->filePath("spoken.wav").toUtf8());
    // Where the choice of the language is kept
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath("store").toUtf8());
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kSandbox).replace("%1", "1"));
    write(m_dir->filePath("two/Sandbox.qml"), QByteArray(kSandbox).replace("%1", "100"));
    m_agent = std::make_unique<ScriptedAgent>();
    m_speech = std::make_unique<ScriptedSpeech>();
    QVERIFY(m_agent->listen());
    QVERIFY(m_speech->listen());
}

void TestAgentMode::cleanup()
{
    m_window.reset();
    m_loader.reset();
    m_agent.reset();
    m_speech.reset();
}

void TestAgentMode::start(bool agent)
{
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->addSandboxes({m_dir->filePath("one/Sandbox.qml"), m_dir->filePath("two/Sandbox.qml")});
    m_loader->setSbxIndex(0);
    m_loader->setSessionName("Ada");
    if (agent) {
        QString error;
        m_loader->setAgent(AgentSettings::read(settingsFile(*m_dir, m_agent->port(), m_speech->port()), &error));
        QCOMPARE(error, "");
    }
    m_window = std::make_unique<MainWindow>(m_loader.get());
    m_window->resize(700, 500);
    m_window->show();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    QTRY_VERIFY(root());
    auto* widget = m_window->findChild<HotReloadContainer*>()->findChild<QQuickWidget*>();
    widget->setFocus();
    if (agent && m_agent->port() && m_speech->port())
        QTRY_VERIFY2(line().startsWith("Hold ") || line().contains("not there"), qPrintable(line()));
}

// QTest presses and lets go of the keys of `modifiers` itself, so the talk key
// is given without one
void TestAgentMode::press(int key, Qt::KeyboardModifiers modifiers)
{
    QTest::keyPress(m_window->windowHandle(), Qt::Key(key), modifiers);
}

void TestAgentMode::release(int key, Qt::KeyboardModifiers modifiers)
{
    QTest::keyRelease(m_window->windowHandle(), Qt::Key(key), modifiers);
}

void TestAgentMode::holdAndLetGo()
{
    press(TalkKey::kKey);
    QVERIFY(sound()->recording());
    QTest::qWait(PushToTalk::kShortestMs + 50);
    release(TalkKey::kKey);
    QVERIFY(!sound()->recording());
}

void TestAgentMode::aQuestionAndItsAnswer()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QVERIFY(!sound()->recording());
    QVERIFY(!m_window->findChild<QWidget*>("agentCard")->isVisible());

    press(TalkKey::kKey);
    QVERIFY(sound()->recording());
    QVERIFY(line().contains("Recording"));
    QCOMPARE(m_window->findChild<QWidget*>("agentBar")->property("look").toInt(), int(AgentBar::Recording));
    QTest::qWait(400);
    release(TalkKey::kKey);
    QVERIFY(!sound()->recording());
    QVERIFY(!line().contains("Recording"));

    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    QCOMPARE(m_agent->heardOf("ask").first()["asker"].toString(), "Ada");
    QCOMPARE(m_agent->heardOf("start").first()["folder"].toString(), m_dir->filePath("one"));
    // About 0.4 s of 16 bit at 16 kHz: what was said while it was held
    QVERIFY(m_speech->recordings.first().size() > 6000);
    QCOMPARE(shown("agentQuestion"), "What is this?");
    QVERIFY(line().contains("thinks"));

    // The first sentence is heard while the agent still writes
    m_agent->state("writing");
    m_agent->sentence("That is a pump.");
    QTRY_VERIFY(sound()->playing());
    QCOMPARE(m_window->agent()->talk()->phase(), AgentTalk::Writing);
    QTRY_COMPARE(shown("agentAnswer"), "That is a pump.");
    QCOMPARE(button("agentStop")->text(), "Stop");
    m_agent->sentence("It is off.");
    m_agent->end();
    QTRY_VERIFY(line().startsWith("Hold "));
    QVERIFY(!sound()->playing());
    QCOMPARE(m_speech->sentences(), QStringList({"That is a pump.", "It is off."}));
    // Still there to be read
    QCOMPARE(shown("agentAnswer"), "That is a pump. It is off.");
    // And the scene has heard nothing of the key
    QCOMPARE(told(), "");
}

void TestAgentMode::theQuestionSaysWhatTheMouseIsOn()
{
    write(m_dir->filePath("one/Sandbox.qml"), R"(import QtQuick
Item {
    property int version: 1
    function told() { return "" }
    Item { objectName: "pump_2"; width: 100; height: 100; Rectangle { anchors.fill: parent; color: "green" } }
    Rectangle { x: 200; width: 100; height: 100; color: "gray" }
}
)");
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    auto* scene = m_window->findChild<HotReloadContainer*>()->findChild<QQuickWidget*>();
    const auto pointAt = [&](int x, int y) { QCursor::setPos(scene->mapToGlobal(QPoint(x, y))); };
    const auto told = [&] { return m_agent->heardOf("ask").last().value("pointsAt"); };

    pointAt(50, 50);
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    QCOMPARE(told(), QJsonValue(QJsonObject{{"name", "pump_2"}, {"kind", "Item"}, {"source", "Sandbox.qml"}}));

    // One without a name
    pointAt(250, 50);
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    QCOMPARE(told(), QJsonValue(QJsonObject{{"kind", "Rectangle"}, {"source", "Sandbox.qml"}}));

    // Nothing is there
    pointAt(150, 200);
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 3);
    QVERIFY(told().isUndefined());

    // The mouse went away while they spoke
    pointAt(50, 50);
    press(TalkKey::kKey);
    QTest::qWait(400);
    pointAt(150, 200);
    release(TalkKey::kKey);
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 4);
    QCOMPARE(told()["name"].toString(), "pump_2");

    // Over the line below the scene it is on nothing of the scene
    QCursor::setPos(m_window->findChild<QLabel*>("agentLine")->mapToGlobal(QPoint(5, 5)));
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 5);
    QVERIFY(told().isUndefined());
}

void TestAgentMode::anotherKeyWithItIsNoQuestion()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    press(TalkKey::kKey);
    QVERIFY(sound()->recording());
    QTest::qWait(400);
    press(Qt::Key_L, TalkKey::kModifier);
    QVERIFY(!sound()->recording());
    release(Qt::Key_L);
    release(TalkKey::kKey);
    // The other one is the scene's, as ever
    QCOMPARE(told(), QString("+%1:alt -%1").arg(Qt::Key_L));
    QTest::qWait(100);
    QCOMPARE(m_speech->recordings.size(), 0);
    // Nor when the other one was there first
    press(Qt::Key_Shift, Qt::ShiftModifier);
    press(TalkKey::kKey, Qt::ShiftModifier);
    QVERIFY(!sound()->recording());
    release(TalkKey::kKey, Qt::ShiftModifier);
    release(Qt::Key_Shift);
    holdAndLetGo();
    QTRY_COMPARE(m_speech->recordings.size(), 1);
}

void TestAgentMode::aMouseButtonWithItIsNoQuestion()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    press(TalkKey::kKey);
    QTest::qWait(400);
    QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, TalkKey::kModifier, QPoint(50, 50));
    QVERIFY(!sound()->recording());
    release(TalkKey::kKey);
    QCOMPARE(root()->property("clicks").toInt(), 1);
    QTest::qWait(100);
    QCOMPARE(m_speech->recordings.size(), 0);
}

// The labs leave their raster that way
void TestAgentMode::theKeyDuringADragIsNoQuestion()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTest::mousePress(m_window->windowHandle(), Qt::LeftButton, {}, QPoint(50, 50));
    press(TalkKey::kKey);
    QVERIFY(!sound()->recording());
    QTest::qWait(400);
    QVERIFY(!sound()->recording());
    // Nor when the button is let go first
    QTest::mouseRelease(m_window->windowHandle(), Qt::LeftButton, {}, QPoint(60, 60));
    QVERIFY(!sound()->recording());
    release(TalkKey::kKey);
    QTest::qWait(100);
    QCOMPARE(m_speech->recordings.size(), 0);
    holdAndLetGo();
    QTRY_COMPARE(m_speech->recordings.size(), 1);
}

void TestAgentMode::theKeyWhileALetterIsHeldIsNoQuestion()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    press(Qt::Key_W);
    press(TalkKey::kKey);
    QVERIFY(!sound()->recording());
    QTest::qWait(400);
    QVERIFY(!sound()->recording());
    release(TalkKey::kKey);
    release(Qt::Key_W);
    QTest::qWait(100);
    QCOMPARE(m_speech->recordings.size(), 0);
    holdAndLetGo();
    QTRY_COMPARE(m_speech->recordings.size(), 1);
}

// macOS does not say that a key is let go while Command is held, which Qt calls
// Control
void TestAgentMode::aKeyWhoseReleaseNeverComesIsNotHeldForEver()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    press(Qt::Key_W);
    press(Qt::Key_Control);
    press(Qt::Key_C, Qt::ControlModifier);
    release(Qt::Key_Control);
    holdAndLetGo();
    QTRY_COMPARE(m_speech->recordings.size(), 1);
}

void TestAgentMode::anotherProgramInFrontIsNoQuestion()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    press(TalkKey::kKey);
    QTest::qWait(400);
    emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);
    QVERIFY(!sound()->recording());
    // It is let go somewhere else, and the next one counts again
    holdAndLetGo();
    QTRY_COMPARE(m_speech->recordings.size(), 1);
}

void TestAgentMode::aTapEndsTheAnswerAndThenItsText()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    m_speech->toneMs = 20000;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->state("writing");
    m_agent->sentence("A long story.");
    QTRY_VERIFY(sound()->playing());

    // A letter with the key leaves the answer alone
    press(TalkKey::kKey);
    press(Qt::Key_L, TalkKey::kModifier);
    release(Qt::Key_L);
    release(TalkKey::kKey);
    QVERIFY(sound()->playing());

    press(TalkKey::kKey);
    release(TalkKey::kKey);
    QVERIFY(!sound()->playing());
    QTRY_COMPARE(m_agent->heardOf("stop").size(), 1);
    QCOMPARE(m_speech->recordings.size(), 1);
    QCOMPARE(shown("agentAnswer"), "A long story.");
    QCOMPARE(button("agentStop")->text(), "Hide text");
    button("agentStop")->click();
    QVERIFY(!m_window->findChild<QWidget*>("agentCard")->isVisible());
    QVERIFY(!button("agentStop")->isVisible());
}

void TestAgentMode::aTapEndsTheAnswerWhenTheAgentHasGone()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    m_speech->toneMs = 20000;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->sentence("A long story.");
    QTRY_VERIFY(sound()->playing());
    m_agent->close();
    QTRY_VERIFY2(line().startsWith("The agent's service is not there"), qPrintable(line()));
    QVERIFY(sound()->playing());
    press(TalkKey::kKey);
    release(TalkKey::kKey);
    QVERIFY(!sound()->playing());
    QCOMPARE(shown("agentAnswer"), "A long story.");
    // And the next one takes the text away, as ever
    press(TalkKey::kKey);
    release(TalkKey::kKey);
    QCOMPARE(shown("agentAnswer"), "");
}

void TestAgentMode::aTapLeavesWhatIsSaidAboutTheMicrophone()
{
    qputenv("CLAY_MICROPHONE_FILE", "/nowhere.wav");
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("not recorded"));
    press(TalkKey::kKey);
    release(TalkKey::kKey);
    QVERIFY2(shown("agentNotice").contains("nowhere.wav"), qPrintable(shown("agentNotice")));
}

void TestAgentMode::aNewQuestionEndsTheOldAnswer()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    m_speech->toneMs = 20000;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->sentence("A long story.");
    m_agent->sentence("And its end.");
    QTRY_COMPARE(m_speech->spoken.size(), 2);
    QTRY_VERIFY(sound()->playing());
    m_speech->text = "And that?";
    holdAndLetGo();
    QVERIFY(!sound()->playing());
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    QCOMPARE(m_agent->heardOf("stop").size(), 1);
    QCOMPARE(shown("agentQuestion"), "And that?");
    QCOMPARE(shown("agentAnswer"), "");
    QTest::qWait(100);
    // What waited of the old answer is not heard after it
    QVERIFY(!sound()->playing());
}

void TestAgentMode::aSaveTouchesNeitherSoundNorText()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    m_speech->toneMs = 2500;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->state("writing");
    m_agent->sentence("One.");
    QTRY_VERIFY(sound()->playing());

    auto* container = m_window->findChild<HotReloadContainer*>();
    QSignalSpy loaded(container, &HotReloadContainer::loadSucceeded);
    QSignalSpy sounds(sound(), &AgentSound::changed);
    QPointer<QObject> before(root());
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kSandbox).replace("%1", "2"));
    QTRY_COMPARE(loaded.size(), 1);
    QCOMPARE(root()->property("version").toInt(), 2);
    QVERIFY(!before);
    // The same sound, not begun again and not ended
    QVERIFY(sound()->playing());
    QCOMPARE(sounds.size(), 0);
    QCOMPARE(shown("agentAnswer"), "One.");
    auto* card = m_window->findChild<QWidget*>("agentCard");
    QCOMPARE(container->children().last(), card);       // over the new scene

    // The rest of the answer comes, and the next question is one of the same
    // conversation
    m_agent->sentence("Two.");
    m_agent->end();
    QTRY_COMPARE(shown("agentAnswer"), "One. Two.");
    QTRY_VERIFY_WITH_TIMEOUT(line().startsWith("Hold "), 8000);
    QCOMPARE(m_speech->sentences(), QStringList({"One.", "Two."}));
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    QCOMPARE(m_agent->heardOf("start").size(), 1);
    QCOMPARE(m_agent->heardOf("stop").size(), 0);
}

void TestAgentMode::anotherSandboxIsAnotherConversation()
{
    write(m_dir->filePath("two/agent.md"), "This one is about bees.");
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    m_loader->restartSandbox(1);
    QTRY_COMPARE(m_agent->heardOf("start").size(), 2);
    QTRY_COMPARE(root()->property("version").toInt(), 100);
    QCOMPARE(m_agent->heardOf("start").last()["folder"].toString(), m_dir->filePath("two"));
    QVERIFY(m_agent->heardOf("start").last()["instructions"].toString().endsWith("This one is about bees."));
    QVERIFY(!m_agent->heardOf("start").first()["instructions"].toString().contains("bees"));
}

void TestAgentMode::theSwitchForFiles()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    auto* may = button("agentMayChange");
    QVERIFY(may->isVisible());
    QVERIFY(!may->isChecked());
    QCOMPARE(m_agent->heardOf("start").first()["mayChangeFiles"], QJsonValue(false));
    may->click();
    QVERIFY(may->isChecked());
    QTRY_COMPARE(m_agent->heardOf("permit").size(), 1);
    QCOMPARE(m_agent->heardOf("permit").first()["mayChangeFiles"], QJsonValue(true));
    QCOMPARE(m_agent->heardOf("start").size(), 1);
}

void TestAgentMode::theSwitchForTheWeb()
{
    // The usual service of these tests cannot search
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QVERIFY(!button("agentMaySearch")->isVisible());
    m_window.reset();
    m_loader.reset();
    m_agent->canSearchWeb = true;
    start();
    auto* may = button("agentMaySearch");
    QTRY_VERIFY(may->isVisible());
    QVERIFY(!may->isChecked());
    may->click();
    QVERIFY(may->isChecked());
    QVERIFY(!button("agentMayChange")->isChecked());
    QTRY_COMPARE(m_agent->heardOf("permit").size(), 1);
    QCOMPARE(m_agent->heardOf("permit").first()["maySearchWeb"], QJsonValue(true));
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->state("searching");
    QTRY_COMPARE(line(), "The agent searches the web ...");
    if (qEnvironmentVariableIsSet("CLAY_AGENT_PICTURES"))
        m_window->grab().save(qEnvironmentVariable("CLAY_AGENT_PICTURES") + "/web.png");
    m_agent->state("writing");
    QTRY_VERIFY(line().startsWith("The agent answers"));
    // Off again at the next start
    m_window.reset();
    m_loader.reset();
    start();
    QTRY_VERIFY(button("agentMaySearch")->isVisible());
    QVERIFY(!button("agentMaySearch")->isChecked());
}

void TestAgentMode::theChoiceOfTheLanguage()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QVERIFY(button("agentLanguage")->isVisible());
    QCOMPARE(button("agentLanguage")->text(), "Language: as spoken");
    QCOMPARE(languages(), QStringList({"German", "English", "*As spoken"}));
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    QCOMPARE(m_speech->toldLanguage(), "");

    choose("German");
    QTRY_COMPARE(button("agentLanguage")->text(), "Language: German");
    QCOMPARE(languages(), QStringList({"*German", "English", "As spoken"}));
    // The same one again stays chosen
    choose("German");
    QTest::qWait(20);
    QCOMPARE(languages(), QStringList({"*German", "English", "As spoken"}));
    m_speech->text = "Was macht der Impeller?";
    m_speech->language = "en";
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    QCOMPARE(m_speech->toldLanguage(), "de");
    QVERIFY(m_agent->heardOf("ask").last()["text"].toString().endsWith("(Answer in German.)"));
    QCOMPARE(shown("agentQuestion"), "Was macht der Impeller?");
    m_agent->sentence("Er dreht sich.");
    QTRY_COMPARE(m_speech->spoken.size(), 1);
    QCOMPARE(m_speech->spoken.last()["voice"].toString(), "anna");

    m_window.reset();
    m_loader.reset();
    start();
    QCOMPARE(button("agentLanguage")->text(), "Language: German");
    choose("As spoken");
    QTRY_COMPARE(button("agentLanguage")->text(), "Language: as spoken");
}

void TestAgentMode::theChoiceFollowsTheScene()
{
    const auto scene = [&](int version) {
        write(m_dir->filePath("one/Sandbox.qml"), "import QtQuick\nItem { property int version: "
              + QByteArray::number(version) + "; property bool german: true\n"
              "property string agentLanguage: german ? \"de\" : \"en\" }\n");
    };
    const auto shows = [&] { return button("agentLanguage")->text(); };
    scene(1);
    start();
    QTRY_COMPARE(shows(), "Language: German");
    QTRY_VERIFY(line().startsWith("Hold "));
    root()->setProperty("german", false);
    QCOMPARE(shows(), "Language: English");
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    QCOMPARE(m_speech->toldLanguage(), "en");
    root()->setProperty("german", true);
    QCOMPARE(shows(), "Language: German");

    // Chosen here, and a save does not take it back, though the scene begins in
    // German again
    root()->setProperty("german", false);
    choose("English");
    QTRY_COMPARE(shows(), "Language: English");
    scene(2);
    QTRY_COMPARE(root()->property("version").toInt(), 2);
    QTest::qWait(50);
    QCOMPARE(shows(), "Language: English");
    root()->setProperty("german", false);
    root()->setProperty("german", true);
    QCOMPARE(shows(), "Language: German");

    // The other sandbox says nothing
    m_loader->restartSandbox(1);
    QTRY_COMPARE(root()->property("version").toInt(), 100);
    QTRY_COMPARE(shows(), "Language: as spoken");
}

void TestAgentMode::theLanguageOfAnotherSandbox()
{
    const auto scene = [&](const char* folder, const QByteArray& language) {
        write(m_dir->filePath(QLatin1String(folder) + "/Sandbox.qml"),
              "import QtQuick\nItem { property int version: 1; property string agentLanguage: \"" + language + "\" }\n");
    };
    const auto shows = [&] { return button("agentLanguage")->text(); };
    scene("one", "de");
    scene("two", "en");
    start();
    QTRY_COMPARE(shows(), "Language: German");
    // Without a save, there and back
    m_loader->restartSandbox(1);
    QTRY_COMPARE(shows(), "Language: English");
    QCOMPARE(root()->property("agentLanguage").toString(), "en");
    m_loader->restartSandbox(0);
    QTRY_COMPARE(shows(), "Language: German");
    // What was chosen holds for the other one as well
    choose("English");
    QTRY_COMPARE(shows(), "Language: English");
    m_loader->restartSandbox(1);
    m_loader->restartSandbox(0);
    QTRY_COMPARE(root()->property("agentLanguage").toString(), "de");
    QCOMPARE(shows(), "Language: English");
}

void TestAgentMode::aVoiceIsChangedWithoutANewStart()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    settingsFile(*m_dir, m_agent->port(), m_speech->port(), {{"de", "anna"}, {"en", "cleo"}, {"nl", "dirk"}});
    emit button("agentLanguage")->menu()->aboutToShow();
    QCOMPARE(languages(), QStringList({"German", "English", "Dutch", "*As spoken"}));
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->sentence("So.");
    QTRY_COMPARE(m_speech->spoken.size(), 1);
    QCOMPARE(m_speech->spoken.last()["voice"].toString(), "cleo");
}

void TestAgentMode::aServiceThatIsNotThere()
{
    m_speech->close();
    start();
    QTRY_VERIFY2(line().startsWith("The speech service is not there"), qPrintable(line()));
    press(TalkKey::kKey);
    QVERIFY(!sound()->recording());
    release(TalkKey::kKey);
    // The scene goes on
    press(Qt::Key_A);
    release(Qt::Key_A);
    QCOMPARE(told(), QString("+%1: -%1").arg(Qt::Key_A));
    QVERIFY(m_speech->listen());
    QTRY_VERIFY_WITH_TIMEOUT(line().startsWith("Hold "), 8000);
    m_agent->close();
    QTRY_VERIFY2(line().startsWith("The agent's service is not there"), qPrintable(line()));
}

void TestAgentMode::silenceIsNotAsked()
{
    QByteArray silent = toneWav(1000);
    silent.replace(44, silent.size() - 44, QByteArray(silent.size() - 44, '\0'));
    write(m_dir->filePath("spoken.wav"), silent);
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("silence and nothing else"));
    holdAndLetGo();
    QVERIFY(shown("agentNotice").contains("heard nothing"));
    QTest::qWait(100);
    QCOMPARE(m_speech->recordings.size(), 0);
}

void TestAgentMode::withoutTheOptionNothingIsThere()
{
    start(false);
    QVERIFY(!m_window->agent());
    QVERIFY(!m_window->findChild<QWidget*>("agentBar"));
    QVERIFY(!m_window->findChild<QWidget*>("agentCard"));
    // The key is the scene's
    press(TalkKey::kKey);
    release(TalkKey::kKey);
    QCOMPARE(told(), QString("+%1:alt -%1").arg(Qt::Key_Alt));
    QCOMPARE(m_agent->heard.size(), 0);
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    TestAgentMode test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_agent_mode.moc"
