// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Talking to an agent at the loader's window (#761): the real window with a
// sandbox that is really loaded again, the key pressed as the system presses
// it, services that follow a script, a file in place of the microphone and
// playback at volume 0. Nobody is recorded, nothing is heard, no model runs.

#include "agentcarry.h"
#include "agentglide.h"
#include "agentmode.h"
#include "agentpicture.h"
#include "agentplace.h"
#include "agentpresence.h"
#include "agentstay.h"
#include "agentview.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"
#include "mainwindow.h"
#include "scriptedservices.h"

#include <clayanchor.h>
#include <clayscenecapture.h>
#include <claythings.h>

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QJSValue>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQmlListReference>
#include <QQuickItem>
#include <QQuickWidget>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTest>
#include <QVector2D>
#include <QVector4D>
#include <QtMath>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

Q_DECLARE_METATYPE(AgentLook)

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

// In 3D, with things that have a name
const char* kScene = R"(import QtQuick
import QtQuick3D
Item {
    property int version: %1
    readonly property alias scene: view.scene
    readonly property alias view: view
    property int presses: 0
    property int moves: 0
    function told() { return "" }
    MouseArea { anchors.fill: parent; onPressed: parent.presses++; onPositionChanged: parent.moves++ }
    View3D {
        id: view
        anchors.fill: parent
        camera: PerspectiveCamera { y: 160; z: 400; eulerRotation.x: -10 }
        Node { objectName: "hall"; Node { objectName: "pump_2"; x: -200; Model { source: "#Cube"; y: 50 } } }
        Node { objectName: "door"; x: 300; z: -200 }
    }
}
)";

// A cube with another colour on each side, a tall thing whose own place is at its
// foot, and a label over the scene
const char* kSides = R"(import QtQuick
import QtQuick3D
Item {
    property int version: 1
    readonly property alias view: view
    readonly property alias eye: eye
    component Side: Model {
        property color tint
        source: "#Rectangle"
        materials: PrincipledMaterial { baseColor: tint; lighting: PrincipledMaterial.NoLighting }
    }
    View3D {
        id: view
        anchors.fill: parent
        environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#203040" }
        camera: PerspectiveCamera { id: eye; y: 50; z: 400 }
        Node {
            objectName: "cube"
            y: 50
            Side { z: 50; tint: "#ff0000" }
            Side { z: -50; eulerRotation.y: 180; tint: "#0000ff" }
            Side { x: 50; eulerRotation.y: 90; tint: "#00ff00" }
            Side { y: 50; eulerRotation.x: -90; tint: "#ffff00" }
        }
        Node { objectName: "mast"; x: -2000; Side { y: 1000; scale: Qt.vector3d(3, 20, 1); tint: "#ff00ff" } }
    }
    Rectangle { width: parent.width / 4; height: parent.height / 4; color: "#ffffff" }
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

// A thing as a box, as a ray meets it
struct Thing { QVector3D low, high; };
Q_DECLARE_METATYPE(Thing)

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
    void aClickClosesTheText();
    void whatIsNoClickOnTheTextIsTheScenes();
    void aLongTextIsScrolledAndClosed();
    void theSameTroubleShowsTheTextAgain();
    void aTapEndsTheAnswerWhenTheAgentHasGone();
    void aTapLeavesWhatIsSaidAboutTheMicrophone();
    void aNewQuestionEndsTheOldAnswer();
    void aSaveTouchesNeitherSoundNorText();
    void anotherSandboxIsAnotherConversation();
    void theSwitchForFiles();
    void theSwitchForTheWeb();
    void theSwitchForPictures();
    void aPictureOfAWindow();
    void aPictureThatCannotBeTaken_data();
    void aPictureThatCannotBeTaken();
    void aPictureAfterAChange();
    void aLargePicture();
    void theChoiceOfTheLanguage();
    void theChoiceFollowsTheScene();
    void theLanguageOfAnotherSandbox();
    void aVoiceIsChangedWithoutANewStart();
    void aServiceThatIsNotThere();
    void silenceIsNotAsked();
    void withoutTheOptionNothingIsThere();

    void aCharacterStandsInAScene();
    void whatItDoesIsTold();
    void itPointsAtWhatTheAnswerMarks();
    void itPointsWhereTheyPointed();
    void itsArmGoesThere();
    void oneAfterTheOther_data();
    void oneAfterTheOther();
    void aLastShortWordIsShownAsWell();
    void itsArmIsNotOutForWhatComesNext();
    void aStoppedAnswerAndANewQuestion();
    void aSaveLeavesItWhereItIs();
    void withoutTheServiceNobodyStandsThere();
    void besideTheStart_data();
    void besideTheStart();
    void besideThem_data();
    void besideThem();
    void itStandsWhereTheyStand_data();
    void itStandsWhereTheyStand();
    void itDoesNotStandOnATableThatIsNotMarked();
    void whenItComesAlong_data();
    void whenItComesAlong();
    void itComesToRest();
    void whoWalksHasItBeforeThem();
    void itGoesAroundThem_data();
    void itGoesAroundThem();
    void itTurnsBackBehindThem();
    void whereItIsPutDown_data();
    void whereItIsPutDown();
    void itIsNeverPutIntoAThing();
    void whatIsSeenIsInItsWayAsWell();
    void itFollowsTheHand();
    void aDragPutsItElsewhere();
    void aShortPressDoesNothing();
    void whatIsNearerThanItIsPressed();
    void whatIsOpenHasThePress();
    void itStaysWhereItWasPut();
    void itComesWhenTheCameraHasGone();
    void whoHasItKeepsIt();
    void itGoesWhileItIsHeld();
    void atTheEdgeOfThePicture_data();
    void atTheEdgeOfThePicture();
    void whatIsNotMarkedIsInTheWayAsWell_data();
    void whatIsNotMarkedIsInTheWayAsWell();
    void whoStepsUpLeavesItWhereItIs();
    void theTextStandsOverItsHead();
    void onScreenItStandsWhereItIsSeen_data();
    void onScreenItStandsWhereItIsSeen();
    void onScreenItStandsBesideATable_data();
    void onScreenItStandsBesideATable();
    void onScreenItIsPutWhereItIsSeen_data();
    void onScreenItIsPutWhereItIsSeen();
    void onScreenAPictureFromAPlace_data();
    void onScreenAPictureFromAPlace();
    void onScreenTheirOwnViewStays();
    void onScreenWhatAHeadsetSees();
    void onScreenATextureIsRead();
    void onScreenThePlaceTheyPointAt_data();
    void onScreenThePlaceTheyPointAt();

private:
    // A question that waits, from an agent that may take pictures
    void askWithPictures(const QByteArray& sandbox);
    // What the service gets for it
    QJsonObject picture(const QJsonObject& wish);
    static QImage imageOf(const QJsonObject& reply)
    {
        return QImage::fromData(QByteArray::fromBase64(reply["data"].toString().toLatin1()));
    }
    // JPEG is not exact
    static bool isNear(const QColor& a, const QColor& b)
    {
        return qAbs(a.red() - b.red()) < 24 && qAbs(a.green() - b.green()) < 24 && qAbs(a.blue() - b.blue()) < 24;
    }
    int m_wishes = 0;
    void startIn3D();
    // The same with a floor, and with these things on it
    void startOnAFloor(const QList<Thing>& things = {});
    AgentPresence* presence() { return m_window->agent()->presence(); }
    // Where this place of the scene is in the window
    QPoint pixelOf(const QVector3D& place);
    // Once it is drawn where it was put
    QPoint chest()
    {
        [&] { QTRY_VERIFY(!figure()->glides() && figure()->at() == figure()->pose().at); }();
        return pixelOf(figure()->at() + QVector3D(0, 70, 0));
    }
    void drag(const QPoint& from, const QPoint& to, int steps = 10);
    static bool isAt(const QVector3D& place, const QVector3D& there) { return (place - there).length() < 4; }
    // How many characters are in the scene that is shown
    int characters()
    {
        const QQmlListReference all(root()->property("scene").value<QObject*>(), "children");
        int found = 0;
        for (int i = 0; i < all.count(); ++i)
            found += all.at(i)->objectName() == "agent";
        return found;
    }
    AgentFigure* figure() { return m_window->agent()->figure(); }
    QVector3D pointsTo() { return figure()->pointsTo().value<QVector3D>(); }
    // One picture of the character: what its body does
    struct Moment
    {
        qint64 ms = 0;
        QString step, gesture;
        float yaw = 0, head = 0;
        float fromListener = 0, fromThing = 0;  // degrees its body is turned away from them
        bool beam = false;
    };
    void watch();
    // The steps in their order, and for how long each
    QList<std::pair<QString, qint64>> steps() const;
    // Never two things at once, whatever it is asked to do
    void checkMoments() const;
    QList<Moment> m_moments;
    struct Person;
    // All of them at once, each with a character of their own, for so many seconds
    void goOn(const std::vector<std::unique_ptr<Person>>& people, float length);
    // On a real screen the windows of other tests take the focus: `active` is only
    // for what needs the keyboard
    void start(bool agent = true, bool active = true);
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

void TestAgentMode::start(bool agent, bool active)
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
    QVERIFY(active ? QTest::qWaitForWindowActive(m_window.get()) : QTest::qWaitForWindowExposed(m_window.get()));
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
    // There is no place in a scene without a 3D view, and nowhere to stand
    QVERIFY(!m_agent->heardOf("ask").last().contains("from"));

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

// The rest of the answer stays closed and is heard, and what is new shows (#811)
void TestAgentMode::aClickClosesTheText()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    m_speech->toneMs = 1500;
    auto* card = m_window->findChild<AgentCard*>("agentCard");
    const auto middle = [&] { return card->mapTo(m_window.get(), card->rect().center()); };
    holdAndLetGo();
    QTRY_COMPARE(shown("agentQuestion"), "What is this?");
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);

    // While it thinks: closed until there is an answer
    QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {}, middle());
    QVERIFY(!card->isVisible());
    m_agent->state("searching");
    QTRY_VERIFY(line().contains("searches"));
    QVERIFY(!card->isVisible());
    m_agent->state("writing");
    m_agent->sentence("That is a pump.");
    QTRY_COMPARE(shown("agentAnswer"), "That is a pump.");
    QTRY_VERIFY(sound()->playing());

    // While it speaks, and with two clicks as with one
    QTest::mouseDClick(m_window->windowHandle(), Qt::LeftButton, {}, middle());
    QVERIFY(!card->isVisible());
    QVERIFY(sound()->playing());
    QCOMPARE(button("agentStop")->text(), "Stop");
    m_agent->sentence("It is off.");
    m_agent->end();
    QTRY_COMPARE(m_window->agent()->talk()->answer().trimmed(), "That is a pump. It is off.");
    QVERIFY(!card->isVisible());
    QTRY_VERIFY(line().startsWith("Hold "));
    QCOMPARE(m_speech->sentences(), QStringList({"That is a pump.", "It is off."}));
    QVERIFY(m_agent->heardOf("stop").isEmpty());
    QVERIFY(!card->isVisible());
    // There is none to be hidden
    QVERIFY(!button("agentStop")->isVisible());
    QCOMPARE(root()->property("clicks").toInt(), 0);

    // The same question once more
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    QCOMPARE(shown("agentQuestion"), "What is this?");
    // And a click where the text was is the scene's again
    const QPoint place = middle();
    QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {}, place);
    QCOMPARE(root()->property("clicks").toInt(), 0);
    QTest::qWait(QApplication::doubleClickInterval() + 50);
    QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {}, place);
    QCOMPARE(root()->property("clicks").toInt(), 1);

    // An answer that is closed and then breaks off says so
    m_agent->sentence("That is");
    QTRY_COMPARE(shown("agentAnswer"), "That is");
    QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {}, middle());
    QVERIFY(!card->isVisible());
    m_agent->end("failed", "The limit is reached.");
    QTRY_VERIFY(shown("agentNotice").contains("The limit is reached."));
    QCOMPARE(shown("agentAnswer"), "That is");
}

void TestAgentMode::whatIsNoClickOnTheTextIsTheScenes()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    holdAndLetGo();
    QTRY_COMPARE(shown("agentQuestion"), "What is this?");
    auto* card = m_window->findChild<AgentCard*>("agentCard");
    const QPoint middle = card->mapTo(m_window.get(), card->rect().center());
    auto* window = m_window->windowHandle();
    const auto clicks = [&] { return root()->property("clicks").toInt(); };
    // A drag has its press before it moves on
    QTest::mousePress(window, Qt::LeftButton, {}, middle);
    QCOMPARE(clicks(), 0);
    QTest::mouseMove(window, middle + QPoint(2, 0));
    QCOMPARE(clicks(), 0);
    QTest::mouseMove(window, middle + QPoint(40, -20));
    QCOMPARE(clicks(), 1);
    QTest::mouseRelease(window, Qt::LeftButton, {}, middle + QPoint(40, -20));
    QVERIFY(card->isVisible());
    // Beside it
    QTest::mouseClick(window, Qt::LeftButton, {}, QPoint(20, 20));
    QCOMPARE(clicks(), 2);
    QVERIFY(card->isVisible());
}

void TestAgentMode::aLongTextIsScrolledAndClosed()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->state("writing");
    m_agent->send({{"type", "text"}, {"id", m_agent->id()}, {"text", QString("many words ").repeated(300)}});
    auto* card = m_window->findChild<AgentCard*>("agentCard");
    auto* bar = card->findChild<QScrollArea*>()->verticalScrollBar();
    QTRY_VERIFY(bar->isVisible() && bar->maximum() > 0);
    const auto in = [&](const QWidget* widget) { return widget->mapTo(m_window.get(), widget->rect().center()); };
    const int end = bar->value();
    QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {}, bar->mapTo(m_window.get(), QPoint(bar->width() / 2, 12)));
    QVERIFY(card->isVisible());
    QVERIFY(bar->value() < end);
    QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {}, in(card));
    QVERIFY(!card->isVisible());
    QCOMPARE(root()->property("clicks").toInt(), 0);
}

void TestAgentMode::theSameTroubleShowsTheTextAgain()
{
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    auto* card = m_window->findChild<AgentCard*>("agentCard");
    for (int i = 0; i < 2; ++i) {
        emit sound()->failed("the microphone is not there");
        QCOMPARE(shown("agentNotice"), "The microphone is not there");
        QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {},
                          card->mapTo(m_window.get(), card->rect().center()));
        QVERIFY(!card->isVisible());
    }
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

void TestAgentMode::askWithPictures(const QByteArray& sandbox)
{
    write(m_dir->filePath("one/Sandbox.qml"), sandbox);
    m_agent->canTakePictures = true;
    start(true, false);
    QTRY_VERIFY(line().startsWith("Hold "));
    m_window->agent()->talk()->setMayTakePictures(true);
    m_window->agent()->askAbout(toneWav(400), {});
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
}

QJsonObject TestAgentMode::picture(const QJsonObject& wish)
{
    const QString name = QStringLiteral("r%1").arg(++m_wishes);
    m_agent->request(name, "picture", wish);
    [[maybe_unused]] const bool came = QTest::qWaitFor([&] { return !m_agent->replyTo(name).isEmpty(); }, 10000);
    return m_agent->replyTo(name);
}

void TestAgentMode::theSwitchForPictures()
{
    // With a service that knows nothing of them there is none
    start();
    auto* may = button("agentMayPicture");
    QVERIFY(may->isHidden());
    m_window.reset();
    m_loader.reset();

    m_agent->close();
    m_agent->canTakePictures = true;
    QVERIFY(m_agent->listen());
    start();
    may = button("agentMayPicture");
    QTRY_VERIFY(!may->isHidden());
    QVERIFY(!may->isChecked());
    QTRY_VERIFY2(line().startsWith("Hold "), qPrintable(line()));
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    QCOMPARE(picture({})["failed"], QJsonValue("notAllowed"));
    QVERIFY(!line().contains("picture"));

    QTest::mouseClick(may, Qt::LeftButton);
    QVERIFY(may->isChecked());
    QTRY_COMPARE(m_agent->heardOf("permit").size(), 1);
    QCOMPARE(m_agent->heardOf("permit").first()["mayTakePictures"], QJsonValue(true));
    QVERIFY(!button("agentMayChange")->isChecked());
    // The line says it at once, and after the answer until the next question
    QVERIFY(picture({}).contains("data"));
    QCOMPARE(line(), "The agent took a picture of the scene ...");
    QVERIFY(picture({}).contains("data"));
    m_agent->sentence("That is nothing.");
    m_agent->end();
    QTRY_VERIFY(line().startsWith("Hold "));
    QVERIFY2(line().endsWith("It took 2 pictures of the scene"), qPrintable(line()));
    if (qEnvironmentVariableIsSet("CLAY_AGENT_PICTURES"))
        m_window->grab().save(qEnvironmentVariable("CLAY_AGENT_PICTURES") + "/pictures.png");
    holdAndLetGo();
    QVERIFY2(!line().contains("picture"), qPrintable(line()));
}

void TestAgentMode::aPictureOfAWindow()
{
    askWithPictures(R"(import QtQuick
Rectangle { color: "#ff0000"; Rectangle { width: parent.width / 2; height: parent.height; color: "#0000ff" } })");
    const auto reply = picture({});
    QCOMPARE(reply["what"], QJsonValue("picture"));
    QCOMPARE(reply["mime"], QJsonValue("image/jpeg"));
    const QImage image = imageOf(reply);
    QCOMPARE(image.size(), QSize(reply["width"].toInt(), reply["height"].toInt()));
    QVERIFY(qMax(image.width(), image.height()) <= AgentPictures::kSide);
    // All of the window, in its shape
    const auto* shown = qobject_cast<QQuickItem*>(root());
    QVERIFY(qAbs(double(image.width()) / image.height() - shown->width() / shown->height()) < 0.02);
    QVERIFY(isNear(image.pixelColor(image.width() / 4, image.height() / 2), "#0000ff"));
    QVERIFY(isNear(image.pixelColor(image.width() * 3 / 4, image.height() / 2), "#ff0000"));
    // No place in a scene without a third dimension
    QVERIFY(!reply.contains("from"));
    QCOMPARE(picture({{"from", QJsonArray{0, 0, 9}}, {"at", QJsonArray{0, 0, 0}}})["failed"], QJsonValue("noScene"));
}

