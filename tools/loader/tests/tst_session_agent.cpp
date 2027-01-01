// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// An agent in a session (#762): the host is the loader's own window in this
// process, with scripted services beside it, and two guests are processes of
// their own that join over a real connection. One is Clayground Live with its
// real stage and a head and hands that are made up, the other one that as well
// or a window with --join. Files stand in for the microphones, and everything is
// played at volume 0.

#include "agentmode.h"
#include "agentview.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"
#include "joining.h"
#include "linesin.h"
#include "livescene.h"
#include "mainwindow.h"
#include "meetingserver.h"
#include "scriptedservices.h"
#include "sessionmode.h"

#include <agentlistener.h>
#include <claysandboxname.h>
#include <session.h>

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickWidget>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QVector3D>
#include <QtEndian>
#include <functional>
#include <memory>

namespace {
// As in tst_session.cpp: over the internet with CLAY_SESSION_TEST_OVER=internet
bool overInternet()
{
    return qEnvironmentVariable("CLAY_SESSION_TEST_OVER") == QLatin1String("internet");
}
QByteArray code() { return overInternet() ? "042517482913706155" : "482913706155"; }

// A scene that can be switched, as the manual has it
const char* kLanguages = "property bool german: true\n"
                         "property string agentLanguage: german ? \"de\" : \"en\"\n"
                         "function switchAgentLanguage() { german = !german }";

const char* kScene = R"(import QtQuick
import QtQuick3D
Item {
    property int version: %1
    readonly property alias pump: pump
    readonly property alias wall: wall
    View3D {
        anchors.fill: parent
        camera: eye
        PerspectiveCamera { id: eye; y: 150; z: 300 }
        Node { id: pump; objectName: "pump_2"; property Model body: Model { parent: pump; source: "#Cube"; pickable: true } }
        Model { id: wall; source: "#Cube"; pickable: true }
    }
    Rectangle { objectName: "sign"; width: 100; height: 100 }
}
)";

// The stage of the app itself; without a VR session nothing answers a ray
const char* kStage = R"(import QtQuick
import QtQuick3D
LiveStage {
    id: stage
    property Model target: null
    property bool beam: false
    property int pulls: 0
    onTriggerPressed: ++pulls
    // The right hand at the agent's text, wherever that stands
    function pullAtText() {
        const text = _takers.find(one => one.words !== undefined);
        aimAt(text.mapPositionToScene(Qt.vector3d(0, text.above ? 40 : text.lower ? -520 : -190, 0)));
        _rightTrigger.read(1);
    }
    function aimAt(place, hand) {
        const one = hand || rightHand;
        one.rotation = locomotion.origin.sceneRotation.inverted().times(Quaternion.lookAt(one.scenePosition, place));
    }
    // And at the agent's character, at its chest
    function chest() {
        const figure = _takers.find(one => one.figure !== undefined).figure;
        return figure.at.plus(Qt.vector3d(0, figure.size * 0.6, 0));
    }
    function pullAtCharacter() { aimAt(chest()); _rightTrigger.read(1); }
    comfort.storeName: ""
    askAtFirstStart: false
    locomotion.castRay: () => ({ hit: false })
    _pick: (from, direction) => beam ? { hitType: PickResult.Model, distance: 200,
        scenePosition: from.plus(direction.times(200)), sceneNormal: Qt.vector3d(0, 0, 1),
        objectHit: target, itemHit: null } : null
    Component.onCompleted: {
        _tracking = true;
        locomotion.headPosition = Qt.vector3d(0, 160, 0);
        rightHand.position = Qt.vector3d(20, 120, -30);
        rightHand.visible = true;
    }
}
)";

void write(const QString& path, const QByteArray& content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size())
        qFatal("cannot write %s", qPrintable(path));
}

// A second of a tone that is told from another one by how loud it is
QByteArray voice(int part)
{
    QByteArray wav = toneWav(1000);
    auto* samples = reinterpret_cast<qint16*>(wav.data() + 44);
    for (qsizetype i = 0; i < (wav.size() - 44) / 2; ++i)
        samples[i] = qint16(samples[i] / part);
    return wav;
}

// Which of them this recording has, by its loudest sample; 0 for none
int voiceIn(const QByteArray& form)
{
    const QByteArray wav = form.mid(form.indexOf("RIFF"));
    int most = 0;
    for (qsizetype at = 44; at + 1 < qMin<qsizetype>(wav.size(), 8000); at += 2)
        most = qMax(most, qAbs(int(qFromLittleEndian<qint16>(wav.constData() + at))));
    return most > 3000 ? qRound(12000. / most) : 0;
}

// ---------------------------------------------------------------- the guests

void evaluate(QObject* object, const QString& line)
{
    QQmlExpression expression(QQmlEngine::contextForObject(object), object, line);
    expression.evaluate();
    if (expression.hasError())
        qWarning().noquote() << "cannot do" << line << "-" << expression.error().toString();
}

// Does what it reads, line by line, and says what there is whenever it changes
class Report : public QObject
{
public:
    Report(std::function<QJsonObject()> now, std::function<void(const QString&)> act)
        : m_lines(std::move(act))
    {
        connect(&m_often, &QTimer::timeout, this, [this, now] {
            const QByteArray line = QJsonDocument(now()).toJson(QJsonDocument::Compact);
            if (line == m_last)
                return;
            m_last = line;
            writeLine("now " + line);
        });
        m_often.start(10);
    }

private:
    LinesIn m_lines;
    QTimer m_often;
    QByteArray m_last;
};

QJsonObject stateOf(GuestSession& guest, AgentListener& agent)
{
    QJsonArray notes;
    if (const auto* all = guest.notes()) {
        QVariant list = all->property("_list");
        if (list.metaType() == QMetaType::fromType<QJSValue>())
            list = list.value<QJSValue>().toVariant();
        const auto each = list.toList();
        for (const QVariant& one : each)
            notes << one.toMap()["text"].toString();
    }
    const auto& figure = agent.figure();
    const auto place = [](const QVariant& at) {
        return at.canConvert<QVector3D>() ? QJsonValue(QJsonArray::fromVariantList(AgentPoses::list(at.value<QVector3D>())))
                                          : QJsonValue();
    };
    return {{"character", figure.character() != nullptr},
            {"at", figure.character() ? place(figure.at()) : QJsonValue()},
            {"size", figure.size()},
            {"doing", figure.doing()},
            {"step", figure.character() ? figure.character()->property("step").toString() : QString()},
            {"sees", place(figure.sees())},
            {"pointsTo", place(figure.pointsTo())},
            {"wordsAtFigure", figure.showsWords()},
            {"inside", guest.phase() == GuestSession::Inside},
            {"asked", guest.phase() == GuestSession::Asking},
            {"people", guest.peopleShown()},
            {"notes", notes},
            {"agent", agent.isThere()},
            {"mine", agent.isMine()},
            {"words", QJsonObject::fromVariantMap(guest.agentWords())},
            {"sound", agent.sound() != nullptr},
            {"playing", agent.sound() && agent.sound()->playing()},
            {"recording", agent.sound() && agent.sound()->recording()}};
}

// Clayground Live
int headset(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    QQmlComponent component(&engine);
    component.setData(kStage, QUrl::fromLocalFile(QStringLiteral(XR_LIVE_DIR "/Test.qml")));
    std::unique_ptr<QObject> stage(component.create());
    if (!stage) {
        qCritical().noquote() << component.errorString();
        return 1;
    }
    LiveScene scene(stage.get());
    Joining joining(stage.get(), &engine, &scene, QString::fromLocal8Bit(argv[2]));
    joining.guest().setName("Quest 3");
    const auto room = [&] { return joining.guest().room(); };
    Report report([&] {
        QJsonObject now = stateOf(joining.guest(), joining.agent());
        now["version"] = scene.root() ? scene.root()->property("version").toInt() : 0;
        QVariant actions = stage->property("_askActions");
        now["actions"] = actions.value<QJSValue>().property("length").toInt();
        now["languageActions"] = stage->property("_languageActions").value<QJSValue>().property("length").toInt();
        now["language"] = scene.root() ? scene.root()->property("agentLanguage").toString() : QString();
        const auto* board = room() ? room()->property("agentBoard").value<QObject*>() : nullptr;
        now["board"] = board && board->property("visible").toBool();
        now["boardX"] = board ? qRound(board->property("scenePosition").value<QVector3D>().x()) : 0;
        now["pulls"] = stage->property("pulls").toInt();
        now["page"] = stage->property("page").toString();
        now["message"] = stage->property("message").toString();
        return now;
    }, [&](const QString& line) {
        if (line.startsWith("point ")) {
            const QString at = line.mid(6);
            QObject* thing = nullptr;
            if (at == "pump")
                thing = scene.root()->property("pump").value<QObject*>()->property("body").value<QObject*>();
            else if (at == "wall")
                thing = scene.root()->property("wall").value<QObject*>();
            if (thing)
                stage->setProperty("target", QVariant::fromValue(thing));
            else
                evaluate(stage.get(), "target = null");
            stage->setProperty("beam", at != "nowhere");
            evaluate(stage.get(), "laser.on = true; _aimLaser()");
        } else if (line.startsWith("raw ")) {
            // What a changed program could send
            joining.guest().sayAgent(QJsonDocument::fromJson(line.mid(4).toUtf8()).object().toVariantMap());
        } else if (line.startsWith("scene ")) {
            // Somebody uses a switch of the scene there
            evaluate(scene.root(), line.mid(6));
        } else if (line.startsWith("note ")) {
            evaluate(joining.guest().notes(), line.mid(5));
        } else {
            evaluate(stage.get(), line);
        }
    });
    const int code = app.exec();
    scene.clear();
    return code;
}

// The loader with --join
int window(int argc, char** argv)
{
    QApplication app(argc, argv);
    ClayLiveLoader loader;
    loader.setJoins(true);
    loader.setSessionName("Ben");
    MainWindow window(&loader);
    window.show();
    auto* session = window.session();
    const auto button = [&] { return window.findChild<QPushButton*>("sessionYes"); };
    Report report([&] {
        QJsonObject now = stateOf(*session->guest(), *session->agent());
        const auto* root = window.findChild<HotReloadContainer*>()->rootObject();
        now["version"] = root ? root->property("version").toInt() : 0;
        const auto shown = [&](const char* name) {
            const auto* label = window.findChild<QLabel*>(name);
            return label && label->isVisible() ? label->text() : QString();
        };
        now["read"] = QJsonArray{shown("agentQuestion"), shown("agentAnswer"), shown("agentNotice")};
        return now;
    }, [&](const QString& line) {
        if (line.startsWith("code ")) {
            window.findChild<QLineEdit*>("sessionCode")->setText(line.mid(5));
            button()->click();
        } else if (line == "yes") {
            button()->click();
        } else if (line == "click the text") {
            const auto* card = window.findChild<AgentCard*>("agentCard");
            QTest::mouseClick(window.windowHandle(), Qt::LeftButton, {}, card->mapTo(&window, card->rect().center()));
        } else if (line == "hold") {
            QTest::keyPress(window.windowHandle(), Qt::Key(TalkKey::kKey));
            QTimer::singleShot(400, &window, [&] {
                QTest::keyRelease(window.windowHandle(), Qt::Key(TalkKey::kKey));
            });
        } else {
            qWarning().noquote() << "cannot do" << line;
        }
    });
    return app.exec();
}

