// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A session of two processes on this computer (#743): the host is a real
// loader with --share, the guest is the loader's own window in this process,
// whose buttons are pressed here. They find each other with LanRooms on a port
// of this test's own and talk through a real connection.
//
// With CLAY_SESSION_TEST_OVER=internet it is a session over the internet (#796)
// instead, through a meeting server in this process. That one is there without
// it as well, and is asked nothing then.

#include "clayinspector.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"
#include "linesin.h"
#include "mainwindow.h"
#include "sessionmode.h"
#ifdef CLAY_MEETING_SERVER
#include "meetingserver.h"
#include "relayserver.h"
#endif

#include <cadstore.h>
#include <clayanchor.h>
#include <claysandboxname.h>
#include <clayscenequery.h>
#include <dxfreader.h>
#include <readyfile.h>
#include <sandboxshare.h>
#include <session.h>
#include <sessioncode.h>

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
#include <QLineEdit>
#include <QLockFile>
#include <QPlainTextEdit>
#include <QMouseEvent>
#include <QNetworkDatagram>
#include <QProcess>
#include <QPushButton>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQmlListReference>
#include <QQuickItem>
#include <QQuickWidget>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUdpSocket>
#include <QVector3D>
#include <functional>
#include <memory>

namespace {
const char* kCode = "482913706155";
const char* kSecret = "00112233445566778899aabbccddeeff";
const char* kFind = "042517";

bool overInternet()
{
    return qEnvironmentVariable("CLAY_SESSION_TEST_OVER") == QLatin1String("internet");
}
// What the guest types
QString typed(const char* code = kCode)
{
    return QLatin1String(overInternet() ? kFind : "") + QLatin1String(code);
}
// A host in a process of a test
void prepare(HostSession& host)
{
    if (overInternet())
        host.shareOverInternet(QLatin1String(kFind));
}
// Somebody with a network and no session finds the same one
void prepare(QObject& network, const HostSession& host)
{
    network.setProperty("password", host.door());
    network.setProperty("signalingUrl", host.meetingServer());
    if (overInternet())
        network.setProperty("signalingMode", 0);
}

// A camera that somebody moves, a file of its own, and a number to tell the
// versions apart
const char* kSandbox = R"(import QtQuick
import QtQuick3D
Item {
    property int version: %1
    readonly property alias camera: eye
    readonly property alias part: part
    Part { id: part }
    View3D {
        anchors.fill: parent
        camera: eye
        Node {
            id: rig
            PerspectiveCamera { id: eye; z: 300 }
        }
        DirectionalLight {}
        Model { source: "#Cube"; materials: PrincipledMaterial { baseColor: "gray" } }
    }
}
)";
// Whether a View3D shows something here
bool draws()
{
    const QString platform = QGuiApplication::platformName();
    return platform != QLatin1String("offscreen") && platform != QLatin1String("minimal")
        && !qEnvironmentVariableIsSet("QT_QUICK_BACKEND");
}

const char* kPart = "import QtQuick\nItem { property string says: \"%1\" }\n";

// A cube of a metre that a pointer meets, seen from the front, and a sandbox
// that uses the mouse itself
const char* kRoom = R"(import QtQuick
import QtQuick3D
Item {
    property int version: %1
    property int drags: 0
    property int clicks: 0
    readonly property alias camera: eye
    View3D {
        anchors.fill: parent
        camera: eye
        environment: SceneEnvironment { clearColor: "black"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera { id: eye; z: 300 }
        DirectionalLight {}
        Model { source: "#Cube"; pickable: true; materials: PrincipledMaterial { baseColor: "gray" } }
    }
    MouseArea { anchors.fill: parent; onPositionChanged: ++parent.drags; onPressed: ++parent.clicks }
}
)";

// Somebody in a headset that is made up: their right hand points at a wall two
// metres behind the scene's middle, at one place of it while they walk
const char* kHeadset = R"(import QtQuick
import QtQuick3D
import Clayground.Xr
XrStage {
    id: stage
    property bool walking: false
    property bool sweeping: false
    property vector3d target: Qt.vector3d(30, 100, -200)
    comfort.storeName: ""
    askAtFirstStart: false
    // Without a session Qt 6.10 crashes on a ray into the view
    locomotion.castRay: () => ({ hit: false })
    _pick: (from, dir) => {
        if (dir.z > -0.01) return { hitType: PickResult.Null };
        const far = (-200 - from.z) / dir.z;
        return { hitType: PickResult.Model, distance: far, scenePosition: from.plus(dir.times(far)),
                 sceneNormal: Qt.vector3d(0, 0, 1), objectHit: null, itemHit: null };
    }
    function aim() {
        rightHand.rotation = Quaternion.lookAt(rightHand.scenePosition, target);
    }
    FrameAnimation {
        running: stage.walking
        onTriggered: {
            stage.locomotion.origin.x = 80 * Math.sin(elapsedTime * 2);
            stage.aim();
        }
    }
    FrameAnimation {
        running: stage.sweeping
        onTriggered: {
            stage.target = Qt.vector3d(30 + 100 * Math.sin(elapsedTime * 2), 100, -200);
            stage.aim();
        }
    }
    Component.onCompleted: {
        _tracking = true;
        locomotion.headPosition = Qt.vector3d(0, 160, 100);
        rightHand.position = Qt.vector3d(20, 120, 70);
        rightHand.visible = true;
        aim();
    }
}
)";

// The beams somebody sees, by who points
struct Beam
{
    bool on = false;
    bool meets = false;
    QVector3D start, end;
    QString color;
};
QList<Beam> beamsOf(const Session& session)
{
    QList<Beam> out;
    auto* people = session.room()->property("people").value<QObject*>();
    const QQmlListReference all(people, "children");
    for (int i = 0; i < all.count(); ++i) {
        const QQmlListReference parts(all.at(i), "children");
        auto* drawn = parts.at(parts.count() - 1);
        Beam beam;
        beam.on = drawn->property("visible").toBool();
        beam.meets = drawn->property("meets").toBool();
        beam.start = drawn->property("scenePosition").value<QVector3D>();
        beam.end = beam.start + drawn->property("forward").value<QVector3D>() * drawn->property("reach").toFloat();
        beam.color = drawn->property("tint").toString();
        out << beam;
    }
    return out;
}
bool near(const QVector3D& a, const QVector3D& b, float most = 0.5f)
{
    return (a - b).length() < most;
}

// What somebody sees of the notes, as one line
QByteArray notesOf(QObject* notes)
{
    QJsonArray out;
    QVariant list = notes->property("_list");
    if (list.metaType() == QMetaType::fromType<QJSValue>())
        list = list.value<QJSValue>().toVariant();
    const auto all = list.toList();
    for (const QVariant& one : all) {
        const auto map = one.toMap();
        const auto at = map["position"].value<QVector3D>();
        out << QJsonObject{{"id", map["id"].toInt()}, {"text", map["text"].toString()},
                           {"by", map["by"].toString()}, {"changedBy", map["changedBy"].toString()},
                           {"at", QJsonArray{at.x(), at.y(), at.z()}}};
    }
    return QJsonDocument(out).toJson(QJsonDocument::Compact);
}

void evaluate(QObject* object, const QString& line)
{
    QQmlExpression expression(QQmlEngine::contextForObject(object), object, line);
    expression.evaluate();
    if (expression.hasError())
        qWarning().noquote() << "cannot do" << line << "-" << expression.error().toString();
}

// Writes down what somebody sees of the notes whenever it is something else
void writeNotes(QTimer& often, const std::function<QObject*()>& notes)
{
    QObject::connect(&often, &QTimer::timeout, qApp, [notes, last = QByteArray()]() mutable {
        const QByteArray now = notes() ? notesOf(notes()) : QByteArray();
        if (now == last || now.isEmpty())
            return;
        last = now;
        writeLine("notes " + now);
    });
}

// The other process of a test about notes: the host's window of a real loader.
// It does what it reads with the notes of that window.
int window(int argc, char** argv)
{
    QApplication app(argc, argv);
    ClayLiveLoader loader;
    loader.addSandboxes({QString::fromLocal8Bit(argv[2])});
    loader.setSbxIndex(0);
    loader.setShares(true);
    loader.setSharesOverInternet(overInternet());
    loader.setSessionName("Anna");
    MainWindow window(&loader);
    window.show();
    const auto notes = [&] { return window.session()->session()->notes(); };
    LinesIn lines([&](const QString& line) {
        if (line == "line")
            qInfo().noquote() << "line:" << window.findChild<QLabel*>("sessionLine")->text().replace(u'\n', u'|');
        else
            evaluate(notes(), line);
    });
    QTimer often;
    writeNotes(often, notes);
    often.start(5);
    return app.exec();
}

// The other process of a test about pointing: the host of a sandbox, in that
// headset. It does what it reads and writes down whom it sees point.
int headset(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    QQmlComponent component(&engine);
    component.setData(kHeadset, QUrl());
    std::unique_ptr<QObject> stage(component.create());
    if (!stage) {
        qCritical().noquote() << component.errorString();
        return 1;
    }
    HostSession host(QString::fromLatin1(kCode), QString::fromLatin1(kSecret));
    host.setName("Anna");
    prepare(host);
    const QString file = QString::fromLocal8Bit(argv[2]);
    host.share(file);
    if (!host.open(&engine))
        return 1;
    host.enterStage(stage.get());

    LinesIn lines([&](const QString& line) {
        if (line == "share")
            host.share(file);
        else
            evaluate(stage.get(), line);
    });
    QTimer often;
    writeNotes(often, [&] { return stage->property("notes").value<QObject*>(); });
    QObject::connect(&often, &QTimer::timeout, &app, [&] {
        QJsonArray all;
        for (const Beam& beam : beamsOf(host))
            all << QJsonObject{{"on", beam.on}, {"meets", beam.meets}, {"color", beam.color},
                               {"end", QJsonArray{beam.end.x(), beam.end.y(), beam.end.z()}}};
        writeLine("sees " + QJsonDocument(all).toJson(QJsonDocument::Compact));
    });
    often.start(20);
    return app.exec();
}
} // namespace

class TestSession : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void aFriendSeesEverySave();
    void aGuestDoesNotSaveTheScene();
    void theOwnSceneIsSavedWhereTheDialogSays();
    void aSaveWithAnErrorReachesNobody();
    void nothingRunsBeforeTheAnswer();
    void aWrongCodeOpensNothing();
    void whoCannotProveTheCodeIsNoHost();
    void eachSeesWhereTheOtherIs();
    void theOtherIsDrawn();
    void aWholeBuilding();
    void aModelForWhoComesBeforeTheScene();
    void aWholePlant_data();
    void aWholePlant();
    void smallCadFilesAreAsTheyWere();
    void aModelThatIsTooLargeIsSaidToBoth();
    void aPartThatIsBuilt();
    void everybodyStaysWhereTheyStand();
    void whoLeavesKeepsNothing();
    void whatAKilledGuestLeftGoes();
    void theHostEndsIt();
    void theHostComesBack();
    void whoDropsOutStaysWhereTheyWere();
    void whoDoesNotComeBackIsTakenOut();
    void aRelayWhereNothingElseGoesThrough();
    void aRelayIsNotAmongTheSharedFiles();
    void anotherHostWithTheCodeIsAskedAbout();
    void theDoorAloneIsNotEnough();
    void anotherVersionIsSaid_data();
    void anotherVersionIsSaid();
    void aBeamFromAHeadset();
    void aBeamFromAWindow();
    void aBeamIsGoneWithTheConnection();
    void twoWhoPointAreToldApart();
    void notesGoBothWays_data();
    void notesGoBothWays();
    void theLaterOfTwoChangesWins();
    void whoComesLaterGetsTheNotes();
    void aNoteThatIsWrittenOutlivesTheConnection();
    void whoProvesNothingHasNoNotes();
    void theNotesAreThoseOfTheSharedSandbox();
    void aSceneHasNoMoreNotesThanItMay();
    void aNoteByMouseAndKeyboard();
    void whoWaitsSeesItAndCanStop();
    void withoutTheSwitchNobodyIsFound();
    void aGuestAsksOnItsOwnPortOnly();