void TestAgentMode::aPictureThatCannotBeTaken_data()
{
    QTest::addColumn<QJsonObject>("wish");
    QTest::addColumn<QString>("failed");
    const QJsonArray here{0, 160, 400};
    QTest::newRow("a thing that is not there") << QJsonObject{{"from", here}, {"at", "pump_7"}} << "notFound";
    QTest::newRow("this, and they point at nothing") << QJsonObject{{"from", here}, {"at", "this"}} << "notFound";
    QTest::newRow("no way to look") << QJsonObject{{"from", here}} << "notUnderstood";
    QTest::newRow("two numbers") << QJsonObject{{"from", QJsonArray{1, 2}}, {"at", "door"}} << "notUnderstood";
    QTest::newRow("no numbers") << QJsonObject{{"from", here}, {"at", QJsonArray{"a", "b", "c"}}} << "notUnderstood";
    QTest::newRow("beyond everything") << QJsonObject{{"from", QJsonArray{1e30, 0, 0}}, {"at", "door"}} << "notUnderstood";
    QTest::newRow("the same place") << QJsonObject{{"from", here}, {"at", here}} << "notUnderstood";
    QTest::newRow("an object") << QJsonObject{{"at", QJsonObject()}} << "notUnderstood";
}

void TestAgentMode::aPictureThatCannotBeTaken()
{
    QFETCH(QJsonObject, wish);
    QFETCH(QString, failed);
    askWithPictures(QByteArray(kScene).replace("%1", "1"));
    const auto reply = picture(wish);
    QCOMPARE(reply["failed"].toString(), failed);
    QVERIFY(!reply["message"].toString().isEmpty());
    QVERIFY(!reply.contains("data"));
    // And the next one is
    QVERIFY(picture({}).contains("data"));
    QVERIFY(line().contains("took a picture"));
}

void TestAgentMode::aPictureAfterAChange()
{
    const auto scene = [](const char* color) {
        return QByteArray("import QtQuick\nRectangle { property int version: 1; color: \"") + color + "\" }\n";
    };
    askWithPictures(scene("#ff0000"));
    const auto middle = [&](const QJsonObject& reply) {
        const QImage image = imageOf(reply);
        return image.pixelColor(image.width() / 2, image.height() / 2);
    };
    QVERIFY(isNear(middle(picture({})), "#ff0000"));
    // The service says so once the file is written, and asks at once: the scene is
    // still the one before
    const auto change = [&](const QByteArray& content) {
        write(m_dir->filePath("one/Sandbox.qml"), content);
        m_agent->send({{"type", "changed"}, {"id", m_agent->id()}, {"path", "Sandbox.qml"}});
    };
    change(scene("#00ff00"));
    auto reply = picture({});
    QVERIFY(isNear(middle(reply), "#00ff00"));
    QVERIFY(!reply.contains("old"));
    // One that does not load leaves the scene before, and that is said
    change("import QtQuick\nRectangle { color: }\n");
    reply = picture({});
    QVERIFY(isNear(middle(reply), "#00ff00"));
    QCOMPARE(reply["old"], QJsonValue(true));
    // A file that nobody loads: it does not wait for ever
    write(m_dir->filePath("one/notes.txt"), "nothing");
    m_agent->send({{"type", "changed"}, {"id", m_agent->id()}, {"path", "notes.txt"}});
    QVERIFY(picture({}).contains("data"));
}

// Of what does not get smaller as JPEG, too, a message holds no more than it may
void TestAgentMode::aLargePicture()
{
    QImage noise(1024, 1024, QImage::Format_RGB32);
    quint32 seed = 1;
    for (int y = 0; y < noise.height(); ++y)
        for (int x = 0; x < noise.width(); ++x)
            noise.setPixel(x, y, 0xff000000 | (seed = seed * 1664525 + 1013904223) >> 8);
    for (const qsizetype most : {qsizetype(1000000), qsizetype(200000), qsizetype(60000)}) {
        const auto reply = AgentPictures::written(noise, most);
        QVERIFY(!reply.isEmpty());
        QVERIFY(reply["data"].toString().size() <= most);
        QCOMPARE(imageOf(reply).size(), QSize(reply["width"].toInt(), reply["height"].toInt()));
    }
    QVERIFY(AgentPictures::written(noise, 100).isEmpty());
}

void TestAgentMode::onScreenAPictureFromAPlace_data()
{
    QTest::addColumn<QJsonObject>("wish");
    QTest::addColumn<QColor>("middle");
    const QJsonArray cube{0, 50, 0};
    QTest::newRow("from behind") << QJsonObject{{"from", QJsonArray{0, 50, -400}}, {"at", cube}} << QColor("#0000ff");
    QTest::newRow("from the side") << QJsonObject{{"from", QJsonArray{400, 50, 0}}, {"at", cube}} << QColor("#00ff00");
    QTest::newRow("from straight above") << QJsonObject{{"from", QJsonArray{0, 500, 0}}, {"at", cube}} << QColor("#ffff00");
    QTest::newRow("a thing by its name") << QJsonObject{{"from", QJsonArray{0, 50, -400}}, {"at", "cube"}} << QColor("#0000ff");
    // From very near and from very far, where their own camera shows nothing
    QTest::newRow("from very near") << QJsonObject{{"from", QJsonArray{0, 50, -55}}, {"at", cube}} << QColor("#0000ff");
    QTest::newRow("from very far") << QJsonObject{{"from", QJsonArray{0, 1000, 12000}}, {"at", QJsonArray{-2000, 1000, 0}}}
                                   << QColor("#ff00ff");
    // Its middle, which is a thousand over its own place
    QTest::newRow("the middle of a tall one") << QJsonObject{{"from", QJsonArray{-2000, 1000, 1500}}, {"at", "mast"}} << QColor("#ff00ff");
    QTest::newRow("another way from where they are") << QJsonObject{{"at", "mast"}} << QColor("#ff00ff");
}

void TestAgentMode::onScreenAPictureFromAPlace()
{
    if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
        QSKIP("nothing is drawn here");
    QFETCH(QJsonObject, wish);
    QFETCH(QColor, middle);
    askWithPictures(kSides);
    QTRY_VERIFY(figure()->character());
    const auto reply = picture(wish);
    const QImage image = imageOf(reply);
    QCOMPARE(image.size(), QSize(1024, 768));
    const QColor seen = image.pixelColor(512, 384);
    if (qEnvironmentVariableIsSet("CLAY_AGENT_PICTURES"))
        image.save(qEnvironmentVariable("CLAY_AGENT_PICTURES") + "/" + QTest::currentDataTag() + ".png");
    QVERIFY2(isNear(seen, middle), qPrintable(seen.name() + " " + reply["message"].toString()));
    // Of the scene alone, and with its sky
    QVERIFY(!isNear(image.pixelColor(20, 20), "#ffffff"));
    if (wish.contains("from"))
        QCOMPARE(reply["from"], wish["from"]);
    else
        QCOMPARE(reply["from"], QJsonValue(QJsonArray{0, 50, 400}));
}

void TestAgentMode::onScreenTheirOwnViewStays()
{
    if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
        QSKIP("nothing is drawn here");
    askWithPictures(kSides);
    QTRY_VERIFY(figure()->character());
    auto* widget = m_window->findChild<HotReloadContainer*>()->findChild<QQuickWidget*>();
    auto* view = root()->property("view").value<QObject*>();
    auto* eye = root()->property("eye").value<QObject*>();
    // The character moves, so it is out of this
    figure()->character()->setProperty("visible", false);
    QTest::qWait(300);
    const QImage before = widget->grabFramebuffer();
    QVERIFY(isNear(before.pixelColor(before.width() / 2, before.height() / 2), "#ff0000"));

    // What they see now, the label over the scene included
    const auto own = picture({});
    const QImage seen = imageOf(own);
    QVERIFY(isNear(seen.pixelColor(20, 20), "#ffffff"));
    QVERIFY(isNear(seen.pixelColor(seen.width() / 2, seen.height() / 2), "#ff0000"));
    QCOMPARE(own["from"], QJsonValue(QJsonArray{0, 50, 400}));
    QCOMPARE(own["way"], QJsonValue(QJsonArray{0, 0, -1}));

    // Every picture of theirs that is drawn meanwhile
    int drawn = 0, others = 0;
    const auto look = [&] {
        const QImage now = widget->grabFramebuffer();
        ++drawn;
        others += now != before;
    };
    for (int i = 0; i < 5; ++i) {
        const QString name = QStringLiteral("m%1").arg(i);
        m_agent->request(name, "picture", {{"from", QJsonArray{0, 50, -400 - i * 10}}, {"at", "cube"}});
        QElapsedTimer since;
        since.start();
        while (m_agent->replyTo(name).isEmpty() && since.elapsed() < 5000) {
            QTest::qWait(1);
            look();
        }
        QVERIFY(isNear(imageOf(m_agent->replyTo(name)).pixelColor(512, 384), "#0000ff"));
    }
    QTest::qWait(50);
    look();
    QVERIFY2(drawn > 5, qPrintable(QString::number(drawn)));
    QCOMPARE(others, 0);
    QCOMPARE(eye->property("position").value<QVector3D>(), QVector3D(0, 50, 400));
    QCOMPARE(view->property("camera").value<QObject*>(), eye);
    // Nothing of it stays in their window
    for (const auto* item : widget->quickWindow()->contentItem()->childItems())
        QCOMPARE(item, qobject_cast<QQuickItem*>(root()));

    // While the scene is loaded again, and when the window closes
    for (int i = 0; i < 3; ++i)
        m_agent->request(QStringLiteral("s%1").arg(i), "picture", {{"from", QJsonArray{0, 50, -400}}, {"at", "cube"}});
    m_window->findChild<HotReloadContainer*>()->hotReload();
    QTRY_VERIFY_WITH_TIMEOUT(m_agent->replyTo("s2").contains("data"), 10000);
    QVERIFY(m_agent->replyTo("s0").contains("data") && m_agent->replyTo("s1").contains("data"));
    m_agent->request("last", "picture", {{"from", QJsonArray{0, 50, -400}}, {"at", "cube"}});
    QTest::qWait(5);
    m_window.reset();
}

// Drawn here, from where their head is
void TestAgentMode::onScreenWhatAHeadsetSees()
{
    if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
        QSKIP("nothing is drawn here");
    askWithPictures(kSides);
    AgentPresence::Asker asker;
    asker.inHeadset = true;
    m_window->agent()->pictures()->setAsker([&] { return asker; });
    // Not found yet, or gone
    QCOMPARE(picture({})["failed"], QJsonValue("notThere"));
    QVERIFY(picture({{"from", QJsonArray{0, 50, 400}}, {"at", "cube"}}).contains("data"));
    // Behind it, with the head on one side: what is up for them is up in the picture
    asker.look = AgentLook{{0, 50, -300}, QQuaternion::fromEulerAngles(0, 180, 0)};
    const QImage behind = imageOf(picture({}));
    QCOMPARE(behind.size(), QSize(1024, 768));
    QVERIFY(isNear(behind.pixelColor(512, 384), "#0000ff"));
    QVERIFY(isNear(behind.pixelColor(20, 384), "#203040"));
    asker.look = AgentLook{{0, 250, 0}, QQuaternion::fromEulerAngles(-90, 0, 0)};
    QVERIFY(isNear(imageOf(picture({})).pixelColor(512, 384), "#ffff00"));
}

// A person at 0 100 500 who looks along -z, at things that stand in the middle
void TestAgentMode::onScreenThePlaceTheyPointAt_data()
{
    QTest::addColumn<QByteArray>("thing");
    QTest::addColumn<QVector3D>("on");      // a place they see, and point at
    QTest::addColumn<QVector3D>("normal");
    QTest::addColumn<QString>("name");
    QTest::newRow("a floor") << QByteArray("Model { source: \"#Rectangle\"; objectName: \"Floor\"; eulerRotation.x: -90; "
                                           "scale: Qt.vector3d(10, 10, 1); pickable: true }")
                             << QVector3D(60, 0, 100) << QVector3D(0, 1, 0) << "Floor";
    QTest::newRow("a wall without a name") << QByteArray("Model { source: \"#Cube\"; scale: Qt.vector3d(4, 4, 1) }")
                                           << QVector3D(120, 130, 50) << QVector3D(0, 0, 1) << "";
    QTest::newRow("a part of a thing") << QByteArray("Node { objectName: \"house\"; y: 50; Model { source: \"#Cube\"; pickable: true } }")
                                       << QVector3D(20, 60, 50) << QVector3D(0, 0, 1) << "house";
    QTest::newRow("a slope") << QByteArray("Model { source: \"#Cube\"; objectName: \"ramp\"; eulerRotation.x: 30; "
                                           "scale: Qt.vector3d(4, 1, 4) }")
                             << QVector3D(0, 50 * std::cos(M_PI / 6), 50 * std::sin(M_PI / 6))
                             << QVector3D(0, std::cos(M_PI / 6), std::sin(M_PI / 6)) << "ramp";
    // As high as it is wide is another way than its scale has it
    QTest::newRow("a flat hill") << QByteArray("Model { source: \"#Cone\"; objectName: \"hill\"; scale: Qt.vector3d(4, 1, 4) }")
                                 << QVector3D(0, 50, 100) << QVector3D(0, 2, 1).normalized() << "hill";
    QTest::newRow("a sign before a wall") << QByteArray("Node { z: 200; Rectangle { objectName: \"sign\"; x: -100; y: -100; width: 200; height: 200 } }\n"
                                                        "Model { source: \"#Cube\"; objectName: \"wall\"; scale: Qt.vector3d(9, 9, 1); pickable: true }")
                                          << QVector3D(30, 40, 200) << QVector3D(0, 0, 1) << "sign";
    // What is marked as pickable is no nearer for that (#775)
    const QByteArray paint = "materials: PrincipledMaterial { baseColor: \"#7d8a72\" }";
    const QByteArray floor = "Model { source: \"#Rectangle\"; objectName: \"Floor\"; eulerRotation.x: -90; "
                             "scale: Qt.vector3d(40, 40, 1); pickable: true; " + paint + " }\n";
    const QByteArray wall = "Model { source: \"#Cube\"; objectName: \"wall\"; scale: Qt.vector3d(4, 4, 1); " + paint + " }\n";
    const QVector3D onWall(120, 30, 50), ahead(0, 0, 1);
    QTest::newRow("a wall before a marked floor") << floor + wall << onWall << ahead << "wall";
    QTest::newRow("where something is called scene") << floor + wall + "Node { id: scene }\n" << onWall << ahead << "wall";
    QTest::newRow("a marked box before a wall") << wall + "Model { source: \"#Cube\"; objectName: \"box\"; x: 120; y: 30; z: 200; "
                                                          "pickable: true; " + paint + " }"
                                                << QVector3D(120, 30, 250) << ahead << "box";
    // To be picked, and nothing of it is seen
    QTest::newRow("a wall behind what is not drawn")
        << wall + "Model { source: \"#Cube\"; objectName: \"target\"; x: 120; z: 200; pickable: true }\n"
                  "Model { source: \"#Cube\"; objectName: \"clear\"; x: 120; z: 300; scale: Qt.vector3d(3, 3, 0.1); pickable: true; "
                  "materials: PrincipledMaterial { opacity: 0 } }"
        << onWall << ahead << "wall";
    // Through the corner of the box around it, where the hill itself is not
    QTest::newRow("a floor beside a hill") << floor + "Model { source: \"#Cone\"; objectName: \"hill\"; z: 100; "
                                                      "scale: Qt.vector3d(4, 1, 4); " + paint + " }"
                                           << QVector3D(190, 0, 250) << QVector3D(0, 1, 0) << "Floor";
    // From within its box, as in a room that is one model
    QTest::newRow("a floor in a large frame")
        << floor + "Model { objectName: \"frame\"; " + paint + "\n geometry: ProceduralMesh { "
                   "positions: [Qt.vector3d(-900, -10, -900), Qt.vector3d(-880, -10, -900), Qt.vector3d(-880, 800, 900)]; "
                   "indexes: [0, 1, 2] } }"
        << QVector3D(60, 0, 100) << QVector3D(0, 1, 0) << "Floor";
    QTest::newRow("marked instances before a floor")
        << floor + "Model { source: \"#Cube\"; objectName: \"crates\"; pickable: true; " + paint + "\n instancing: InstanceList { "
                   "instances: [InstanceListEntry { position: Qt.vector3d(120, 50, 0) }, InstanceListEntry { position: Qt.vector3d(-120, 50, 0) }] } }"
        << QVector3D(120, 30, 50) << ahead << "crates";
}

void TestAgentMode::onScreenThePlaceTheyPointAt()
{
    if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
        QSKIP("nothing is drawn here");
    QFETCH(QByteArray, thing);
    QFETCH(QVector3D, on);
    QFETCH(QVector3D, normal);
    QFETCH(QString, name);
    write(m_dir->filePath("one/Sandbox.qml"), R"(import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
Item {
    property int version: 1
    readonly property alias view: view
    View3D {
        id: view
        anchors.fill: parent; anchors.topMargin: 30
        camera: PerspectiveCamera { y: 100; z: 500 }
        )" + thing + "\n    }\n}\n");
    start(true, false);
    QTRY_VERIFY(line().startsWith("Hold "));
    auto* view = root()->property("view").value<QQuickItem*>();
    auto* widget = m_window->findChild<HotReloadContainer*>()->findChild<QQuickWidget*>();
    // Not the mouse of whoever sits here
    const auto pointed = [&] {
        QVector3D pixel;
        QMetaObject::invokeMethod(view, "mapFrom3DScene", Q_RETURN_ARG(QVector3D, pixel), Q_ARG(QVector3D, on));
        return ClayScene::pointedAt(qobject_cast<QQuickItem*>(root()), view->mapToScene(pixel.toPointF()),
                                    [widget] { widget->grabFramebuffer(); });
    };
    QTRY_VERIFY(!pointed().isNull());
    QTest::qWait(300);
    m_window->agent()->askAbout(toneWav(400), pointed());
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    const QJsonObject ask = m_agent->heardOf("ask").first();
    const QByteArray said = QJsonDocument(ask).toJson(QJsonDocument::Compact);
    const auto place = [](const QJsonValue& from) { return AgentPoses::place(from.toVariant()).value_or(QVector3D(1e6, 0, 0)); };
    // A pixel is some units deep on a floor
    QVERIFY2((place(ask["pointsAt"]["at"]) - on).length() < 4, said);
    QVERIFY2((place(ask["pointsAt"]["normal"]) - normal).length() < 0.05f, said);
    QVERIFY2(ask["pointsAt"]["name"].toString() == name, said);
    QCOMPARE(ask["pointsAt"].toObject().contains("name"), !name.isEmpty());
    QVERIFY2(ask["from"] == QJsonValue(QJsonArray{0, 100, 500}), said);
    // The scene is as it was
    QQmlExpression marked(qmlContext(root()), root(), "(function() { let n = 0; const count = of => { for (const c of of.children) "
                                                      "if (c.objectName !== 'agent') { if (c.pickable) ++n; count(c); } }; "
                                                      "count(view.scene); return n; })()");
    QCOMPARE(marked.evaluate().toInt(), int(thing.count("pickable: true")));
}