// One of them, seen from here
class Guest
{
public:
    Guest(const QString& kind, const QString& folder, int microphone)
    {
        write(folder + "/spoken.wav", voice(microphone));
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("CLAY_MICROPHONE_FILE", folder + "/spoken.wav");
        environment.insert("CLAY_STORAGE_DIR", folder + "/store");
        environment.insert("CLAY_SOUND_MUTE", "1");
        environment.insert("QT_QPA_PLATFORM", "offscreen");
        environment.insert("QT_QUICK_BACKEND", "software");
        // No headset and no simulator is asked
        environment.insert("XR_RUNTIME_JSON", folder + "/no-runtime.json");
        environment.insert("XR_LOADER_DEBUG", "none");
        m_process.setProcessEnvironment(environment);
        m_process.setProcessChannelMode(QProcess::MergedChannels);
        m_process.start(QCoreApplication::applicationFilePath(), {"--" + kind, folder + "/copy"});
    }
    ~Guest()
    {
        m_process.closeWriteChannel();
        if (!m_process.waitForFinished(3000)) {
            m_process.kill();
            m_process.waitForFinished();
        }
    }

    // As when its battery is empty
    void kill() { m_process.kill(); }
    void tell(const QByteArray& line) { m_process.write(line + '\n'); }
    QByteArray log()
    {
        m_log += m_process.readAll();
        return m_log;
    }
    QJsonObject now()
    {
        log();
        const qsizetype end = m_log.lastIndexOf('\n');
        const qsizetype begin = m_log.lastIndexOf("now {", end);
        return begin < 0 ? QJsonObject()
                         : QJsonDocument::fromJson(m_log.mid(begin + 4, m_log.indexOf('\n', begin) - begin - 4)).object();
    }
    QJsonValue operator[](const char* name) { return now()[QLatin1String(name)]; }
    QString said(const char* part) { return now()["words"][QLatin1String(part)].toString(); }
    // How many sentences were played, and to their end
    int played() { return int(log().count("speech: played")); }

private:
    QProcess m_process;
    QByteArray m_log;
};
} // namespace

#define TRY(condition) QTRY_VERIFY2_WITH_TIMEOUT(condition, qPrintable(trouble()), 20000)

class TestSessionAgent : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void askedInAHeadsetAndHeardByAll();
    void theQuestionSaysWhatTheHeadsetPointsAt();
    void aSaveCutsNothingOff();
    void onlyTheHostAsks();
    void theLanguageOfTheHeadsetsScene();
    void theSceneIsSwitchedFromTheHeadset();
    void theSettingsFileIsAMatterOfTheHost();
    void everybodyReadsThatItSearches();
    void aRefusalCanBeReadWhileTheAnswerGrows();
    void theTextComesAlong();
    void theTextGoesByItself();
    void eachClosesTheirOwnText();
    void theSameErrorIsReadAgain();
    void theMarkStaysWithTheHeadset();
    void theAgentGoesAndTheSessionStays();
    void everybodySeesOneCharacter();
    void aPictureOfWhatTheHeadsetSees();
    void whatCameOfAChangeInTheHeadset();
    void whatTheHeadsetCouldNotShowBefore();
    void itComesAlongWithWhoAsks();
    void itComesAlongWhileTheAnswerGoesOn();
    void theHandOfAHeadsetHasIt();
    void theirHeadsetPutsItElsewhere();
    void itIsPutDownWhenTheHeadsetGoes();
    void theyLookAroundWhereTheyArrive();
    void theyTurnRoundBeforeAWall();
    void theyLookAtAMachineOnAWall_data();
    void theyLookAtAMachineOnAWall();
    void twoHeadsetsWithoutAnAgent_data();
    void twoHeadsetsWithoutAnAgent();

private:
    enum Agent { NoAgent, WithAgent };
    void host(Agent agent);
    // Both are in, and one has a headset in any case
    void join(const QString& other);
    void mark(const QString& name);
    void askFromHeadset(int asks);
    QString trouble()
    {
        QString out = QStringLiteral("host: %1\n").arg(m_window ? m_window->findChild<QLabel*>("sessionLine")->text() : "");
        for (auto* guest : {m_headset.get(), m_other.get()})
            if (guest)
                out += QString::fromUtf8(guest->log().right(2500)) + "\n----\n";
        return out;
    }
    QPushButton* button(const char* name) { return m_window->findChild<QPushButton*>(name); }
    QString line() { return m_window->findChild<QLabel*>("agentLine")->text(); }
    AgentSound* sound() { return m_window->agent()->sound(); }
    HostSession* sharing() { return m_window->session()->host(); }
    int version() { return m_window->findChild<HotReloadContainer*>()->rootObject()->property("version").toInt(); }
    // `more` of its root's properties
    void save(int version, const QByteArray& more = {})
    {
        write(m_dir->filePath("room/Sandbox.qml"), QByteArray(kScene).replace("%1", QByteArray::number(version) + "\n" + more));
    }

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<ScriptedAgent> m_agent;
    std::unique_ptr<ScriptedSpeech> m_speech;
    std::unique_ptr<ClayLiveLoader> m_loader;
    std::unique_ptr<MainWindow> m_window;
    std::unique_ptr<Guest> m_headset;
    std::unique_ptr<Guest> m_other;
    std::unique_ptr<MeetingServer> m_server;
};

void TestSessionAgent::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    // Tests run beside each other, and beside a session somebody has open
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    qputenv("CLAY_SESSION_CODE", code());
    m_server = std::make_unique<MeetingServer>();
    m_server->use();
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath("host-store").toUtf8());
    write(m_dir->filePath("host.wav"), voice(1));
    qputenv("CLAY_MICROPHONE_FILE", m_dir->filePath("host.wav").toUtf8());
    save(1);
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->filePath("room")}), 0);
    m_agent = std::make_unique<ScriptedAgent>();
    m_speech = std::make_unique<ScriptedSpeech>();
}

void TestSessionAgent::cleanup()
{
    QByteArray logs;
    for (auto* guest : {&m_headset, &m_other}) {
        if (*guest)
            logs += (*guest)->log();
        guest->reset();
    }
    m_window.reset();
    m_loader.reset();
    m_agent.reset();
    m_speech.reset();
    if (overInternet())
        QVERIFY2(!m_server->knows(QString::fromLatin1(code().right(12))), "the meeting server was told the secret digits");
    else
        QVERIFY2(m_server->asked() == 0, "somebody outside the Wi-Fi was asked");
    m_server.reset();
    QVERIFY2(!logs.contains("cannot do"), logs.right(3000).constData());
}

void TestSessionAgent::host(Agent agent)
{
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->addSandboxes({m_dir->filePath("room/Sandbox.qml")});
    m_loader->setSbxIndex(0);
    m_loader->setShares(true);
    m_loader->setSharesOverInternet(overInternet());
    m_loader->setSessionName("Anna");
    if (agent == WithAgent) {
        QVERIFY(m_agent->listen());
        QVERIFY(m_speech->listen());
        QString error;
        m_loader->setAgent(AgentSettings::read(settingsFile(*m_dir, m_agent->port(), m_speech->port()), &error));
        QCOMPARE(error, "");
    }
    m_window = std::make_unique<MainWindow>(m_loader.get());
    m_window->resize(900, 600);
    m_window->show();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    if (agent == WithAgent)
        QTRY_VERIFY2(line().startsWith("Hold "), qPrintable(line()));
}

void TestSessionAgent::join(const QString& other)
{
    m_headset = std::make_unique<Guest>("headset", m_dir->filePath("one"), 2);
    m_other = std::make_unique<Guest>(other, m_dir->filePath("two"), 3);
    m_headset->tell("codeEntered('" + code() + "')");
    m_other->tell(other == "window" ? "code " + code() : "codeEntered('" + code() + "')");
    TRY((*m_headset)["asked"].toBool() && (*m_other)["asked"].toBool());
    m_headset->tell("agreed()");
    m_other->tell(other == "window" ? "yes" : "agreed()");
    TRY((*m_headset)["inside"].toBool() && (*m_other)["inside"].toBool());
    TRY((*m_headset)["version"].toInt() == 1 && (*m_other)["version"].toInt() == 1);
}

void TestSessionAgent::mark(const QString& name)
{
    auto* choose = button("agentHeadset");
    TRY(choose->isVisible());
    QAction* found = nullptr;
    const auto actions = choose->menu()->actions();
    for (auto* action : actions)
        if (action->text() == name)
            found = action;
    QVERIFY2(found, qPrintable(name));
    found->trigger();
}

void TestSessionAgent::askFromHeadset(int asks)
{
    m_headset->tell("_askPressed(true)");
    TRY((*m_headset)["recording"].toBool());
    QTest::qWait(400);
    m_headset->tell("_askPressed(false)");
    TRY(m_agent->heardOf("ask").size() == asks);
    // The question can be here before the headset's next line, which says that its
    // microphone is closed (#854)
    TRY(!(*m_headset)["recording"].toBool());
}