private:
    void write(const QString& name, const QString& text);
    void host(const QStringList& more = {"--share", "--as", "Anna"});
    void hostInHeadset();
    void hostAtWindow();
    // The host's file of notes, and what is in it
    QString notesFile() const
    {
        return m_dir->filePath(".store/notes/" + ClayScene::sandboxName(m_dir->filePath("Sandbox.qml")) + ".json");
    }
    QJsonArray notesInFile(const QString& more = {}) const
    {
        QFile file(notesFile() + more);
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()["notes"].toArray()
                                              : QJsonArray();
    }
    void writeNotesFile(int count);
    // What is seen of them here and in the other process
    QByteArray notesHere() const { return guest()->notes() ? notesOf(guest()->notes()) : QByteArray(); }
    QByteArray notesThere()
    {
        hostLog();
        const qsizetype end = m_hostLog.lastIndexOf('\n');
        const qsizetype begin = m_hostLog.lastIndexOf("notes [", end);
        return begin < 0 ? QByteArray() : m_hostLog.mid(begin + 6, m_hostLog.indexOf('\n', begin) - begin - 6);
    }
    static QString said(const QByteArray& notes)
    {
        QStringList out;
        const auto all = QJsonDocument::fromJson(notes).array();
        for (const auto& one : all)
            out << one[u"text"].toString() + '/' + one[u"by"].toString() + '/' + one[u"changedBy"].toString();
        return out.join(u'|');
    }
    // The host says what became of a note and then that this was done; what is
    // asked in between is not taken
    void here(const char* line)
    {
        QTRY_VERIFY(!guest()->notes()->property("_waits").toBool());
        evaluate(guest()->notes(), QString::fromUtf8(line));
    }
    void tell(const char* line) { m_host->write(QByteArray(line) + '\n'); }
    // What the other process saw last of the only one who is there
    Beam headsetSees();
    // The only one this process sees
    Beam seen() const { return beamsOf(*guest()).value(0); }
    QQuickWidget* scene() const { return container()->findChild<QQuickWidget*>(); }
    void stopHost();
    // For a host that ends without a goodbye. On the Wi-Fi a guest sees that
    // its program has ended; over the internet it could only be away (#325)
    static void holdNoPlaceForLong()
    {
        if (overInternet())
            qputenv("CLAY_SESSION_HOLD", "1");
    }
    void join(const QString& code = typed());
    void enterAndAgree();
    // Until the scene of this version shows at the guest
    bool shows(int version, int ms = 15000);
    QString hostLog()
    {
        if (m_host)
            m_hostLog += m_host->readAll();
        return QString::fromUtf8(m_hostLog);
    }
    bool hostSays(const QString& text, int ms = 15000);

    QQuickItem* root() const { return container()->rootObject(); }
    HotReloadContainer* container() const { return m_window->findChild<HotReloadContainer*>(); }
    GuestSession* guest() const { return m_window->session()->guest(); }
    template <typename T> T* part(const char* name) const { return m_window->findChild<T*>(QLatin1String(name)); }
    void press(const char* name) { QTest::mouseClick(part<QPushButton>(name), Qt::LeftButton); }

#ifdef CLAY_MEETING_SERVER
    std::unique_ptr<MeetingServer> m_server;
#endif
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<QProcess> m_host;
    QByteArray m_hostLog;
    std::unique_ptr<ClayLiveLoader> m_loader;
    std::unique_ptr<MainWindow> m_window;
};

void TestSession::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    // Tests run beside each other, and beside a session somebody has open
    // Nothing of a guest's is to be in there after a test
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".guest").toUtf8());
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->path()}), 0);
    write("Part.qml", QString::fromLatin1(kPart).arg("one"));
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(1));
    m_hostLog.clear();
    qunsetenv("CLAY_SESSION_HOLD");
#ifdef CLAY_MEETING_SERVER
    m_server = std::make_unique<MeetingServer>();
    m_server->use();
#else
    if (overInternet())
        QSKIP("needs Qt WebSockets");
#endif
}

void TestSession::cleanup()
{
    if (QTest::currentTestFailed())
        qWarning().noquote() << "host:\n" + hostLog().right(4000);
    m_window.reset();
    m_loader.reset();
    stopHost();
#ifdef CLAY_MEETING_SERVER
    if (overInternet())
        QVERIFY2(!m_server->knows(kCode), "the meeting server was told the secret digits");
    else
        QVERIFY2(m_server->asked() == 0, "somebody outside the Wi-Fi was asked");
#endif
    QVERIFY2(!QFileInfo::exists(m_dir->filePath(".guest/notes")), "notes were kept at the guest");
    // A test that told the other process something it does not know has tested
    // something else
    QVERIFY2(!hostLog().contains("cannot do"), qPrintable(hostLog().right(4000)));
}

void TestSession::write(const QString& name, const QString& text)
{
    QFile file(m_dir->filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text.toUtf8());
}

void TestSession::host(const QStringList& more)
{
    m_host = std::make_unique<QProcess>();
    m_host->setProcessChannelMode(QProcess::MergedChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("CLAY_SESSION_CODE", typed());
    environment.insert("CLAY_SESSION_SECRET", kSecret);
    environment.insert("CLAY_STORAGE_DIR", m_dir->filePath(".store"));
    m_host->setProcessEnvironment(environment);
    QStringList all = QStringList{"--sbx", m_dir->filePath("Sandbox.qml")} + more;
    if (overInternet() && all.contains("--share"))
        all << "--internet";
    m_host->start(LOADER_BIN, all);
    QVERIFY(m_host->waitForStarted());
}

void TestSession::hostInHeadset()
{
    write("Sandbox.qml", QString::fromLatin1(kRoom).arg(1));
    m_host = std::make_unique<QProcess>();
    m_host->setProcessChannelMode(QProcess::MergedChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("QT_QPA_PLATFORM", "offscreen");
    environment.insert("QT_QUICK_BACKEND", "software");
    // No headset and no simulator is asked
    environment.insert("XR_RUNTIME_JSON", m_dir->filePath("no-runtime.json"));
    environment.insert("XR_LOADER_DEBUG", "none");
    // Where notes are kept
    environment.insert("CLAY_STORAGE_DIR", m_dir->filePath(".store"));
    m_host->setProcessEnvironment(environment);
    m_host->start(QCoreApplication::applicationFilePath(), {"--headset", m_dir->filePath("Sandbox.qml")});
    QVERIFY(m_host->waitForStarted());
}

void TestSession::hostAtWindow()
{
    write("Sandbox.qml", QString::fromLatin1(kRoom).arg(1));
    m_host = std::make_unique<QProcess>();
    m_host->setProcessChannelMode(QProcess::MergedChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("QT_QPA_PLATFORM", "offscreen");
    environment.insert("QT_QUICK_BACKEND", "software");
    environment.insert("CLAY_SESSION_CODE", typed());
    environment.insert("CLAY_SESSION_SECRET", kSecret);
    environment.insert("CLAY_STORAGE_DIR", m_dir->filePath(".store"));
    m_host->setProcessEnvironment(environment);
    m_host->start(QCoreApplication::applicationFilePath(), {"--window", m_dir->filePath("Sandbox.qml")});
    QVERIFY(m_host->waitForStarted());
}

void TestSession::writeNotesFile(int count)
{
    QJsonArray notes;
    for (int i = 1; i <= count; ++i)
        notes << QJsonObject{{"id", i}, {"text", QStringLiteral("note %1 ").arg(i) + QString(180, u'x')},
                             {"position", QJsonArray{i, 50, -100}}, {"normal", QJsonArray{0, 1, 0}},
                             {"object", "wall"}, {"written", "2026-12-27T10:00:00.000Z"}};
    QVERIFY(QDir().mkpath(QFileInfo(notesFile()).absolutePath()));
    QFile file(notesFile());
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(QJsonObject{{"format", 1}, {"scene", "x"}, {"notes", notes}}).toJson());
}

Beam TestSession::headsetSees()
{
    hostLog();
    const qsizetype end = m_hostLog.lastIndexOf('\n');
    const qsizetype begin = m_hostLog.lastIndexOf("sees ", end);
    if (begin < 0 || end < begin)
        return {};
    const auto all = QJsonDocument::fromJson(m_hostLog.mid(begin + 5, end - begin - 5)).array();
    if (all.size() != 1)
        return {};
    const auto one = all.first().toObject();
    const auto place = one["end"].toArray();
    Beam beam;
    beam.on = one["on"].toBool();
    beam.meets = one["meets"].toBool();
    beam.color = one["color"].toString();
    beam.end = QVector3D(place[0].toDouble(), place[1].toDouble(), place[2].toDouble());
    return beam;
}

void TestSession::stopHost()
{
    if (!m_host)
        return;
    m_host->kill();
    m_host->waitForFinished();
    hostLog();
    m_host.reset();
}

bool TestSession::hostSays(const QString& text, int ms)
{
    return QTest::qWaitFor([&] { return hostLog().contains(text); }, ms);
}

void TestSession::join(const QString& code)
{
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->setJoins(true);
    m_loader->setSessionName("Ben");
    m_window = std::make_unique<MainWindow>(m_loader.get());
    // By itself it is a third of the screen: on a small one a beam in the
    // picture is thinner than a pixel
    m_window->resize(900, 640);
    m_window->show();
    part<QLineEdit>("sessionCode")->setText(code);
    press("sessionYes");
}

void TestSession::enterAndAgree()
{
    join();
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Asking, 15000);
    press("sessionYes");
}

bool TestSession::shows(int version, int ms)
{
    return QTest::qWaitFor([&] {
        return root() && root()->property("version").toInt() == version
            && guest()->phase() == GuestSession::Inside;
    }, ms);
}

void TestSession::aFriendSeesEverySave()
{
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    const QString line = part<QLabel>("sessionLine")->text();
    QVERIFY2(line.startsWith("Anna's session"), qPrintable(line));
    QVERIFY(hostSays("Session: Ben is here"));

    QElapsedTimer since;
    since.start();
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    QVERIFY(shows(2));
    qInfo() << "from the save to the friend's scene:" << since.elapsed() << "ms";

    write("Part.qml", QString::fromLatin1(kPart).arg("two"));
    QTRY_COMPARE_WITH_TIMEOUT(root()->property("part").value<QObject*>()->property("says").toString(),
                              QString("two"), 15000);
}

// Neither their dojo nor the scene itself, which is the host's code (#857)
void TestSession::aGuestDoesNotSaveTheScene()
{
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    write("Sandbox.qml", QStringLiteral(R"(import QtQuick
import QtQuick3D
import Clayground.Cad3d
Item {
    property int version: 2
    function save(file) { return JSON.stringify(CadWriter.save(view, file)) }
    View3D { id: view; anchors.fill: parent; Model { source: "#Cube"; materials: DefaultMaterial {} } }
}
)"));
    QVERIFY(shows(2));
    QTemporaryDir own;
    const QString file = own.filePath("theirs.dxf");
    QVariant said;
    QVERIFY(QMetaObject::invokeMethod(root(), "save", Q_RETURN_ARG(QVariant, said), Q_ARG(QVariant, file)));
    QVERIFY2(said.toString().contains("somebody else's"), qPrintable(said.toString()));
    QVERIFY(!QFile::exists(file));

    QTest::keyClick(m_window.get(), Qt::Key_E, Qt::ControlModifier);
    QTRY_VERIFY(part<QLabel>("said"));
    QVERIFY2(part<QLabel>("said")->text().contains("somebody else's"), qPrintable(part<QLabel>("said")->text()));
    QVERIFY(!m_window->findChild<QFileDialog*>());
}

// And the same key without a session
void TestSession::theOwnSceneIsSavedWhereTheDialogSays()
{
    QTemporaryDir own;
    QFile sandbox(own.filePath("Sandbox.qml"));
    QVERIFY(sandbox.open(QIODevice::WriteOnly));
    sandbox.write(QByteArray(kRoom).replace("%1", "1"));
    sandbox.close();
    ClayLiveLoader loader;
    loader.addSandboxes({sandbox.fileName()});
    loader.setSbxIndex(0);
    MainWindow window(&loader);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QTRY_VERIFY_WITH_TIMEOUT(window.findChild<HotReloadContainer*>()->rootObject(), 15000);

    QTest::keyClick(&window, Qt::Key_E, Qt::ControlModifier);
    auto* dialog = window.findChild<QFileDialog*>();
    QVERIFY(dialog);
    // No DWG without a converter
    QCOMPARE(dialog->nameFilters().size(), qEnvironmentVariableIsSet("CLAY_DWG_WRITER") ? 2 : 1);
    QVERIFY(!dialog->testOption(QFileDialog::DontConfirmOverwrite));
    dialog->selectFile(own.filePath("room"));
    QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
    const auto* said = window.findChild<QLabel*>("said");
    QVERIFY(said);
    QCOMPARE(said->text(), QString("Saved room.dxf, 1 part, 100 x 100 x 100 m"));
    QVERIFY(QFile(own.filePath("room.dxf")).size() > 1000);
}

// The two programs as people start them, with networks in between that let
// nothing through directly: the host has --relay, the guest a code (#797)
void TestSession::aRelayWhereNothingElseGoesThrough()
{
#ifdef CLAY_MEETING_SERVER
    if (!overInternet())
        QSKIP("on the Wi-Fi there is no relay");
    RelayServer relay("anna", "nobody-reads-this");
    m_server->use(relay.stun());
    m_server->cheat = &RelayServer::withoutHome;
    QTemporaryDir own;
    const QString settings = own.filePath("relay.json");
    QFile file(settings);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(QJsonObject{{"address", relay.address()}, {"username", "anna"},
                                         {"password", "nobody-reads-this"}}).toJson());
    file.close();
    host({"--share", "--as", "Anna", "--relay", settings});
    enterAndAgree();
    QVERIFY(shows(1));
    const auto line = [this] { return part<QLabel>("sessionLine")->text(); };
    QTRY_VERIFY2(line().startsWith("Anna's session, through a relay: "), qPrintable(line()));
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    QVERIFY(shows(2));
    QVERIFY(hostSays("Session: the connection to Ben goes through a relay server"));
    QVERIFY(relay.knocks() > 0);
    QVERIFY(!hostLog().contains("nobody-reads-this"));
    QVERIFY(!m_server->heard().contains("nobody-reads-this"));
#endif
}

void TestSession::aRelayIsNotAmongTheSharedFiles()
{
#ifdef CLAY_MEETING_SERVER
    if (!overInternet())
        QSKIP("on the Wi-Fi there is no relay");
    write("relay.json", R"({"address": "turn:127.0.0.1:1", "username": "anna", "password": "x"})");
    host({"--share", "--as", "Anna", "--relay", m_dir->filePath("relay.json")});
    QVERIFY(m_host->waitForFinished(15000));
    QCOMPARE(m_host->exitCode(), 1);
    QVERIFY2(hostLog().contains("goes to whoever joins"), qPrintable(hostLog()));
    // Nobody could join meanwhile
    QCOMPARE(m_server->asked(), 0);
#endif
}

void TestSession::aSaveWithAnErrorReachesNobody()
{
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    write("Sandbox.qml", "import QtQuick\nItem { nonsense }\n");
    QVERIFY(hostSays("QML loading failed"));
    QTest::qWait(1500);
    QCOMPARE(root()->property("version").toInt(), 1);
    QCOMPARE(guest()->notice(), QString());
    // Who joins now gets what worked last
    press("sessionLeave");
    part<QLineEdit>("sessionCode")->setText(typed());
    press("sessionYes");
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Asking, 15000);
    press("sessionYes");
    QVERIFY(shows(1));
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(3));
    QVERIFY(shows(3));
}