// How a picture is taken where the scene is in a VR view, whose window cannot be
// grabbed. Also with OpenGL, which has a texture the other way up.
void TestAgentMode::onScreenATextureIsRead()
{
    if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
        QSKIP("nothing is drawn here");
    write(m_dir->filePath("Texture.qml"), R"(import QtQuick
import QtQuick3D
Item {
    property alias view: view
    width: 200; height: 200
    View3D {
        id: view
        width: 64; height: 48; x: -80
        environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#0000ff" }
        camera: PerspectiveCamera { z: 300 }
        Model {
            source: "#Rectangle"; y: 500; scale: Qt.vector3d(20, 10, 1)
            materials: PrincipledMaterial { baseColor: "#ff0000"; lighting: PrincipledMaterial.NoLighting }
        }
    }
}
)");
    QQuickWidget window;
    window.setSource(QUrl::fromLocalFile(m_dir->filePath("Texture.qml")));
    QVERIFY(window.rootObject());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* view = window.rootObject()->property("view").value<QQuickItem*>();
    QImage got;
    int times = 0;
    ClayScene::readTexture(view, [&](const QImage& image) {
        got = image;
        ++times;
    });
    QTRY_COMPARE(times, 1);
    QCOMPARE(got.width() * 48, got.height() * 64);
    QVERIFY2(isNear(got.pixelColor(got.width() / 2, got.height() / 8), "#ff0000"), "above");
    QVERIFY2(isNear(got.pixelColor(got.width() / 2, got.height() * 7 / 8), "#0000ff"), "below");
    // Once, and an item that goes is no trouble
    window.quickWindow()->update();
    QTest::qWait(100);
    QCOMPARE(times, 1);
    ClayScene::readTexture(view, [&](const QImage&) { ++times; });
    delete view;
    window.quickWindow()->update();
    QTest::qWait(100);
    QCOMPARE(times, 1);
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
    // In the middle of a conversation the agent hears of it with the question
    QVERIFY(m_agent->heardOf("ask").last()["text"].toString().endsWith("(From now on answer in German.)"));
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

void TestAgentMode::startIn3D()
{
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "1"));
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTRY_VERIFY(figure()->character());
}

void TestAgentMode::aCharacterStandsInAScene()
{
    // Not in one without a 3D view
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTest::qWait(1500);
    QVERIFY(!figure()->character());
    QVERIFY(!figure()->pose().shown);

    write(m_dir->filePath("two/Sandbox.qml"), QByteArray(kScene).replace("%1", "100"));
    m_loader->setSbxIndex(1);
    QTRY_VERIFY(figure()->character());
    QCOMPARE(characters(), 1);
    // Of a person's size beside where a person would start, who is under the
    // camera and looks along -z; and it looks there
    const auto pose = figure()->pose();
    QCOMPARE(pose.size, 125);
    QCOMPARE(pose.at, QVector3D(80, 0, 180));
    QVERIFY(qAbs(pose.yaw - -19.98f) < 0.1f);
    // As high as it says, whatever its own units are. Asked after the wait: the
    // file that was just written may be loaded once more, and it is made anew.
    QTest::qWait(700);
    QTRY_VERIFY(figure()->character());
    auto* body = figure()->character()->property("body").value<QObject*>();
    QVERIFY(body);
    const auto neck = body->property("head").value<QObject*>()->property("scenePosition").value<QVector3D>();
    QVERIFY2(neck.y() > 90 && neck.y() < 125, qPrintable(QString::number(neck.y())));

    // And it goes with that sandbox
    m_loader->setSbxIndex(0);
    QTRY_VERIFY(!figure()->character());
}

void TestAgentMode::whatItDoesIsTold()
{
    startIn3D();
    const auto doing = [&] { return figure()->character()->property("doing").toInt(); };
    QCOMPARE(doing(), int(AgentPose::Resting));
    press(TalkKey::kKey);
    QCOMPARE(doing(), int(AgentPose::Listening));
    // To who asks: at this window, where its camera is
    QTRY_VERIFY(figure()->pose().sees);
    QCOMPARE(*figure()->pose().sees, QVector3D(0, 160, 400));
    QTest::qWait(400);
    release(TalkKey::kKey);
    // At once, before anything was understood
    QCOMPARE(doing(), int(AgentPose::Thinking));
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->state("thinking");
    m_agent->state("writing");
    QTest::qWait(100);
    QCOMPARE(doing(), int(AgentPose::Thinking));
    m_speech->toneMs = 800;
    m_agent->sentence("I paint it.");
    QTRY_COMPARE(doing(), int(AgentPose::Speaking));
    QTRY_VERIFY(figure()->mouthOpen() > 0.5);
    m_agent->state("changing");
    QTRY_COMPARE(doing(), int(AgentPose::Changing));
    // On the web, which is something else than thinking
    m_agent->state("searching");
    QTRY_COMPARE(doing(), int(AgentPose::Searching));
    m_agent->state("writing");
    m_agent->sentence("Done.");
    QTRY_COMPARE(doing(), int(AgentPose::Speaking));
    m_agent->end();
    QTRY_COMPARE(doing(), int(AgentPose::Resting));
    QTRY_COMPARE(figure()->mouthOpen(), 0.);

    // Stopped by a tap
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    QCOMPARE(doing(), int(AgentPose::Thinking));
    press(TalkKey::kKey);
    release(TalkKey::kKey);
    QCOMPARE(doing(), int(AgentPose::Resting));
}

void TestAgentMode::itPointsAtWhatTheAnswerMarks()
{
    startIn3D();
    m_speech->toneMs = 1200;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    // What there is came with the question, and nothing of the character itself
    const QString asked = m_agent->heardOf("ask").first()["text"].toString();
    QVERIFY2(asked.endsWith("[What has a name in the scene: hall, door, pump_2]"), qPrintable(asked));
    QCOMPARE(shown("agentQuestion"), "What is this?");
    m_agent->state("writing");
    m_agent->sentence("Look over there.");
    m_agent->sentence("[[pump_2]] That is a pump.");
    m_agent->sentence("[[no such thing]] And that is nothing.");
    m_agent->sentence("[[door]] That is the way out.");
    QTRY_VERIFY(sound()->playing());
    QVERIFY(pointsTo().isNull());
    auto* character = figure()->character();
    QTRY_COMPARE_WITH_TIMEOUT(pointsTo(), QVector3D(-200, 50, 0), 4000);
    // Its arm, and a beam from there to the pump
    auto* body = character->property("body").value<QObject*>();
    QTRY_COMPARE_WITH_TIMEOUT(body->property("gesture").toString(), "point", 3000);
    QTRY_VERIFY(character->property("points").toBool());
    QTRY_COMPARE_WITH_TIMEOUT(pointsTo(), QVector3D(300, 0, -200), 6000);
    QCOMPARE(shown("agentAnswer"), "Look over there. That is a pump. And that is nothing. That is the way out.");
    QCOMPARE(m_speech->sentences().at(1), "That is a pump.");
    m_agent->end();
    QTRY_COMPARE_WITH_TIMEOUT(body->property("gesture").toString(), "", 8000);
    QVERIFY(!character->property("points").toBool());
}

// Whatever the agent calls it: "this", its name, or that of the whole it is a part of
void TestAgentMode::itPointsWhereTheyPointed()
{
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "1").replace(
        "Node { objectName: \"door\";",
        "Node { objectName: \"pipe\"; x: -900 }\n"
        "Model { source: \"#Cube\"; objectName: \"pipe\"; x: 500; z: 300; Model { source: \"#Cube\"; objectName: \"flange\"; x: 100 } }\n"
        "Node { objectName: \"door\";"));
    start();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTRY_VERIFY(figure()->character());
    const QVector3D spot(612, 33, 300);
    m_speech->toneMs = 500;
    int asks = 0;
    const auto showsFor = [&](const QJsonValue& pointed, const QString& sentence) {
        emit m_window->agent()->talk()->hushed();
        [&] { QTRY_VERIFY(!figure()->pointsTo().canConvert<QVector3D>()); }();
        QMetaObject::invokeMethod(m_window->agent(), "askAbout", Q_ARG(QByteArray, toneWav(500)), Q_ARG(QJsonValue, pointed));
        ++asks;
        [&] { QTRY_COMPARE(m_agent->heardOf("ask").size(), asks); }();
        m_agent->sentence(sentence);
        m_agent->end();
        [&] { QTRY_VERIFY(figure()->pointsTo().canConvert<QVector3D>()); }();
        return pointsTo();
    };
    const auto pointed = [&](const char* name, const QVector3D& at) {
        return ClayScene::withPlace(QJsonObject{{"name", name}, {"kind", "Node"}}, at);
    };
    QCOMPARE(showsFor(pointed("pipe", spot), "[[this]] A pipe."), spot);
    QCOMPARE(showsFor(pointed("pipe", spot), "[[pipe]] A pipe."), spot);
    // A part, and the answer is about the whole
    QCOMPARE(showsFor(pointed("flange", QVector3D(600, 0, 300)), "[[pipe]] That belongs to a pipe."), QVector3D(600, 0, 300));
    // Something else than they pointed at: the one of its name that is nearest to
    // them, at 0 160 400
    QCOMPARE(showsFor(pointed("door", QVector3D(310, 90, -200)), "[[pipe]] Look at the pipe."), QVector3D(500, 0, 300));
    QCOMPARE(showsFor({}, "[[pipe]] There is a pipe."), QVector3D(500, 0, 300));
}

// To every side, however it is turned before, and high and low: the finger and the
// beam go to the place itself
void TestAgentMode::itsArmGoesThere()
{
    startIn3D();
    auto* character = figure()->character();
    character->setProperty("holdMs", 250);
    character->setProperty("listenerMs", 100);
    const QVector3D feet = figure()->at();
    const auto places = [&](const QString& what) {
        QQmlExpression expression(QQmlEngine::contextForObject(character), character, what);
        const QVariantList all = expression.evaluate().value<QJSValue>().toVariant().toList();
        QList<QVector3D> out;
        for (const QVariant& one : all)
            out << one.value<QVector3D>();
        return out;
    };
    int side = 0;
    // In an order that turns it far and near, to the left and to the right
    for (const int degrees : {0, 170, -170, 90, -90, 45, 180, -45, 135, -135}) {
        const float at = qDegreesToRadians(float(degrees)), far = side % 2 ? 900 : 180, high = side % 3 * 90;
        const QVector3D place = feet + QVector3D(std::sin(at) * far, high, std::cos(at) * far);
        ++side;
        figure()->hush();
        QTRY_COMPARE_WITH_TIMEOUT(character->property("step").toString(), "", 4000);
        figure()->say(toneWav(1500), place);
        QTRY_VERIFY_WITH_TIMEOUT(character->property("points").toBool(), 5000);
        QTest::qWait(100);
        const auto all = places("[(body.gestureHand === 'left' ? body.leftArm : body.rightArm).upperArm.scenePosition,"
                                " (body.gestureHand === 'left' ? body.leftArm : body.rightArm).hand.mapPositionToScene("
                                "(body.gestureHand === 'left' ? body.leftArm : body.rightArm).indexTip),"
                                " pointer.mapPositionToScene(Qt.vector3d(0, 0, 0)),"
                                " pointer.mapPositionToScene(Qt.vector3d(0, 0, -pointer._long))]");
        QCOMPARE(all.size(), 4);
        const auto off = [](const QVector3D& a, const QVector3D& b) {
            return qRadiansToDegrees(std::acos(qBound(-1.f, QVector3D::dotProduct(a.normalized(), b.normalized()), 1.f)));
        };
        const float arm = off(all[1] - all[0], place - all[0]);
        const QString said = QStringLiteral("to %1 degrees, %2 far, %3 high: the arm is %4 degrees off, the beam ends %5 away")
                                 .arg(degrees).arg(far).arg(high).arg(arm).arg((all[3] - place).length());
        QVERIFY2(arm < 12, qPrintable(said));
        QVERIFY2((all[3] - place).length() < 0.5f && (all[2] - all[1]).length() < 2, qPrintable(said));
    }
}

static float turned(float from, float to)
{
    return float(std::remainder(double(to - from), 360.0));
}

void TestAgentMode::watch()
{
    m_moments.clear();
    auto since = std::make_shared<QElapsedTimer>();
    since->start();
    connect(figure(), &AgentFigure::pictured, this, [this, since] {
        auto* character = figure()->character();
        if (!character)
            return;
        auto* body = character->property("body").value<QObject*>();
        Moment now;
        now.ms = since->elapsed();
        now.step = character->property("step").toString();
        now.gesture = body->property("gesture").toString();
        now.yaw = character->property("yaw").toFloat();
        now.head = character->property("headYaw").toFloat();
        now.beam = character->property("points").toBool();
        const auto from = [&](const QVector3D& place) {
            const QVector3D way = place - figure()->at();
            return std::abs(turned(now.yaw, float(qRadiansToDegrees(std::atan2(way.x(), way.z())))));
        };
        now.fromListener = from(QVector3D(0, 160, 400));
        now.fromThing = figure()->pointsTo().canConvert<QVector3D>() ? from(pointsTo()) : 0;
        m_moments << now;
    });
}

QList<std::pair<QString, qint64>> TestAgentMode::steps() const
{
    QList<std::pair<QString, qint64>> out;
    qint64 since = 0;
    for (const Moment& now : m_moments) {
        if (out.isEmpty() || out.last().first != now.step) {
            if (!out.isEmpty())
                out.last().second = now.ms - since;
            out << std::pair{now.step, 0};
            since = now.ms;
        }
        out.last().second = now.ms - since;
    }
    return out;
}

void TestAgentMode::checkMoments() const
{
    QVERIFY(m_moments.size() > 50);
    qint64 handsUp = -1000;     // when its hands last did something
    for (qsizetype i = 1; i < m_moments.size(); ++i) {
        const Moment& before = m_moments[i - 1];
        const Moment& now = m_moments[i];
        const QString said = QStringLiteral("at %1 ms: step \"%2\", gesture \"%3\", turned %4, head %5, %6 from the listener, "
                                            "%7 from the thing").arg(now.ms).arg(now.step, now.gesture).arg(now.yaw)
                                 .arg(now.head).arg(now.fromListener).arg(now.fromThing);
        // As far as a person's head goes
        QVERIFY2(std::abs(now.head) <= 70, qPrintable(said));
        const bool turns = std::abs(turned(before.yaw, now.yaw)) > 0.05f;
        // It turns with its arms down, and they are down since a while
        if (turns)
            QVERIFY2(now.gesture.isEmpty() && now.ms - handsUp > 300, qPrintable(said));
        if (!now.gesture.isEmpty())
            handsUp = now.ms;
        // Its hands talk to who listens, and its arm goes to the thing it faces
        if (now.gesture == "talk")
            QVERIFY2(now.step.isEmpty() && now.fromListener < 21, qPrintable(said));
        if (now.gesture == "point" && before.gesture != "point")
            QVERIFY2(now.step == "points" && now.fromThing < 2, qPrintable(said));
        if (now.beam)
            QVERIFY2(now.step == "points", qPrintable(said));
    }
}

void TestAgentMode::oneAfterTheOther_data()
{
    QTest::addColumn<int>("ms");            // a sentence
    QTest::addColumn<QStringList>("sentences");
    QTest::addColumn<QStringList>("steps");
    const QStringList once{"turns", "points", "lowers"};
    QTest::newRow("one thing, and it goes on talking")
        << 1500 << QStringList{"Yes.", "[[pump_2]] That is a pump.", "It moves the water.", "It is new.", "Is that all?"}
        << QStringList{"", "turns", "points", "lowers", ""};
    QTest::newRow("in one short sentence")
        << 500 << QStringList{"[[pump_2]] There."} << QStringList{"", "turns", "points", "lowers", ""};
    // Straight from one to the other, and not to the listener between
    QTest::newRow("two things in short sentences")
        << 700 << QStringList{"[[pump_2]] A pump.", "It is old.", "[[door]] A door.", "It is shut."}
        << QStringList{"", "turns", "points", "lowers", "turns", "points", "lowers", ""};
    QTest::newRow("the same thing in each sentence")
        << 900 << QStringList{"[[pump_2]] A pump.", "[[pump_2]] It is old.", "[[pump_2]] It is loud.", "[[pump_2]] It is red."}
        << QStringList{"", "turns", "points", "lowers", ""};
    QTest::newRow("two things with much to say between them")
        << 1700 << QStringList{"[[pump_2]] A pump.", "One.", "Two.", "Three.", "Four.", "[[door]] A door.", "One.", "Two."}
        << QStringList{"", "turns", "points", "lowers", "", "turns", "points", "lowers", ""};
}