void TestSessionAgent::askedInAHeadsetAndHeardByAll()
{
    host(WithAgent);
    join("window");
    TRY((*m_headset)["agent"].toBool() && (*m_other)["agent"].toBool());
    // Nobody's yet: at this computer it is asked and heard
    QCOMPARE(button("agentHeadset")->text(), "Which headset is mine?");
    QVERIFY(!button("agentSoundHere")->isVisible());
    // A window has no button to ask with
    QCOMPARE(button("agentHeadset")->menu()->actions().size(), 2);
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    QVERIFY(!(*m_other)["mine"].toBool());
    QCOMPARE(button("agentHeadset")->text(), "My headset: Quest 3");
    QVERIFY(button("agentSoundHere")->isVisible() && !button("agentSoundHere")->isChecked());
    // And they are told which one it is, and how to ask
    TRY(m_headset->said("notice").contains("B on the right controller"));
    TRY((*m_headset)["board"].toBool());
    QCOMPARE(m_other->said("notice"), "");
    QVERIFY(!(*m_headset)["recording"].toBool());

    askFromHeadset(1);
    // What was said into that headset, by the name of the one who shares
    QCOMPARE(voiceIn(m_speech->recordings.value(0)), 2);
    QCOMPARE(m_agent->heardOf("ask").first()["asker"].toString(), "Anna");
    QVERIFY(m_agent->heardOf("ask").first().value("pointsAt").isUndefined());
    TRY(m_headset->said("question") == "What is this?" && m_other->said("question") == "What is this?");
    TRY(m_headset->said("doing").contains("thinks"));

    // Long enough to be sent in several pieces
    m_speech->toneMs = 1500;
    m_agent->state("writing");
    m_agent->sentence("That is a pump.");
    TRY((*m_headset)["playing"].toBool() && (*m_other)["playing"].toBool());
    m_agent->sentence("It is off.");
    m_agent->end();
    TRY(m_headset->said("answer") == "That is a pump. It is off." && m_other->said("answer") == "That is a pump. It is off.");
    QCOMPARE((*m_other)["read"], QJsonValue(QJsonArray{"What is this?", "That is a pump. It is off.", ""}));
    QCOMPARE(m_window->findChild<QLabel*>("agentAnswer")->text(), "That is a pump. It is off.");
    if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
        m_window->grab().save(qEnvironmentVariable("CLAY_SESSION_PICTURES") + "/agent.png");
    TRY(m_headset->played() == 2 && m_other->played() == 2);
    // The host has it in their ears already
    QVERIFY(!sound()->playing());
    QTest::qWait(300);
    QCOMPARE(m_headset->played(), 2);
    QCOMPARE(m_other->played(), 2);
    QTRY_VERIFY2(line().startsWith("Ask the agent from your headset"), qPrintable(line()));

    // This computer's own microphone goes on being a choice, and its loudspeaker
    button("agentSoundHere")->click();
    m_speech->toneMs = 300;
    QTest::keyPress(m_window->windowHandle(), Qt::Key(TalkKey::kKey));
    QVERIFY(sound()->recording());
    QTest::qWait(400);
    QTest::keyRelease(m_window->windowHandle(), Qt::Key(TalkKey::kKey));
    TRY(m_agent->heardOf("ask").size() == 2);
    QCOMPARE(voiceIn(m_speech->recordings.last()), 1);
    m_agent->sentence("Here as well.");
    QTRY_VERIFY(sound()->playing());
    m_agent->end();
    TRY(m_headset->played() == 3 && m_other->played() == 3);
}

void TestSessionAgent::theQuestionSaysWhatTheHeadsetPointsAt()
{
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    const auto told = [&] { return m_agent->heardOf("ask").last().value("pointsAt"); };

    m_headset->tell("point pump");
    askFromHeadset(1);
    QCOMPARE(told()["name"].toString(), "pump_2");
    // One without a name
    m_headset->tell("point wall");
    askFromHeadset(2);
    QCOMPARE(told()["kind"].toString(), "Model");
    QCOMPARE(told()["source"].toString(), "Sandbox.qml");
    QVERIFY(!told().toObject().contains("name"));
    // Where on it, 200 from their hand, which way it faces, and where their eyes are (#800)
    const auto place = [](const QJsonValue& from) { return AgentPoses::place(from.toVariant()).value_or(QVector3D()); };
    const auto theirs = [&] { return place(m_agent->heardOf("ask").last().value("from")); };
    const auto isExact = [&] {
        const QVector3D way = place(told()["at"]) - theirs();
        return told()["normal"] == QJsonValue(QJsonArray{0, 0, 1}) && qAbs(theirs().y() - 160) < 1
            && way.length() > 150 && way.length() < 280;
    };
    QVERIFY2(isExact(), QJsonDocument(m_agent->heardOf("ask").last()).toJson());
    m_headset->tell("point something");
    askFromHeadset(3);
    QCOMPARE(told().toObject().keys(), QStringList({"at", "normal"}));
    QVERIFY2(isExact(), QJsonDocument(m_agent->heardOf("ask").last()).toJson());
    m_headset->tell("point nowhere");
    askFromHeadset(4);
    QVERIFY(told().isUndefined());
    QVERIFY(qAbs(theirs().y() - 160) < 1);

    // At the window of the host, in a session as without one
    auto* scene = m_window->findChild<HotReloadContainer*>()->findChild<QQuickWidget*>();
    QCursor::setPos(scene->mapToGlobal(QPoint(50, 50)));
    QTest::keyPress(m_window->windowHandle(), Qt::Key(TalkKey::kKey));
    QTest::qWait(400);
    QTest::keyRelease(m_window->windowHandle(), Qt::Key(TalkKey::kKey));
    TRY(m_agent->heardOf("ask").size() == 5);
    QCOMPARE(told()["name"].toString(), "sign");
}

void TestSessionAgent::aSaveCutsNothingOff()
{
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    askFromHeadset(1);
    m_speech->toneMs = 3000;
    m_agent->state("changing");
    TRY(m_other->said("doing").contains("changes the scene"));
    m_agent->sentence("I paint it red.");
    TRY((*m_headset)["playing"].toBool() && (*m_other)["playing"].toBool());
    save(2);
    TRY((*m_headset)["version"].toInt() == 2 && (*m_other)["version"].toInt() == 2);
    // The same sound still, in both
    QVERIFY2((*m_headset)["playing"].toBool() && (*m_other)["playing"].toBool(), qPrintable(trouble()));
    QCOMPARE(m_headset->played(), 0);
    QCOMPARE(m_headset->said("answer"), "I paint it red.");
    m_speech->toneMs = 100;
    m_agent->sentence("Done.");
    m_agent->end();
    TRY(m_headset->played() == 2 && m_other->played() == 2);
    QVERIFY(!m_headset->log().contains("playback stopped") && !m_other->log().contains("playback stopped"));
    TRY((*m_other)["read"][1].toString() == "I paint it red. Done.");
    // The button is still there with the new scene
    QCOMPARE((*m_headset)["actions"].toInt(), 2 + 1);
    askFromHeadset(2);

    // And a tap ends the answer for everybody
    m_speech->toneMs = 20000;
    m_agent->sentence("A long story.");
    TRY((*m_headset)["playing"].toBool() && (*m_other)["playing"].toBool());
    m_headset->tell("_askPressed(true)");
    m_headset->tell("_askPressed(false)");
    TRY(!(*m_headset)["playing"].toBool() && !(*m_other)["playing"].toBool());
    QTRY_COMPARE(m_agent->heardOf("stop").size(), 1);
    QCOMPARE(m_agent->heardOf("ask").size(), 2);
}

void TestSessionAgent::onlyTheHostAsks()
{
    host(WithAgent);
    join("headset");
    // Two of one name are told apart
    TRY(button("agentHeadset")->menu()->actions().size() == 3);
    const auto actions = button("agentHeadset")->menu()->actions();
    QCOMPARE(actions[0]->text(), "Quest 3");
    QCOMPARE(actions[1]->text(), "Quest 3 (2)");
    // Nobody is the host's yet, so nobody asks
    m_headset->tell("_askPressed(true)");
    TRY(m_headset->said("notice") == "Only Anna can ask the agent.");
    m_headset->tell("_askPressed(false)");

    mark("Quest 3 (2)");
    TRY((*m_headset)["mine"].toBool() != (*m_other)["mine"].toBool() && ((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool()));
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    m_other->tell("_askPressed(true)");
    TRY(m_other->said("notice") == "Only Anna can ask the agent.");
    TRY((*m_other)["board"].toBool());
    QTest::qWait(400);
    QVERIFY(!(*m_other)["recording"].toBool());
    m_other->tell("_askPressed(false)");

    // Another program than ours gets no further
    const QByteArray wav = voice(3).left(20000);
    const QByteArray piece = QJsonDocument(QJsonObject{{"agent", "voice"}, {"id", 1}, {"z", wav.size()}, {"at", 0},
                                                       {"d", QString::fromLatin1(wav.toBase64())}}).toJson(QJsonDocument::Compact);
    m_other->tell("raw " + piece);
    QTest::qWait(300);
    QCOMPARE(m_speech->recordings.size(), 0);
    askFromHeadset(1);
    m_speech->toneMs = 10000;
    m_agent->sentence("A long story.");
    TRY((*m_other)["playing"].toBool());
    m_other->tell("raw {\"agent\":\"tap\"}");
    QTest::qWait(300);
    QCOMPARE(m_agent->heardOf("stop").size(), 0);
    QVERIFY((*m_other)["playing"].toBool());

    // The other one is marked: only one can be
    mark((*m_headset)["mine"].toBool() ? "Quest 3" : "Quest 3 (2)");
    TRY(!(*m_headset)["mine"].toBool() && (*m_other)["mine"].toBool());
}

void TestSessionAgent::theLanguageOfTheHeadsetsScene()
{
    const QByteArray german = "property string agentLanguage: \"de\"";
    save(1, german);
    host(WithAgent);
    const auto shows = [&] { return button("agentLanguage")->text(); };
    QCOMPARE(shows(), "Language: German");
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);

    // Switched where the host stands, and not at the window
    m_headset->tell("scene agentLanguage = 'en'");
    TRY(shows() == "Language: English");
    askFromHeadset(1);
    QCOMPARE(m_speech->toldLanguage(), "en");
    // The agent was told before the first question, which is what was said
    QVERIFY(m_agent->heardOf("start").last()["instructions"].toString().contains("They have chosen English."));
    QCOMPARE(m_agent->heardOf("ask").last()["text"].toString(), "What is this?\n\n[What has a name in the scene: pump_2]");
    TRY(m_other->said("question") == "What is this?");
    m_agent->sentence("That is a pump.");
    m_agent->end();
    TRY(m_headset->played() == 1 && m_other->played() == 1);
    QCOMPARE(m_speech->spoken.last()["voice"].toString(), "ben");

    // The others have the same scene, and theirs is their own matter
    m_other->tell("scene agentLanguage = 'nl'");
    m_other->tell("raw {\"agent\":\"scene\",\"l\":\"nl\"}");
    QTest::qWait(300);
    QCOMPARE(shows(), "Language: English");

    // Chosen at the window, and asked in the headset
    auto actions = button("agentLanguage")->menu()->actions();
    QCOMPARE(actions.first()->text(), "German");
    actions.first()->trigger();
    QTRY_COMPARE(shows(), "Language: German");
    askFromHeadset(2);
    QCOMPARE(m_speech->toldLanguage(), "de");
    QCOMPARE(m_agent->heardOf("ask").last()["text"].toString(), "What is this?\n\n(From now on answer in German.)");
    m_agent->sentence("Eine Pumpe.");
    m_agent->end();
    TRY(m_headset->played() == 2 && m_other->played() == 2);
    QCOMPARE(m_speech->spoken.last()["voice"].toString(), "anna");

    // A save: it begins in German again there, and nobody has switched it
    actions = button("agentLanguage")->menu()->actions();
    actions[1]->trigger();
    QTRY_COMPARE(shows(), "Language: English");
    save(2, german);
    TRY((*m_headset)["version"].toInt() == 2 && (*m_other)["version"].toInt() == 2);
    QTest::qWait(300);
    QCOMPARE(shows(), "Language: English");

    // The headset leaves, and the scene at the window is what is left
    m_headset->tell("scene agentLanguage = 'nl'");
    TRY(shows() == "Language: Dutch");
    m_headset->tell("leaveAsked()");
    TRY(shows() == "Language: German");
}