void TestSession::nothingRunsBeforeTheAnswer()
{
    host();
    join();
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Asking, 15000);
    const QString asked = part<QLabel>("sessionText")->text();
    QVERIFY2(asked.contains("Anna's session") && asked.contains("Sandbox.qml, 2 files")
                 && asked.contains("your rights"), qPrintable(asked));
    if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
        m_window->grab().save(qEnvironmentVariable("CLAY_SESSION_PICTURES") + "/asked.png");
    // Neither answer is chosen, and Return is none
    QVERIFY(!part<QPushButton>("sessionYes")->hasFocus());
    QTest::keyClick(m_window->focusWidget() ? m_window->focusWidget() : m_window.get(), Qt::Key_Return);
    QTest::qWait(1500);
    QVERIFY(!root());
    QVERIFY(!guest()->source().hasVersion());
    QVERIFY(!hostLog().contains("Ben is here"));

    press("sessionNo");
    QCOMPARE(guest()->phase(), GuestSession::Entering);
    QVERIFY(!guest()->isOpen());
    QVERIFY(hostSays("Session: Ben has left"));
    QVERIFY(!root());
}

void TestSession::aWrongCodeOpensNothing()
{
    host();
    join(typed("482913706156"));
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains("another code"), 15000);
    QVERIFY(guest()->hostName().isEmpty());
    QVERIFY(!root());
    QVERIFY(!hostLog().contains("Ben"));

    // Not even a try with too few. Over the internet the page for the code is
    // back already.
    if (overInternet())
        QCOMPARE(guest()->phase(), GuestSession::Entering);
    else
        press("sessionNo");
    part<QLineEdit>("sessionCode")->setText("4829");
    press("sessionYes");
    QCOMPARE(guest()->phase(), GuestSession::Entering);
    QVERIFY(guest()->notice().contains("twelve"));
    QVERIFY(!guest()->isOpen());
}

// Somebody who has the door of this session and not its code
class Pretender : public HostSession
{
public:
    Pretender() : HostSession(QStringLiteral("000000000000")) {}
    QString door() const override
    {
        // Over the internet there is none, and everybody is let as far as that
        if (HostSession::overInternet())
            return HostSession::door();
        return SessionCode::door(SessionCode::key(QString::fromLatin1(kCode), tag()));
    }
};

void TestSession::whoCannotProveTheCodeIsNoHost()
{
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    Pretender other;
    other.setName("Anna");
    prepare(other);
    other.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(other.open(&engine));
    join();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains(overInternet() ? "answered in its place" : "could not prove"),
                             15000);
    // Not even whose session it says to be is shown
    QVERIFY(guest()->hostName().isEmpty());
    QCOMPARE(guest()->phase(), overInternet() ? GuestSession::Entering : GuestSession::Searching);
    QVERIFY(!guest()->source().hasVersion());
    QVERIFY(!root());
    other.close();
}

void TestSession::eachSeesWhereTheOtherIs()
{
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    // The host is where its camera is
    QTRY_COMPARE_WITH_TIMEOUT(guest()->peopleShown(), 1, 10000);
    auto* people = guest()->room()->property("people").value<QObject*>();
    auto* view = ClayScene::findView3D(root());
    QCOMPARE(people->property("parent").value<QObject*>(), view->property("scene").value<QObject*>());
    // And stands in the scene that comes after a save, too
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    QVERIFY(shows(2));
    QCOMPARE(guest()->peopleShown(), 1);
    view = ClayScene::findView3D(root());
    QCOMPARE(people->property("parent").value<QObject*>(), view->property("scene").value<QObject*>());
}

// In a rendered picture: a shape that was drawn in one window has to come up in
// the next one, after each save
void TestSession::theOtherIsDrawn()
{
    if (!draws())
        QSKIP("needs a GPU, which this platform plugin has none of");
    host();
    enterAndAgree();
    // Blue is the host's head, seen from behind it and over the gray cube
    const auto blue = [this] {
        auto* widget = container()->findChild<QQuickWidget*>();
        const QImage image = widget ? widget->grabFramebuffer().convertToFormat(QImage::Format_RGB32) : QImage();
        int count = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x) {
                const QColor c = image.pixelColor(x, y);
                count += c.blue() > 60 && c.blue() - c.red() > 40 && c.blue() > c.green() && c.green() > c.red();
            }
        if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
            image.save(qEnvironmentVariable("CLAY_SESSION_PICTURES") + QStringLiteral("/version-%1.png")
                           .arg(root() ? root()->property("version").toInt() : 0));
        return count;
    };
    for (int version = 1; version <= 4; ++version) {
        if (version > 1)
            write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(version));
        QVERIFY(shows(version));
        if (version == 1) {
            // With the host at z = 300 this is where they look from, too: a
            // head that near is not drawn
            QTRY_COMPARE_WITH_TIMEOUT(guest()->peopleShown(), 1, 10000);
            QTest::qWait(500);
            QCOMPARE(blue(), 0);
            root()->property("camera").value<QObject*>()->setProperty("position", QVector3D(0, 20, 420));
        }
        QTRY_VERIFY2_WITH_TIMEOUT(blue() > 1000, "the other one is not in the picture", 5000);
    }
}

// examples/xr-hall, a scene of several files: a changed number in sizes.js,
// and somebody who has walked in and stays there
void TestSession::aWholeBuilding()
{
    const bool drawn = draws();
    const QDir from(HALL_DIR);
    const auto names = from.entryList(QDir::Files);
    for (const QString& name : names) {
        QFile::remove(m_dir->filePath(name));
        QVERIFY(QFile::copy(from.filePath(name), m_dir->filePath(name)));
    }
    const auto across = [this] {
        QJsonValue value;
        if (root())
            ClayScene::evalValue(root(), "Sizes.columns.across", &value);
        return value.toInt();
    };
    host();
    enterAndAgree();
    QTRY_COMPARE_WITH_TIMEOUT(across(), 4, 20000);
    // Later, as somebody does who walks in: the host's dojo is at rest again
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Inside, 5000);
    QTest::qWait(1000);
    QVERIFY(ClayScene::callVoid(root(), "walker.placeHead(Qt.vector3d(120, 0, 200), 30)"));
    const auto head = [this] {
        return root()->property("view").value<QObject*>()->property("camera").value<QObject*>()
            ->property("scenePosition").value<QVector3D>();
    };
    const QVector3D stood = head();

    QFile sizes(m_dir->filePath("sizes.js"));
    QVERIFY(sizes.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(sizes.readAll());
    sizes.close();
    QVERIFY(text.contains("across: 4,"));
    QElapsedTimer since;
    since.start();
    write("sizes.js", QString(text).replace("across: 4,", "across: 6,"));
    QTRY_COMPARE_WITH_TIMEOUT(across(), 6, 20000);
    if (drawn) {
        const QImage image = container()->findChild<QQuickWidget*>()->grabFramebuffer();
        QVERIFY(!image.isNull());
        if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
            image.save(qEnvironmentVariable("CLAY_SESSION_PICTURES") + "/hall.png");
    }
    qInfo() << "hall: from the save to the friend's" << (drawn ? "picture:" : "scene:") << since.elapsed() << "ms";
    QVERIFY2((head() - stood).length() < 1, qPrintable(QDebug::toString(head())));
}

// examples/cad-plant (#856): the friend sees all of a large model, points at a
// part and reads its name, and has no CAD file and nothing a converter made of one
void TestSession::aWholePlant_data()
{
    QTest::addColumn<bool>("relay");
    QTest::newRow("directly") << false;
    if (overInternet())
        QTest::newRow("through a relay") << true;
}

void TestSession::aWholePlant()
{
    QFETCH(bool, relay);
    for (const char* name : {"Sandbox.qml", "Hall.qml", "plant.dxf"}) {
        QFile::remove(m_dir->filePath(name));
        QVERIFY(QFile::copy(QDir(PLANT_DIR).filePath(name), m_dir->filePath(name)));
    }
    QStringList how{"--share", "--as", "Anna"};
#ifdef CLAY_MEETING_SERVER
    std::unique_ptr<RelayServer> between;
    QTemporaryDir own;
    if (relay) {
        between = std::make_unique<RelayServer>("anna", "word");
        m_server->use(between->stun());
        m_server->cheat = &RelayServer::withoutHome;
        QFile file(own.filePath("relay.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(QJsonObject{{"address", between->address()}, {"username", "anna"},
                                             {"password", "word"}}).toJson());
        how << "--relay" << file.fileName();
    }
#endif
    host(how);
    enterAndAgree();
    const auto ask = [this](const char* what) {
        QJsonValue value;
        if (root())
            ClayScene::evalValue(root(), QLatin1String(what), &value);
        return value;
    };
    // The host reads it beside its picture, and it follows
    QTRY_COMPARE_WITH_TIMEOUT(ask("hall.drawing.partCount").toInt(), 6372, 60000);
    QTRY_VERIFY_WITH_TIMEOUT(ask("hall.plant._drawn.pieces.length").toInt() > 1, 20000);
    QVERIFY(ask("hall.drawing.triangleCount").toInt() > 1000000);
    QCOMPARE(ask("hall.plant._drawn.shownTriangles"), ask("hall.drawing.triangleCount"));
#ifdef CLAY_MEETING_SERVER
    if (relay) {
        QTRY_VERIFY(part<QLabel>("sessionLine")->text().contains("through a relay"));
        QVERIFY(between->knocks() > 0);
    }
#endif

    // Straight down onto a tank
    const auto met = ask("(function() { const t = hall.plant.findNamed('Tank', Qt.vector3d(0, 0, 0)).middle;"
                         "return hall.plant.castRay(t.plus(Qt.vector3d(0, 1000, 0)), Qt.vector3d(0, -1, 0), 5000).part })()")
                         .toObject();
    QCOMPARE(met["name"].toString(), QString("Tank"));
    QCOMPARE(met["layer"].toString(), QString("Tanks"));
    // What its maker has written to it stays with the host
    QCOMPARE(met["attributes"].toObject(), QJsonObject());
    QCOMPARE(met["handle"].toString(), QString());

    // Everything the friend was sent
    QVERIFY(m_loader->sandboxDir().contains("clayground-session-"));
    QDir theirs(m_loader->sandboxDir());
    QVERIFY(theirs.cdUp());
    int files = 0, ready = 0;
    QDirIterator it(theirs.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        ++files;
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray begin = file.read(4096);
        ready += begin.startsWith("CLAYCAD");
        QVERIFY2(!Clayground::Cad::isCadFile(path) && !begin.contains("SECTION"), qPrintable(path));
        QVERIFY2(!path.endsWith(".dxf") && !path.endsWith(".dwg"), qPrintable(path));
    }
    QVERIFY(files > 3 && ready > 0);
    QVERIFY(!hostLog().contains("not for the others: plant.dxf - it has"));
    // The host itself has kept it for its next start
    QCOMPARE(QDir(m_dir->filePath(".clay/cad")).entryList({"plant-*.claycad"}).size(), 1);

    if (!draws())
        return;
    // What the mouse is on: on the scene's own sign, for a note, and in a question
    // to the agent
    QVERIFY(ClayScene::callVoid(root(), "walker.placeHead(Qt.vector3d(-900, 0, 1500), 0)"));
    QTest::qWait(300);
    QPointF on;
    QString name;
    for (int x = 1; x < 20 && name != "Tank"; ++x) {
        on = QPointF(scene()->width() * x / 20., scene()->height() * 0.45);
        name = ask(qPrintable(QStringLiteral("(hall.plant.partAt(view, %1, %2) || { name: '' }).name").arg(on.x()).arg(on.y()))).toString();
    }
    QCOMPARE(name, QString("Tank"));
    const QJsonValue told = ClayScene::pointedAt(root(), on, [this] { scene()->grabFramebuffer(); });
    QCOMPARE(told["name"].toString(), QString("Tank"));
    QCOMPARE(told["kind"].toString(), QString("Part"));
    QVERIFY(told["at"].isArray() && told["normal"].isArray());
    QVERIFY(!QJsonDocument(told.toObject()).toJson().contains("T-1"));
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notesReady(), 5000);
    guest()->setNoting(true);
    QVERIFY(QTest::qWaitFor([&] { return guest()->noteAt(on); }, 5000));
    QCOMPARE(guest()->notes()->property("_draftObject").toString(), QString("Tank"));
    if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
        m_window->grab().save(qEnvironmentVariable("CLAY_SESSION_PICTURES") + "/plant.png");
}