// Its body turns, then its arm goes out, then it comes down, then the body turns
// back, then its hands talk (#771)
void TestAgentMode::oneAfterTheOther()
{
    QFETCH(int, ms);
    QFETCH(QStringList, sentences);
    startIn3D();
    m_speech->toneMs = ms;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    QTest::qWait(1200);
    watch();
    m_agent->state("writing");
    for (const QString& sentence : std::as_const(sentences))
        m_agent->sentence(sentence);
    m_agent->end();
    QTRY_VERIFY(figure()->speaks());
    QTRY_VERIFY_WITH_TIMEOUT(!figure()->speaks() && !figure()->pointsTo().canConvert<QVector3D>(), 25000);
    QTest::qWait(2500);

    QStringList names;
    QString said;
    const auto all = steps();
    for (const auto& [name, took] : all) {
        names << name;
        said += QStringLiteral("\"%1\" %2 ms, ").arg(name).arg(took);
        // Long enough to be seen, and it is not to and fro
        if (name == "points")
            QVERIFY2(took >= 1100, qPrintable(said));
    }
    for (qsizetype i = 1; i + 1 < all.size(); ++i)
        if (all[i].first.isEmpty())
            QVERIFY2(all[i].second >= 1500, qPrintable(said));
    QTEST(names, "steps");
    checkMoments();
    // It stays turned to who asked
    QVERIFY2(m_moments.last().fromListener < 21, qPrintable(QString::number(m_moments.last().fromListener)));
    QCOMPARE(m_moments.last().gesture, "");
    if (ms > 1000)
        QVERIFY(std::any_of(m_moments.cbegin(), m_moments.cend(), [](const Moment& now) { return now.gesture == "talk"; }));
}

// It comes when it has just turned back, and is over before it may turn again
void TestAgentMode::aLastShortWordIsShownAsWell()
{
    startIn3D();
    const auto step = [&] { return figure()->character()->property("step").toString(); };
    m_speech->toneMs = 2500;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->sentence("[[pump_2]] That is a pump, and it is an old one.");
    QTRY_COMPARE(step(), "points");
    QTRY_COMPARE_WITH_TIMEOUT(step(), "", 5000);
    m_speech->toneMs = 200;
    m_agent->sentence("[[door]] There.");
    m_agent->end();
    QTRY_COMPARE_WITH_TIMEOUT(step(), "points", 6000);
    QCOMPARE(pointsTo(), QVector3D(300, 0, -200));
    QTRY_COMPARE_WITH_TIMEOUT(step(), "", 5000);
}

// The place stays for some seconds after a short word, and the arm must not (#859)
void TestAgentMode::itsArmIsNotOutForWhatComesNext()
{
    startIn3D();
    const auto step = [&] { return figure()->character()->property("step").toString(); };
    const auto staysDown = [&](int ms) {
        return !QTest::qWaitFor([&] { return step() == "turns" || step() == "points"; }, ms);
    };
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_speech->toneMs = 200;
    m_agent->sentence("[[door]] There.");
    QTRY_COMPARE_WITH_TIMEOUT(step(), "points", 6000);
    QElapsedTimer out;
    out.start();
    // Another sentence about nothing: it lowers its arm in the middle of it
    m_speech->toneMs = 5000;
    m_agent->sentence("It is a fine day.");
    QTRY_VERIFY(figure()->speaks());
    QTRY_VERIFY_WITH_TIMEOUT(step() != "points", 4000);
    QVERIFY2(out.elapsed() < 3500, qPrintable(QString::number(out.elapsed())));
    QTRY_COMPARE(step(), "");
    QVERIFY(figure()->speaks());
    QVERIFY(staysDown(1500));

    // A new question: at once, and the answer to it does not take it up again
    m_speech->toneMs = 200;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    m_agent->sentence("[[door]] There.");
    QTRY_COMPARE_WITH_TIMEOUT(step(), "points", 6000);
    press(TalkKey::kKey);
    QCOMPARE(step(), "");
    QVERIFY(staysDown(400));
    release(TalkKey::kKey);
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 3);
    QVERIFY(!figure()->pointsTo().canConvert<QVector3D>());
    m_speech->toneMs = 2500;
    m_agent->sentence("It is a fine day.");
    QTRY_VERIFY(figure()->speaks());
    QVERIFY(staysDown(2500));
}

void TestAgentMode::aStoppedAnswerAndANewQuestion()
{
    startIn3D();
    m_speech->toneMs = 3000;
    const auto step = [&] { return figure()->character()->property("step").toString(); };
    const auto last = [&] { return m_moments.last(); };
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    watch();
    m_agent->sentence("[[door]] That is the way out.");
    QTRY_VERIFY(figure()->character()->property("points").toBool());
    // A tap: the arm comes down at once, and it turns back
    press(TalkKey::kKey);
    release(TalkKey::kKey);
    QTRY_VERIFY_WITH_TIMEOUT(last().gesture.isEmpty() && !last().beam, 300);
    QTRY_VERIFY_WITH_TIMEOUT(step().isEmpty() && last().fromListener < 21, 3000);

    // A new question while its arm is out: it listens, turned to who asks
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    m_agent->sentence("[[door]] That is the way out.");
    QTRY_VERIFY(figure()->character()->property("points").toBool());
    press(TalkKey::kKey);
    QCOMPARE(step(), "");
    QTRY_VERIFY_WITH_TIMEOUT(last().fromListener < 21, 3000);
    QTest::qWait(300);
    release(TalkKey::kKey);
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 3);

    // And while it turns
    m_agent->sentence("[[pump_2]] That is a pump.");
    QTRY_COMPARE(step(), "turns");
    QTest::qWait(150);
    press(TalkKey::kKey);
    QTest::qWait(400);
    release(TalkKey::kKey);
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 4);
    QTRY_VERIFY_WITH_TIMEOUT(last().fromListener < 21, 3000);
    checkMoments();
}

void TestAgentMode::aSaveLeavesItWhereItIs()
{
    startIn3D();
    m_speech->toneMs = 2500;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->state("writing");
    m_agent->sentence("[[door]] One.");
    QTRY_VERIFY(sound()->playing());
    m_agent->state("changing");
    QTRY_COMPARE(figure()->doing(), int(AgentPose::Changing));
    const auto pose = figure()->pose();
    QPointer<QObject> before(root());
    // The camera starts elsewhere now, and it does not jump for that
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "2").replace("z: 400", "z: 700"));
    QTRY_VERIFY(!before && root() && root()->property("version").toInt() == 2);
    QTRY_VERIFY(figure()->character());
    QCOMPARE(characters(), 1);
    QCOMPARE(figure()->pose().at, pose.at);
    // It goes on with what it did, and so does the voice
    QCOMPARE(figure()->character()->property("doing").toInt(), int(AgentPose::Changing));
    QVERIFY(figure()->speaks() && sound()->playing());
    QCOMPARE(pointsTo(), QVector3D(300, 0, -200));
    m_agent->end();
    QTRY_COMPARE(figure()->doing(), int(AgentPose::Speaking));
    QTRY_COMPARE_WITH_TIMEOUT(figure()->doing(), int(AgentPose::Resting), 4000);
    // One conversation
    QCOMPARE(m_agent->heardOf("start").size(), 1);
}

void TestAgentMode::withoutTheServiceNobodyStandsThere()
{
    m_agent->close();
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "1"));
    start();
    QTRY_VERIFY(line().contains("not there"));
    QTest::qWait(1500);
    QVERIFY(!figure()->character());
    QCOMPARE(characters(), 0);
    QVERIFY(m_agent->listen());
    QTRY_VERIFY_WITH_TIMEOUT(figure()->character(), 8000);
    QCOMPARE(characters(), 1);
    m_agent->close();
    QTRY_VERIFY(!figure()->character());
    QCOMPARE(characters(), 0);
}

void TestAgentMode::besideTheStart_data()
{
    QTest::addColumn<float>("wall");        // on the right, in front of it
    QTest::addColumn<float>("ground");
    QTest::addColumn<QVector3D>("at");
    QTest::newRow("free") << 1e6f << 0.f << QVector3D(80, 0, -220);
    QTest::newRow("on a floor above") << 1e6f << 30.f << QVector3D(80, 30, -220);
    QTest::newRow("a wall on the right") << 60.f << 0.f << QVector3D(-80, 0, -220);
}

void TestAgentMode::besideTheStart()
{
    QFETCH(float, wall);
    QFETCH(float, ground);
    AgentPlace::Scene scene;
    scene.meets = [=](const QVector3D& from, const QVector3D& way, float length) -> std::optional<QVector3D> {
        if (way.y() < -0.99f && from.y() - ground <= length)
            return QVector3D(from.x(), ground, from.z());
        if (way.x() > 0 && way.y() > -0.99f && (wall - from.x()) / way.x() <= length)
            return from + way * ((wall - from.x()) / way.x());
        return std::nullopt;
    };
    const auto place = AgentPlace::besideTheStart({{0, ground, 0}, 0}, scene, {});
    QTEST(place.at, "at");
    QCOMPARE(place.size, AgentPlace::kPerson);
    // To the person
    const float yaw = qDegreesToRadians(place.yaw);
    const QVector3D looks(std::sin(yaw), 0, std::cos(yaw));
    QVERIFY(QVector3D::dotProduct(looks, (QVector3D(0, ground, 0) - place.at).normalized()) > 0.999f);
    // As the settings say, and for somebody who looks another way
    const auto wished = AgentPlace::besideTheStart({{0, 0, 0}, 90}, {}, {80, 100, -50});
    QCOMPARE(wished.size, 80);
    QVERIFY((wished.at - QVector3D(-100, 0, 50)).length() < 0.01f);
}

// Somebody who looks this way: 0 along -z, 90 along -x
static AgentLook who(const QVector3D& eyes, float yaw, float down = 0)
{
    return {eyes, QQuaternion::fromEulerAngles(-down, yaw, 0)};
}

void TestAgentMode::besideThem_data()
{
    QTest::addColumn<QVector3D>("stands");
    QTest::addColumn<AgentLook>("look");
    QTest::addColumn<float>("wall");        // to the right of here there is one
    QTest::addColumn<bool>("left");         // they have left it behind
    QTest::addColumn<bool>("before");       // they have it before them
    QTest::addColumn<QVector3D>("at");
    const float none = 1e6;
    const QVector3D here(80, 0, -220), right(80, 0, -1220), left(-80, 0, -1220);
    QTest::newRow("they stand where they were") << here << who({0, 160, 0}, 0) << none << false << true << here;
    QTest::newRow("a step back, and they look down") << here << who({0, 160, 60}, 0, 60) << none << false << true << QVector3D(80, 0, -160);
    QTest::newRow("they went past it") << here << who({0, 160, -1000}, 0) << none << true << false << right;
    QTest::newRow("it was on their left") << QVector3D(-80, 0, -220) << who({0, 160, -1000}, 0) << none << true << false << left;
    QTest::newRow("they went and look back") << here << who({0, 160, -1000}, 180) << none << true << false << QVector3D(80, 0, -780);
    QTest::newRow("they have turned away") << here << who({0, 160, 0}, 90) << none << false << false << QVector3D(-220, 0, -80);
    QTest::newRow("they sit") << here << who({0, 110, -1000}, 0) << none << true << false << right;
    QTest::newRow("a wall on that side") << here << who({0, 160, -1000}, 0) << 40.f << true << false << left;
}

void TestAgentMode::besideThem()
{
    QFETCH(QVector3D, stands);
    QFETCH(AgentLook, look);
    QFETCH(float, wall);
    AgentPlace::Scene scene;
    scene.meets = [=](const QVector3D& from, const QVector3D& way, float length) -> std::optional<QVector3D> {
        if (way.y() < -0.99f)
            return from.y() <= length ? std::optional(QVector3D(from.x(), 0, from.z())) : std::nullopt;
        if (way.x() > 0 && (wall - from.x()) / way.x() <= length)
            return from + way * ((wall - from.x()) / way.x());
        return std::nullopt;
    };
    AgentPlace place;
    place.at = stands;
    QTEST(place.isLeftBy(look, {}), "left");
    QTEST(place.isBefore(look, scene, {}), "before");
    const auto there = place.besideThem(look, scene, {});
    QVERIFY(there);
    QFETCH(QVector3D, at);
    QVERIFY2((there->at - at).length() < 0.1f, qPrintable(QDebug::toString(there->at)));
    QCOMPARE(there->size, 125);
    // Once it is there it is where it belongs
    QVERIFY(!there->isLeftBy(look, {}) && there->isBefore(look, scene, {}));
    // Something between them
    scene.meets = [](const QVector3D& from, const QVector3D& way, float) { return std::optional(from + way * 30); };
    QVERIFY(!there->isBefore(look, scene, {}));
    QVERIFY(!place.besideThem(look, scene, {}));
}

static AgentPlace::Scene through(const QVector3D& eye, float down);

static std::optional<QVector3D> meetsOneOf(const QList<Thing>& things, const QVector3D& from, const QVector3D& way, float length)
{
    float nearest = length;
    bool any = false;
    for (const Thing& thing : things) {
        float in = 0, out = nearest;
        for (int i = 0; i < 3; ++i) {
            if (qFuzzyIsNull(way[i])) {
                if (from[i] < thing.low[i] || from[i] > thing.high[i])
                    out = -1;
                continue;
            }
            const float a = (thing.low[i] - from[i]) / way[i], b = (thing.high[i] - from[i]) / way[i];
            in = qMax(in, qMin(a, b));
            out = qMin(out, qMax(a, b));
        }
        // From within nothing is met: its faces look outwards
        if (in <= 0 || in > out)
            continue;
        nearest = in;
        any = true;
    }
    return any ? std::optional(from + way * nearest) : std::nullopt;
}

void TestAgentMode::itStandsWhereTheyStand_data()
{
    QTest::addColumn<QList<Thing>>("things");
    QTest::addColumn<QVector3D>("eyes");
    QTest::addColumn<float>("height");      // it stands on; below -999 there is no place
    QTest::addColumn<bool>("usual");        // ahead of them and to the right
    const Thing floor{{-2000, -10, -2000}, {2000, 0, 2000}};
    const QVector3D standing(0, 162, 0);
    const Thing table{{0, 70, -270}, {160, 75, -180}};
    QTest::newRow("a floor") << QList{floor} << standing << 0.f << true;
    QTest::newRow("a table there") << QList{floor, table} << standing << 0.f << false;
    QTest::newRow("a low table there") << QList{floor, Thing{{0, 0, -270}, {160, 42, -180}}} << standing << 0.f << false;
    QTest::newRow("something on a table") << QList{floor, table, Thing{{60, 75, -240}, {100, 110, -200}}} << standing << 0.f << false;
    QTest::newRow("the edge of a table beside it") << QList{floor, Thing{{95, 70, -270}, {250, 75, -180}}} << standing << 0.f << false;
    QTest::newRow("a lamp over it") << QList{floor, Thing{{0, 150, -270}, {160, 155, -180}}} << standing << 0.f << true;
    QTest::newRow("a step there") << QList{floor, Thing{{0, -5, -500}, {500, 18, -100}}} << standing << 18.f << true;
    // They bend over one, or kneel before it
    const Thing under{{-80, 70, -45}, {80, 75, 45}};
    QTest::newRow("they lean over a table") << QList{floor, under} << QVector3D(0, 125, 0) << 0.f << true;
    QTest::newRow("they lean far over it") << QList{floor, under} << QVector3D(0, 95, 0) << 0.f << true;
    QTest::newRow("they stand at a bench") << QList{floor, Thing{{-80, 40, -45}, {80, 45, 45}}} << QVector3D(0, 170, 0) << 0.f << true;
    QTest::newRow("they sit on the floor") << QList{floor} << QVector3D(0, 78, 0) << 0.f << true;
    QTest::newRow("they lean over a table and one is there") << QList{floor, under, table} << QVector3D(0, 120, 0) << 0.f << false;
    // They stand on something themselves
    const Thing stage{{-2000, 0, -2000}, {2000, 90, 2000}};
    QTest::newRow("a stage") << QList{floor, stage} << QVector3D(0, 250, 0) << 90.f << true;
    QTest::newRow("a stage, and it was below") << QList{floor, Thing{{-150, 0, -2000}, {150, 90, 150}}} << QVector3D(0, 250, 0) << 90.f << true;
    // Only the table is marked
    QTest::newRow("a table over nothing") << QList{under} << QVector3D(0, 125, 0) << 0.f << true;
    // No place at all: it stays where it is
    QTest::newRow("tables everywhere") << QList{floor, Thing{{-900, 70, -900}, {900, 75, -60}}} << standing << -1000.f << false;
}

void TestAgentMode::itStandsWhereTheyStand()
{
    QFETCH(QList<Thing>, things);
    QFETCH(QVector3D, eyes);
    QFETCH(float, height);
    QFETCH(bool, usual);
    AgentPlace::Scene scene;
    scene.meets = [=](const QVector3D& from, const QVector3D& way, float length) { return meetsOneOf(things, from, way, length); };
    AgentPlace before;
    before.at = {80, 0, 700};
    const auto check = [&](const AgentPlace& place) {
        const QString at = QStringLiteral("%1 %2 %3").arg(place.at.x()).arg(place.at.y()).arg(place.at.z());
        QVERIFY2(std::abs(place.at.y() - height) < 0.1f, qPrintable(at));
        QVERIFY2(((place.at - QVector3D(80, height, -220)).length() < 1) == usual, qPrintable(at));
        // Nothing is where it stands, from above a step to over its head
        for (const Thing& thing : std::as_const(things))
            QVERIFY2(place.at.x() + 20 < thing.low.x() || place.at.x() - 20 > thing.high.x() || place.at.z() + 20 < thing.low.z()
                         || place.at.z() - 20 > thing.high.z() || thing.high.y() <= height + 0.1f || thing.low.y() >= height + place.size,
                     qPrintable(at));
    };
    const auto there = before.besideThem(who(eyes, 0, 30), scene, {});
    QCOMPARE(there.has_value(), height > -999);
    if (there)
        check(*there);
    // And at the start, where they stand upright
    if (there && height == 0 && things.size() > 1 && eyes == QVector3D(0, 162, 0))
        check(AgentPlace::besideTheStart({{0, 0, 0}, 0}, scene, {}));
}