void TestSessionAgent::theSceneIsSwitchedFromTheHeadset()
{
    save(1, kLanguages);
    host(WithAgent);
    const auto shows = [&] { return button("agentLanguage")->text(); };
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    QCOMPARE(shows(), "Language: German");
    TRY((*m_headset)["languageActions"].toInt() > 0 && (*m_headset)["character"].toBool());

    const auto hold = [](Guest& guest) {
        guest.tell("_languagePressed(true)");
        QTest::qWait(1300);
        guest.tell("_languagePressed(false)");
    };
    hold(*m_headset);
    TRY((*m_headset)["language"].toString() == "en" && shows() == "Language: English");
    QCOMPARE((*m_other)["language"].toString(), "de");
    // The next question goes by it, and the character is there for it
    askFromHeadset(1);
    QCOMPARE(m_speech->toldLanguage(), "en");
    QVERIFY(m_agent->heardOf("start").last()["instructions"].toString().contains("They have chosen English."));
    m_agent->sentence("[[pump_2]] That is a pump.");
    m_agent->end();
    TRY((*m_headset)["pointsTo"].isArray() && (*m_other)["pointsTo"].isArray());
    TRY(m_headset->played() == 1 && m_other->played() == 1);
    QCOMPARE(m_speech->spoken.last()["voice"].toString(), "ben");

    // Somebody else has a scene of their own to switch
    hold(*m_other);
    TRY((*m_other)["language"].toString() == "en");
    hold(*m_other);
    TRY((*m_other)["language"].toString() == "de");
    QCOMPARE(shows(), "Language: English");

    // The button is still there after a save, and goes with a scene that has none
    const int before = (*m_headset)["languageActions"].toInt();
    save(2, kLanguages);
    TRY((*m_headset)["version"].toInt() == 2 && (*m_headset)["languageActions"].toInt() == before + 1);
    hold(*m_headset);
    TRY((*m_headset)["language"].toString() == "en");
    save(3);
    TRY((*m_headset)["version"].toInt() == 3);
    QCOMPARE((*m_headset)["languageActions"].toInt(), before + 1);
    hold(*m_headset);
}

void TestSessionAgent::theSettingsFileIsAMatterOfTheHost()
{
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    auto* notice = m_window->findChild<QLabel*>("agentNotice");
    auto* languages = button("agentLanguage")->menu();

    write(m_dir->filePath("agent.json"), "{ \"speech\": ");
    emit languages->aboutToShow();
    QVERIFY2(notice->isVisible() && notice->text().contains("agent.json"), qPrintable(notice->text()));
    // In order again, and nothing is said about it any more
    settingsFile(*m_dir, m_agent->port(), m_speech->port());
    emit languages->aboutToShow();
    QVERIFY2(!notice->isVisible(), qPrintable(notice->text()));

    // With a question, which is answered all the same
    write(m_dir->filePath("agent.json"), "{ \"speech\": ");
    askFromHeadset(1);
    m_agent->sentence("That is a pump.");
    m_agent->end();
    TRY(m_headset->played() == 1 && m_other->played() == 1);
    TRY(m_other->said("answer") == "That is a pump.");
    QVERIFY2(notice->isVisible() && notice->text().contains("agent.json"), qPrintable(notice->text()));
    // All they were told since they came
    for (auto* guest : {m_headset.get(), m_other.get()})
        QVERIFY2(!guest->log().contains("agent.json"), qPrintable(trouble()));
}

void TestSessionAgent::everybodyReadsThatItSearches()
{
    m_agent->canSearchWeb = true;
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    QVERIFY(button("agentMaySearch")->isVisible() && !button("agentMaySearch")->isChecked());
    button("agentMaySearch")->click();
    askFromHeadset(1);
    // Before the question, so it counts for it
    QCOMPARE(m_agent->heard[m_agent->heard.size() - 2],
             QJsonObject({{"type", "permit"}, {"maySearchWeb", true}}));
    m_agent->state("searching");
    TRY(m_headset->said("doing") == "The agent searches the web ..." && m_other->said("doing") == "The agent searches the web ...");
    TRY((*m_headset)["doing"].toInt() == AgentPose::Searching && (*m_other)["doing"].toInt() == AgentPose::Searching);
    // Over the character's head, where it is read
    TRY((*m_headset)["wordsAtFigure"].toBool());
    QCOMPARE(line(), "The agent searches the web ...");
    m_agent->state("writing");
    m_agent->sentence("From the web: it turns.");
    m_agent->end();
    TRY(m_headset->said("doing").isEmpty() && m_headset->said("answer") == "From the web: it turns.");
}

// It is then that somebody else tries the button, too
void TestSessionAgent::aRefusalCanBeReadWhileTheAnswerGrows()
{
    host(WithAgent);
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    askFromHeadset(1);
    m_agent->state("writing");
    QTimer writes;
    int words = 0;
    connect(&writes, &QTimer::timeout, this, [&] {
        ++words;
        m_agent->send({{"type", "text"}, {"id", m_agent->id()}, {"text", "word "}});
    });
    writes.start(200);
    TRY(!m_other->said("answer").isEmpty());
    m_other->tell("_askPressed(true)");
    TRY(m_other->said("notice") == "Only Anna can ask the agent.");
    const auto length = m_other->said("answer").size();
    m_other->tell("_askPressed(false)");
    QElapsedTimer since;
    since.start();
    while (since.elapsed() < 2000) {
        QTest::qWait(50);
        QCOMPARE(m_other->said("notice"), "Only Anna can ask the agent.");
    }
    QVERIFY(m_other->said("answer").size() > length + 20);
    // It is about that device, and nobody else reads it
    QCOMPARE(m_headset->said("notice"), "");
}

void TestSessionAgent::theTextComesAlong()
{
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    // Too far off to read it beside the character (#763)
    m_headset->tell("locomotion.headPosition = Qt.vector3d(3000, 160, 0)");
    askFromHeadset(1);
    TRY((*m_headset)["board"].toBool() && (*m_headset)["boardX"].toInt() == 3000);
    // It stands still to be read, also for a head that moves a little
    m_headset->tell("locomotion.headPosition = Qt.vector3d(3030, 160, 0)");
    QTest::qWait(1600);
    QCOMPARE((*m_headset)["boardX"].toInt(), 3000);
    m_headset->tell("locomotion.headPosition = Qt.vector3d(3600, 160, 0)");
    TRY((*m_headset)["boardX"].toInt() == 3600);
    QVERIFY((*m_headset)["board"].toBool());
}

void TestSessionAgent::theTextGoesByItself()
{
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    askFromHeadset(1);
    m_agent->sentence("That is a pump.");
    m_agent->end();
    TRY(m_headset->played() == 1 && m_other->played() == 1);
    // Beside the character, or before the person
    const auto textIsSeen = [&] { return (*m_headset)["board"].toBool() || (*m_headset)["wordsAtFigure"].toBool(); };
    QElapsedTimer since;
    since.start();
    // Time to read it
    while (since.elapsed() < AgentListener::kStaysMs - 3000) {
        QTest::qWait(200);
        QVERIFY2(textIsSeen() && m_headset->said("answer") == "That is a pump."
                     && m_other->said("answer") == "That is a pump.", qPrintable(trouble()));
    }
    QTRY_VERIFY2_WITH_TIMEOUT(!textIsSeen() && (*m_headset)["words"].toObject().isEmpty()
                                  && (*m_other)["words"].toObject().isEmpty(), qPrintable(trouble()), 6000);
    // The host has a button for that
    QVERIFY(m_window->findChild<QLabel*>("agentAnswer")->isVisible());
}

// With the trigger or a click (#811), and nobody else notices
void TestSessionAgent::eachClosesTheirOwnText()
{
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    m_speech->toneMs = 3000;
    askFromHeadset(1);
    m_agent->state("writing");
    m_agent->sentence("That is a pump.");
    TRY((*m_headset)["wordsAtFigure"].toBool() && (*m_headset)["playing"].toBool());
    TRY(m_headset->said("answer") == "That is a pump.");
    const auto isGone = [&] {
        return (*m_headset)["words"].toObject().isEmpty() && !(*m_headset)["wordsAtFigure"].toBool()
            && !(*m_headset)["board"].toBool();
    };
    auto* card = m_window->findChild<AgentCard*>("agentCard");

    // Over the character's head
    m_headset->tell("pullAtText()");
    TRY(isGone());
    // The text has gone by the time a finger lets go
    m_headset->tell("_rightTrigger.read(0)");
    QVERIFY((*m_headset)["playing"].toBool());
    m_agent->sentence("It is off.");
    TRY((*m_other)["read"][1].toString() == "That is a pump. It is off.");
    QVERIFY(isGone() && card->isVisible());

    // At the window of the other one
    m_other->tell("click the text");
    TRY((*m_other)["words"].toObject().isEmpty() && (*m_other)["read"][1].toString().isEmpty());
    QVERIFY(card->isVisible());
    m_agent->end();
    TRY(m_headset->played() == 2 && m_other->played() == 2);
    QVERIFY(isGone() && (*m_other)["words"].toObject().isEmpty());
    QVERIFY(m_agent->heardOf("stop").isEmpty());
    QCOMPARE((*m_headset)["pulls"].toInt(), 0);

    // The next question is there for both, and in front of who is far off
    m_headset->tell("locomotion.headPosition = Qt.vector3d(3000, 160, 0)");
    askFromHeadset(2);
    TRY((*m_headset)["board"].toBool() && m_headset->said("question") == "What is this?");
    TRY((*m_other)["read"][0].toString() == "What is this?");
    m_headset->tell("rightHand.position = Qt.vector3d(3020, 120, -30)");
    m_headset->tell("pullAtText()");
    TRY(isGone());
    m_headset->tell("_rightTrigger.read(0)");
    QCOMPARE((*m_headset)["pulls"].toInt(), 0);
    // Without a text the pull is the scene's
    m_headset->tell("_rightTrigger.read(1)");
    m_headset->tell("_rightTrigger.read(0)");
    TRY((*m_headset)["pulls"].toInt() == 1);
    // It is back with the first words
    m_agent->sentence("A valve.");
    TRY(m_headset->said("answer") == "A valve." && (*m_headset)["board"].toBool());
    QVERIFY2(!m_headset->log().contains("TypeError"), qPrintable(trouble()));
}