// Somebody joins while the host's sandbox does not load yet (#870): once it does,
// they get it with its model
void TestSession::aModelForWhoComesBeforeTheScene()
{
    write("Sandbox.qml", "import QtQuick\nItem { not finished");
    host();
    join();
    QTRY_COMPARE_WITH_TIMEOUT(guest()->doing(), QString("Waiting for the scene"), 15000);
    for (const char* name : {"Hall.qml", "plant.dxf"})
        QVERIFY(QFile::copy(QDir(PLANT_DIR).filePath(name), m_dir->filePath(name)));
    QFile sandbox(QDir(PLANT_DIR).filePath("Sandbox.qml"));
    QVERIFY(sandbox.open(QIODevice::ReadOnly));
    write("Sandbox.qml", QString::fromUtf8(sandbox.readAll()));
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Asking, 20000);
    press("sessionYes");
    QJsonValue parts;
    QTRY_VERIFY_WITH_TIMEOUT(root() && ClayScene::evalValue(root(), "hall.drawing.partCount", &parts)
                                 && parts.toInt() == 6372, 60000);
}

// Read at once, also without a view and with lines alone
void TestSession::smallCadFilesAreAsTheyWere()
{
    for (const char* name : {"meshes.dxf", "linework.dxf", "blocks.dxf"})
        QVERIFY(QFile::copy(QStringLiteral(CAD_DATA_DIR "/") + name, m_dir->filePath(name)));
    const QString sandbox = QStringLiteral(R"(import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d
Item {
    id: root
    property int version: %1
    property var atOnce: []
    function all(f) {
        // Without what stays with the host
        const parts = f.parts().map(p => { p.attributes = {}; p.handle = ""; return p })
        return JSON.stringify([f.status, f.unit, f.layers, parts, f.triangleCount, f.segmentCount, f.extentsMin,
                               f.extentsMax, f.unknownEntities, f.warnings, f.triangles().count, f.lines().count])
    }
    function told() { return [all(meshes), all(lines), all(blocks)].join("
") }
    CadFile { id: lines; source: "linework.dxf" }
    CadFile { id: blocks; source: "./blocks.dxf"; tolerance: 0.5 }
    View3D { anchors.fill: parent; CadView3D { file: CadFile { id: meshes; source: Qt.resolvedUrl("meshes.dxf") } } }
    Component.onCompleted: { root.atOnce = [lines.status, blocks.status, meshes.status]; console.log("told " + Qt.md5(told())) }
}
)");
    write("Sandbox.qml", sandbox.arg(1));
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    QJsonValue atOnce, told;
    ClayScene::evalValue(root(), "atOnce", &atOnce);
    QCOMPARE(atOnce, (QJsonValue(QJsonArray{1, 1, 1})));
    ClayScene::evalValue(root(), "Qt.md5(told())", &told);
    QVERIFY2(hostSays("told " + told.toString()), qPrintable(hostLog().right(2000)));
    // And after a save of the drawing
    QFile drawing(m_dir->filePath("linework.dxf"));
    QVERIFY(drawing.open(QIODevice::ReadOnly));
    const QByteArray content = drawing.readAll();
    drawing.close();
    QJsonValue before;
    ClayScene::evalValue(root(), "lines.segmentCount", &before);
    QVERIFY(before.toInt() > 1);
    write("linework.dxf", "0\nSECTION\n2\nENTITIES\n0\nLINE\n8\n0\n11\n5\n0\nENDSEC\n0\nEOF\n");
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        QJsonValue now;
        return root() && ClayScene::evalValue(root(), "lines.segmentCount", &now) && now.toInt() == 1;
    }()), 15000);
}

void TestSession::aModelThatIsTooLargeIsSaidToBoth()
{
    // What the host keeps of it ready to draw has more than 50 MB, for real
    QVERIFY(QFile::copy(CAD_DATA_DIR "/meshes.dxf", m_dir->filePath("huge.dxf")));
    QVERIFY(QFile::copy(CAD_DATA_DIR "/linework.dxf", m_dir->filePath("small.dxf")));
    {
        Clayground::Cad::Drawing d;
        d.layers.resize(1);
        Clayground::Cad::Mesh m;
        m.positions.resize(17'000'001);
        auto* numbers = reinterpret_cast<quint32*>(m.positions.data());
        QRandomGenerator random(1);
        for (size_t i = 0; i < m.positions.size(); ++i)
            numbers[i] = random.generate() & 0xbfffffff;
        m.indices = {0, 1, 2};
        d.meshes.push_back(std::move(m));
        // What stands nowhere would not go at all
        Clayground::Cad::Placed placed;
        placed.mesh = 0;
        d.placed.push_back(placed);
        CadStore store;
        store.keepFor(m_dir->path());
        const QString huge = m_dir->filePath("huge.dxf");
        const QString to = store.ready(huge, 0).value("file").toString();
        QVERIFY(Clayground::Cad::writeReadyFile(to, d, Clayground::Cad::madeFrom(huge, 0)));
        QVERIFY(QFileInfo(to).size() > SandboxShare::kMaxBytes);
    }
    write("Sandbox.qml", QStringLiteral(R"(import QtQuick
import Clayground.Cad
Item {
    property int version: 1
    readonly property alias why: huge.errorString
    readonly property alias lines: small.polylineCount
    CadFile { id: huge; source: "huge.dxf" }
    CadFile { id: small; source: "small.dxf" }
}
)"));
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    QVERIFY2(hostSays("Session: not for the others: huge.dxf - it has "), qPrintable(hostLog().right(2000)));
    QTRY_VERIFY_WITH_TIMEOUT(root()->property("why").toString().contains("50 MB"), 15000);
    QVERIFY2(root()->property("why").toString().startsWith("huge.dxf is not in this session: it has "),
             qPrintable(root()->property("why").toString()));
    QVERIFY(root()->property("lines").toInt() > 0);
    const auto line = [this] { return part<QLabel>("sessionLine")->text(); };
    QTRY_VERIFY2(line().contains("huge.dxf is not in this session: it has "), qPrintable(line()));
}

// examples/empty-room, as an agent builds in it (#789): a new file in a new
// folder and then its name in the list, one save after the other
void TestSession::aPartThatIsBuilt()
{
    const QDir from(ROOM_DIR);
    for (const QString& folder : {QString(), QStringLiteral("kit/")}) {
        QVERIFY(QDir(m_dir->path()).mkpath(folder.isEmpty() ? QStringLiteral(".") : folder));
        const auto names = QDir(from.filePath(folder)).entryList(QDir::Files);
        for (const QString& name : names) {
            QFile::remove(m_dir->filePath(folder + name));
            QVERIFY(QFile::copy(from.filePath(folder + name), m_dir->filePath(folder + name)));
        }
    }
    const auto parts = [this] {
        QJsonValue value;
        if (root())
            ClayScene::evalValue(root(), "Object.keys(room.parts).join() + room.mistakes.length", &value);
        return value.toString();
    };
    host();
    enterAndAgree();
    QTRY_COMPARE_WITH_TIMEOUT(parts(), QStringLiteral("0"), 20000);
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Inside, 5000);
    QTest::qWait(1000);

    QVERIFY(QDir(m_dir->path()).mkpath("parts"));
    // What sounds by itself does so on every device, as each runs the scene (#802)
    write("parts/Lamp.qml", R"(import QtQuick
import QtQuick3D
import "../kit"
Node {
    property alias hum: hum
    Toggle {}
    Sound3D {
        id: hum
        on: true
        recipe: ({ layers: [{ source: "sine", freq: 200, length: 500 }] })
        onSoundingChanged: console.log("the lamp hums", sounding, loudness > 0)
    }
}
)");
    QTest::qWait(300);
    write("parts.js", ".pragma library\nvar shown = [ \"Lamp\" ];\n");
    QTRY_COMPARE_WITH_TIMEOUT(parts(), QStringLiteral("Lamp0"), 20000);
    const auto hums = [this] {
        QJsonValue value;
        if (root())
            ClayScene::evalValue(root(), "room.parts.Lamp.hum.sounding && room.parts.Lamp.hum.loudness > 0", &value);
        return value.toBool();
    };
    QTRY_VERIFY_WITH_TIMEOUT(hums(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(hostLog().contains("the lamp hums true true"), 5000);
}

void TestSession::everybodyStaysWhereTheyStand()
{
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    auto* eye = root()->property("camera").value<QObject*>();
    eye->setProperty("position", QVector3D(10, 20, 30));
    eye->property("parent").value<QObject*>()->setProperty("position", QVector3D(1, 0, 0));
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    QVERIFY(shows(2));
    eye = root()->property("camera").value<QObject*>();
    QCOMPARE(eye->property("position").value<QVector3D>(), QVector3D(10, 20, 30));
    QCOMPARE(eye->property("scenePosition").value<QVector3D>(), QVector3D(11, 20, 30));

    // A save that puts the camera somewhere else means it
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(3).replace("z: 300", "z: 500"));
    QVERIFY(shows(3));
    eye = root()->property("camera").value<QObject*>();
    QCOMPARE(eye->property("scenePosition").value<QVector3D>(), QVector3D(0, 0, 500));
}

void TestSession::whoLeavesKeepsNothing()
{
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    const QString folder = QFileInfo(container()->source().toLocalFile()).absolutePath();
    QVERIFY(QFileInfo::exists(folder + "/Part.qml"));
    press("sessionLeave");
    QVERIFY(!root());
    QVERIFY(!QFileInfo::exists(folder));
    QVERIFY(!guest()->isOpen());
    QVERIFY(part<QWidget>("sessionPage")->isVisible());
    QVERIFY(hostSays("Session: Ben has left"));
    // And is asked again the next time
    part<QLineEdit>("sessionCode")->setText(typed());
    press("sessionYes");
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Asking, 15000);
}

void TestSession::whatAKilledGuestLeftGoes()
{
    QTemporaryDir left(QDir::temp().filePath("clayground-session-XXXXXX"));
    left.setAutoRemove(false);
    // The lock of a process that is gone
    QProcess gone;
    gone.start("git", {"--version"});
    const qint64 id = gone.processId();
    QVERIFY(gone.waitForFinished());
    QFile lock(left.filePath(".lock"));
    QVERIFY(lock.open(QIODevice::WriteOnly));
    lock.write(QByteArray::number(id) + "\ngit\n" + QSysInfo::machineHostName().toUtf8() + "\n\n\n");
    lock.close();
    // One that is in use, and one that somebody else made
    QTemporaryDir used(QDir::temp().filePath("clayground-session-XXXXXX"));
    QLockFile held(used.filePath(".lock"));
    held.setStaleLockTime(0);
    QVERIFY(held.lock());
    QTemporaryDir other(QDir::temp().filePath("clayground-session-XXXXXX"));

    join();
    QVERIFY(!QFileInfo::exists(left.path()));
    QVERIFY(QFileInfo::exists(used.path()));
    QVERIFY(QFileInfo::exists(other.path()));
}

void TestSession::theHostEndsIt()
{
    qputenv("CLAY_SESSION_CODE", typed().toLatin1());
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->addSandboxes({m_dir->filePath("Sandbox.qml")});
    m_loader->setSbxIndex(0);
    m_loader->setShares(true);
    m_loader->setSharesOverInternet(overInternet());
    m_window = std::make_unique<MainWindow>(m_loader.get());
    m_window->show();
    qunsetenv("CLAY_SESSION_CODE");
    const auto line = [this] { return part<QLabel>("sessionLine")->text(); };
    QTRY_VERIFY2_WITH_TIMEOUT(line().contains("code " + SessionCode::spoken(typed())) && line().contains(m_dir->path())
                                  && line().contains("2 files"), qPrintable(line()), 10000);

    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    GuestSession ben(m_dir->filePath(".came"));
    ben.setName("Ben");
    connect(&ben.source(), &LiveSource::ready, &ben, [&](const QString& folder) { ben.shown(folder); });
    QVERIFY(ben.enter(&engine, typed()));
    QTRY_COMPARE_WITH_TIMEOUT(ben.phase(), GuestSession::Asking, 15000);
    ben.agree();
    QTRY_VERIFY_WITH_TIMEOUT(line().contains("Here: Ben"), 15000);

    // A file that comes later is named
    write("letter.txt", "x");
    write("Part.qml", QString::fromLatin1(kPart).arg("two"));
    QTRY_VERIFY_WITH_TIMEOUT(line().contains("new: letter.txt"), 15000);

    press("sessionLeave");
    QVERIFY(line().contains("has ended"));
    QVERIFY(!m_window->session()->session()->isOpen());
    QTRY_VERIFY_WITH_TIMEOUT(ben.notice().contains("has ended the session"), 10000);
    // The host's own sandbox goes on
    QVERIFY(root());
    ben.leave();
}

void TestSession::theHostComesBack()
{
    host();
    enterAndAgree();
    QVERIFY(shows(1));
    // As the dojo does with its loader after a rebuild. The place there is
    // gone with it, and nobody waits for the end of its time.
    stopHost();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains("lost"), 15000);
    QCOMPARE(root()->property("version").toInt(), 1);
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    host();
    QVERIFY(shows(2, 25000));
    QCOMPARE(guest()->notice(), QString());
}

namespace {
QObject* networkOf(const Session& session)
{
    return session.room()->property("net").value<QObject*>();
}
void setDark(const Session& session, bool dark)
{
    networkOf(session)->setProperty("linkConditions", QVariantMap{{"blackout", dark}});
}
QObject* onlyPerson(const Session& session)
{
    QQmlListReference all(session.room()->property("people").value<QObject*>(), "children");
    return all.count() == 1 ? all.at(0) : nullptr;
}
QVector3D headOf(QObject* person)
{
    return QQmlListReference(person, "children").at(0)->property("position").value<QVector3D>();
}
} // namespace