// At a window the floor is what is seen, and so is a table
void TestAgentMode::itDoesNotStandOnATableThatIsNotMarked()
{
    const QVector3D eye(0, 400, 400);
    const QList<Thing> things{{{-2000, -10, -2000}, {2000, 0, 2000}}, {{10, 0, 60}, {190, 75, 200}}};
    for (const bool marked : {false, true}) {
        auto scene = through(eye, 35);
        scene.meets = [=](const QVector3D& from, const QVector3D& way, float length) {
            return marked ? meetsOneOf(things.mid(0, 1), from, way, length) : std::nullopt;
        };
        scene.seen = [=, from = scene.fromPicture](const QPointF& pixel) {
            return meetsOneOf(things, eye, (from(pixel, 1000) - eye).normalized(), 1e5f);
        };
        const auto place = AgentPlace::besideTheStart({{eye.x(), 0, eye.z()}, 0}, scene, {0, 270, 90});
        const QString at = QStringLiteral("%1 %2 %3").arg(place.at.x()).arg(place.at.y()).arg(place.at.z());
        QVERIFY2(std::abs(place.at.y()) < 1, qPrintable(at));
        QVERIFY2(place.at.x() < 10 || place.at.x() > 190 || place.at.z() < 60 || place.at.z() > 200, qPrintable(at));
    }
}

void TestAgentMode::whereItIsPutDown_data()
{
    // It stands at 80, 0, -220, and somebody points from 0, 120, 0
    QTest::addColumn<QList<Thing>>("things");
    QTest::addColumn<QVector3D>("pointed");
    QTest::addColumn<bool>("room");
    QTest::addColumn<QVector3D>("at");
    const Thing floor{{-2000, -10, -2000}, {2000, 0, 2000}};
    const Thing table{{100, 70, -350}, {260, 75, -260}}, block{{100, 0, -350}, {260, 75, -260}};
    const Thing wall{{-2000, 0, -520}, {2000, 300, -500}};
    const QVector3D none;
    QTest::newRow("the floor") << QList{floor} << QVector3D(-150, 0, -300) << true << QVector3D(-150, 0, -300);
    QTest::newRow("a table") << QList{floor, table} << QVector3D(180, 75, -300) << true << QVector3D(180, 75, -300);
    QTest::newRow("the side of a block") << QList{floor, block} << QVector3D(180, 30, -260) << true << QVector3D(163.6f, 0, -236.4f);
    QTest::newRow("beside a thing on a table") << QList{floor, table, Thing{{190, 75, -350}, {260, 110, -260}}} << QVector3D(178, 75, -300) << true << QVector3D(163.6f, 75, -276);
    QTest::newRow("a table with things all over it") << QList{floor, Thing{{100, 0, -2000}, {260, 75, 2000}}, Thing{{190, 75, -2000}, {260, 110, 2000}}, Thing{{100, 75, -2000}, {165, 110, 2000}}} << QVector3D(178, 75, -300) << true << QVector3D(71.3f, 0, -120.1f);
    QTest::newRow("under a table") << QList{floor, table} << QVector3D(180, 0, -330) << false << none;
    QTest::newRow("under a lamp") << QList{floor, Thing{{-200, 110, -350}, {-100, 115, -250}}} << QVector3D(-150, 0, -300) << false << none;
    QTest::newRow("under a high lamp") << QList{floor, Thing{{-200, 126, -350}, {-100, 130, -250}}} << QVector3D(-150, 0, -300) << true << QVector3D(-150, 0, -300);
    QTest::newRow("a wall") << QList{floor, wall} << QVector3D(0, 100, -500) << true << QVector3D(0, 0, -471.9f);
    // 28 from it along the way is too near there
    QTest::newRow("a wall from the side") << QList{floor, wall} << QVector3D(600, 100, -500) << true << QVector3D(556.6f, 0, -463.8f);
    QTest::newRow("a wall that alone is marked") << QList{wall} << QVector3D(0, 100, -500) << true << QVector3D(0, 0, -471.9f);
    QTest::newRow("a step") << QList{floor, Thing{{-500, 0, -500}, {0, 18, -200}}} << QVector3D(-150, 18, -300) << true << QVector3D(-150, 18, -300);
    QTest::newRow("beyond the edge of the floor") << QList{Thing{{-200, -10, -400}, {200, 0, 200}}} << QVector3D(0, 0, -900) << false << none;
    QTest::newRow("where no ground is marked") << QList<Thing>{} << QVector3D(-150, 0, -300) << true << QVector3D(-150, 0, -300);
    QTest::newRow("the sky") << QList{floor} << QVector3D(0, 200, -300) << false << none;
    QTest::newRow("almost level") << QList{floor} << QVector3D(0, 0, -1990) << false << none;
}

void TestAgentMode::whereItIsPutDown()
{
    QFETCH(QList<Thing>, things);
    QFETCH(QVector3D, pointed);
    QFETCH(bool, room);
    QFETCH(QVector3D, at);
    AgentPlace::Scene scene;
    scene.meets = [=](const QVector3D& from, const QVector3D& way, float length) { return meetsOneOf(things, from, way, length); };
    AgentPlace before;
    before.at = {80, 0, -220};
    const QVector3D hand(0, 120, 0);
    const auto place = before.pointedAt({hand, pointed - hand}, 1900, scene, false);
    QCOMPARE(place.has_value(), room);
    if (!place)
        return;
    // A finger's width before what it is pointed at
    QVERIFY2((place->at - at).length() < 3, qPrintable(QDebug::toString(place->at)));
    QCOMPARE(place->size, before.size);
    const float yaw = qDegreesToRadians(place->yaw);
    const QVector3D to = QVector3D(hand.x() - place->at.x(), 0, hand.z() - place->at.z()).normalized();
    QVERIFY(QVector3D::dotProduct(QVector3D(std::sin(yaw), 0, std::cos(yaw)), to) > 0.999f);
}

void TestAgentMode::itIsNeverPutIntoAThing()
{
    QRandomGenerator chance(810);
    const auto any = [&](double from, double to) { return float(from + chance.generateDouble() * (to - from)); };
    // The corner of a board at its head, between two of the rays that look for one
    {
        const QList<Thing> board{{{-76.9f, 105, 152}, {-23.5f, 121, 343.3f}}};
        AgentPlace::Scene scene;
        scene.meets = [&](const QVector3D& from, const QVector3D& way, float length) { return meetsOneOf(board, from, way, length); };
        AgentPlace place;
        place.at = {-9.5f, 0, 355.5f};
        QVERIFY(!place.hasRoom(scene));
        place.at = {0, 0, 366};
        QVERIFY(place.hasRoom(scene));
    }
    int stood = 0;
    for (int room = 0; room < 1500; ++room) {
        QList<Thing> things{{{-1000, -10, -1000}, {1000, 0, 1000}}};
        for (int i = 0; i < 12; ++i) {
            // In braces they are made in this order, whoever compiles it
            const QVector3D low{any(-500, 500), chance.bounded(3) ? 0 : any(0, 150), any(-500, 500)};
            things << Thing{low, low + QVector3D{any(10, 200), any(10, 250), any(10, 200)}};
        }
        AgentPlace::Scene scene;
        scene.meets = [&](const QVector3D& from, const QVector3D& way, float length) { return meetsOneOf(things, from, way, length); };
        AgentPlace now;
        const QVector3D hand{0, any(60, 300), any(-600, 600)};
        // A hand in a thing sees only what is outside of it
        if (std::any_of(things.cbegin(), things.cend(), [&](const Thing& thing) {
                return hand.x() > thing.low.x() && hand.y() > thing.low.y() && hand.z() > thing.low.z() && hand.x() < thing.high.x()
                    && hand.y() < thing.high.y() && hand.z() < thing.high.z();
            }))
            continue;
        for (int i = 0; i < 100; ++i) {
            const auto place = now.pointedAt({hand, QVector3D{any(-600, 600), any(-50, 250), any(-600, 600)} - hand}, 2000, scene, false);
            if (!place)
                continue;
            ++stood;
            bool stands = false;
            for (const Thing& thing : std::as_const(things)) {
                const float dx = qMax(0.f, qMax(thing.low.x() - place->at.x(), place->at.x() - thing.high.x()));
                const float dz = qMax(0.f, qMax(thing.low.z() - place->at.z(), place->at.z() - thing.high.z()));
                const bool beside = std::hypot(dx, dz) > place->size * 0.15f;
                const QString said = QStringLiteral("room %1: %2 %3 %4 in %5 %6 %7 to %8 %9 %10").arg(room).arg(place->at.x())
                    .arg(place->at.y()).arg(place->at.z()).arg(thing.low.x()).arg(thing.low.y()).arg(thing.low.z())
                    .arg(thing.high.x()).arg(thing.high.y()).arg(thing.high.z());
                QVERIFY2(beside || thing.high.y() < place->at.y() + place->size * 0.11f || thing.low.y() > place->at.y() + place->size * 0.97f,
                         qPrintable(said));
                stands = stands || (dx == 0 && dz == 0 && std::abs(thing.high.y() - place->at.y()) < 0.1f);
            }
            QVERIFY(stands);
            now = *place;
        }
    }
    QVERIFY2(stood > 25000, qPrintable(QString::number(stood)));
}

// At a window also what is not marked: a floor, a table and a wall
void TestAgentMode::whatIsSeenIsInItsWayAsWell()
{
    const QVector3D eye(0, 400, 400);
    const QList<Thing> things{{{-2000, -10, -2000}, {2000, 0, 2000}}, {{10, 0, 60}, {190, 75, 200}}, {{-2000, 0, -320}, {2000, 300, -300}}};
    for (const bool marked : {false, true}) {
        auto scene = through(eye, 35);
        scene.meets = [=](const QVector3D& from, const QVector3D& way, float length) {
            return marked ? meetsOneOf(things.mid(0, 1), from, way, length) : std::nullopt;
        };
        scene.seen = [=, from = scene.fromPicture](const QPointF& pixel) {
            return meetsOneOf(things, eye, (from(pixel, 1000) - eye).normalized(), 1e5f);
        };
        AgentPlace now;
        now.at = {-200, 0, 0};
        const auto put = [&](const QVector3D& there) { return now.pointedAt({eye, there - eye}, 2000, scene, true); };
        const auto free = put({-100, 0, 100});
        QVERIFY(free && (free->at - QVector3D(-100, 0, 100)).length() < 5);
        const auto onTable = put({100, 75, 130});
        QVERIFY2(onTable && (onTable->at - QVector3D(100, 75, 130)).length() < 5, qPrintable(onTable ? QDebug::toString(onTable->at) : "none"));
        const auto beforeWall = put({-100, 60, -300});
        QVERIFY2(beforeWall && std::abs(beforeWall->at.y()) < 5 && beforeWall->at.z() > -300 + 20 && beforeWall->at.z() < -200,
                 qPrintable(beforeWall ? QDebug::toString(beforeWall->at) : "none"));
    }
}

void TestAgentMode::itFollowsTheHand()
{
    AgentPlace place;
    place.at = {0, 0, -230};
    const QVector3D hand(0, 120, 0);
    const auto along = [](float down) { return QVector3D(0, -std::sin(qDegreesToRadians(down)), -std::cos(qDegreesToRadians(down))); };
    // By its chest, its head, over its head from close by, and its feet
    for (const float taken : {12.f, -1.f, 27.f}) {
        AgentCarry carry;
        carry.begin(place, {hand, along(taken)});
        const auto lands = [&](float down) {
            const auto put = place.pointedAt(carry.aim({hand, along(down)}), 1e5f, {}, false);
            return put ? -put->at.z() : 1e6f;
        };
        // It does not jump
        QVERIFY2(std::abs(lands(taken) - 230) < 1 && std::abs(lands(taken + 0.5f) - 230) < 12, qPrintable(QString::number(lands(taken + 0.5f))));
        // The hand goes down and it comes nearer, all the way
        float last = lands(taken);
        for (float down = taken + 1; down < 80; ++down) {
            QVERIFY2(lands(down) < last, qPrintable(QStringLiteral("%1 taken, %2 down: %3 after %4").arg(taken).arg(down).arg(lands(down)).arg(last)));
            last = lands(down);
        }
        // And stands where it is pointed at in the end
        QVERIFY(std::abs(lands(70) - 120 / std::tan(qDegreesToRadians(70.f))) < 1);
        QVERIFY(carry.reach() > 1900);
    }
}

void TestAgentMode::startOnAFloor(const QList<Thing>& things)
{
    startIn3D();
    // The file that was just written may be loaded once more, and a load ends a drag
    QTest::qWait(700);
    QTRY_VERIFY(figure()->character());
    presence()->setMeets([things = things + QList{Thing{{-2000, -10, -2000}, {2000, 0, 2000}}}](
                             const QVector3D& from, const QVector3D& way, float length) { return meetsOneOf(things, from, way, length); });
    QCOMPARE(figure()->pose().at, QVector3D(80, 0, 180));
}

QPoint TestAgentMode::pixelOf(const QVector3D& place)
{
    auto* view = root()->property("view").value<QQuickItem*>();
    QVector3D out;
    QMetaObject::invokeMethod(view, "mapFrom3DScene", Q_RETURN_ARG(QVector3D, out), Q_ARG(QVector3D, place));
    auto* widget = m_window->findChild<HotReloadContainer*>()->findChild<QQuickWidget*>();
    return widget->mapTo(m_window.get(), view->mapToScene(out.toPointF()).toPoint());
}

void TestAgentMode::drag(const QPoint& from, const QPoint& to, int steps)
{
    auto* window = m_window->windowHandle();
    QTest::mousePress(window, Qt::LeftButton, {}, from);
    for (int i = 1; i <= steps; ++i) {
        QTest::mouseMove(window, from + (to - from) * i / steps);
        QTest::qWait(20);
    }
    QTest::mouseRelease(window, Qt::LeftButton, {}, to);
}

void TestAgentMode::aDragPutsItElsewhere()
{
    startOnAFloor({{{-2000, 0, -320}, {2000, 300, -300}}});
    const auto pose = [&] { return figure()->pose(); };
    const int arrival = pose().arrival;
    // On the way it goes along
    auto* window = m_window->windowHandle();
    const QPoint there = pixelOf({-100, 0, 60}), before = chest();
    QTest::mousePress(window, Qt::LeftButton, {}, before);
    QCOMPARE(presence()->holder(), AgentPresence::Nobody);
    QTest::mouseMove(window, before + QPoint(-20, 0));
    QCOMPARE(presence()->holder(), AgentPresence::Mouse);
    QTRY_VERIFY(pose().at.x() < 75 && pose().at.x() > 20);
    QTest::mouseMove(window, there);
    QTRY_VERIFY2(isAt(pose().at, {-100, 0, 60}), qPrintable(QDebug::toString(pose().at)));
    QTest::mouseRelease(window, Qt::LeftButton, {}, there);
    QCOMPARE(presence()->holder(), AgentPresence::Nobody);
    // It is the same one, as large as before, and looks at who put it there
    QCOMPARE(pose().size, 125);
    QCOMPARE(pose().arrival, arrival);
    QVERIFY2(qAbs(pose().yaw - qRadiansToDegrees(std::atan2(100., 340.))) < 2, qPrintable(QString::number(pose().yaw)));
    QTRY_COMPARE(figure()->at(), pose().at);

    // At a wall it stands before it, and at the sky where it was last
    drag(chest(), pixelOf({-60, 100, -300}));
    QVERIFY2(pose().at.z() > -300 + 20 && pose().at.z() < -260 && pose().at.y() == 0, qPrintable(QDebug::toString(pose().at)));
    const QVector3D last = pose().at;
    drag(chest(), QPoint(chest().x(), 1));
    QVERIFY2((pose().at - last).length() < 30 && pose().at.z() > -300 + 20, qPrintable(QDebug::toString(pose().at)));
    QCOMPARE(root()->property("presses").toInt(), 0);
    QCOMPARE(root()->property("moves").toInt(), 0);
    // Beside it everything is the scene's
    drag(pixelOf({200, 0, 0}), pixelOf({150, 0, 0}));
    QCOMPARE(root()->property("presses").toInt(), 1);
    QVERIFY(root()->property("moves").toInt() > 0);
}

void TestAgentMode::aShortPressDoesNothing()
{
    startOnAFloor();
    auto* window = m_window->windowHandle();
    const auto pose = figure()->pose();
    QTest::mouseClick(window, Qt::LeftButton, {}, chest());
    QTest::mouseDClick(window, Qt::LeftButton, {}, chest());
    QTest::mousePress(window, Qt::LeftButton, {}, chest());
    QTest::mouseMove(window, chest() + QPoint(2, 1));
    QTest::qWait(700);
    QTest::mouseRelease(window, Qt::LeftButton, {}, chest() + QPoint(2, 1));
    QTest::qWait(200);
    QVERIFY(figure()->pose() == pose);
    QCOMPARE(root()->property("presses").toInt(), 0);
    // Another button is not for it
    QTest::mouseClick(window, Qt::RightButton, {}, chest());
    QVERIFY(figure()->pose() == pose);
}

