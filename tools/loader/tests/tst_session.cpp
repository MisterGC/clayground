// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A session of two processes on this computer (#743): the host is a real
// loader with --share, the guest is the loader's own window in this process,
// whose buttons are pressed here. They find each other with LanRooms on a port
// of this test's own and talk through a real connection.

#include "clayinspector.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"
#include "mainwindow.h"
#include "sessionmode.h"

#include <clayscenequery.h>
#include <session.h>
#include <sessioncode.h>

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonValue>
#include <QLabel>
#include <QLineEdit>
#include <QLockFile>
#include <QProcess>
#include <QPushButton>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlListReference>
#include <QQuickItem>
#include <QQuickWidget>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <QVector3D>
#include <memory>

namespace {
const char* kCode = "482913706155";
const char* kSecret = "00112233445566778899aabbccddeeff";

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
} // namespace

class TestSession : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void aFriendSeesEverySave();
    void aSaveWithAnErrorReachesNobody();
    void nothingRunsBeforeTheAnswer();
    void aWrongCodeOpensNothing();
    void whoCannotProveTheCodeIsNoHost();
    void eachSeesWhereTheOtherIs();
    void theOtherIsDrawn();
    void aWholeBuilding();
    void everybodyStaysWhereTheyStand();
    void whoLeavesKeepsNothing();
    void whatAKilledGuestLeftGoes();
    void theHostEndsIt();
    void theHostComesBack();
    void anotherHostWithTheCodeIsAskedAbout();
    void theDoorAloneIsNotEnough();
    void anotherVersionIsSaid();
    void withoutTheSwitchNobodyIsFound();

private:
    void write(const QString& name, const QString& text);
    void host(const QStringList& more = {"--share", "--as", "Anna"});
    void stopHost();
    void join(const QString& code = QString::fromLatin1(kCode));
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
    qputenv("CLAY_SESSION_PORT", QByteArray::number(20000 + QRandomGenerator::global()->bounded(20000)));
    QCOMPARE(QProcess::execute("git", {"init", "-q", m_dir->path()}), 0);
    write("Part.qml", QString::fromLatin1(kPart).arg("one"));
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(1));
    m_hostLog.clear();
}

void TestSession::cleanup()
{
    if (QTest::currentTestFailed())
        qWarning().noquote() << "host:\n" + hostLog().right(4000);
    m_window.reset();
    m_loader.reset();
    stopHost();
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
    environment.insert("CLAY_SESSION_CODE", kCode);
    environment.insert("CLAY_SESSION_SECRET", kSecret);
    environment.insert("CLAY_STORAGE_DIR", m_dir->filePath(".store"));
    m_host->setProcessEnvironment(environment);
    m_host->start(LOADER_BIN, QStringList{"--sbx", m_dir->filePath("Sandbox.qml")} + more);
    QVERIFY(m_host->waitForStarted());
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
    QVERIFY2(line.startsWith("Anna's session: "), qPrintable(line));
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
    part<QLineEdit>("sessionCode")->setText(kCode);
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
    join("482913706156");
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains("another code"), 15000);
    QVERIFY(guest()->hostName().isEmpty());
    QVERIFY(!root());
    QVERIFY(!hostLog().contains("Ben"));

    // Not even a try with too few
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
        return SessionCode::door(SessionCode::key(QString::fromLatin1(kCode), tag()));
    }
};

void TestSession::whoCannotProveTheCodeIsNoHost()
{
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    Pretender other;
    other.setName("Anna");
    other.share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(other.open(&engine));
    join();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains("could not prove"), 15000);
    // Not even whose session it says to be is shown
    QVERIFY(guest()->hostName().isEmpty());
    QCOMPARE(guest()->phase(), GuestSession::Searching);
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
    // Orange is the host's head, seen from behind it and over the gray cube
    const auto orange = [this] {
        auto* widget = container()->findChild<QQuickWidget*>();
        const QImage image = widget ? widget->grabFramebuffer().convertToFormat(QImage::Format_RGB32) : QImage();
        int count = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x) {
                const QColor c = image.pixelColor(x, y);
                count += c.red() > 60 && c.red() - c.blue() > 40 && c.red() > c.green() && c.green() > c.blue();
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
            QCOMPARE(orange(), 0);
            root()->property("camera").value<QObject*>()->setProperty("position", QVector3D(0, 20, 420));
        }
        QTRY_VERIFY2_WITH_TIMEOUT(orange() > 1000, "the other one is not in the picture", 5000);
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
    part<QLineEdit>("sessionCode")->setText(kCode);
    press("sessionYes");
    QTRY_COMPARE_WITH_TIMEOUT(guest()->phase(), GuestSession::Asking, 15000);
}