// The connection between the two is gone for a while (#325). Each sees the other
// one where they were, paler, and what is saved meanwhile comes with it.
void TestSession::whoDropsOutStaysWhereTheyWere()
{
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    // The host's notes are not where cleanup() looks for a guest's
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".store").toUtf8());
    HostSession anna(QString::fromLatin1(kCode));
    anna.setName("Anna");
    prepare(anna);
    anna.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(anna.open(&engine));
    // A view of the host's own, and what it looks from
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nimport QtQuick3D\nItem { property alias view: view; property alias eye: eye\n"
                      "View3D { id: view; camera: eye; PerspectiveCamera { id: eye; position: Qt.vector3d(7, 150, 400) } } }",
                      QUrl());
    std::unique_ptr<QObject> window(component.create());
    QVERIFY2(window, qPrintable(component.errorString()));
    anna.enterView(window->property("view").value<QObject*>());
    const auto leaves = qScopeGuard([&] { anna.close(true); });

    enterAndAgree();
    QVERIFY(shows(1));
    root()->property("camera").value<QObject*>()->setProperty("position", QVector3D(40, 60, 80));
    QTRY_VERIFY_WITH_TIMEOUT(onlyPerson(anna) && onlyPerson(*guest()), 10000);
    QObject* ben = onlyPerson(anna);
    QObject* host = onlyPerson(*guest());
    QTRY_COMPARE_WITH_TIMEOUT(headOf(ben), QVector3D(40, 60, 80), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(headOf(host), QVector3D(7, 150, 400), 5000);
    QTRY_COMPARE(ben->property("opacity").toReal(), 1.0);
    QCOMPARE(networkOf(anna)->property("holdTime").toInt(), 30000);
    const QString node = networkOf(*guest())->property("nodeId").toString();
    const QString before = anna.line();
    QVERIFY2(before.contains("Here: Ben") && !before.contains("(away)"), qPrintable(before));

    // Noticed sooner than usual
    networkOf(anna)->setProperty("gracePeriod", 1000);
    networkOf(*guest())->setProperty("gracePeriod", 1000);
    setDark(*guest(), true);
    QTRY_VERIFY2_WITH_TIMEOUT(anna.line().contains("Here: Ben (away)"), qPrintable(anna.line()), 5000);
    QTRY_VERIFY2_WITH_TIMEOUT(guest()->notice().contains("The connection to Anna was lost. Trying to get it back."),
                              qPrintable(guest()->notice()), 5000);
    QVERIFY(part<QLabel>("sessionLine")->text().contains("Trying to get it back"));
    // Both are still in it, and nobody has moved
    QCOMPARE(guest()->phase(), GuestSession::Inside);
    QVERIFY(guest()->isAway());
    root()->property("camera").value<QObject*>()->setProperty("position", QVector3D(0, 0, 90));
    QTRY_VERIFY(qAbs(ben->property("opacity").toReal() - 0.3) < 0.01);
    QTRY_VERIFY(qAbs(host->property("opacity").toReal() - 0.3) < 0.01);
    QCOMPARE(headOf(ben), QVector3D(40, 60, 80));
    QCOMPARE(headOf(host), QVector3D(7, 150, 400));
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    anna.share(m_dir->filePath("Sandbox.qml"));
    // A note that is left meanwhile waits for the way back
    here("add(Qt.vector3d(1, 2, 3), 'from far away', Qt.vector3d(0, 1, 0), '')");
    QTest::qWait(200);
    QCOMPARE(anna.notes()->property("count").toInt(), 0);

    QElapsedTimer since;
    since.start();
    setDark(*guest(), false);
    QTRY_VERIFY_WITH_TIMEOUT(!guest()->isAway(), 15000);
    qInfo() << "back" << since.elapsed() << "ms after the link was";
    QVERIFY(shows(2));
    QCOMPARE(guest()->notice(), QString());
    QTRY_COMPARE(said(notesOf(anna.notes())), QString("from far away/Ben/"));
    QTRY_COMPARE(notesHere(), notesOf(anna.notes()));
    QTRY_VERIFY2(anna.line().contains("Here: Ben") && !anna.line().contains("away"), qPrintable(anna.line()));
    QVERIFY(!anna.line().contains("has left"));
    QCOMPARE(networkOf(*guest())->property("nodeId").toString(), node);
    // The same figures, in the same colour, that go on from where they stood
    QCOMPARE(onlyPerson(anna), ben);
    QCOMPARE(onlyPerson(*guest()), host);
    QTRY_COMPARE_WITH_TIMEOUT(ben->property("opacity").toReal(), 1.0, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(host->property("opacity").toReal(), 1.0, 5000);
    root()->property("camera").value<QObject*>()->setProperty("position", QVector3D(5, 5, 200));
    QTRY_COMPARE_WITH_TIMEOUT(headOf(ben), QVector3D(5, 5, 200), 5000);
}

void TestSession::whoDoesNotComeBackIsTakenOut()
{
    qputenv("CLAY_SESSION_HOLD", "2");
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    HostSession anna(QString::fromLatin1(kCode));
    anna.setName("Anna");
    prepare(anna);
    anna.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(anna.open(&engine));
    enterAndAgree();
    QVERIFY(shows(1));
    QTRY_VERIFY(anna.line().contains("Here: Ben"));
    networkOf(anna)->setProperty("gracePeriod", 1000);
    networkOf(*guest())->setProperty("gracePeriod", 1000);
    setDark(*guest(), true);
    QTRY_VERIFY2_WITH_TIMEOUT(anna.line().contains("Here: Ben (away)"), qPrintable(anna.line()), 5000);
    QElapsedTimer since;
    since.start();
    QTRY_VERIFY2_WITH_TIMEOUT(anna.line().contains("Ben has left."), qPrintable(anna.line()), 5000);
    QVERIFY(since.elapsed() > 1500 && since.elapsed() < 3000);
    QVERIFY(!anna.line().contains("Here:"));
    QTRY_VERIFY2_WITH_TIMEOUT(guest()->notice().contains("It goes on when the session is back"),
                              qPrintable(guest()->notice()), 5000);
    QCOMPARE(guest()->phase(), GuestSession::Searching);
    QVERIFY(root());
    // And it does, as before: somebody new, who has agreed already
    setDark(*guest(), false);
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Inside, 25000);
    QTRY_VERIFY(anna.line().contains("Here: Ben"));
    anna.close();
}

// The code is known to everybody in a session, so it does not say whose
// session it is
void TestSession::anotherHostWithTheCodeIsAskedAbout()
{
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    auto anna = std::make_unique<HostSession>(QString::fromLatin1(kCode));
    anna->setName("Anna");
    prepare(*anna);
    anna->share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(anna->open(&engine));
    enterAndAgree();
    QVERIFY(shows(1));
    anna.reset();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->phase() == GuestSession::Searching, 15000);

    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    HostSession other(QString::fromLatin1(kCode));
    other.setName("Carol");
    prepare(other);
    other.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(other.open(&engine));
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Asking, 15000);
    const QString asked = part<QLabel>("sessionText")->text();
    QVERIFY2(asked.contains("another session than before, Carol's"), qPrintable(asked));
    QVERIFY(part<QWidget>("sessionPage")->isVisible());
    QTest::qWait(1000);
    QVERIFY(!guest()->source().hasVersion());
    QCOMPARE(root()->property("version").toInt(), 1);
    // And no sooner than somebody agrees
    press("sessionYes");
    QVERIFY(shows(2));
    other.close();
}

// What somebody at a window sends who points at this place
static QVariantMap pose(const QVector3D& end)
{
    QVariantMap out{{"window", 1}, {"leftSeen", 0}, {"rightSeen", 0}, {"beam", 3}, {"meets", 1},
                    {"endX", end.x()}, {"endY", end.y()}, {"endZ", end.z()}};
    for (const char* part : {"head", "left", "right"})
        for (const char* axis : {"X", "Y", "Z", "S", "I", "J", "K"})
            out.insert(QLatin1String(part) + QLatin1String(axis), axis[0] == 'S' ? 1 : 0);
    return out;
}

// A node that got into the network and proves nothing after that
void TestSession::theDoorAloneIsNotEnough()
{
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    HostSession host(QString::fromLatin1(kCode));
    prepare(host);
    host.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(host.open(&engine));
    auto* net = host.room()->property("net").value<QObject*>();
    QTRY_VERIFY(!net->property("networkId").toString().isEmpty() && net->property("connected").toBool());

    QQmlComponent component(&engine);
    component.setData(R"(import QtQuick
import Clayground.Network
Network {
    property int heard: 0
    signalingMode: Network.SignalingMode.Local
    appId: "org.clayground.session"
    iceServers: [{ urls: "" }]
    onNodeJoined: (node) => { if (node !== hostId) ++heard; }
    onMessageReceived: ++heard
    onStateReceived: ++heard
})", QUrl());
    std::unique_ptr<QObject> node(component.create());
    QVERIFY2(node, qPrintable(component.errorString()));
    prepare(*node, host);
    QMetaObject::invokeMethod(node.get(), "join", Q_ARG(QVariant, net->property("networkId")));
    QTRY_VERIFY_WITH_TIMEOUT(node->property("connected").toBool(), 15000);
    QElapsedTimer there;
    there.start();

    // Meanwhile somebody comes who does prove it, asks, and moves about
    enterAndAgree();
    QVERIFY(shows(1));
    // This host has no scene, so whoever it would show is counted
    const auto shapes = [&host] {
        return QQmlListReference(host.room()->property("people").value<QObject*>(), "children").size();
    };
    QTRY_COMPARE_WITH_TIMEOUT(shapes(), 1, 5000);
    QVERIFY(host.showsItself());
    if (there.elapsed() < HostSession::kProveMs)
        QVERIFY(node->property("connected").toBool());
    // It says a whole pose and that it points, and the host has some of its own
    const QVariantMap state = pose({1, 2, 3});
    QMetaObject::invokeMethod(net, "broadcastState", Q_ARG(QVariant, state), Q_ARG(QVariant, QVariant()));
    QMetaObject::invokeMethod(node.get(), "broadcastState", Q_ARG(QVariant, state), Q_ARG(QVariant, QVariant()));
    QTRY_VERIFY_WITH_TIMEOUT(!node->property("connected").toBool(), HostSession::kProveMs + 3000);
    qInfo() << "put out after about" << there.elapsed() << "ms";
    QCOMPARE(node->property("heard").toInt(), 0);
    // The two who belong there go on
    QCOMPARE(guest()->phase(), GuestSession::Inside);
    QCOMPARE(shapes(), 1);
    host.close();
}

void TestSession::anotherVersionIsSaid_data()
{
    QTest::addColumn<QString>("version");
    QTest::addColumn<int>("protocol");
    QTest::addColumn<QString>("said");
    QTest::newRow("another Clayground") << "2020.1" << Session::kProtocol << "Clayground 2020.1";
    // One of the two does not know the pointer (#746)
    QTest::newRow("an older one of the same") << Session::version() << 1 << "Anna's session is older";
    QTest::newRow("a newer one of the same") << Session::version() << Session::kProtocol + 1
                                             << "Anna's session is newer";
}

void TestSession::anotherVersionIsSaid()
{
    QFETCH(QString, version);
    QFETCH(int, protocol);
    QFETCH(QString, said);
    // A host in this process, so that its version can be another one
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    HostSession other(QString::fromLatin1(kCode));
    prepare(other);
    other.setName("Anna");
    other.share(m_dir->filePath("Sandbox.qml"));
    const_cast<SandboxShare&>(other.files()).setAbout(
        {{"protocol", protocol}, {"clayground", version}, {"host", "Anna"}, {"sandbox", "x"}});
    QVERIFY(other.open(&engine));
    join();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains(said)
                                 && guest()->notice().contains(Session::version()), 15000);
    QCOMPARE(guest()->phase(), GuestSession::Entering);
    QVERIFY(!root());
    other.close();
}

// Nobody shares anything (#870)
void TestSession::whoWaitsSeesItAndCanStop()
{
    join();
    const auto text = [this] { return part<QLabel>("sessionText")->text(); };
    const auto seen = [this](const char* name) { return part<QWidget>(name)->isVisible(); };
    QCOMPARE(part<QLabel>("sessionTitle")->text(), QStringLiteral("Looking for the session"));
    QTRY_VERIFY2_WITH_TIMEOUT(text().endsWith("\n2 of at most 30 seconds"), qPrintable(text()), 5000);
    QVERIFY(seen("sessionNo") && !seen("sessionYes") && !seen("sessionCode"));
    const auto* stop = part<QPushButton>("sessionNo");
    QCOMPARE(stop->text(), QStringLiteral("Stop"));
    const QRect at = stop->geometry();
    if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
        m_window->grab().save(qEnvironmentVariable("CLAY_SESSION_PICTURES") + "/waits.png");
    press("sessionNo");
    QCOMPARE(guest()->phase(), GuestSession::Entering);
    QVERIFY(!guest()->isOpen());
    QVERIFY(seen("sessionCode") && seen("sessionYes") && !seen("sessionNo") && !seen("sessionNotice"));
    QCOMPARE(part<QLineEdit>("sessionCode")->text(), typed());
    // One click too many begins nothing
    QTest::qWait(100);
    const QRect find = part<QPushButton>("sessionYes")->geometry();
    QVERIFY(find.right() < at.left() || find.left() > at.right());

    guest()->setTryMs(3000);
    press("sessionYes");
    QCOMPARE(guest()->phase(), GuestSession::Searching);
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Entering, 4000);
    const QString why = part<QLabel>("sessionNotice")->text();
    QVERIFY2(seen("sessionNotice") && why.endsWith(" Tried for 3 seconds.")
                 && why.startsWith(overInternet() ? "There is no session with these first six digits now."
                                                  : "No session was found on this Wi-Fi."), qPrintable(why));
    QCOMPARE(part<QLineEdit>("sessionCode")->text(), typed());
}