void TestAgentMode::whatIsNearerThanItIsPressed()
{
    // A box between the camera and it
    startOnAFloor({{{30, 0, 260}, {110, 90, 280}}});
    const auto pose = figure()->pose();
    drag(pixelOf({70, 80, 280}), pixelOf({-100, 0, 60}));
    QCOMPARE(root()->property("presses").toInt(), 1);
    QVERIFY(figure()->pose() == pose);
    // Its head is over that
    drag(pixelOf({80, 115, 180}), pixelOf({-100, 0, 60}));
    QCOMPARE(root()->property("presses").toInt(), 1);
    QVERIFY(figure()->pose().at.x() < 0);

    // Something of the sandbox's window lies over it, or shows in place of the 3D view:
    // that hears the press, however large it is
    m_window.reset();
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "1")
              .replace("Item {\n    property int version", R"(Item {
    id: root
    property string shows: ""
    property int heard: 0
    component Page: Rectangle {
        color: "#304060"
        MouseArea { anchors.fill: parent; onPressed: ++root.heard }
    }
    Rectangle { anchors.fill: parent; color: "#204020" }
    Page { anchors.fill: parent; visible: root.shows === "instead" }
    Page { anchors.fill: parent; z: 2; visible: root.shows === "page" }
    Page { anchors.fill: parent; z: 2; visible: root.shows === "dimmed"; color: "#80000000" }
    Page { x: parent.width / 2; width: parent.width / 2; height: parent.height; z: 2; visible: root.shows === "panel" }
    Item {
        anchors.fill: parent; z: 2; visible: root.shows === "drawn"
        Canvas { x: parent.width / 2; width: parent.width / 2; height: parent.height }
        MouseArea { anchors.fill: parent; onPressed: ++root.heard }
    }
    Canvas { anchors.fill: parent; z: 2; visible: root.shows === "lines" }
    property int version)")
              .replace("        id: view\n", "        id: view\n        visible: root.shows !== \"instead\"\n"));
    start();
    QTRY_VERIFY(figure()->character());
    QTest::qWait(700);
    QTRY_VERIFY(figure()->character());
    const QPoint there = chest(), elsewhere = pixelOf({-100, 0, 60});
    const auto now = figure()->pose();
    // By the page, or by what the sandbox has over all of its window
    const auto sandboxHeard = [&] { return root()->property("heard").toInt() + root()->property("presses").toInt(); };
    int heard = 0;
    for (const char* shows : {"panel", "page", "dimmed", "drawn", "instead"}) {
        root()->setProperty("shows", shows);
        QTest::qWait(50);
        QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {}, there);
        QVERIFY2(sandboxHeard() == ++heard, shows);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        drag(there, elsewhere);
        QVERIFY2(sandboxHeard() == ++heard, shows);
        QVERIFY2(figure()->pose() == now, shows);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
    }
    // A layer that is seen through does not keep it from being taken, and what is
    // behind the 3D view neither
    for (const char* shows : {"lines", ""}) {
        root()->setProperty("shows", shows);
        QTest::qWait(50);
        const QVector3D before = figure()->pose().at;
        drag(chest(), pixelOf(*shows ? QVector3D(-100, 0, 60) : QVector3D(150, 0, 0)));
        QVERIFY2((figure()->pose().at - before).length() > 50, shows);
    }
    QCOMPARE(sandboxHeard(), heard);
}

// Popups are not below the sandbox's own item, they are beside it in the window
void TestAgentMode::whatIsOpenHasThePress()
{
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "1")
              .replace("import QtQuick3D\n", "import QtQuick3D\nimport QtQuick.Controls.Basic\n")
              .replace("Item {\n    property int version", R"(Item {
    id: root
    property int heard: 0
    property point over: Qt.point(0, 0)
    readonly property var parts: ({ popup: popup, dialog: dialog, list: list.popup, modal: modal })
    Popup {
        id: popup
        x: root.over.x - 60; y: root.over.y - 60; width: 120; height: 120; padding: 0
        closePolicy: Popup.NoAutoClose
        background: null
        contentItem: MouseArea { onPressed: ++root.heard }
    }
    Dialog {
        id: dialog
        x: root.over.x - 80; y: root.over.y - 60; width: 160; height: 120; padding: 0
        modal: true
        closePolicy: Popup.NoAutoClose
        contentItem: Button { text: "Go on"; onPressed: ++root.heard }
    }
    ComboBox {
        id: list
        x: root.over.x - 60; y: root.over.y - 90; width: 120; height: 30
        model: ["one", "two", "three"]
        onActivated: ++root.heard
    }
    Popup { id: modal; width: 30; height: 30; modal: true; dim: false; closePolicy: Popup.NoAutoClose }
    property int version)"));
    start();
    QTRY_VERIFY(figure()->character());
    QTest::qWait(700);
    QTRY_VERIFY(figure()->character());
    auto* window = m_window->windowHandle();
    const QPoint there = chest(), elsewhere = pixelOf({-100, 0, 60});
    root()->setProperty("over", QPointF(m_window->findChild<HotReloadContainer*>()->findChild<QQuickWidget*>()->mapFrom(m_window.get(), there)));
    const auto heard = [&] { return root()->property("heard").toInt(); };
    const auto now = figure()->pose();
    int clicks = 0;
    for (const QString& name : {"popup", "dialog", "list", "modal"}) {
        auto* part = root()->property("parts").value<QJSValue>().property(name).toQObject();
        QVERIFY2(part, qPrintable(name));
        const auto open = [&] {
            QMetaObject::invokeMethod(part, "open");
            [&] { QTRY_VERIFY2(part->property("opened").toBool(), qPrintable(name)); }();
        };
        open();
        // As a hand does: an entry of a list that just opened is not pressed before
        // the mouse has moved
        for (const int x : {-3, 0}) {
            QTest::mouseMove(window, there + QPoint(x, 0));
            QTest::qWait(50);
        }
        QTest::mouseClick(window, Qt::LeftButton, {}, there);
        // The last one is elsewhere, and still nothing behind it is pressed
        clicks += name != "modal";
        QTRY_VERIFY2(heard() == clicks, qPrintable(name));
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        if (!part->property("opened").toBool())
            open();
        drag(there, elsewhere);
        QVERIFY2(figure()->pose() == now, qPrintable(name));
        clicks = heard();
        QMetaObject::invokeMethod(part, "close");
        QTRY_VERIFY2(!part->property("visible").toBool(), qPrintable(name));
        QTest::qWait(QApplication::doubleClickInterval() + 50);
    }
    // Closed, they are no more in the way
    drag(there, elsewhere);
    QVERIFY(figure()->pose().at.x() < 0);
}

// While it talks, points and changes files, and after a save
void TestAgentMode::itStaysWhereItWasPut()
{
    startOnAFloor();
    drag(chest(), pixelOf({-100, 0, 60}));
    const QVector3D there = figure()->pose().at;
    QVERIFY(isAt(there, {-100, 0, 60}));
    m_speech->toneMs = 1200;
    holdAndLetGo();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    m_agent->state("writing");
    m_agent->sentence("[[door]] One.");
    QTRY_COMPARE(pointsTo(), QVector3D(300, 0, -200));
    // It is taken elsewhere while it does so, and goes on
    drag(chest(), pixelOf({150, 0, 0}));
    const QVector3D then = figure()->pose().at;
    QVERIFY2(isAt(then, {150, 0, 0}), qPrintable(QDebug::toString(then)));
    QCOMPARE(pointsTo(), QVector3D(300, 0, -200));
    m_agent->state("changing");
    QTRY_COMPARE(figure()->doing(), int(AgentPose::Changing));
    const int arrival = figure()->pose().arrival;
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "2"));
    QTRY_VERIFY(root() && root()->property("version").toInt() == 2);
    QTRY_VERIFY(figure()->character());
    QCOMPARE(figure()->pose().at, then);
    m_agent->end();
    QTRY_COMPARE_WITH_TIMEOUT(figure()->doing(), int(AgentPose::Resting), 8000);
    // Somebody joins with a headset: it is a person already, and stays
    presence()->beAPerson();
    QTest::qWait(1500);
    QCOMPARE(figure()->pose().at, then);
    QCOMPARE(figure()->pose().arrival, arrival);

    // A save without a 3D view, and one with it
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kSandbox).replace("%1", "3"));
    QTRY_VERIFY(root() && root()->property("version").toInt() == 3);
    QVERIFY(!figure()->character());
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "4"));
    QTRY_VERIFY(root() && root()->property("version").toInt() == 4);
    QTRY_VERIFY(figure()->character());
    QCOMPARE(figure()->pose().at, then);
    // It is taken hold of there, too
    drag(chest(), pixelOf({-100, 0, 60}));
    QVERIFY2(isAt(figure()->pose().at, {-100, 0, 60}), qPrintable(QDebug::toString(figure()->pose().at)));

    // In another sandbox it begins as ever
    write(m_dir->filePath("two/Sandbox.qml"), QByteArray(kScene).replace("%1", "100"));
    m_loader->setSbxIndex(1);
    QTRY_VERIFY(root() && root()->property("version").toInt() == 100);
    QTRY_COMPARE(figure()->pose().at, QVector3D(80, 0, 180));
}

void TestAgentMode::itComesWhenTheCameraHasGone()
{
    startOnAFloor();
    drag(chest(), pixelOf({-100, 0, 60}));
    const QVector3D there = figure()->pose().at;
    auto* eye = root()->property("view").value<QObject*>()->property("camera").value<QObject*>();
    const auto ask = [&] {
        holdAndLetGo();
        QTest::qWait(300);
        QTRY_VERIFY_WITH_TIMEOUT(!presence()->glides(), 8000);
    };
    // Turned away, and a little aside: it is not in the picture and stays
    eye->setProperty("eulerRotation", QVector3D(-10, 180, 0));
    eye->setProperty("position", QVector3D(200, 160, 500));
    ask();
    QCOMPARE(figure()->pose().at, there);
    // Farther than twice its height: it comes
    eye->setProperty("position", QVector3D(200, 160, 640));
    ask();
    QVERIFY2(figure()->pose().at.z() > 640, qPrintable(QDebug::toString(figure()->pose().at)));
    // And from there it comes as it does without having been put
    const QVector3D then = figure()->pose().at;
    eye->setProperty("eulerRotation", QVector3D(-10, 0, 0));
    ask();
    QVERIFY(figure()->pose().at != then);
}

void TestAgentMode::whoHasItKeepsIt()
{
    startOnAFloor();
    const QVector3D hand(80, 120, 400);
    const auto at = [&](const QVector3D& place) { return AgentRay{hand, place - hand}; };
    presence()->carry(AgentPresence::Headset, at({80, 70, 180}));
    presence()->carry(AgentPresence::Headset, at({-150, 0, 200}));
    QTRY_VERIFY(isAt(figure()->pose().at, {-150, 0, 200}));
    drag(chest(), pixelOf({0, 0, 0}));
    QCOMPARE(presence()->holder(), AgentPresence::Headset);
    QVERIFY(isAt(figure()->pose().at, {-150, 0, 200}));
    // It does not come along while it is held, and only who has it puts it down
    presence()->beSeen();
    presence()->putDown(AgentPresence::Mouse);
    QCOMPARE(presence()->holder(), AgentPresence::Headset);
    // The last place counts, however soon it is let go
    presence()->carry(AgentPresence::Headset, at({-150, 0, 100}));
    presence()->putDown(AgentPresence::Headset);
    QVERIFY(isAt(figure()->pose().at, {-150, 0, 100}));
    QCOMPARE(presence()->holder(), AgentPresence::Nobody);
}

void TestAgentMode::itGoesWhileItIsHeld()
{
    startOnAFloor();
    auto* window = m_window->windowHandle();
    const QPoint from = chest(), to = pixelOf({-100, 0, 60});
    QTest::mousePress(window, Qt::LeftButton, {}, from);
    QTest::mouseMove(window, to);
    QTRY_VERIFY(isAt(figure()->pose().at, {-100, 0, 60}));
    // A save: what it stood on goes
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(kScene).replace("%1", "2"));
    QTRY_VERIFY(root() && root()->property("version").toInt() == 2);
    QCOMPARE(presence()->holder(), AgentPresence::Nobody);
    QTest::mouseMove(window, to + QPoint(50, 0));
    QTest::mouseRelease(window, Qt::LeftButton, {}, to + QPoint(50, 0));
    QVERIFY(isAt(figure()->pose().at, {-100, 0, 60}));
    QCOMPARE(root()->property("presses").toInt(), 0);
    // And its service
    QTRY_VERIFY(figure()->character());
    QTest::mousePress(window, Qt::LeftButton, {}, chest());
    QTest::mouseMove(window, pixelOf({-50, 0, 100}));
    QCOMPARE(presence()->holder(), AgentPresence::Mouse);
    m_agent->close();
    QTRY_VERIFY(!figure()->character());
    QCOMPARE(presence()->holder(), AgentPresence::Nobody);
    QTest::mouseMove(window, to);
    QTest::mouseRelease(window, Qt::LeftButton, {}, to);
    QCOMPARE(presence()->holder(), AgentPresence::Nobody);
}

void TestAgentMode::whenItComesAlong_data()
{
    // Where they are, x and z, at these seconds, in a straight line between; how
    // many degrees they look aside from the way they looked at first; and whether
    // it comes, and at about which second
    QTest::addColumn<QList<QVector4D>>("way");
    QTest::addColumn<double>("comes");
    using Way = QList<QVector4D>;
    const double never = -1;
    QTest::newRow("they stand") << Way{{0, 0, 0, 0}, {20, 0, 0, 0}} << never;
    QTest::newRow("they turn all the way round") << Way{{0, 0, 0, 0}, {5, 0, 0, 180}, {15, 0, 0, 180}, {20, 0, 0, 360}} << never;
    QTest::newRow("they lean over something and turn") << Way{{0, 0, 0, 0}, {1, 50, -40, 90}, {15, 50, -40, 120}} << never;
    QTest::newRow("two steps, and they look the other way") << Way{{0, 0, 0, 0}, {2, -150, 60, 180}, {20, -150, 60, 180}} << never;
    QTest::newRow("around a table and back") << Way{{0, 0, 0, 0}, {3, -200, 0, 90}, {6, -200, 100, 180}, {9, 0, 0, 0}, {15, 0, 0, 90}} << never;
    QTest::newRow("away for half a second") << Way{{0, 0, 0, 0}, {1, 0, 270, 0}, {1.4f, 0, 270, 0}, {2, 0, 0, 0}, {9, 0, 0, 0}} << never;
    // Three metres off, with it behind them: once they stand there
    QTest::newRow("to another place, away from it") << Way{{0, 0, 0, 0}, {3, -300, 0, 90}, {20, -300, 0, 90}} << 3.7;
    // The same way, and they look back at it: they are at home there, and turning
    // there is nothing
    QTest::newRow("to another place, and they see it") << Way{{0, 0, 0, 0}, {3, -180, -200, -90}, {8, -180, -200, -90}, {9, -180, -200, 90}, {20, -180, -200, 90}} << never;
    // Far on it does not wait until they stand: from 398 it is far behind
    QTest::newRow("they walk on and on") << Way{{0, 0, 0, 0}, {20, 0, 2000, 180}} << 3.2;
    QTest::newRow("a jump, as with a stick") << Way{{0, 0, 0, 0}, {2, 0, 0, 0}, {2.01f, 0, 1200, 0}, {9, 0, 1200, 0}} << 2.8;
    // Little by little counts as well
    QTest::newRow("step by step") << Way{{0, 0, 0, 90}, {2, -100, 0, 90}, {6, -100, 0, 90}, {8, -200, 0, 90}, {12, -200, 0, 90}, {14, -300, 0, 90}, {22, -300, 0, 90}} << 14.0;
}

void TestAgentMode::whenItComesAlong()
{
    QFETCH(QList<QVector4D>, way);
    QFETCH(double, comes);
    AgentPlace place;
    place.at = {80, 0, -220};
    AgentStay stay;
    double when = -1;
    for (int ms = 0; ms <= way.last().x() * 1000 && when < 0; ms += 100) {
        const float s = ms / 1000.f;
        qsizetype i = 1;
        while (i + 1 < way.size() && way[i].x() < s)
            ++i;
        const QVector4D a = way[i - 1], b = way[i];
        const QVector4D now = a + (b - a) * qBound(0.f, (s - a.x()) / (b.x() - a.x()), 1.f);
        // The head goes up and down, and nobody is quite still
        const auto look = who({now.y() + 6 * std::sin(s * 3), 150 + 30 * std::sin(s), now.z() + 6 * std::cos(s * 2)}, now.w());
        if (stay.comes(look.eyes, ms, AgentPlace::anotherPlace({}), place.isLeftBy(look, {}), [&] { return place.isBefore(look, {}, {}); }))
            when = s;
    }
    QVERIFY2(comes < 0 ? when < 0 : std::abs(when - comes) < 0.8, qPrintable(QString::number(when)));
}

// Somebody in a headset. They stand at the start for a moment, and then the seconds
// begin.
struct TestAgentMode::Person
{
    QString name;
    std::function<float(float)> yaw;    // degrees
    std::function<QVector3D(float)> eyes;
    std::optional<float> wall;          // across everything, at this z
    AgentPlace::Wishes wishes;
    bool before = false;                // they have it before them at the end
    float quietFrom = 10;               // from this second on it does not move

    std::unique_ptr<AgentFigure> figure;
    std::unique_ptr<AgentPresence> presence;
    QVector3D was;
    float path = 0, lastMoved = 0;
    int begun = 0;
    bool goes = false;

    QString said() const
    {
        return QStringLiteral("%1: moved until %2 s, %3 m, set off %4 times").arg(name).arg(lastMoved).arg(path / 100).arg(begun);
    }
    bool hasItBefore(float seconds) const
    {
        return presence->place()->isBefore(who(eyes(seconds), yaw(seconds)), {}, wishes);
    }
};

void TestAgentMode::goOn(const std::vector<std::unique_ptr<Person>>& people, float length)
{
    auto* container = m_window->findChild<HotReloadContainer*>();
    // Longer than this function: the characters go on until their people do
    auto since = std::make_shared<QElapsedTimer>();
    const auto seconds = [since] { return since->isValid() ? float(since->elapsed()) / 1000 : -1; };
    for (const auto& one : people) {
        Person* person = one.get();
        person->figure = std::make_unique<AgentFigure>();
        person->presence = std::make_unique<AgentPresence>(*person->figure, container, nullptr, nullptr);
        person->presence->setAsker([person, seconds] {
            const float s = seconds();
            AgentPresence::Asker out;
            out.inHeadset = true;
            out.who = "one";
            out.look = s < 0 ? who({0, 160, 400}, 0) : who(person->eyes(s), person->yaw(s));
            return out;
        });
        person->presence->setMeets([person](const QVector3D& from, const QVector3D& way, float most) -> std::optional<QVector3D> {
            std::optional<QVector3D> out;
            for (const float far : {way.y() < 0 && from.y() > 0 ? -from.y() / way.y() : -1,
                                    person->wall && way.z() < 0 && from.z() > *person->wall ? (*person->wall - from.z()) / way.z() : -1})
                if (far > 0 && far <= most) {
                    most = far;
                    out = from + way * far;
                }
            return out;
        });
        person->presence->findPlaces({125, person->wishes.ahead, person->wishes.side});
    }
    QTRY_VERIFY(std::all_of(people.begin(), people.end(), [](const auto& one) { return one->presence->place().has_value(); }));
    QTest::qWait(500);
    for (const auto& one : people)
        one->was = one->presence->place()->at;
    since->start();
    while (seconds() < length) {
        QTest::qWait(20);
        for (const auto& one : people) {
            const QVector3D at = one->presence->place()->at;
            if (const float step = (at - one->was).length(); step > 0.01f) {
                one->path += step;
                one->lastMoved = seconds();
            }
            one->was = at;
            if (one->presence->glides() && !one->goes)
                ++one->begun;
            one->goes = one->presence->glides();
        }
    }
}