void TestSessionAgent::theSameErrorIsReadAgain()
{
    // At once, as a service on the same computer does it
    m_speech->refuse["/v1/audio/transcriptions"] = 500;
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    for (int i = 1; i <= 3; ++i) {
        m_headset->tell("_askPressed(true)");
        TRY((*m_headset)["recording"].toBool());
        QTest::qWait(400);
        m_headset->tell("_askPressed(false)");
        QTRY_COMPARE(m_speech->recordings.size(), i);
        TRY(m_headset->said("notice").contains("did not understand")
            && (*m_other)["read"][2].toString().contains("did not understand"));
        TRY((*m_headset)["board"].toBool() || (*m_headset)["wordsAtFigure"].toBool());
        TRY(m_headset->now()["doing"].toInt() == AgentPose::Resting);
        m_headset->tell("pullAtText()");
        m_other->tell("click the text");
        TRY((*m_headset)["words"].toObject().isEmpty() && (*m_other)["words"].toObject().isEmpty());
        m_headset->tell("_rightTrigger.read(0)");
    }
}

void TestSessionAgent::theMarkStaysWithTheHeadset()
{
    host(WithAgent);
    join("window");
    // At a window somebody tries the key that asks at the host's
    m_other->tell("hold");
    TRY((*m_other)["read"][2].toString() == "Only Anna can ask the agent.");
    QCOMPARE(m_speech->recordings.size(), 0);
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());

    // The mark is a matter of this session: who leaves and joins again is new
    m_headset->tell("leaveAsked()");
    TRY(!(*m_headset)["inside"].toBool() && !(*m_headset)["agent"].toBool());
    QTRY_VERIFY(!button("agentHeadset")->isVisible());
    m_headset->tell("codeEntered('" + code() + "')");
    TRY((*m_headset)["asked"].toBool());
    m_headset->tell("agreed()");
    TRY((*m_headset)["inside"].toBool() && (*m_headset)["agent"].toBool());
    QVERIFY(!(*m_headset)["mine"].toBool());
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());

    // "End session" in the middle of a question, and nothing of the headsets is
    // left at the window
    askFromHeadset(1);
    TRY(m_headset->said("doing").contains("thinks") && m_other->said("doing").contains("thinks"));
    button("sessionLeave")->click();
    QTRY_VERIFY(!button("agentHeadset")->isVisible());
    QVERIFY(!button("agentSoundHere")->isVisible());
    TRY(!(*m_headset)["agent"].toBool() && !(*m_other)["agent"].toBool());
    // Nobody goes on reading that it thinks
    TRY(m_headset->said("doing").isEmpty() && m_other->said("doing").isEmpty());
    QCOMPARE(m_headset->said("question"), "What is this?");
}

void TestSessionAgent::theAgentGoesAndTheSessionStays()
{
    host(WithAgent);
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    askFromHeadset(1);
    m_speech->toneMs = 1000;
    m_agent->sentence("That is");
    TRY((*m_other)["playing"].toBool());
    m_agent->close();
    TRY(!(*m_headset)["agent"].toBool() && !(*m_other)["agent"].toBool());
    // The others are told nothing, and the host only when they ask
    m_other->tell("_askPressed(true)");
    m_other->tell("_askPressed(false)");
    m_headset->tell("_askPressed(true)");
    TRY(m_headset->said("notice").contains("The agent's service is not there"));
    m_headset->tell("_askPressed(false)");
    QVERIFY(!m_other->said("notice").contains("Only"));
    QVERIFY(!(*m_headset)["recording"].toBool() && !(*m_other)["recording"].toBool());

    // The session goes on
    save(2);
    TRY((*m_headset)["version"].toInt() == 2 && (*m_other)["version"].toInt() == 2);
    QCOMPARE((*m_headset)["people"].toInt(), 2);
    // And the agent is back when its service is
    QVERIFY(m_agent->listen());
    TRY((*m_headset)["agent"].toBool() && (*m_headset)["mine"].toBool() && (*m_other)["agent"].toBool());
    askFromHeadset(2);
}

void TestSessionAgent::everybodySeesOneCharacter()
{
    host(WithAgent);
    auto* own = m_window->agent()->figure();
    QTRY_VERIFY(own->character());
    join("headset");
    // Somebody is there with a headset, so it is a person beside the start
    const QJsonValue place(QJsonArray{80, 0, 80});
    const auto here = [&] { return QJsonValue(QJsonArray::fromVariantList(AgentPoses::list(own->at()))); };
    TRY((*m_headset)["at"] == place && (*m_other)["at"] == place && here() == place);
    QCOMPARE((*m_headset)["size"].toInt(), 125);
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    const auto all = [&](AgentPose::Doing doing) {
        return (*m_headset)["doing"].toInt() == doing && (*m_other)["doing"].toInt() == doing && own->doing() == doing;
    };
    QVERIFY(all(AgentPose::Resting));

    // It listens to who holds the button, for everybody, and looks at their eyes
    m_headset->tell("locomotion.headPosition = Qt.vector3d(40, 160, 0)");
    m_headset->tell("_askPressed(true)");
    TRY(all(AgentPose::Listening));
    const auto looks = [](const QJsonValue& at) {
        return (*AgentPoses::place(at.toVariant()) - QVector3D(40, 160, 300)).length() < 1;
    };
    TRY((*m_other)["sees"].isArray() && looks((*m_other)["sees"]) && looks((*m_headset)["sees"]));
    QTest::qWait(400);
    // And thinks from when it is let go
    m_headset->tell("_askPressed(false)");
    TRY(all(AgentPose::Thinking));
    TRY(m_agent->heardOf("ask").size() == 1);
    QVERIFY(m_agent->heardOf("ask").first()["text"].toString().endsWith("[What has a name in the scene: pump_2]"));
    // The text is beside it, and not before the person as well
    TRY((*m_other)["wordsAtFigure"].toBool() && !(*m_other)["board"].toBool());

    m_speech->toneMs = 1500;
    m_agent->state("writing");
    m_agent->sentence("[[pump_2]] That is a pump.");
    TRY(all(AgentPose::Speaking));
    const QJsonValue pump(QJsonArray{0, 0, 0});
    TRY((*m_headset)["pointsTo"] == pump && (*m_other)["pointsTo"] == pump);
    TRY(m_other->said("answer") == "That is a pump.");
    // It works while the scene changes, and stays through the save
    m_agent->state("changing");
    TRY(all(AgentPose::Changing));
    save(2);
    TRY((*m_headset)["version"].toInt() == 2 && (*m_other)["version"].toInt() == 2 && version() == 2);
    TRY((*m_headset)["at"] == place && (*m_other)["at"] == place && own->character() && here() == place);
    QVERIFY(all(AgentPose::Changing));
    m_agent->end();
    TRY(all(AgentPose::Resting));

    // From far off nobody reads it there
    m_other->tell("locomotion.headPosition = Qt.vector3d(2000, 160, 0)");
    TRY(!(*m_other)["wordsAtFigure"].toBool() && (*m_other)["board"].toBool());

    // What is said about one device alone comes before the person
    m_other->tell("locomotion.headPosition = Qt.vector3d(0, 160, 0)");
    TRY((*m_other)["wordsAtFigure"].toBool());
    m_other->tell("_askPressed(true)");
    m_other->tell("_askPressed(false)");
    TRY(m_other->said("notice").contains("Only") && (*m_other)["board"].toBool() && !(*m_other)["wordsAtFigure"].toBool());

    // With the service it goes
    m_agent->close();
    TRY(!(*m_headset)["character"].toBool() && !(*m_other)["character"].toBool() && !own->character());
}

// Drawn by the host, from where the headset says its head is (#798). Without a
// screen the place alone is looked at.
void TestSessionAgent::whatCameOfAChangeInTheHeadset()
{
    m_agent->hearsOutcomes = true;
    host(WithAgent);
    join("window");
    m_window->agent()->askAbout(toneWav(400), {});
    TRY(m_agent->heardOf("ask").size() == 1);
    const auto change = [&](int version, const QByteArray& more = {}) {
        save(version, more);
        const auto had = m_agent->heardOf("outcome").size();
        m_agent->changed("Sandbox.qml");
        [[maybe_unused]] const bool came = QTest::qWaitFor([&] { return m_agent->heardOf("outcome").size() > had; }, 20000);
        return m_agent->heardOf("outcome").value(had);
    };
    const auto rate = [](const QJsonObject& outcome, const char* where) {
        return outcome["rate"].toObject()[QLatin1String(where)].toInt();
    };
    // Nobody has said that one of them is the host's
    auto one = change(2);
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QVERIFY(rate(one, "window") > 0);
    QVERIFY(!one["rate"].toObject().contains("headset"));

    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    one = change(3);
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QVERIFY(rate(one, "window") > 0);
    QVERIFY2(rate(one, "headset") > 10, qPrintable(trouble()));
    // Counted in the new scene, and by the host's headset alone
    QCOMPARE((*m_headset)["version"].toInt(), 3);

    // It shows in the window, and there is nothing in it for a headset
    write(m_dir->filePath("room/Sandbox.qml"), "import QtQuick\nItem { property int version: 4 }\n");
    m_agent->changed("Sandbox.qml");
    TRY(m_agent->heardOf("outcome").size() == 3);
    one = m_agent->heardOf("outcome").last();
    QCOMPARE(one["result"], QJsonValue("loaded"));
    QVERIFY(rate(one, "window") > 0);
    QVERIFY(!one["rate"].toObject().contains("headset"));
    QCOMPARE(one["mistakes"].toArray().size(), 1);
    const auto mistake = one["mistakes"].toArray().first().toObject();
    QCOMPARE(mistake["where"], QJsonValue("headset"));
    QVERIFY2(mistake["text"].toString().contains("no View3D"), qPrintable(mistake["text"].toString()));
}