void TestSession::withoutTheSwitchNobodyIsFound()
{
    if (overInternet())
        QSKIP("of the Wi-Fi alone");
    host({});
    QVERIFY(hostSays("QML loaded successfully"));
    QVERIFY(!hostLog().contains("Session"));
#ifdef Q_OS_MACOS
    // No socket others could reach
    QProcess lsof;
    lsof.start("lsof", {"-nP", "-a", "-p", QString::number(m_host->processId())});
    QVERIFY(lsof.waitForFinished(20000));
    const QString open = QString::fromUtf8(lsof.readAllStandardOutput());
    QVERIFY(!open.isEmpty());
    QVERIFY2(!open.contains("UDP") && !open.contains("(LISTEN)"), qPrintable(open));
#endif
    join();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains("No session found"), 15000);
}

// With a port of its own, as every test here has: whoever shares a scene on the
// usual one was asked first and had to refuse (#787)
void TestSession::aGuestAsksOnItsOwnPortOnly()
{
    if (overInternet())
        QSKIP("of the Wi-Fi alone");
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    QQmlComponent component(&engine);
    component.setData("import Clayground.Network\nLanRooms {}", QUrl());
    const std::unique_ptr<QObject> rooms(component.create());
    QVERIFY2(rooms, qPrintable(component.errorString()));
    const int usual = rooms->property("port").toInt();
    const int own = qEnvironmentVariableIntValue("CLAY_SESSION_PORT");
    QVERIFY(usual > 0 && own > 0 && usual != own);

    // On this address alone and shared, so that a session somebody has open
    // on this computer goes on hearing the network
    QUdpSocket atUsual, atOwn;
    const auto shared = QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint;
    QVERIFY2(atUsual.bind(QHostAddress::LocalHost, quint16(usual), shared), qPrintable(atUsual.errorString()));
    QVERIFY2(atOwn.bind(QHostAddress::LocalHost, quint16(own), shared), qPrintable(atOwn.errorString()));
    // Whoever asked there for a session, by the port they ask from
    const auto hear = [](QUdpSocket& socket, QSet<int>& asked) {
        while (socket.hasPendingDatagrams()) {
            const QNetworkDatagram question = socket.receiveDatagram();
            const auto said = QJsonDocument::fromJson(question.data()).object();
            if (said["clay"].toString() == "rooms?" && said["app"].toString() == "org.clayground.session")
                asked.insert(question.senderPort());
        }
    };
    QSet<int> askedUsual, askedOwn;
    join();
    QVERIFY(QTest::qWaitFor([&] { hear(atOwn, askedOwn); return !askedOwn.isEmpty(); }, 5000));
    QTest::qWait(300);
    hear(atUsual, askedUsual);
    // Others on this computer may ask on the usual port, this guest may not
    QVERIFY2(!askedUsual.intersects(askedOwn), "the guest asked on the usual port as well");
}

// Somebody in a headset in the other process: seen here from the hand to the
// dot, at one place while they walk, and no longer once it is off
void TestSession::aBeamFromAHeadset()
{
    hostInHeadset();
    enterAndAgree();
    QVERIFY(shows(1));
    QTRY_COMPARE_WITH_TIMEOUT(guest()->peopleShown(), 1, 10000);
    QTest::qWait(300);
    QVERIFY(!seen().on);

    tell("laser.on = true");
    QTRY_VERIFY_WITH_TIMEOUT(seen().on, 5000);
    const QVector3D target(30, 100, -200);
    QTRY_VERIFY2_WITH_TIMEOUT(near(seen().end, target), qPrintable(QDebug::toString(seen().end)), 5000);
    QVERIFY(seen().meets);
    QTRY_VERIFY(near(seen().start, {20, 120, 70}));

    // Every picture for two seconds
    tell("walking = true");
    float astray = 0, from = 1e6f, to = -1e6f;
    QElapsedTimer since;
    since.start();
    while (since.elapsed() < 2000) {
        QTest::qWait(8);
        const Beam beam = seen();
        QVERIFY(beam.on);
        astray = qMax(astray, (beam.end - target).length());
        from = qMin(from, beam.start.x());
        to = qMax(to, beam.start.x());
    }
    QVERIFY2(to - from > 60, qPrintable(QString::number(to - from)));
    QVERIFY2(astray < 0.5f, qPrintable(QString::number(astray)));

    // The dot is swept over the wall, at 2 m/s at the most: it goes along and
    // does not jump
    tell("walking = false; sweeping = true");
    QTest::qWait(200);
    float widest = 0, step = 0;
    QVector3D before = seen().end;
    QElapsedTimer picture;
    picture.start();
    since.restart();
    while (since.elapsed() < 2000) {
        QTest::qWait(8);
        const QVector3D now = seen().end;
        widest = qMax(widest, (now - target).length());
        // What it moved more than such a hand does in this time
        step = qMax(step, (now - before).length() - 0.2f * picture.restart());
        before = now;
    }
    qInfo() << "swept over" << widest << "cm to a side, and jumped by" << step << "cm at the most";
    QVERIFY(widest > 70);
    QVERIFY(step < 20);
    tell("sweeping = false; target = Qt.vector3d(30, 100, -200); aim()");

    if (draws()) {
        // The person's blue where the dot is, left of the cube and well below the hand, also
        // in the scenes that come after a save
        tell("walking = false");
        tell("target = Qt.vector3d(-150, 60, -200)");
        tell("aim()");
        const auto blue = [this] {
            const QImage image = scene()->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
            if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
                image.save(qEnvironmentVariable("CLAY_SESSION_PICTURES")
                           + QStringLiteral("/beam-%1-%2.png").arg(root()->property("version").toInt())
                                 .arg(seen().on ? "on" : "off"));
            int count = 0;
            for (int y = image.height() / 4; y < image.height(); ++y)
                for (int x = 0; x < image.width() * 3 / 8; ++x) {
                    const QColor c = image.pixelColor(x, y);
                    count += qAbs(c.red() - 0x4a) < 12 && qAbs(c.green() - 0x90) < 12 && qAbs(c.blue() - 0xd9) < 12;
                }
            return count;
        };
        for (int version = 1; version <= 3; ++version) {
            if (version > 1) {
                write("Sandbox.qml", QString::fromLatin1(kRoom).arg(version));
                tell("share");
            }
            QVERIFY(shows(version));
            QTRY_VERIFY2_WITH_TIMEOUT(blue() > 50, "the beam is not in the picture", 5000);
        }
        tell("laser.on = false");
        QTRY_VERIFY(!seen().on);
        QTRY_COMPARE(blue(), 0);
        tell("laser.on = true");
        QTRY_VERIFY(seen().on);
    }

    // The one that notes are taken with is their own, whether they pointed
    // before or not
    tell("laser.on = false");
    QTRY_VERIFY(!seen().on);
    tell("notes.scene = 'test'; notes.on = true");
    tell("console.log('first notes:', notes.active, laser.shown)");
    QVERIFY(hostSays("first notes: true true"));
    QTest::qWait(500);
    QVERIFY(!seen().on);

    tell("notes.on = false; laser.on = true");
    QTRY_VERIFY(seen().on);
    tell("notes.on = true");
    tell("console.log('second notes:', notes.active, laser.on, laser.shown)");
    QVERIFY(hostSays("second notes: true true true"));
    QTRY_VERIFY(!seen().on);
    QTest::qWait(500);
    QVERIFY(!seen().on);
    // They point again once the notes are done
    tell("notes.on = false");
    QTRY_VERIFY(seen().on);
}

// Somebody at a window here, seen in the other process
void TestSession::aBeamFromAWindow()
{
    if (!draws())
        QSKIP("needs a GPU: without one a window does not know what the mouse is over");
    hostInHeadset();
    enterAndAgree();
    QVERIFY(shows(1));
    auto* button = part<QPushButton>("sessionPointer");
    QTRY_VERIFY(button->isVisible());
    const auto over = [this](double x, double y) {
        return QPoint(int(scene()->width() * x), int(scene()->height() * y));
    };
    // Not QTest's, which moves the computer's own mouse
    const auto move = [this](QPoint to, Qt::MouseButtons held = {}) {
        QMouseEvent event(QEvent::MouseMove, to, scene()->mapToGlobal(to), Qt::NoButton, held, {});
        QApplication::sendEvent(scene(), &event);
    };
    // More than once: the computer's own mouse may lie over this window, and
    // then says where it is each time a scene comes up
    const auto meets = [&](QPoint at, const QVector3D& place, Qt::MouseButtons held = {}) {
        return QTest::qWaitFor([&] {
            move(at, held);
            const Beam beam = headsetSees();
            return beam.on && beam.meets && near(beam.end, place, 2);
        }, 5000);
    };
    move(over(0.5, 0.5));
    QTest::qWait(300);
    QVERIFY(!headsetSees().on);

    QTest::mouseClick(button, Qt::LeftButton);
    QTRY_VERIFY_WITH_TIMEOUT(headsetSees().on, 5000);
    QVERIFY2(meets(over(0.5, 0.5), {0, 0, 50}), qPrintable(QDebug::toString(headsetSees().end)));
    // Beside the cube there is no dot
    move(over(0.95, 0.05));
    QTRY_VERIFY(headsetSees().on && !headsetSees().meets);
    QTRY_VERIFY2(headsetSees().end.z() < -300, qPrintable(QDebug::toString(headsetSees().end)));

    // The sandbox still has the mouse
    const int drags = root()->property("drags").toInt();
    QTest::mousePress(scene(), Qt::LeftButton, {}, over(0.4, 0.5));
    move(over(0.45, 0.5), Qt::LeftButton);
    QVERIFY(root()->property("drags").toInt() > drags);
    QVERIFY(meets(over(0.5, 0.5), {0, 0, 50}, Qt::LeftButton));
    QTest::mouseRelease(scene(), Qt::LeftButton, {}, over(0.5, 0.5));

    // It stays on in the scene of the next save, and meets what is there now
    write("Sandbox.qml", QString::fromLatin1(kRoom).arg(2).replace("source: \"#Cube\"", "z: 40; source: \"#Cube\""));
    tell("share");
    QVERIFY(shows(2));
    QVERIFY(button->isChecked());
    QTRY_VERIFY_WITH_TIMEOUT(headsetSees().on, 5000);
    QVERIFY2(meets(over(0.5, 0.5), {0, 0, 90}), qPrintable(QDebug::toString(headsetSees().end)));
    if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
        m_window->grab().save(qEnvironmentVariable("CLAY_SESSION_PICTURES") + "/own-beam.png");

    // Off and on again, and the mouse out of the scene
    QTest::mouseClick(button, Qt::LeftButton);
    QTRY_VERIFY(!headsetSees().on);
    QTest::mouseClick(button, Qt::LeftButton);
    QTRY_VERIFY(headsetSees().on);
    QEvent out(QEvent::Leave);
    QApplication::sendEvent(scene(), &out);
    QTRY_VERIFY(!headsetSees().on);
}

void TestSession::aBeamIsGoneWithTheConnection()
{
    holdNoPlaceForLong();
    hostInHeadset();
    enterAndAgree();
    QVERIFY(shows(1));
    tell("laser.on = true");
    QTRY_VERIFY_WITH_TIMEOUT(seen().on, 5000);
    auto* button = part<QPushButton>("sessionPointer");
    QTRY_VERIFY(button->isVisible());
    // The key and the button do the same
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    QTest::keyClick(m_window.get(), Qt::Key_P, Qt::ControlModifier);
    QVERIFY(guest()->pointing() && button->isChecked());
    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY(!guest()->pointing());
    QTest::keyClick(m_window.get(), Qt::Key_P, Qt::ControlModifier);
    QVERIFY(guest()->pointing());

    // Without a goodbye
    QElapsedTimer since;
    since.start();
    stopHost();
    QTRY_VERIFY_WITH_TIMEOUT(!seen().on, 3000);
    qInfo() << "the beam of somebody who is gone went after" << since.elapsed() << "ms";
    QTRY_VERIFY_WITH_TIMEOUT(guest()->phase() == GuestSession::Searching, 15000);
    QVERIFY(!guest()->pointing());
    QVERIFY(!button->isVisible());
    QTest::keyClick(m_window.get(), Qt::Key_P, Qt::ControlModifier);
    QVERIFY(!guest()->pointing());

    // And is off when it is back
    hostInHeadset();
    QTRY_VERIFY_WITH_TIMEOUT(button->isVisible(), 25000);
    QVERIFY(!button->isChecked());
    QTRY_COMPARE_WITH_TIMEOUT(guest()->peopleShown(), 1, 5000);
    QVERIFY(!seen().on);
}