void TestSession::whatAKilledGuestLeftGoes()
{
    QTemporaryDir left(QDir::temp().filePath("clayground-session-XXXXXX"));
    left.setAutoRemove(false);
    // The lock of a process that is gone
    QProcess gone;
    gone.start("true", QStringList());
    const qint64 id = gone.processId();
    QVERIFY(gone.waitForFinished());
    QFile lock(left.filePath(".lock"));
    QVERIFY(lock.open(QIODevice::WriteOnly));
    lock.write(QByteArray::number(id) + "\ntrue\n" + QSysInfo::machineHostName().toUtf8() + "\n\n\n");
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
    qputenv("CLAY_SESSION_CODE", kCode);
    m_loader = std::make_unique<ClayLiveLoader>();
    m_loader->addSandboxes({m_dir->filePath("Sandbox.qml")});
    m_loader->setSbxIndex(0);
    m_loader->setShares(true);
    m_window = std::make_unique<MainWindow>(m_loader.get());
    m_window->show();
    qunsetenv("CLAY_SESSION_CODE");
    const auto line = [this] { return part<QLabel>("sessionLine")->text(); };
    QTRY_VERIFY2_WITH_TIMEOUT(line().contains("code 482 913 706 155") && line().contains(m_dir->path())
                                  && line().contains("2 files"), qPrintable(line()), 10000);

    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    GuestSession ben(m_dir->filePath(".came"));
    ben.setName("Ben");
    connect(&ben.source(), &LiveSource::ready, &ben, [&](const QString& folder) { ben.shown(folder); });
    QVERIFY(ben.enter(&engine, kCode));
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
    // As the dojo does with its loader after a rebuild
    stopHost();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains("lost"), 15000);
    QCOMPARE(root()->property("version").toInt(), 1);
    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    host();
    QVERIFY(shows(2, 25000));
    QCOMPARE(guest()->notice(), QString());
}

// The code is known to everybody in a session, so it does not say whose
// session it is
void TestSession::anotherHostWithTheCodeIsAskedAbout()
{
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    auto anna = std::make_unique<HostSession>(QString::fromLatin1(kCode));
    anna->setName("Anna");
    anna->share(m_dir->filePath("Sandbox.qml"));
    QVERIFY(anna->open(&engine));
    enterAndAgree();
    QVERIFY(shows(1));
    anna.reset();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->phase() == GuestSession::Searching, 15000);

    write("Sandbox.qml", QString::fromLatin1(kSandbox).arg(2));
    HostSession other(QString::fromLatin1(kCode));
    other.setName("Carol");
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

// A node that got into the network and proves nothing after that
void TestSession::theDoorAloneIsNotEnough()
{
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    HostSession host(QString::fromLatin1(kCode));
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
    node->setProperty("password", host.door());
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
    QVariantMap state{{"headX", 1}};
    QMetaObject::invokeMethod(node.get(), "broadcastState", Q_ARG(QVariant, state), Q_ARG(QVariant, QVariant()));
    QTRY_VERIFY_WITH_TIMEOUT(!node->property("connected").toBool(), HostSession::kProveMs + 3000);
    qInfo() << "put out after about" << there.elapsed() << "ms";
    QCOMPARE(node->property("heard").toInt(), 0);
    // The two who belong there go on
    QCOMPARE(guest()->phase(), GuestSession::Inside);
    QCOMPARE(shapes(), 1);
    host.close();
}

void TestSession::anotherVersionIsSaid()
{
    // A host in this process, so that its version can be another one
    QQmlEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    HostSession other(QString::fromLatin1(kCode));
    other.setName("Anna");
    other.share(m_dir->filePath("Sandbox.qml"));
    const_cast<SandboxShare&>(other.files()).setAbout(
        {{"protocol", Session::kProtocol}, {"clayground", "2020.1"}, {"host", "Anna"}, {"sandbox", "x"}});
    QVERIFY(other.open(&engine));
    join();
    QTRY_VERIFY_WITH_TIMEOUT(guest()->notice().contains("Clayground 2020.1")
                                 && guest()->notice().contains(Session::version()), 15000);
    QCOMPARE(guest()->phase(), GuestSession::Entering);
    QVERIFY(!root());
    other.close();
}

void TestSession::withoutTheSwitchNobodyIsFound()
{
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

QTEST_MAIN(TestSession)
#include "tst_session.moc"