void TestSessionAgent::whatTheHeadsetCouldNotShowBefore()
{
    m_agent->hearsOutcomes = true;
    host(WithAgent);
    join("window");
    const auto flat = [&](int version) {
        write(m_dir->filePath("room/Sandbox.qml"),
              "import QtQuick\nItem { property int version: " + QByteArray::number(version) + " }\n");
    };
    // The person did that, before the headset was theirs
    flat(2);
    TRY((*m_headset)["message"].toString().contains("no View3D"));
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    m_window->agent()->askAbout(toneWav(400), {});
    TRY(m_agent->heardOf("ask").size() == 1);
    const auto outcome = [&] {
        const auto had = m_agent->heardOf("outcome").size();
        m_agent->changed("Sandbox.qml");
        [[maybe_unused]] const bool came = QTest::qWaitFor([&] { return m_agent->heardOf("outcome").size() > had; }, 20000);
        const auto all = m_agent->heardOf("outcome").value(had)["mistakes"].toArray();
        QList<QJsonObject> out;
        for (const auto& one : all)
            if (one.toObject()["where"] == QJsonValue("headset"))
                out << one.toObject();
        return out;
    };
    flat(3);
    auto said = outcome();
    QCOMPARE(said.size(), 1);
    QCOMPARE(said[0]["old"], QJsonValue(true));
    save(4);
    QCOMPARE(outcome().size(), 0);
    // This time the change did it
    flat(5);
    said = outcome();
    QCOMPARE(said.size(), 1);
    QVERIFY(!said[0].contains("old"));
    flat(6);
    said = outcome();
    QCOMPARE(said.size(), 1);
    QCOMPARE(said[0]["old"], QJsonValue(true));
}

void TestSessionAgent::aPictureOfWhatTheHeadsetSees()
{
    // Before them red, behind them blue, and nothing else is these colours
    write(m_dir->filePath("room/Sandbox.qml"), R"(import QtQuick
import QtQuick3D
Item {
    property int version: 1
    component Wall: Model {
        property color tint
        source: "#Rectangle"; y: 160; scale: Qt.vector3d(12, 12, 1)
        materials: PrincipledMaterial { baseColor: tint; lighting: PrincipledMaterial.NoLighting }
    }
    View3D {
        anchors.fill: parent
        camera: PerspectiveCamera { y: 150; z: 300 }
        Wall { z: -400; tint: "#ff0000"; objectName: "front" }
        Wall { z: 600; eulerRotation.y: 180; tint: "#0000ff"; objectName: "back" }
    }
}
)");
    m_agent->canTakePictures = true;
    host(WithAgent);
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool());
    button("agentMayPicture")->click();
    m_headset->tell("locomotion.headPosition = Qt.vector3d(30, 170, -50)");
    askFromHeadset(1);

    const auto isAt = [](const QJsonValue& value, const QVector3D& place) {
        const auto is = AgentPoses::place(value.toVariant());
        return is && (*is - place).length() < 1;
    };
    int count = 0;
    const auto picture = [&](const QJsonObject& wish) {
        const QString name = QStringLiteral("r%1").arg(++count);
        m_agent->request(name, "picture", wish);
        [[maybe_unused]] const bool came = QTest::qWaitFor([&] { return !m_agent->replyTo(name).isEmpty(); }, 10000);
        return m_agent->replyTo(name);
    };
    const bool drawn = QGuiApplication::platformName() != "offscreen" && QGuiApplication::platformName() != "minimal";
    const auto isAll = [&](const QJsonObject& reply, const QColor& color) {
        const QImage image = QImage::fromData(QByteArray::fromBase64(reply["data"].toString().toLatin1()));
        // Their own shape is around where the picture is taken, and not in it
        for (const QPoint at : {QPoint(512, 384), QPoint(400, 300), QPoint(620, 300), QPoint(400, 460), QPoint(620, 460)}) {
            const QColor seen = image.pixelColor(at);
            if (qAbs(seen.red() - color.red()) + qAbs(seen.green() - color.green()) + qAbs(seen.blue() - color.blue()) > 40)
                return false;
        }
        return true;
    };
    // They stand under the scene's camera, at 300, and it takes a moment until the
    // others see them walk
    const QVector3D eyes(30, 170, 250);
    TRY(m_window->agent()->figure()->pose().sees && (*m_window->agent()->figure()->pose().sees - eyes).length() < 1);
    QJsonObject reply = picture({});
    QVERIFY2(isAt(reply["from"], eyes), qPrintable(trouble()));
    QVERIFY(isAt(QJsonArray{reply["way"][0].toDouble() * 100, reply["way"][1].toDouble() * 100, reply["way"][2].toDouble() * 100},
                 {0, 0, -100}));
    QVERIFY(reply.contains("data"));
    if (drawn)
        QVERIFY(isAll(reply, "#ff0000"));
    // From there to a thing that is behind them
    reply = picture({{"at", "back"}});
    QVERIFY(isAt(reply["from"], eyes) && reply["way"][2].toDouble() > 0.9);
    if (drawn)
        QVERIFY(isAll(reply, "#0000ff"));
    // Everybody reads it, and nothing of the picture goes to them
    TRY(m_headset->said("doing").contains("took a picture") && m_other->said("doing").contains("took a picture"));
    QVERIFY(line().contains("took a picture"));
}

void TestSessionAgent::itComesAlongWithWhoAsks()
{
    host(WithAgent);
    auto* own = m_window->agent()->figure();
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    const auto at = [](const QJsonValue& value) { return AgentPoses::place(value.toVariant()).value_or(QVector3D()); };
    const QVector3D start(80, 0, 80);
    TRY(at((*m_headset)["at"]) == start && at((*m_other)["at"]) == start && own->at() == start);

    // The other one walks away, and a step or two of who asks are nothing
    m_other->tell("locomotion.headPosition = Qt.vector3d(0, 160, -900)");
    m_headset->tell("locomotion.headPosition = Qt.vector3d(0, 160, -100)");
    QTest::qWait(1500);
    QCOMPARE(own->pose().at, start);

    // Who asks goes on, past it. Where everybody sees it meanwhile.
    QList<QVector3D> here, inOne, inOther;
    const QVector3D eyes(0, 160, -500);
    m_headset->tell("locomotion.headPosition = Qt.vector3d(0, 160, -800)");
    const QVector3D end(80, 0, -720);
    QElapsedTimer since;
    since.start();
    while (since.elapsed() < 12000 && !(at((*m_headset)["at"]) == end && at((*m_other)["at"]) == end && own->at() == end)) {
        QTest::qWait(10);
        for (auto& [all, now] : {std::pair{&here, own->pose().at}, {&inOne, at((*m_headset)["at"])}, {&inOther, at((*m_other)["at"])}})
            if (all->isEmpty() || all->last() != now)
                *all << now;
    }
    const auto said = [](const QList<QVector3D>& all) {
        QString out;
        for (const QVector3D& one : all)
            out += QStringLiteral("(%1 %2 %3) ").arg(qRound(one.x())).arg(qRound(one.y())).arg(qRound(one.z()));
        return out;
    };
    QVERIFY2(own->at() == end, qPrintable(said(here) + trouble()));
    QVERIFY2(inOne.last() == end && inOther.last() == end, qPrintable(said(inOne) + "| " + said(inOther)));
    // On the same way, not there at once, and never through who asks
    for (const auto* all : {&inOne, &inOther}) {
        QVERIFY2(all->size() > 20, qPrintable(said(*all)));
        for (const QVector3D& one : *all) {
            float off = 1e6;
            for (qsizetype i = 1; i < here.size(); ++i)
                off = qMin(off, one.distanceToLine(here[i - 1], (here[i] - here[i - 1]).normalized())
                                    + qMax(0.f, (one - here[i]).length() - (here[i] - here[i - 1]).length()));
            QVERIFY2(off < 12, qPrintable(QStringLiteral("%1 off at %2 %3: ").arg(off).arg(one.x()).arg(one.z()) + said(here)));
            QVERIFY((QVector3D(one.x(), 160, one.z()) - eyes).length() > 140 || one == start);
        }
    }

    // It is the same one all the time, and it is asked where it is now, in a
    // language that was chosen
    const auto actions = button("agentLanguage")->menu()->actions();
    actions.first()->trigger();
    QTRY_COMPARE(button("agentLanguage")->text(), "Language: German");
    askFromHeadset(1);
    QCOMPARE(m_speech->toldLanguage(), "de");
    m_agent->sentence("[[pump_2]] Eine Pumpe.");
    m_agent->end();
    TRY(m_headset->played() == 1 && m_other->played() == 1);
    TRY((*m_headset)["doing"].toInt() == AgentPose::Resting && (*m_other)["doing"].toInt() == AgentPose::Resting);
    QCOMPARE(m_speech->spoken.last()["voice"].toString(), "anna");
    QCOMPARE(own->pose().at, end);

    // Turned the other way and bent over something, they ask: it stays
    m_headset->tell("head.eulerRotation = Qt.vector3d(-40, 180, 0)");
    m_headset->tell("locomotion.headPosition = Qt.vector3d(-120, 110, -760)");
    askFromHeadset(2);
    m_agent->sentence("[[pump_2]] Eine Pumpe.");
    m_agent->end();
    TRY(m_headset->played() == 2 && m_other->played() == 2);
    QTest::qWait(1500);
    QCOMPARE(own->pose().at, end);

    // Three metres on, and it is behind them: it comes to where they look
    m_headset->tell("head.eulerRotation = Qt.vector3d(0, 180, 0)");
    m_headset->tell("locomotion.headPosition = Qt.vector3d(0, 160, -500)");
    const auto isThere = [&](const QVector3D& place) { return (place - QVector3D(80, 0, 20)).length() < 2; };
    TRY(isThere(own->at()) && isThere(at((*m_headset)["at"])) && isThere(at((*m_other)["at"])));
}

// A floor, and a wall across everything
static AgentPresence::Meets aWallAt(float z)
{
    return [z](const QVector3D& from, const QVector3D& way, float length) -> std::optional<QVector3D> {
        std::optional<QVector3D> out;
        for (const float far : {way.y() < 0 && from.y() > 0 ? -from.y() / way.y() : -1, way.z() < 0 && from.z() > z ? (z - from.z()) / way.z() : -1})
            if (far > 0 && far <= length) {
                length = far;
                out = from + way * far;
            }
        return out;
    };
}