void TestSession::twoWhoPointAreToldApart()
{
    hostInHeadset();
    enterAndAgree();
    QVERIFY(shows(1));
    tell("laser.on = true");
    QTRY_VERIFY_WITH_TIMEOUT(seen().on, 5000);

    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    const auto comes = [&](const char* folder) {
        auto one = std::make_unique<GuestSession>(m_dir->filePath(QLatin1String(folder)));
        auto* raw = one.get();
        connect(&raw->source(), &LiveSource::ready, raw, [raw](const QString& version) { raw->shown(version); });
        raw->enter(&engine, typed());
        if (QTest::qWaitFor([&] { return raw->phase() == GuestSession::Asking; }, 15000))
            raw->agree();
        if (!QTest::qWaitFor([&] { return raw->phase() == GuestSession::Inside; }, 15000))
            one.reset();
        return one;
    };
    // They have no scene here, so what they send is made up
    const QVector3D place(10, 20, 30);
    const auto says = [](const GuestSession& one, const QVariantMap& what) {
        QMetaObject::invokeMethod(one.room()->property("net").value<QObject*>(), "broadcastState",
                                  Q_ARG(QVariant, what), Q_ARG(QVariant, QVariant()));
    };
    const auto colors = [this] {
        QSet<QString> out;
        for (const Beam& beam : beamsOf(*guest()))
            if (beam.on)
                out << beam.color;
        return out.size();
    };
    auto carol = comes(".carol");
    QVERIFY(carol);
    QVERIFY(QTest::qWaitFor([&] { says(*carol, pose(place)); return colors() == 2; }, 5000));

    // What is no place is not drawn, and neither is the pose it came with
    const auto pointsThere = [&] {
        const auto all = beamsOf(*guest());
        return std::any_of(all.cbegin(), all.cend(),
                           [&](const Beam& beam) { return beam.on && near(beam.end, place); });
    };
    QVERIFY(QTest::qWaitFor([&] { says(*carol, pose(place)); return pointsThere(); }, 5000));
    const std::pair<const char*, QVariant> wrongs[] = {
        {"endX", 1e9}, {"endY", "up"}, {"endZ", QVariant()}, {"beam", 9}, {"beam", "length"}, {"meets", 7}};
    for (const auto& [key, value] : wrongs) {
        QVariantMap wrong = pose({500, 500, 500});
        wrong[QLatin1String(key)] = value;
        says(*carol, wrong);
        QTest::qWait(60);
        QVERIFY2(pointsThere(), key);
    }

    // Whoever comes after somebody left does not get the colour of one who
    // stayed
    auto dave = comes(".dave");
    QVERIFY(dave);
    QVERIFY(QTest::qWaitFor([&] { says(*carol, pose(place)); says(*dave, pose(place)); return colors() == 3; }, 5000));
    carol->leave();
    QTRY_COMPARE(guest()->peopleShown(), 2);
    auto erin = comes(".erin");
    QVERIFY(erin);
    QVERIFY(QTest::qWaitFor([&] { says(*dave, pose(place)); says(*erin, pose(place)); return colors() == 3; }, 5000));
    erin->leave();
    dave->leave();
}

// ---------------------------------------------------------------- notes (#747)

void TestSession::notesGoBothWays_data()
{
    QTest::addColumn<bool>("headset");
    QTest::newRow("the host at a window") << false;
    QTest::newRow("the host in a headset") << true;
}

void TestSession::notesGoBothWays()
{
    QFETCH(bool, headset);
    writeNotesFile(1);
    if (headset)
        hostInHeadset();
    else
        hostAtWindow();
    enterAndAgree();
    QVERIFY(shows(1));
    QTRY_VERIFY_WITH_TIMEOUT(said(notesHere()).startsWith("note 1 "), 5000);
    const QByteArray there = headset ? "notes." : "";
    const auto host = [&](const char* line) { tell((there + line).constData()); };
    // Both see the same, and how long that took
    const auto both = [&](const QString& expected) {
        QElapsedTimer since;
        since.start();
        const bool same = QTest::qWaitFor([&] {
            return said(notesHere()) == expected && notesHere() == notesThere();
        }, 5000);
        if (!same)
            qWarning().noquote() << "here" << notesHere() << "\nthere" << notesThere() << "\nand not" << expected;
        else if (since.elapsed() >= 1000)
            qWarning() << "it took" << since.elapsed() << "ms";
        else
            return true;
        return false;
    };
    // As the dojo and the app on the Quest do with the sandbox's name
    if (headset)
        tell("notes.scene = 'room'");
    host("remove(1)");
    QVERIFY(both({}));
    host("add(Qt.vector3d(10, 20.5, -30), 'too low', Qt.vector3d(0, 0, 1), 'crane')");
    QVERIFY(both("too low/Anna/"));
    QCOMPARE(QJsonDocument::fromJson(notesHere())[0][u"at"].toArray(), (QJsonArray{10, 20.5, -30}));
    here("add(Qt.vector3d(1, 2, 3), 'why?', Qt.vector3d(0, 1, 0), '')");
    QVERIFY(both("too low/Anna/|why?/Ben/"));
    here("change(ids()[0], 'fine now')");
    QVERIFY(both("fine now/Anna/Ben|why?/Ben/"));
    host("change(3, 'because')");
    QVERIFY(both("fine now/Anna/Ben|because/Ben/Anna"));

    // A save leaves them where they are
    write("Sandbox.qml", QString::fromLatin1(kRoom).arg(2));
    if (headset)
        tell("share");
    QVERIFY(shows(2));
    QVERIFY(both("fine now/Anna/Ben|because/Ben/Anna"));

    // What a text could do to a picture or a line
    here("add(Qt.vector3d(0, 0, 0), '<b>bold</b>\\n<img src=\"http://127.0.0.1:1/x\">\\u202egnp', Qt.vector3d(0, 1, 0), '')");
    QVERIFY(both("fine now/Anna/Ben|because/Ben/Anna|<b>bold</b> <img src=\"http://127.0.0.1:1/x\">gnp/Ben/"));
    host("remove(4)");
    QVERIFY(both("fine now/Anna/Ben|because/Ben/Anna"));

    // They are the host's: in its file, and nowhere here (cleanup() looks)
    QCOMPARE(notesInFile().size(), 2);
    QCOMPARE(notesInFile()[0][u"by"].toString(), QString("Anna"));
    here("removeAll()");
    QVERIFY(both({}));
    QCOMPARE(notesInFile().size(), 0);
    QCOMPARE(notesInFile(".before-delete-all").size(), 2);
    // Another time leaves another copy, and the first one is what it was
    here("add(Qt.vector3d(0, 0, 0), 'a third', Qt.vector3d(0, 1, 0), '')");
    QVERIFY(both("a third/Ben/"));
    host("removeAll()");
    QVERIFY(both({}));
    QCOMPARE(notesInFile(".before-delete-all").size(), 2);
    QCOMPARE(notesInFile(".before-delete-all2").size(), 1);
    if (!headset) {
        host("add(Qt.vector3d(0, 0, 0), 'one', Qt.vector3d(0, 1, 0), '')");
        QVERIFY(both("one/Anna/"));
        tell("line");
        QVERIFY(hostSays("and the note left in this scene"));
        QVERIFY(hostSays("kept in " + notesFile()));
    }
    // A guest who leaves has none
    press("sessionLeave");
    QVERIFY(!guest()->notes());
}

void TestSession::theLaterOfTwoChangesWins()
{
    writeNotesFile(3);
    hostAtWindow();
    enterAndAgree();
    QVERIFY(shows(1));
    QTRY_COMPARE_WITH_TIMEOUT(QJsonDocument::fromJson(notesHere()).array().size(), 3, 5000);
    for (int round = 0; round < 8; ++round) {
        tell(qPrintable(QStringLiteral("change(2, 'Anna %1')").arg(round)));
        here(qPrintable(QStringLiteral("change(2, 'Ben %1')").arg(round)));
        // One of the two everywhere, and in the file
        const QString either = QString::number(round);
        QTRY_VERIFY_WITH_TIMEOUT(notesHere() == notesThere() && said(notesHere()).contains(" " + either + "/"), 5000);
        QTest::qWait(50);
        QCOMPARE(notesHere(), notesThere());
        QCOMPARE(notesInFile()[1][u"text"].toString(), QJsonDocument::fromJson(notesHere())[1][u"text"].toString());
    }
    // One deletes what the other changes at the same time: it is gone, and the
    // text is still in the page
    here("on = Qt.binding(() => true); _open(2); _draftText = 'mine'");
    tell("remove(2)");
    here("_keep()");
    QTRY_VERIFY_WITH_TIMEOUT(!guest()->notes()->property("_waits").toBool() && notesHere() == notesThere()
                                 && QJsonDocument::fromJson(notesHere()).array().size() == 2, 5000);
}

void TestSession::whoComesLaterGetsTheNotes()
{
    holdNoPlaceForLong();
    writeNotesFile(NoteTalk::kMostNotes);
    hostAtWindow();
    enterAndAgree();
    QVERIFY(shows(1));
    // The longest this window was busy with one thing, as a picture that waits
    QElapsedTimer busy;
    qint64 longest = 0;
    QTimer often;
    connect(&often, &QTimer::timeout, this, [&] { longest = qMax(longest, busy.restart()); });
    const auto measured = [&](const char* what) {
        qInfo() << what << "with" << NoteTalk::kMostNotes << "notes held this window up for" << longest << "ms";
        const bool good = longest < 100;
        longest = 0;
        busy.restart();
        return good;
    };
    busy.start();
    often.start(0);
    const auto count = [](const QByteArray& notes) { return notes.count("\"id\""); };
    const auto counted = [&] { return guest()->notes()->property("count").toInt(); };
    QTRY_COMPARE_WITH_TIMEOUT(counted(), NoteTalk::kMostNotes, 5000);
    QTest::qWait(500);
    QVERIFY(measured("joining"));
    // One too many is said, and one less makes room
    here("add(Qt.vector3d(0, 0, 0), 'one more', Qt.vector3d(0, 1, 0), '')");
    QTRY_VERIFY(guest()->notes()->property("_refused").toString().contains("500"));
    here("remove(1)");
    QTRY_COMPARE(counted(), NoteTalk::kMostNotes - 1);
    here("add(Qt.vector3d(0, 0, 0), 'one more', Qt.vector3d(0, 1, 0), '')");
    QTRY_COMPARE(counted(), NoteTalk::kMostNotes);
    QTest::qWait(200);
    QVERIFY(measured("one more"));
    often.stop();
    write("Sandbox.qml", QString::fromLatin1(kRoom).arg(2));
    QVERIFY(shows(2));
    QCOMPARE(counted(), NoteTalk::kMostNotes);
    QTRY_COMPARE(count(notesThere()), NoteTalk::kMostNotes);
    QCOMPARE(notesHere(), notesThere());

    // The host's dojo starts again, and they are what they were
    const QByteArray before = notesHere();
    stopHost();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->phase() == GuestSession::Searching, 15000);
    QCOMPARE(notesHere(), before);
    m_hostLog.clear();
    hostAtWindow();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notesReady(), 25000);
    QCOMPARE(notesHere(), before);
}

void TestSession::aNoteThatIsWrittenOutlivesTheConnection()
{
    holdNoPlaceForLong();
    writeNotesFile(1);
    hostAtWindow();
    enterAndAgree();
    QVERIFY(shows(1));
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notesReady(), 5000);
    auto* button = part<QPushButton>("sessionNotes");
    QTRY_VERIFY(button->isVisible());
    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY(guest()->noting());
    here("_begin(Qt.vector3d(5, 6, 7), Qt.vector3d(0, 1, 0), 'crane')");
    auto* text = part<QPlainTextEdit>("noteText");
    QTRY_VERIFY(text->isVisible());
    QCOMPARE(part<QLabel>("noteAbout")->text(), QString("about crane"));
    QTest::keyClicks(text, "half a");

    // A save in between, also with the keyboard still in the field
    write("Sandbox.qml", QString::fromLatin1(kRoom).arg(2));
    QVERIFY(shows(2));
    QVERIFY(text->isVisible());
    QTest::keyClicks(text, " text");
    stopHost();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->phase() == GuestSession::Searching, 15000);
    QVERIFY(text->isVisible());
    QCOMPARE(text->toPlainText(), QString("half a text"));
    QVERIFY(!part<QPushButton>("noteKeep")->isEnabled());
    QVERIFY2(part<QLabel>("noteState")->text().contains("lost"), qPrintable(part<QLabel>("noteState")->text()));
    QTest::keyClick(text, Qt::Key_Return);
    QVERIFY(text->isVisible());

    m_hostLog.clear();
    hostAtWindow();
    QTRY_VERIFY_WITH_TIMEOUT(part<QPushButton>("noteKeep")->isEnabled(), 25000);
    QTest::keyClick(text, Qt::Key_Return);
    QTRY_VERIFY(!text->isVisible());
    QTRY_VERIFY(said(notesThere()).endsWith("half a text/Ben/"));
    QCOMPARE(QJsonDocument::fromJson(notesThere())[1][u"at"].toArray(), (QJsonArray{5, 6, 7}));
}