static QString wrongOnes(const QStringList& wrong, size_t all)
{
    return QStringLiteral("%1 of %2 wrong:\n").arg(wrong.size()).arg(all) + wrong.mid(0, 12).join('\n');
}

// However they move their head, near a wall and in a room, on the way and after it:
// it has an end, and then turning is nothing. Many people side by side, as this takes
// the time it takes.
void TestAgentMode::itComesToRest()
{
    startIn3D();
    std::vector<std::unique_ptr<Person>> people;
    const auto add = [&](const QString& name, float far, std::optional<float> wall, const std::function<float(float)>& yaw) {
        auto person = std::make_unique<Person>();
        person->name = name;
        person->yaw = yaw;
        person->eyes = [far](float) { return QVector3D(0, 160, 400 - far); };
        if (wall)
            person->wall = 400 - far - *wall;
        people.push_back(std::move(person));
        return people.back().get();
    };
    // They look at a machine on the wall, and their head goes to and fro
    for (const float wall : {150.f, 155.f, 160.f, 165.f, 170.f, 175.f})
        for (const float turn : {3.f, 5.f, 10.f, 15.f, 25.f, 40.f})
            for (const float each : {1.3f, 2.f, 3.7f})
                for (const float side : {1.f, -1.f})
                    add(QStringLiteral("%1 before a wall, %2 degrees to each side every %3 s").arg(wall).arg(turn * side).arg(each), 1100, wall,
                        [=](float s) { return (int(s / each) % 2 ? turn : -turn) * side; });
    // They look around where they arrive
    for (const float far : {300.f, 600.f, 800.f})
        for (const float turn : {60.f, 90.f, 135.f, 180.f})
            for (const float after : {0.9f, 1.5f, 2.2f})
                for (const float side : {1.f, -1.f})
                    add(QStringLiteral("%1 on, turned by %2 after %3 s").arg(far).arg(turn * side).arg(after), far, {},
                        [=](float s) { return s < after ? 0 : turn * side; })->before = true;
    // They look at a wall, and then turn round
    for (const float wall : {40.f, 60.f, 80.f, 110.f})
        for (const float turn : {180.f, 150.f, -150.f}) {
            auto* person = add(QStringLiteral("%1 before a wall, turned by %2 after 5 s").arg(wall).arg(turn), 700, wall,
                               [=](float s) { return s < 5 ? 0 : turn; });
            person->before = true;
            person->quietFrom = 13;
        }
    // Farther aside than ahead, and they turn once it stands
    for (const auto& [ahead, aside] : {std::pair{150., 200.}, {150., 170.}, {100., 150.}, {50., 200.}})
        for (const float turn : {90.f, -90.f, 180.f}) {
            auto* person = add(QStringLiteral("%1 ahead and %2 aside, turned by %3 after 8 s").arg(ahead).arg(aside).arg(turn), 800, {},
                               [=](float s) { return s < 8 ? 0 : turn; });
            person->wishes = {125, ahead, aside};
            person->quietFrom = 7;
        }

    goOn(people, 18);
    QStringList wrong;
    for (const auto& one : people) {
        if (one->lastMoved > one->quietFrom || one->begun < 1 || one->begun > 2)
            wrong << one->said();
        else if (one->before && !one->hasItBefore(18))
            wrong << one->said() + ", and it is not before them";
    }
    QVERIFY2(wrong.isEmpty(), qPrintable(wrongOnes(wrong, people.size())));
}

// Who walks on and stops has it before them, however far that was: on a straight way,
// around a corner, and with one teleport after the other
void TestAgentMode::whoWalksHasItBeforeThem()
{
    startIn3D();
    std::vector<std::unique_ptr<Person>> people;
    // From the start along these points, each after so many seconds, looking where
    // they go to
    struct Stop { float s; QVector3D at; };
    const auto add = [&](const QString& name, const QList<Stop>& way, bool jumps) {
        auto person = std::make_unique<Person>();
        person->name = name;
        person->before = true;
        const auto part = [way](float s) {
            qsizetype i = 1;
            while (i + 1 < way.size() && way[i].s <= s)
                ++i;
            return i;
        };
        person->eyes = [=](float s) {
            const auto& a = way[part(s) - 1];
            const auto& b = way[part(s)];
            if (jumps)
                return s < b.s ? a.at : b.at;
            return a.at + (b.at - a.at) * qBound(0.f, (s - a.s) / (b.s - a.s), 1.f);
        };
        person->yaw = [=](float s) {
            const QVector3D to = way[part(s)].at - way[part(s) - 1].at;
            return qRadiansToDegrees(std::atan2(-to.x(), -to.z()));
        };
        people.push_back(std::move(person));
    };
    const QVector3D start(0, 160, 400);
    const auto towards = [](float degrees) {
        const float to = qDegreesToRadians(degrees);
        return QVector3D(-std::sin(to), 0, -std::cos(to));
    };
    for (const float speed : {80.f, 110.f, 140.f})
        for (float far = 300; far <= 1500; far += 25)
            add(QStringLiteral("%1 m straight on at %2 m/s").arg(far / 100).arg(speed / 100),
                {{0, start}, {far / speed, start + towards(0) * far}}, false);
    // Far enough after the corner to be another place: who goes back for two metres
    // is still at the one before
    for (const float speed : {80.f, 110.f, 140.f})
        for (const float first : {300.f, 500.f, 700.f})
            for (const float then : {400.f, 600.f, 800.f})
                for (const float corner : {45.f, 90.f, 135.f, -45.f, -90.f, -135.f}) {
                    const QVector3D there = start + towards(0) * first;
                    add(QStringLiteral("%1 m, around a corner of %2 and %3 m at %4 m/s").arg(first / 100).arg(corner).arg(then / 100).arg(speed / 100),
                        {{0, start}, {first / speed, there}, {(first + then) / speed, there + towards(corner) * then}}, false);
                }
    for (const int jumps : {2, 3, 4})
        for (const float far : {200.f, 350.f, 500.f})
            for (const float each : {0.6f, 1.2f, 2.f}) {
                QList<Stop> way{{0, start}};
                for (int i = 1; i <= jumps; ++i)
                    way << Stop{i * each, start + towards(0) * (far * float(i))};
                add(QStringLiteral("%1 teleports of %2 m, one every %3 s").arg(jumps).arg(far / 100).arg(each), way, true);
            }

    // The longest walk takes 19 s
    goOn(people, 30);
    QStringList wrong;
    for (const auto& one : people) {
        if (one->lastMoved > 29)
            wrong << one->said();
        else if (!one->hasItBefore(30)) {
            const QVector3D off = one->presence->place()->at - one->eyes(30);
            wrong << one->said() + QStringLiteral(", and it is not before them, %1 cm off").arg(std::hypot(off.x(), off.z()));
        }
    }
    QVERIFY2(wrong.isEmpty(), qPrintable(wrongOnes(wrong, people.size())));
}

void TestAgentMode::itGoesAroundThem_data()
{
    QTest::addColumn<QVector3D>("from");
    QTest::addColumn<QVector3D>("to");
    QTest::addColumn<QVector3D>("walks");   // so far in a second, while it goes
    const QVector3D still, right(80, 0, -220), left(-80, 0, -220);
    QTest::newRow("from behind") << QVector3D(80, 0, 800) << right << still;
    QTest::newRow("from right behind them") << QVector3D(1, 0, 500) << right << still;
    QTest::newRow("from the other side") << QVector3D(-80, 0, -220) << right << still;
    QTest::newRow("from the other side, far behind") << QVector3D(200, 0, 700) << left << still;
    QTest::newRow("from very far") << QVector3D(300, 0, 5000) << right << still;
    QTest::newRow("they come towards it") << QVector3D(120, 0, 500) << right << QVector3D(20, 0, 100);
    QTest::newRow("a step down") << QVector3D(80, 90, 500) << right << still;
    // They look straight at it, a hair to the one side or the other
    const float hair = 500 * std::tan(qDegreesToRadians(1.f));
    QTest::newRow("before them, a hair left, to the right") << QVector3D(-hair, 0, -500) << right << still;
    QTest::newRow("before them, a hair right, to the right") << QVector3D(hair, 0, -500) << right << still;
    QTest::newRow("before them, a hair left, to the left") << QVector3D(-hair, 0, -500) << left << still;
    QTest::newRow("before them, a hair right, to the left") << QVector3D(hair, 0, -500) << left << still;
    // And they step aside while it goes
    QTest::newRow("before them, and they step aside") << QVector3D(hair, 0, -900) << right << QVector3D(60, 0, 0);
}

// Not through them, and not through what they look at, which is ahead of them
void TestAgentMode::itGoesAroundThem()
{
    QFETCH(QVector3D, from);
    QFETCH(QVector3D, to);
    QFETCH(QVector3D, walks);
    // Turned and moved, so that no direction is a special one
    for (const float yaw : {0.f, 130.f}) {
        const QQuaternion turn = QQuaternion::fromAxisAndAngle(0, 1, 0, yaw);
        QVector3D eyes(1000, 160, -500);
        const QVector3D foot(1000, 0, -500);
        AgentPlace now, there;
        now.at = foot + turn * from;
        there.at = foot + turn * to;
        there.size = 100;
        AgentGlide glide;
        glide.go(there, who(eyes, yaw));
        QVERIFY(glide.isOn());
        const float dt = 0.04f;
        const bool before = std::abs(from.x()) < 20 && from.z() < 0;
        float nearest = 1e6, narrowest = 180, fastest = 0, hardest = 0, seconds = 0, around = 0;
        std::optional<float> angle;
        QVector3D speed;
        for (; glide.isOn() && seconds < 20; seconds += dt) {
            const QVector3D was = now.at;
            if (seconds < 2)
                eyes += turn * walks * dt;
            now = glide.step(now, eyes, dt);
            const QVector3D way = turn.conjugated() * (now.at - QVector3D(eyes.x(), 0, eyes.z()));
            nearest = qMin(nearest, float(std::hypot(way.x(), way.z())));
            narrowest = qMin(narrowest, float(qRadiansToDegrees(std::abs(std::atan2(way.x(), -way.z())))));
            const float is_at = float(qRadiansToDegrees(std::atan2(way.x(), -way.z())));
            around += turned(angle.value_or(is_at), is_at);
            angle = is_at;
            const QVector3D is = (now.at - was) / dt;
            fastest = qMax(fastest, is.length());
            hardest = qMax(hardest, glide.isOn() ? (is - speed).length() : 0);
            speed = is;
            // Turned to them all the way
            const QVector3D looks(std::sin(qDegreesToRadians(now.yaw)), 0, std::cos(qDegreesToRadians(now.yaw)));
            QVERIFY(QVector3D::dotProduct(looks, (eyes - QVector3D(now.at.x(), eyes.y(), now.at.z())).normalized()) > 0.99f);
        }
        const QString said = QStringLiteral("%1 s, no nearer than %2, no closer to where they look than %3 degrees, "
                                            "at most %4 a second, and %5 more at once")
                                 .arg(seconds).arg(nearest).arg(narrowest).arg(fastest).arg(hardest);
        QCOMPARE(now.at, there.at);
        QCOMPARE(now.size, 100);
        QVERIFY2(seconds < 9, qPrintable(said));
        QVERIFY2(nearest > 140, qPrintable(said));
        // Where it belongs may be nearer to that, when they have moved
        const QVector3D end = turn.conjugated() * (there.at - eyes);
        const float aside = float(qRadiansToDegrees(std::abs(std::atan2(end.x(), -end.z()))));
        if (before)
            QVERIFY2(std::abs(around) < 60, qPrintable(said + QStringLiteral(", %1 degrees around them").arg(around)));
        else
            QVERIFY2(narrowest > qMin(15.f, aside - 1), qPrintable(said));
        // No jerk
        QVERIFY2(hardest < qMax(80.f, fastest * 0.4f), qPrintable(said));
    }
}

// Nearly behind them, and with speed for the other side, it is to go back
void TestAgentMode::itTurnsBackBehindThem()
{
    const auto look = who({0, 160, 0}, 0);
    AgentPlace now, right, left;
    now.at = {-150, 0, 300};
    right.at = {80, 0, -220};
    left.at = {-80, 0, -220};
    AgentGlide glide;
    glide.go(right, look);
    const auto angle = [&] { return qRadiansToDegrees(std::atan2(now.at.x(), -now.at.z())); };
    while (angle() < 0 && angle() > -178)
        now = glide.step(now, look.eyes, 0.02f);
    glide.go(left, look);
    float around = 0, most = 0, before = angle();
    for (int i = 0; i < 1000 && glide.isOn(); ++i) {
        now = glide.step(now, look.eyes, 0.02f);
        around += turned(before, angle());
        before = angle();
        most = qMax(most, std::abs(around));
    }
    QCOMPARE(now.at, left.at);
    QVERIFY2(most < 180, qPrintable(QString::number(most)));
}

// A camera of 60 degrees in a window of 1200 by 800
static AgentPlace::Scene through(const QVector3D& eye, float down)
{
    const QQuaternion gaze = QQuaternion::fromAxisAndAngle(1, 0, 0, -down);
    const float w = 1200, h = 800, f = h / 2 / std::tan(qDegreesToRadians(30.f));
    AgentPlace::Scene scene;
    scene.picture = {w, h};
    scene.toPicture = [=](const QVector3D& place) {
        const QVector3D at = gaze.conjugated() * (place - eye);
        return QVector3D(w / 2 - at.x() * f / at.z(), h / 2 + at.y() * f / at.z(), -at.z());
    };
    scene.fromPicture = [=](const QPointF& pixel, float distance) {
        return eye + gaze * (QVector3D((float(pixel.x()) - w / 2) / f, (h / 2 - float(pixel.y())) / f, -1) * qMax(1e-3f, distance));
    };
    return scene;
}

void TestAgentMode::whatIsNotMarkedIsInTheWayAsWell_data()
{
    QTest::addColumn<float>("floor");
    QTest::addColumn<bool>("wall");         // before the place on the right
    QTest::addColumn<bool>("right");
    QTest::newRow("nothing") << 0.f << false << true;
    QTest::newRow("a wall") << 0.f << true << false;
    QTest::newRow("a floor above") << 60.f << false << true;
    QTest::newRow("a floor below") << -40.f << false << true;
    QTest::newRow("a wall on a floor above") << 60.f << true << false;
}

// No ray meets anything here, as in a scene whose maker marked nothing as pickable
void TestAgentMode::whatIsNotMarkedIsInTheWayAsWell()
{
    QFETCH(float, floor);
    QFETCH(bool, wall);
    QFETCH(bool, right);
    const QVector3D eye(0, 160, 400);
    auto scene = through(eye, 10);
    scene.meets = [](const QVector3D&, const QVector3D&, float) { return std::nullopt; };
    // 200 wide and high at x 120, z 200
    const auto seen = [=, from = scene.fromPicture](const QPointF& pixel) -> std::optional<QVector3D> {
        const QVector3D way = (from(pixel, 1000) - eye).normalized();
        std::optional<QVector3D> out;
        if (way.y() < 0)
            out = eye + way * ((floor - eye.y()) / way.y());
        const QVector3D there = eye + way * ((200 - eye.z()) / way.z());
        if (wall && there.x() > 20 && there.x() < 220 && there.y() > floor && there.y() < floor + 200
            && (!out || (there - eye).length() < (*out - eye).length()))
            out = there;
        return out;
    };
    scene.seen = seen;

    const AgentPlace::Start start{{eye.x(), 0, eye.z()}, 0};
    // As far off as its feet are still in the picture
    const auto beside = AgentPlace::besideTheStart(start, scene, {0, 270, 90});
    const auto at = [](const AgentPlace& place) {
        return QStringLiteral("%1 %2 %3, %4 high").arg(place.at.x()).arg(place.at.y()).arg(place.at.z()).arg(place.size);
    };
    const auto fitting = AgentPlace::inThePicture(eye, scene);
    QVERIFY(fitting);
    for (const AgentPlace& place : {beside, *fitting}) {
        QVERIFY2(place.isSeen(scene), qPrintable(at(place)));
        // On the floor, not in it and not over it
        QVERIFY2(qAbs(place.at.y() - floor) < 1, qPrintable(at(place)));
        // Nothing of it is behind the wall
        QVERIFY2(!wall || place.at.x() < 0 || place.at.z() > 200, qPrintable(at(place)));
    }
    QCOMPARE(beside.at.x() > 0, right);
    // One that is behind the wall is not seen, though it is in the picture
    AgentPlace behind;
    behind.at = {90, floor, 130};
    if (wall)
        QVERIFY(!behind.isSeen(scene));
}

void TestAgentMode::whoStepsUpLeavesItWhereItIs()
{
    AgentPlace place;
    place.at = {90, 0, 130};
    auto near = through({0, 160, 280}, 0);
    // Its feet are below the picture
    QVERIFY(near.toPicture(place.at).y() > near.picture.height());
    QVERIFY(!place.isSeen(near));
    QVERIFY(place.isInView(near));
    // Something before its face
    near.seen = [](const QPointF&) { return QVector3D(60, 150, 200); };
    QVERIFY(!place.isInView(near));
    // Turned away, and past it
    QVERIFY(!place.isInView(through({-400, 160, 280}, 0)));
    QVERIFY(!place.isInView(through({0, 160, 0}, 0)));
    QVERIFY(!place.isInView({}));
}