// What the trigger does to it on the real stage, with a made-up hand (#810)
void TestSessionAgent::theHandOfAHeadsetHasIt()
{
    // No headset and no simulator is asked
    qputenv("XR_RUNTIME_JSON", m_dir->filePath("no-runtime.json").toUtf8());
    qputenv("XR_LOADER_DEBUG", "none");
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    QQmlComponent component(&engine);
    component.setData(kStage, QUrl::fromLocalFile(QStringLiteral(XR_LIVE_DIR "/Test.qml")));
    std::unique_ptr<QObject> stage(component.create());
    QVERIFY2(stage, qPrintable(component.errorString()));
    AgentFigure figure;
    QSignalSpy carried(&figure, &AgentFigure::carried), letGo(&figure, &AgentFigure::letGo);
    AgentPose pose;
    pose.shown = true;
    pose.at = {0, 0, -250};
    figure.enterStage(&engine, stage.get());
    figure.show(pose);
    QVERIFY(figure.character());
    const auto does = [&](const QString& line) { evaluate(stage.get(), line); };
    const auto pulls = [&] { return stage->property("pulls").toInt(); };
    const auto lets = [&] { does("_rightTrigger.read(0); _leftTrigger.read(0)"); };

    // Not theirs to move: it is the scene's
    does("pullAtCharacter()");
    lets();
    QCOMPARE(pulls(), 1);
    figure.setMovable(true);

    // A short pull, and one that trembles for a while
    does("pullAtCharacter()");
    lets();
    does("pullAtCharacter()");
    for (int i = 0; i < 20; ++i) {
        does(QStringLiteral("aimAt(chest().plus(Qt.vector3d(%1, 3, 0)))").arg(i % 2 ? 6 : -6));
        QTest::qWait(16);
    }
    lets();
    QTest::qWait(50);
    QCOMPARE(carried.size() + letGo.size(), 0);
    QCOMPARE(pulls(), 1);

    // It is moved, and the first way is the one of the pull
    does("pullAtCharacter()");
    does("aimAt(Qt.vector3d(-150, 0, -200))");
    QTRY_VERIFY(carried.size() >= 3);
    const auto way = [&](qsizetype i) { return carried[i][1].value<QVector3D>(); };
    const QVector3D hand = carried[0][0].value<QVector3D>();
    QVERIFY(QVector3D::dotProduct(way(0), (QVector3D(0, 75, -250) - hand).normalized()) > 0.9999f);
    QVERIFY(QVector3D::dotProduct(way(carried.size() - 1), (QVector3D(-150, 0, -200) - hand).normalized()) > 0.9999f);
    // The other hand on it does nothing, and does not let go of it either
    does("leftHand.position = Qt.vector3d(-20, 120, -30); aimAt(chest(), leftHand); _leftTrigger.read(1)");
    does("_leftTrigger.read(0)");
    QCOMPARE(letGo.size(), 0);
    lets();
    QCOMPARE(letGo.size(), 1);
    QCOMPARE(pulls(), 1);
    const auto told = carried.size();
    QTest::qWait(100);
    QCOMPARE(carried.size(), told);

    // Something of the scene is nearer: 200 away, and it is 230
    pose.at = {0, 0, -280};
    figure.show(pose);
    QTRY_COMPARE(figure.at(), pose.at);
    does("beam = true");
    does("pullAtCharacter()");
    lets();
    QCOMPARE(pulls(), 2);
    does("beam = false");

    // It is not theirs any more, or gone, while they hold it
    const auto hold = [&] {
        does("pullAtCharacter()");
        does("aimAt(Qt.vector3d(-150, 0, -200))");
        const auto before = carried.size();
        QTRY_VERIFY(carried.size() > before);
    };
    hold();
    figure.setMovable(false);
    QCOMPARE(letGo.size(), 2);
    lets();
    figure.setMovable(true);
    hold();
    figure.show({});
    QTRY_COMPARE(letGo.size(), 3);
    lets();
    // And then the pull is the scene's
    does("_rightTrigger.read(1)");
    lets();
    QCOMPARE(pulls(), 3);
}

void TestSessionAgent::theirHeadsetPutsItElsewhere()
{
    host(WithAgent);
    auto* own = m_window->agent()->figure();
    auto* presence = m_window->agent()->presence();
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    const auto at = [](const QJsonValue& value) { return AgentPoses::place(value.toVariant()).value_or(QVector3D(0, -999, 0)); };
    // Everybody has it where the host says it is, and not only near each other: each
    // picture glides there by itself, and on the way they can be side by side (#854)
    const auto allAt = [&](const QVector3D& place, float off = 3) {
        const QVector3D said = own->pose().at;
        return (said - place).length() < off && own->at() == said && at((*m_headset)["at"]) == said
            && at((*m_other)["at"]) == said;
    };
    const QVector3D start(80, 0, 80), there(-150, 0, 0);
    TRY(allAt(start, 0.1f));
    presence->setMeets(aWallAt(-200));

    // Somebody else: it is their scene's, and what a changed program says is nothing
    m_other->tell("pullAtCharacter()");
    TRY((*m_other)["pulls"].toInt() == 1);
    m_other->tell("aimAt(Qt.vector3d(-150, 0, 0))");
    m_other->tell("_rightTrigger.read(0)");
    for (int i = 0; i < 2; ++i)
        m_other->tell(R"(raw {"agent": "move", "from": [20, 120, 270], "way": [-0.5, -0.4, -0.7]})");
    m_other->tell(R"(raw {"agent": "move"})");
    // And a short pull of the one whose agent it is
    m_headset->tell("pullAtCharacter()");
    m_headset->tell("_rightTrigger.read(0)");
    QTest::qWait(500);
    QCOMPARE(presence->holder(), AgentPresence::Nobody);
    QCOMPARE(own->pose().at, start);

    // They have it, and everybody sees where it goes
    m_headset->tell("pullAtCharacter()");
    m_headset->tell("aimAt(Qt.vector3d(-150, 0, 0))");
    TRY(allAt(there));
    QCOMPARE(presence->holder(), AgentPresence::Headset);
    m_headset->tell("_rightTrigger.read(0)");
    TRY(presence->holder() == AgentPresence::Nobody);
    QVERIFY(allAt(there));
    QCOMPARE((*m_headset)["pulls"].toInt(), 0);

    // It stays while they turn round and take a step, while it answers and changes
    // files, and after the save
    m_headset->tell("head.eulerRotation = Qt.vector3d(0, 180, 0)");
    m_headset->tell("locomotion.headPosition = Qt.vector3d(150, 160, 0)");
    askFromHeadset(1);
    m_agent->sentence("[[pump_2]] That is a pump.");
    TRY(m_headset->played() == 1);
    m_agent->state("changing");
    save(2);
    TRY((*m_headset)["version"].toInt() == 2 && (*m_other)["version"].toInt() == 2 && version() == 2);
    m_agent->end();
    TRY((*m_headset)["doing"].toInt() == AgentPose::Resting && (*m_other)["doing"].toInt() == AgentPose::Resting);
    QTest::qWait(1800);
    QVERIFY(allAt(there));

    // At a wall it stands before it. From a hand that is not one: no place at all.
    m_headset->tell("pullAtCharacter()");
    m_headset->tell("aimAt(Qt.vector3d(-100, 80, -200))");
    TRY(own->pose().at.z() < -150);
    QVERIFY2(own->pose().at.z() > -200 + 20 && own->pose().at.y() == 0, qPrintable(trouble()));
    m_headset->tell(R"(raw {"agent": "move", "from": [20, 1e30, 270], "way": [0, 0, 0]})");
    m_headset->tell("_rightTrigger.read(0)");
    TRY(presence->holder() == AgentPresence::Nobody);

    // The host takes the mark away while they hold it, and gives it back
    m_headset->tell("pullAtCharacter()");
    const QVector3D then(200, 0, 100);
    m_headset->tell("aimAt(Qt.vector3d(200, 0, 100))");
    TRY(presence->holder() == AgentPresence::Headset && allAt(then));
    sharing()->agent().setMine({});
    QCOMPARE(presence->holder(), AgentPresence::Nobody);
    TRY(!(*m_headset)["mine"].toBool());
    m_headset->tell("aimAt(Qt.vector3d(-150, 0, 0))");
    QTest::qWait(300);
    QVERIFY(allAt(then));
    m_headset->tell("_rightTrigger.read(0)");
    sharing()->agent().setMine(sharing()->agent().headsets().at(0).node);
    if (!sharing()->agent().hasMine())
        QFAIL("no mark");

    // Another place: it comes along as ever
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    QTest::qWait(500);
    QVERIFY(allAt(then));
    presence->setMeets(aWallAt(-5000));
    m_headset->tell("head.eulerRotation = Qt.vector3d(0, 0, 0)");
    m_headset->tell("locomotion.headPosition = Qt.vector3d(0, 160, -900)");
    TRY(own->pose().at.z() < -700 && !presence->glides());
    TRY(allAt(own->pose().at));
    QVERIFY2(!m_headset->log().contains("TypeError") && !m_other->log().contains("TypeError"), qPrintable(trouble()));
}

void TestSessionAgent::itIsPutDownWhenTheHeadsetGoes()
{
    host(WithAgent);
    auto* own = m_window->agent()->figure();
    auto* presence = m_window->agent()->presence();
    join("window");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() && (*m_headset)["at"] == QJsonValue(QJsonArray{80, 0, 80}));
    m_headset->tell("pullAtCharacter()");
    m_headset->tell("aimAt(Qt.vector3d(-150, 0, 0))");
    TRY(presence->holder() == AgentPresence::Headset && (own->pose().at - QVector3D(-150, 0, 0)).length() < 3);
    m_headset->kill();
    TRY(presence->holder() == AgentPresence::Nobody);
    // Though their place is held
    QVERIFY(sharing()->agent().hasMine());
    QVERIFY((own->pose().at - QVector3D(-150, 0, 0)).length() < 3);
    TRY((AgentPoses::place((*m_other)["at"].toVariant()).value_or(QVector3D()) - own->pose().at).length() < 0.1f);
}

// Who walks to the thing while the agent goes on talking about it is not left
// alone. While its arm is out it stays, or it would point past that.
void TestSessionAgent::itComesAlongWhileTheAnswerGoesOn()
{
    host(WithAgent);
    auto* own = m_window->agent()->figure();
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    const QVector3D start(80, 0, 80), end(80, 0, -720);
    TRY(own->at() == start);
    const auto step = [&] { return own->character()->property("step").toString(); };

    askFromHeadset(1);
    m_speech->toneMs = 1000;
    m_agent->sentence("[[pump_2]] That is a pump.");
    for (int i = 0; i < 12; ++i)
        m_agent->sentence("It has much to say for itself.");
    TRY(step() == "turns" || step() == "points");
    // They walk on at once, long before the arm is down
    m_headset->tell("locomotion.headPosition = Qt.vector3d(0, 160, -800)");
    QElapsedTimer pointed;
    pointed.start();
    while (!step().isEmpty() && pointed.elapsed() < 8000) {
        QCOMPARE(own->pose().at, start);
        QTest::qWait(10);
    }
    QVERIFY2(pointed.elapsed() > 1500 && step().isEmpty(), qPrintable(QString::number(pointed.elapsed())));
    TRY(own->pose().at != start);
    QVERIFY(own->speaks() && own->pointsTo().canConvert<QVector3D>());
    TRY(own->at() == end && (*m_headset)["at"] == QJsonValue(QJsonArray{80, 0, -720}) && (*m_other)["at"] == QJsonValue(QJsonArray{80, 0, -720}));
    // The answer is not over yet, and it does not point at the same thing again
    QVERIFY(own->speaks());
    QCOMPARE(step(), "");
    m_agent->end();
}