// A node that got into the network and proves nothing, and one that has proven
// it and whose person has not agreed yet
void TestSession::whoProvesNothingHasNoNotes()
{
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    HostSession host(QString::fromLatin1(kCode));
    prepare(host);
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".store").toUtf8());
    writeNotesFile(2);
    host.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(host.open(&engine));
    QCOMPARE(QJsonDocument::fromJson(notesOf(host.notes())).array().size(), 2);
    auto* net = host.room()->property("net").value<QObject*>();
    QTRY_VERIFY(!net->property("networkId").toString().isEmpty() && net->property("connected").toBool());
    int said = 0;
    connect(&host, &Session::say, this, [&](const QString&, const QVariantMap& message) { said += message.contains("note"); });

    QQmlComponent component(&engine);
    component.setData(R"(import QtQuick
import Clayground.Network
Network {
    property int heard: 0
    signalingMode: Network.SignalingMode.Local
    appId: "org.clayground.session"
    iceServers: [{ urls: "" }]
    onMessageReceived: ++heard
    function speak(scene) {
        sendTo(hostId, { note: "all" });
        sendTo(hostId, { note: "add", ref: 1, scene: scene, text: "from outside", position: [0, 0, 0],
                         normal: [0, 1, 0], object: "" });
        sendTo(hostId, { note: "none", ref: 2, scene: scene });
    }
})", QUrl());
    std::unique_ptr<QObject> node(component.create());
    QVERIFY2(node, qPrintable(component.errorString()));
    prepare(*node, host);
    QMetaObject::invokeMethod(node.get(), "join", Q_ARG(QVariant, net->property("networkId")));
    QTRY_VERIFY_WITH_TIMEOUT(node->property("connected").toBool(), 15000);
    QMetaObject::invokeMethod(node.get(), "speak", Q_ARG(QVariant, host.scene()));
    QTest::qWait(700);
    QCOMPARE(QJsonDocument::fromJson(notesOf(host.notes())).array().size(), 2);

    // Its notes change meanwhile, and that is told to nobody
    evaluate(host.notes(), "add(Qt.vector3d(0, 0, 0), 'inside', Qt.vector3d(0, 1, 0), '')");
    join();
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Asking, 15000);
    auto* net2 = guest()->room()->property("net").value<QObject*>();
    evaluate(net2, "sendTo(hostId, { note: 'all' })");
    evaluate(net2, "sendTo(hostId, { note: 'none', ref: 1, scene: '" + host.scene() + "' })");
    QTest::qWait(700);
    QCOMPARE(QJsonDocument::fromJson(notesOf(host.notes())).array().size(), 3);
    QCOMPARE(QJsonDocument::fromJson(notesHere()).array().size(), 0);
    QCOMPARE(node->property("heard").toInt(), 0);
    QCOMPARE(said, 0);
    press("sessionYes");
    QTRY_COMPARE_WITH_TIMEOUT(QJsonDocument::fromJson(notesHere()).array().size(), 3, 15000);
    QCOMPARE(node->property("heard").toInt(), 0);
    host.close();
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".guest").toUtf8());
}

// The host goes from a sandbox that is shared to one that is not, and back
void TestSession::theNotesAreThoseOfTheSharedSandbox()
{
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".store").toUtf8());
    writeNotesFile(1);
    // In no git checkout, so it stays at the host
    QTemporaryDir other;
    const QString entry = other.filePath("Sandbox.qml");
    QFile sandbox(entry);
    QVERIFY(sandbox.open(QIODevice::WriteOnly));
    sandbox.write(QString::fromLatin1(kSandbox).arg(9).toUtf8());
    sandbox.close();
    const QString path = m_dir->filePath(".store/notes/" + ClayScene::sandboxName(entry) + ".json");
    const QByteArray stored = R"({"format": 1, "scene": "x", "notes": [{"id": 1, "text": "of the other", "position": [1, 2, 3]}]})";
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(stored);
    file.close();

    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    HostSession host(QString::fromLatin1(kCode));
    prepare(host);
    host.setName("Anna");
    host.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(host.open(&engine));
    const QString shared = host.scene();
    enterAndAgree();
    QVERIFY(shows(1));
    QTRY_VERIFY_WITH_TIMEOUT(said(notesHere()).startsWith("note 1 "), 5000);
    const QByteArray before = notesHere();
    int told = 0;
    connect(&host, &Session::say, this, [&](const QString&, const QVariantMap& message) {
        told += message.contains("note") && message.value("note") != "done";
    });

    host.share(entry);
    QVERIFY(host.line().contains("Not shared"));
    // The host has them, and can still leave one
    QCOMPARE(said(notesOf(host.notes())), QString("of the other//"));
    auto* net = guest()->room()->property("net").value<QObject*>();
    const auto speak = [&](const QString& message) { evaluate(net, "sendTo(hostId, " + message + ")"); };
    speak("{ note: 'all' }");
    for (const QString& scene : {host.scene(), shared}) {
        speak("{ note: 'none', ref: 1, scene: '" + scene + "' }");
        speak("{ note: 'change', ref: 2, id: 1, text: 'x', scene: '" + scene + "' }");
        speak("{ note: 'add', ref: 3, text: 'x', position: [0, 0, 0], normal: [0, 1, 0], object: '', scene: '" + scene + "' }");
    }
    QTest::qWait(700);
    QCOMPARE(told, 0);
    QCOMPARE(notesHere(), before);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), stored);
    file.close();
    evaluate(host.notes(), "add(Qt.vector3d(0, 0, 0), 'one more', Qt.vector3d(0, 1, 0), '')");
    QCOMPARE(said(notesOf(host.notes())), QString("of the other//|one more/Anna/"));
    QTest::qWait(300);
    QCOMPARE(told, 0);
    QCOMPARE(notesHere(), before);

    // The same sandbox can be shared once it is in one
    QCOMPARE(QProcess::execute("git", {"init", "-q", other.path()}), 0);
    host.share(entry);
    QTRY_COMPARE_WITH_TIMEOUT(said(notesHere()), QString("of the other//|one more/Anna/"), 5000);
    host.share(m_dir->filePath("Sandbox.qml"));
    QTRY_COMPARE_WITH_TIMEOUT(notesHere(), before, 5000);
    host.close();
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".guest").toUtf8());
}

// One list or one at a time, a guest has as many as a host may keep
void TestSession::aSceneHasNoMoreNotesThanItMay()
{
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".store").toUtf8());
    writeNotesFile(1);
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    HostSession host(QString::fromLatin1(kCode));
    prepare(host);
    host.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(host.open(&engine));
    QString node;
    connect(&host, &Session::say, this, [&](const QString& to, const QVariantMap&) { node = to; });
    enterAndAgree();
    QVERIFY(shows(1));
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notesReady(), 5000);
    const auto count = [&] { return guest()->notes()->property("count").toInt(); };
    QCOMPARE(count(), 1);
    const auto set = [&](int id, const QString& text) {
        emit host.say(node, {{"note", "set"}, {"one", QVariantMap{{"id", id}, {"text", text},
                                                                  {"position", QVariantList{id, 0, 0}}}}});
    };
    for (int id = 2; id <= NoteTalk::kMostNotes + 40; ++id)
        set(id, "one more");
    // One that is there can still be another
    set(1, "the last word");
    QTRY_VERIFY_WITH_TIMEOUT(said(notesHere()).startsWith("the last word/"), 10000);
    QCOMPARE(count(), NoteTalk::kMostNotes);
    // And one less makes room
    emit host.say(node, {{"note", "gone"}, {"id", 2}, {"by", "Anna"}});
    set(9999, "in its place");
    QTRY_VERIFY(said(notesHere()).endsWith("in its place//"));
    QCOMPARE(count(), NoteTalk::kMostNotes);
    host.close();
    qputenv("CLAY_STORAGE_DIR", m_dir->filePath(".guest").toUtf8());
}

void TestSession::aNoteByMouseAndKeyboard()
{
    if (!draws())
        QSKIP("needs a GPU: without one a window does not know what the mouse is over");
    hostInHeadset();
    enterAndAgree();
    QVERIFY(shows(1));
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notesReady(), 5000);
    const auto picture = [this](const char* name) {
        QTest::qWait(150);
        if (qEnvironmentVariableIsSet("CLAY_SESSION_PICTURES"))
            m_window->grab().save(qEnvironmentVariable("CLAY_SESSION_PICTURES") + '/' + QLatin1String(name) + ".png");
    };
    const auto send = [this](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent event(type, at, scene()->mapToGlobal(at), button, held, {});
        QApplication::sendEvent(scene(), &event);
    };
    const auto click = [&](QPointF at) {
        send(QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
        send(QEvent::MouseMove, at + QPointF(1, 1), Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, at + QPointF(1, 1), Qt::LeftButton, {});
    };
    const auto clicks = [this] { return root()->property("clicks").toInt(); };
    const auto over = [this](double x, double y) { return QPointF(scene()->width() * x, scene()->height() * y); };
    auto* text = part<QPlainTextEdit>("noteText");

    // Without the mode a click is the sandbox's
    click(over(0.5, 0.5));
    QCOMPARE(clicks(), 1);
    QVERIFY(!text->isVisible());

    QTest::mouseClick(part<QPushButton>("sessionNotes"), Qt::LeftButton);
    // Not QTRY_VERIFY, which clicks once more when it has worked
    QVERIFY(QTest::qWaitFor([&] { click(over(0.5, 0.5)); return text->isVisible(); }, 5000));
    // The second half of a double click is for the note as well
    const int before = clicks();
    send(QEvent::MouseButtonDblClick, over(0.5, 0.5), Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, over(0.5, 0.5), Qt::LeftButton, {});
    QCOMPARE(clicks(), before);
    // And the next click is the sandbox's again while the page is open
    click(over(0.2, 0.8));
    QCOMPARE(clicks(), before + 1);
    text->setFocus();
    QTest::keyClicks(text, "Too low");
    picture("note-new");
    QTest::keyClick(text, Qt::Key_Return);
    QTRY_COMPARE_WITH_TIMEOUT(said(notesThere()), QString("Too low/Ben/"), 1000);
    QVERIFY(!text->isVisible());
    const auto at = QJsonDocument::fromJson(notesThere())[0][u"at"].toArray();
    QVERIFY2(near({float(at[0].toDouble()), float(at[1].toDouble()), float(at[2].toDouble())}, {0, 0, 50}, 2),
             qPrintable(notesThere()));

    tell("notes.scene = 'room'");
    // Somebody else's, seen here: the mark and its text are in the picture, also
    // in the window of the next save
    tell("notes.add(Qt.vector3d(-90, 40, 0), 'here', Qt.vector3d(0, 1, 0), '')");
    QTRY_COMPARE_WITH_TIMEOUT(said(notesHere()), QString("Too low/Ben/|here/Anna/"), 1000);
    const auto amber = [this] {
        const QImage image = scene()->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
        int count = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width() * 2 / 5; ++x) {
                const QColor c = image.pixelColor(x, y);
                count += c.red() > 90 && c.blue() < 30 && c.red() > c.green() * 1.3;
            }
        return count;
    };
    QTRY_VERIFY(amber() > 30);
    picture("note-two");
    write("Sandbox.qml", QString::fromLatin1(kRoom).arg(2));
    tell("share");
    QVERIFY(shows(2));
    QTRY_VERIFY2(amber() > 30, qPrintable(QString::number(amber())));
    picture("note-after-save");

    // A drag, and a click beside everything, are the sandbox's with their press
    QCOMPARE(clicks(), 0);
    send(QEvent::MouseButtonPress, over(0.5, 0.5), Qt::LeftButton, Qt::LeftButton);
    QCOMPARE(clicks(), 0);
    send(QEvent::MouseMove, over(0.6, 0.5), Qt::NoButton, Qt::LeftButton);
    QCOMPARE(clicks(), 1);
    QVERIFY(root()->property("drags").toInt() > 0);
    send(QEvent::MouseButtonRelease, over(0.6, 0.5), Qt::LeftButton, {});
    QVERIFY(!text->isVisible());
    click(over(0.95, 0.05));
    QCOMPARE(clicks(), 2);
    QVERIFY(!text->isVisible());

    // The mark of the first one, which stands off the front of the cube
    const auto open = [&] { return QTest::qWaitFor([&] { click(over(0.5, 0.5)); return text->isVisible(); }, 3000); };
    QVERIFY(open());
    QCOMPARE(text->toPlainText(), QString("Too low"));
    QCOMPARE(part<QLabel>("noteAbout")->text(), QString("Ben"));
    QTest::keyClicks(text, ", by a hand");
    picture("note-change");
    QTest::mouseClick(part<QPushButton>("noteKeep"), Qt::LeftButton);
    QTRY_COMPARE_WITH_TIMEOUT(said(notesThere()), QString("Too low, by a hand/Ben/Ben|here/Anna/"), 1000);
    // What was typed and given up is nowhere
    QVERIFY(open());
    QTest::keyClicks(text, "x");
    QTest::keyClick(text, Qt::Key_Escape);
    QVERIFY(!text->isVisible());
    QVERIFY(open());
    QCOMPARE(text->toPlainText(), QString("Too low, by a hand"));
    QTest::mouseClick(part<QPushButton>("noteRemove"), Qt::LeftButton);
    QTRY_COMPARE_WITH_TIMEOUT(said(notesThere()), QString("here/Anna/"), 1000);

    // All of them, after a question
    QVERIFY(open());
    QTest::mouseClick(part<QPushButton>("noteAskAll"), Qt::LeftButton);
    QVERIFY(part<QLabel>("noteQuestion")->isVisible() && part<QLabel>("noteQuestion")->text().contains("for everybody"));
    QVERIFY(!text->isVisible());
    picture("note-all");
    QTest::mouseClick(part<QPushButton>("noteKeepAll"), Qt::LeftButton);
    QVERIFY(text->isVisible());
    QTest::mouseClick(part<QPushButton>("noteAskAll"), Qt::LeftButton);
    QTest::mouseClick(part<QPushButton>("noteRemoveAll"), Qt::LeftButton);
    QTRY_COMPARE_WITH_TIMEOUT(notesThere(), QByteArray("[]"), 1000);
    QVERIFY(!text->isVisible());
    QCOMPARE(clicks(), 2);
}

int main(int argc, char** argv)
{
    // Under a rebase or a hook git names its own repository to all that runs, and
    // the "git init" here would write into that one (#799)
    for (const char* name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"})
        qunsetenv(name);
    if (argc == 3 && qstrcmp(argv[1], "--window") == 0)
        return window(argc, argv);
    if (argc == 3 && qstrcmp(argv[1], "--headset") == 0)
        return headset(argc, argv);
    QApplication app(argc, argv);
    TestSession test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_session.moc"