// All of it in a window that is really drawn: what a ray meets, what is seen, and
// the key. Skipped where nothing is drawn; the test loader_agent_render has it.
void TestAgentMode::onScreenItStandsWhereItIsSeen_data()
{
    QTest::addColumn<bool>("marked");       // the floor
    QTest::addColumn<bool>("wall");
    QTest::addColumn<bool>("above");        // a second floor, never marked
    QTest::addColumn<QByteArray>("ids");    // what the sandbox calls something in it
    QTest::newRow("a wall, nothing marked") << false << true << false << QByteArray();
    QTest::newRow("a wall, the floor marked") << true << true << false << QByteArray();
    QTest::newRow("a floor over a marked one") << true << false << true << QByteArray();
    QTest::newRow("a marked floor alone") << true << false << false << QByteArray();
    // Names the view has as well
    QTest::newRow("a wall, the root is the scene") << true << true << false << QByteArray("ROOT scene");
    QTest::newRow("a wall, a node is the scene") << true << true << false << QByteArray("NODE scene");
    QTest::newRow("a wall, a node is pickSubset") << true << true << false << QByteArray("NODE pickSubset");
}

void TestAgentMode::onScreenItStandsWhereItIsSeen()
{
    if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
        QSKIP("nothing is drawn here");
    QFETCH(bool, marked);
    QFETCH(bool, wall);
    QFETCH(bool, above);
    QFETCH(QByteArray, ids);
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(R"(import QtQuick
import QtQuick3D
Item {
    ROOT
    property int version: 1
    readonly property alias view: view
    readonly property alias eye: eye
    readonly property alias wall: wall
    function told() { return "" }
    component Plain: Model { source: "#Rectangle"; materials: PrincipledMaterial { baseColor: "#7d8a72" } }
    View3D {
        id: view
        anchors.fill: parent
        camera: eye
        PerspectiveCamera { id: eye; y: ABOVE ? 160 : 300; z: ABOVE ? 400 : 450; eulerRotation.x: ABOVE ? -10 : -30 }
        DirectionalLight { eulerRotation.x: -50 }
        Node { NODE }
        Plain { eulerRotation.x: -90; scale: Qt.vector3d(40, 40, 1); pickable: MARKED }
        Plain { eulerRotation.x: -90; scale: Qt.vector3d(40, 40, 1); y: 60; visible: ABOVE }
        Plain { id: wall; visible: WALL; x: 120; y: 100; z: 200; scale: Qt.vector3d(2, 2, 1) }
        // To be picked, and nothing of it is drawn
        Model { source: "#Cube"; pickable: true; x: 90; y: 100; z: 280; scale: Qt.vector3d(3, 3, 0.1); visible: !WALL }
    }
}
)").replace("MARKED", marked ? "true" : "false").replace("ABOVE", above ? "true" : "false")
              .replace("WALL", wall ? "true" : "false")
              .replace("ROOT", ids.startsWith("ROOT") ? "id: " + ids.mid(5) : QByteArray())
              .replace("NODE", ids.startsWith("NODE") ? "id: " + ids.mid(5) : QByteArray()));
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->addSandboxes({m_dir->filePath("one/Sandbox.qml")});
    m_loader->setSbxIndex(0);
    QString error;
    m_loader->setAgent(AgentSettings::read(settingsFile(*m_dir, m_agent->port(), m_speech->port()), &error));
    QCOMPARE(error, "");
    m_window = std::make_unique<MainWindow>(m_loader.get());
    m_window->resize(1200, 860);
    m_window->show();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTRY_VERIFY(figure()->character());
    QTest::qWait(200);

    auto* view = root()->property("view").value<QQuickItem*>();
    auto* eye = root()->property("eye").value<QObject*>();
    auto* container = m_window->findChild<HotReloadContainer*>();
    const auto pixel = [&](const QVector3D& place) {
        QVector3D out;
        QMetaObject::invokeMethod(view, "mapFrom3DScene", Q_RETURN_ARG(QVector3D, out), Q_ARG(QVector3D, place));
        return out.toPointF();
    };
    // The nearest of what is marked and what is not
    if (wall) {
        const auto seen = ClayScene::seenAt(view, pixel({120, 100, 200}), container->engine());
        QVERIFY(seen);
        QVERIFY2((*seen - QVector3D(120, 100, 200)).length() < 2,
                 qPrintable(QStringLiteral("%1 %2 %3").arg(seen->x()).arg(seen->y()).arg(seen->z())));
    }
    const auto ask = [&] {
        press(TalkKey::kKey);
        QTest::qWait(100);
        release(TalkKey::kKey);
        // It may have to go somewhere
        QTest::qWait(300);
        QTRY_VERIFY_WITH_TIMEOUT(!figure()->glides(), 8000);
        QCOMPARE(figure()->at(), figure()->pose().at);
    };
    const auto at = [&] {
        const auto pose = figure()->pose();
        return QStringLiteral("%1 %2 %3, %4 high").arg(pose.at.x()).arg(pose.at.y()).arg(pose.at.z()).arg(pose.size);
    };
    const auto stands = [&] {
        const QVector3D place = figure()->pose().at;
        return qAbs(place.y() - (above ? 60 : 0)) < 1 && (!wall || place.x() < 0 || place.z() > 200);
    };
    QVERIFY2(stands(), qPrintable(at()));
    ask();
    QVERIFY2(stands(), qPrintable(at()));
    if (wall || above)
        return;

    // Somebody steps up to it: its feet are out of the picture, and it stays
    const auto before = figure()->pose();
    QCOMPARE(before.size, 125);
    eye->setProperty("position", before.at + QVector3D(-40, 160, 130));
    eye->setProperty("eulerRotation", QVector3D(0, 0, 0));
    QTest::qWait(200);
    QVERIFY(pixel(before.at).y() > view->height());
    ask();
    QCOMPARE(figure()->pose().at, before.at);
    QCOMPARE(figure()->pose().size, before.size);

    // Something is put before it: it comes to where it is seen
    auto* before_it = root()->property("wall").value<QObject*>();
    before_it->setProperty("position", before.at + QVector3D(0, 100, 50));
    before_it->setProperty("visible", true);
    QTest::qWait(200);
    ask();
    QVERIFY2(figure()->pose().at != before.at, qPrintable(at()));
    before_it->setProperty("visible", false);

    // And when they have turned away
    const auto there = figure()->pose().at;
    eye->setProperty("eulerRotation", QVector3D(-20, 180, 0));
    QTest::qWait(200);
    ask();
    QVERIFY2(figure()->pose().at != there, qPrintable(at()));
    const QPointF seen = pixel(figure()->pose().at + QVector3D(0, figure()->pose().size, 0));
    QVERIFY(QRectF(0, 0, view->width(), view->height()).contains(seen));
}

void TestAgentMode::onScreenItStandsBesideATable_data()
{
    QTest::addColumn<QByteArray>("shape");
    QTest::addColumn<bool>("marked");       // the table; the floor is
    QTest::newRow("a table") << QByteArray("y: 72; scale: Qt.vector3d(1.6, 0.05, 0.9)") << true;
    QTest::newRow("a block") << QByteArray("y: 37; scale: Qt.vector3d(1.6, 0.74, 0.9)") << true;
    QTest::newRow("a block that is not marked") << QByteArray("y: 37; scale: Qt.vector3d(1.6, 0.74, 0.9)") << false;
}

// Rays that meet real models, from above and through a table. They go on and ask,
// and where it would stand beside them is one.
void TestAgentMode::onScreenItStandsBesideATable()
{
    if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
        QSKIP("nothing is drawn here");
    QFETCH(QByteArray, shape);
    QFETCH(bool, marked);
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(R"(import QtQuick
import QtQuick3D
Item {
    property int version: 1
    readonly property alias eye: eye
    function told() { return "" }
    View3D {
        anchors.fill: parent
        camera: eye
        PerspectiveCamera { id: eye; y: 160; z: 1500; eulerRotation.x: -20 }
        DirectionalLight { eulerRotation.x: -50 }
        Model { source: "#Rectangle"; eulerRotation.x: -90; scale: Qt.vector3d(40, 40, 1); pickable: true
                materials: PrincipledMaterial { baseColor: "#7d8a72" } }
        Model { source: "#Cube"; x: 80; z: 230; SHAPE; pickable: MARKED
                materials: PrincipledMaterial { baseColor: "#a0522d" } }
    }
}
)").replace("SHAPE", shape).replace("MARKED", marked ? "true" : "false"));
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->addSandboxes({m_dir->filePath("one/Sandbox.qml")});
    m_loader->setSbxIndex(0);
    QString error;
    // With a size of its own it goes where it does for somebody in a headset, and not
    // where it fits the picture
    AgentSettings settings = AgentSettings::read(settingsFile(*m_dir, m_agent->port(), m_speech->port()), &error);
    QCOMPARE(error, "");
    settings.characterSize = 125;
    m_loader->setAgent(settings);
    m_window = std::make_unique<MainWindow>(m_loader.get());
    m_window->resize(1200, 860);
    m_window->show();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTRY_VERIFY(figure()->character());
    QTest::qWait(200);
    QVERIFY((figure()->pose().at - QVector3D(80, 0, 1280)).length() < 1);
    root()->property("eye").value<QObject*>()->setProperty("position", QVector3D(0, 160, 450));
    QTest::qWait(200);
    press(TalkKey::kKey);
    QTest::qWait(100);
    release(TalkKey::kKey);
    QTRY_VERIFY_WITH_TIMEOUT(figure()->pose().at.z() < 1000 && !figure()->glides(), 8000);
    QTest::qWait(300);
    const auto pose = figure()->pose();
    const QString at = QStringLiteral("%1 %2 %3, %4 high").arg(pose.at.x()).arg(pose.at.y()).arg(pose.at.z()).arg(pose.size);
    QVERIFY2(qAbs(pose.at.y()) < 1, qPrintable(at));
    QCOMPARE(pose.size, 125);
    QVERIFY2(std::abs(pose.at.x() - 80) > 80 || std::abs(pose.at.z() - 230) > 45, qPrintable(at));
}

void TestAgentMode::onScreenItIsPutWhereItIsSeen_data()
{
    QTest::addColumn<bool>("marked");
    QTest::newRow("marked") << true;
    QTest::newRow("not marked") << false;
}

// The mouse and real models: a floor, a block, a wall and a post before it all
void TestAgentMode::onScreenItIsPutWhereItIsSeen()
{
    if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
        QSKIP("nothing is drawn here");
    QFETCH(bool, marked);
    write(m_dir->filePath("one/Sandbox.qml"), QByteArray(R"(import QtQuick
import QtQuick3D
Item {
    property int version: 1
    readonly property alias view: view
    property int presses: 0
    function told() { return "" }
    MouseArea { anchors.fill: parent; onPressed: parent.presses++ }
    component Thing: Model {
        property color tint
        pickable: MARKED
        materials: PrincipledMaterial { baseColor: tint }
    }
    View3D {
        id: view
        anchors.fill: parent
        environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#a8c0d8" }
        camera: PerspectiveCamera { y: 200; z: 1500; eulerRotation.x: -20 }
        DirectionalLight { eulerRotation: Qt.vector3d(-50, 30, 0); castsShadow: true }
        Thing { source: "#Rectangle"; eulerRotation.x: -90; scale: Qt.vector3d(40, 40, 1); tint: "#7d8a72" }
        Thing { source: "#Cube"; x: -120; y: 37; z: 1130; scale: Qt.vector3d(1.6, 0.74, 0.9); tint: "#a0522d" }
        Thing { source: "#Cube"; y: 150; z: 900; scale: Qt.vector3d(20, 3, 0.2); tint: "#d8d0c0" }
        Thing { source: "#Cylinder"; x: 51; y: 40; z: 1330; scale: Qt.vector3d(0.1, 0.8, 0.1); tint: "#404040" }
    }
}
)").replace("MARKED", marked ? "true" : "false"));
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->addSandboxes({m_dir->filePath("one/Sandbox.qml")});
    m_loader->setSbxIndex(0);
    QString error;
    AgentSettings settings = AgentSettings::read(settingsFile(*m_dir, m_agent->port(), m_speech->port()), &error);
    QCOMPARE(error, "");
    settings.characterSize = 125;
    m_loader->setAgent(settings);
    m_window = std::make_unique<MainWindow>(m_loader.get());
    m_window->resize(1200, 860);
    m_window->show();
    QTRY_VERIFY(line().startsWith("Hold "));
    QTRY_VERIFY(figure()->character());
    QTest::qWait(300);
    const auto at = [&] { return figure()->pose().at; };
    const auto said = [&] { return QDebug::toString(at()); };
    QVERIFY2(isAt(at(), {80, 0, 1280}), qPrintable(said()));
    const auto presses = [&] { return root()->property("presses").toInt(); };

    // The post is before it
    const QVector3D start = at();
    drag(pixelOf({51, 50, 1335}), pixelOf({250, 0, 1100}));
    QCOMPARE(presses(), 1);
    QCOMPARE(at(), start);
    // On the block, and all of it is on it
    drag(chest(), pixelOf({-120, 74, 1130}));
    QVERIFY2(isAt(at(), {-120, 74, 1130}), qPrintable(said()));
    // Before the wall
    drag(chest(), pixelOf({150, 60, 910}), 1);
    QVERIFY2(qAbs(at().y()) < 3 && at().z() > 910 + 18 && at().z() < 990, qPrintable(said()));
    // On the floor again, and at the side of the block beside it
    drag(chest(), pixelOf({250, 0, 1200}));
    QVERIFY2(isAt(at(), {250, 0, 1200}), qPrintable(said()));
    drag(chest(), pixelOf({-100, 20, 1175}));
    QVERIFY2(qAbs(at().y()) < 3 && at().z() > 1175 + 18, qPrintable(said()));
    QCOMPARE(presses(), 1);
    if (const QString folder = qEnvironmentVariable("CLAY_TEST_PICTURES"); !folder.isEmpty())
        QTest::qWait(400), m_window->grab().save(folder + "/put-" + QTest::currentDataTag() + ".png");
}

void TestAgentMode::atTheEdgeOfThePicture_data()
{
    QTest::addColumn<QVector3D>("eye");
    QTest::addColumn<float>("down");        // degrees it looks down
    QTest::addColumn<bool>("panel");        // on the right
    QTest::newRow("a room") << QVector3D(0, 160, 400) << 0.f << false;
    QTest::newRow("a table") << QVector3D(0, 12, 12) << 45.f << false;
    QTest::newRow("a table with a panel") << QVector3D(0, 12, 12) << 45.f << true;
    QTest::newRow("a country") << QVector3D(0, 9000, 9000) << 45.f << false;
    QTest::newRow("from above") << QVector3D(0, 500, 0) << 80.f << false;
    QTest::newRow("from below") << QVector3D(0, -50, 300) << -10.f << false;
}

void TestAgentMode::atTheEdgeOfThePicture()
{
    QFETCH(QVector3D, eye);
    QFETCH(float, down);
    QFETCH(bool, panel);
    const float w = 1200, h = 800;
    AgentPlace::Scene scene = through(eye, down);
    if (panel)
        scene.covered = [=](const QPointF& pixel) { return pixel.x() > w * 0.6; };
    const auto place = AgentPlace::inThePicture(eye, scene);
    QVERIFY(place);
    const QVector3D feet = scene.toPicture(place->at), top = scene.toPicture(place->at + QVector3D(0, place->size, 0));
    const QString said = QStringLiteral("feet %1 %2, top %3 %4, size %5").arg(feet.x()).arg(feet.y())
                             .arg(top.x()).arg(top.y()).arg(place->size);
    for (const QVector3D& part : {feet, top})
        QVERIFY2(part.z() > 0 && QRectF(0, 0, w, h).contains(part.toPointF()), qPrintable(said));
    const float tall = (top - feet).toVector2D().length();
    QVERIFY2(tall < h * 0.4f && (down > 70 || tall > h * 0.12f), qPrintable(said));
    if (eye.y() > 0)
        QVERIFY2(qAbs(place->at.y()) < eye.y() * 0.01f, qPrintable(said));
    QCOMPARE(feet.x() > w / 2, !panel);
    // Without a picture nobody knows
    QVERIFY(!AgentPlace::inThePicture(eye, {}));
}

void TestAgentMode::theTextStandsOverItsHead()
{
    startIn3D();
    holdAndLetGo();
    auto* card = m_window->findChild<AgentCard*>("agentCard");
    QTRY_VERIFY(card->isVisible());
    const QRect scene = card->parentWidget()->rect();
    // Where it stands: under the text, and all of it is seen
    QTRY_VERIFY(figure()->overHead());
    const auto apart = [&] {
        const QRectF text(card->geometry());
        const QPointF over = *figure()->overHead();
        return std::hypot(over.x() - qBound(text.left(), over.x(), text.right()),
                          over.y() - qBound(text.top(), over.y(), text.bottom()));
    };
    QTRY_VERIFY2(apart() < 65, qPrintable(QString::number(apart())));
    disconnect(figure(), &AgentFigure::pictured, nullptr, nullptr);
    card->standOver(QPointF(500, 300));
    QCOMPARE(card->geometry().bottom() + 1, 300);
    QVERIFY(qAbs(card->geometry().center().x() - 500) < 80);
    QVERIFY(scene.contains(card->geometry()));
    // No room above: beside it, so that its face is still seen
    card->standOver(QPointF(500, 20));
    QVERIFY(scene.contains(card->geometry()));
    QVERIFY(card->geometry().right() < 500);
    card->standOver({});
    QVERIFY(card->geometry().bottom() > scene.height() - 40);
}

int main(int argc, char** argv)
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && qEnvironmentVariableIsEmpty("DISPLAY")
        && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    // Without it macOS gives one that is too old for 3D
    if (qgetenv("QSG_RHI_BACKEND") == "opengl") {
        QSurfaceFormat format = QSurfaceFormat::defaultFormat();
        format.setVersion(4, 1);
        format.setProfile(QSurfaceFormat::CoreProfile);
        format.setDepthBufferSize(24);
        QSurfaceFormat::setDefaultFormat(format);
    }
    QApplication app(argc, argv);
    TestAgentMode test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_agent_mode.moc"