// While it is on its way they turn, and it comes to where they look then
void TestSessionAgent::theyLookAroundWhereTheyArrive()
{
    host(WithAgent);
    auto* own = m_window->agent()->figure();
    auto* presence = m_window->agent()->presence();
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    TRY(own->at() == QVector3D(80, 0, 80));
    float z = 0;
    for (const float turn : {90.f, -90.f, 180.f}) {
        // From where they looked to: each time they go on, looking along -z
        m_headset->tell("head.eulerRotation = Qt.vector3d(0, 0, 0)");
        z -= 800;
        m_headset->tell("locomotion.headPosition = Qt.vector3d(0, 160, " + QByteArray::number(z) + ")");
        TRY(presence->glides());
        QTest::qWait(500);
        QVERIFY(presence->glides());
        m_headset->tell("head.eulerRotation = Qt.vector3d(0, " + QByteArray::number(turn) + ", 0)");
        // Until it has come to rest, and not for a moment only
        QElapsedTimer still, all;
        still.start();
        all.start();
        while (still.elapsed() < 2000 && all.elapsed() < 20000) {
            if (presence->glides())
                still.restart();
            QTest::qWait(20);
        }
        QVERIFY(!presence->glides());
        const AgentLook look{QVector3D(0, 160, 300 + z), QQuaternion::fromEulerAngles(0, turn, 0)};
        AgentPlace place;
        place.at = own->pose().at;
        const QVector3D way = look.gaze.conjugated() * (place.at - QVector3D(0, 0, 300 + z));
        QVERIFY2(place.isBefore(look, {}, {}), qPrintable(QStringLiteral("turned by %1, it is %2 to the right of them and %3 ahead")
                                                              .arg(turn).arg(way.x()).arg(-way.z())));
        // The same for everybody
        const auto there = [&](Guest& guest) { return (AgentPoses::place(guest["at"].toVariant()).value_or(QVector3D()) - place.at).length() < 1; };
        TRY(there(*m_headset) && there(*m_other));
    }
}


void TestSessionAgent::theyLookAtAMachineOnAWall_data()
{
    QTest::addColumn<int>("turn");
    QTest::newRow("a little") << 10;
    QTest::newRow("from one side of it to the other") << 25;
}

// So near that there is hardly a place beside them, and their head goes to and fro:
// the character comes, and then it stands
void TestSessionAgent::theyLookAtAMachineOnAWall()
{
    QFETCH(int, turn);
    host(WithAgent);
    auto* own = m_window->agent()->figure();
    auto* presence = m_window->agent()->presence();
    presence->setMeets(aWallAt(-860));
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    TRY(own->at() == QVector3D(80, 0, 80));
    m_headset->tell("head.eulerRotation = Qt.vector3d(0, " + QByteArray::number(turn) + ", 0)");
    m_headset->tell("locomotion.headPosition = Qt.vector3d(0, 160, -1000)");
    TRY(presence->glides());
    QElapsedTimer all, still, head;
    all.start();
    still.start();
    head.start();
    int side = 1;
    while (still.elapsed() < 5000 && all.elapsed() < 16000) {
        if (presence->glides())
            still.restart();
        if (head.elapsed() > 1300) {
            head.restart();
            side = -side;
            m_headset->tell("head.eulerRotation = Qt.vector3d(0, " + QByteArray::number(side * turn) + ", 0)");
        }
        QTest::qWait(20);
    }
    QVERIFY2(still.elapsed() >= 5000 && all.elapsed() - still.elapsed() < 10000,
             qPrintable(QStringLiteral("still for %1 of %2 ms").arg(still.elapsed()).arg(all.elapsed())));
}

// They look at the wall, and there is no place for it. Then they turn round, and
// there is a room.
void TestSessionAgent::theyTurnRoundBeforeAWall()
{
    host(WithAgent);
    auto* own = m_window->agent()->figure();
    auto* presence = m_window->agent()->presence();
    presence->setMeets(aWallAt(-760));
    join("headset");
    mark("Quest 3");
    TRY((*m_headset)["mine"].toBool() || (*m_other)["mine"].toBool());
    if ((*m_other)["mine"].toBool())
        std::swap(m_headset, m_other);
    const QVector3D start(80, 0, 80);
    TRY(own->at() == start);
    // 60 before the wall
    m_headset->tell("locomotion.headPosition = Qt.vector3d(0, 160, -1000)");
    QTest::qWait(3000);
    QCOMPARE(own->pose().at, start);
    m_headset->tell("head.eulerRotation = Qt.vector3d(0, 180, 0)");
    TRY(presence->glides());
    TRY(!presence->glides());
    AgentPlace place;
    place.at = own->pose().at;
    const AgentLook look{QVector3D(0, 160, -700), QQuaternion::fromEulerAngles(0, 180, 0)};
    QVERIFY2(place.isBefore(look, {}, {}) && place.at.y() == 0, qPrintable(QDebug::toString(place.at)));
}

void TestSessionAgent::twoHeadsetsWithoutAnAgent_data()
{
    QTest::addColumn<bool>("option");
    QTest::newRow("no agent") << false;
    QTest::newRow("its services were never there") << true;
}

// All of it as in v2026.16, and nothing of an agent to be seen or pressed
void TestSessionAgent::twoHeadsetsWithoutAnAgent()
{
    QFETCH(bool, option);
    // Of a language there is nothing to choose either
    save(1, kLanguages);
    if (option) {
        host(WithAgent);
        m_agent->close();
        m_speech->close();
        QTRY_VERIFY(line().contains("not there"));
        // Not one that was there and went: a loader that never found them
        m_window.reset();
        m_loader.reset();
        m_loader = std::make_unique<ClayLiveLoader>();
        m_loader->addSandboxes({m_dir->filePath("room/Sandbox.qml")});
        m_loader->setSbxIndex(0);
        m_loader->setShares(true);
        m_loader->setSharesOverInternet(overInternet());
        m_loader->setSessionName("Anna");
        QString error;
        m_loader->setAgent(AgentSettings::read(settingsFile(*m_dir, m_agent->port(), m_speech->port()), &error));
        m_window = std::make_unique<MainWindow>(m_loader.get());
        m_window->show();
    } else {
        host(NoAgent);
        QVERIFY(!m_window->agent());
    }
    join("headset");
    Guest& one = *m_headset;
    Guest& two = *m_other;
    const auto nothing = [&](Guest& guest) {
        const auto now = guest.now();
        return !now["agent"].toBool() && !now["mine"].toBool() && !now["sound"].toBool() && now["words"].toObject().isEmpty()
            && !now["character"].toBool() && !now["board"].toBool() && now["actions"].toInt() == 0
            && now["languageActions"].toInt() == 0 && now["language"].toString() == "de" && now["message"].toString().isEmpty();
    };
    // They see the host and each other
    TRY(one["people"].toInt() == 2 && two["people"].toInt() == 2);
    QVERIFY(nothing(one) && nothing(two));
    if (option)
        QVERIFY(!button("agentHeadset")->isVisible());

    // A pointer that is seen by the other two
    auto* room = m_window->session()->session()->room();
    const auto beams = [&] {
        int on = 0;
        const QQmlListReference people(room->property("people").value<QObject*>(), "children");
        for (int i = 0; i < people.count(); ++i) {
            const QQmlListReference parts(people.at(i), "children");
            on += parts.at(parts.count() - 1)->property("visible").toBool();
        }
        return on;
    };
    QCOMPARE(beams(), 0);
    one.tell("point pump");
    TRY(beams() == 1);
    one.tell("laser.on = false");
    TRY(beams() == 0);

    // Notes for everybody
    one.tell("note add(Qt.vector3d(1, 2, 3), 'loose', Qt.vector3d(0, 1, 0), 'pump_2')");
    TRY(one["notes"] == QJsonValue(QJsonArray{"loose"}) && two["notes"] == QJsonValue(QJsonArray{"loose"}));

    // A save
    save(2, kLanguages);
    TRY(one["version"].toInt() == 2 && two["version"].toInt() == 2);
    QCOMPARE(one["notes"], QJsonValue(QJsonArray{"loose"}));
    QCOMPARE(one["page"].toString(), "inside");

    // B, X and Y do nothing: not an action is there that could hear them. What
    // B would call is called all the same.
    one.tell("_askPressed(true)");
    QTest::qWait(400);
    one.tell("_askPressed(false)");
    one.tell("_languagePressed(true)");
    QTest::qWait(1300);
    one.tell("_languagePressed(false)");
    QTest::qWait(200);
    QVERIFY2(nothing(one) && nothing(two), qPrintable(trouble()));

    // Leaving, and coming back
    one.tell("leaveAsked()");
    TRY(!one["inside"].toBool() && two["people"].toInt() == 1);
    QCOMPARE(one["page"].toString(), "code");
    one.tell("codeEntered('" + code() + "')");
    TRY(one["asked"].toBool());
    one.tell("agreed()");
    TRY(one["inside"].toBool() && one["version"].toInt() == 2 && one["people"].toInt() == 2 && two["people"].toInt() == 2);
    TRY(one["notes"] == QJsonValue(QJsonArray{"loose"}));
    QVERIFY(nothing(one) && nothing(two));
    for (auto* guest : {&one, &two}) {
        QVERIFY(!guest->log().contains("speech:"));
        QVERIFY(!guest->log().contains("agent:"));
    }
}

int main(int argc, char** argv)
{
    // Under a rebase or a hook git names its own repository to all that runs, and
    // the "git init" here would write into that one (#799)
    for (const char* name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"})
        qunsetenv(name);
    if (argc > 2 && QByteArray(argv[1]) == "--headset")
        return headset(argc, argv);
    if (argc > 2 && QByteArray(argv[1]) == "--window")
        return window(argc, argv);
    QApplication app(argc, argv);
    TestSessionAgent test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_session_agent.moc"
