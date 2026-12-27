// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The picture on XrScene's still screen (#706), measured in a rendered frame
// without a headset: StillScreen.qml in a window whose main view draws the way
// the headset's does. The screen has to show what the stand-in sees, the right
// way up and in the colours of the scene, without the viewer's hands, and in
// front of the cover that dims the room and of a wall nearer than itself. And
// the laser pointer's beam and dot, in the room and over the screen (#734).
//
// Run twice, with the platform's own graphics API and with OpenGL: a Quest app
// uses OpenGL, where a view's picture is stored the other way up. The test
// imports the plugins' QML by directory, so it needs no compiled plugin.

#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QLibraryInfo>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTest>
#include <QVector3D>
#include <QVersionNumber>
#include <QtMath>

namespace {

// The viewer looks along -Z over a grey nothing. The stand-in is put far to
// the side by the test, in front of a wall that is red above eye height and
// blue below it.
const char *kScene = R"(
import QtQuick
import QtQuick3D
import "%1"
import "%2"

Item {
    id: root
    property bool ready: false
    property bool dimmed: false
    property bool nearWall: false
    property bool plainMaterial: false
    property real fade: 0
    // The laser pointer: where its dot is, and what it is drawn over
    property bool pointing: false
    property vector3d spot: Qt.vector3d(0, 0, 0)
    property string over: ""
    readonly property bool possible: still.possible
    readonly property bool shown: still.shown
    function walk() {
        walker.walking = true;
        still.standIn.position = Qt.vector3d(5000, -head.y, 0);
    }
    function stop() { walker.walking = false; }

    // What StillScreen asks of a Locomotion3D
    QtObject {
        id: walker
        property bool walking: false
        function groundPosition() {
            const p = still.shown ? still.standIn.position : room.position;
            return Qt.vector3d(p.x, p.y, p.z);
        }
    }

    component Plain: Model {
        property alias color: paint.baseColor
        source: "#Rectangle"
        materials: PrincipledMaterial { id: paint; lighting: PrincipledMaterial.NoLighting }
    }

    Node {
        id: scene
        Node {
            id: room
            y: -160
            PerspectiveCamera {
                id: head
                y: 160
                clipNear: 5; clipFar: 10000
                ComfortVignette3D { running: false; strength: "off"; fade: root.dimmed ? 0.6 : 0 }
            }
            // Held in the hand: beside the screen for the viewer, right in
            // front of the stand-in on the picture if it were not hidden
            Plain { x: 5000; y: 160; z: -50; scale: Qt.vector3d(20, 20, 1); color: "white" }
        }
        Plain { position: Qt.vector3d(5000, 500, -300); scale: Qt.vector3d(20, 10, 1); color: "#c04020" }
        Plain { position: Qt.vector3d(5000, -500, -300); scale: Qt.vector3d(20, 10, 1); color: "#2040c0" }
        // The same red, beside the screen
        Plain { position: Qt.vector3d(-45, 0, -100); scale: Qt.vector3d(0.2, 0.2, 1); color: "#c04020" }
        Plain { visible: root.nearWall; z: -20; scale: Qt.vector3d(4, 4, 1); color: "#00ff00" }

        Node {
            id: hand
            position: Qt.vector3d(20, -30, -30)
            readonly property vector3d way: root.spot.minus(position)
            rotation: Quaternion.lookAt(Qt.vector3d(0, 0, 0), way)
        }
        HandRay {
            id: ray
            from: hand
            on: root.pointing
            laser: true
            eye: head
            reach: hand.way.length()
            meets: true
            over: root.over
            fade: root.fade
        }

        StillScreen {
            id: still
            scene: scene
            room: room
            head: head
            walker: walker
            viewerNodes: [room, still, ray]
            canvas: root.ready ? root : null
            environment: main.environment
            wanted: true
            width: 60
            distance: 100
            fade: root.fade
        }
        // The picture as Qt's own material shows it, below the screen
        Model {
            source: "#Rectangle"
            visible: root.plainMaterial
            position: Qt.vector3d(30, -40, -100)
            scale: Qt.vector3d(0.3, 0.3, 1)
            layers: 1 << 23
            materials: PrincipledMaterial {
                lighting: PrincipledMaterial.NoLighting
                baseColorMap: Texture { sourceItem: root.plainMaterial ? still._picture.item : null }
            }
        }
    }

    View3D {
        id: main
        anchors.fill: parent
        renderMode: View3D.Underlay
        importScene: scene
        camera: head
        environment: SceneEnvironment { clearColor: "#808080"; backgroundMode: SceneEnvironment.Color }
    }
}
)";

} // namespace

class TestStillScreen : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void showsWhatTheStandInSees();
    void staysBrightInADimmedRoom();
    void aNearWallDoesNotCoverIt();
    void fadesWithATeleport();
    void hasTheFrameOfAMonitor();
    void theLaserIsSeenAcrossAHall();
    void theLaserIsOverTheScreen();
    void theLaserIsBrightInTheDimmedRoom();
    void theLaserEndsBehindTheScreen();
    void goesWithTheWalk();

private:
    void pointAt(double x, double y, double z, const QString &over);
    // The dot is there, in its colour and with its rim
    static bool dotAt(const QImage &image, double x, double y, double z);
    QImage grab(const QString &name);
    // The colour at (x, y), in units of the scene at \a depth ahead
    static QColor at(const QImage &image, double x, double y, double depth = 100.0);
    void redAboveBlueBelow(const QImage &image);

    QTemporaryDir m_dir;
    QQuickView *m_view = nullptr;
};

void TestStillScreen::initTestCase()
{
    // Without a GPU surface a View3D draws nothing
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("the screen can only be checked in a real render - this platform plugin has no "
              "GPU surface and draws View3D content blank");
    if (QLibraryInfo::version() < QVersionNumber(6, 11))
        QSKIP("the screen needs Node.layers, which Qt has from 6.11 on");
    QVERIFY(m_dir.isValid());
    QFile file(m_dir.filePath(QStringLiteral("scene.qml")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QString::fromLatin1(kScene)
                   .arg(QUrl::fromLocalFile(QStringLiteral(XR_QML_DIR)).toString(),
                        QUrl::fromLocalFile(QStringLiteral(CANVAS3D_QML_DIR)).toString())
                   .toUtf8());
}

void TestStillScreen::init()
{
    m_view = new QQuickView;
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(400, 400);
    m_view->setSource(QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("scene.qml"))));
    QStringList messages;
    for (const QQmlError &error : m_view->errors())
        messages << error.toString();
    QVERIFY2(m_view->status() == QQuickView::Ready, qPrintable(messages.join('\n')));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view));
    grab(QStringLiteral("before"));     // the main view has drawn
    QObject *root = m_view->rootObject();
    QVERIFY(root->property("possible").toBool());
    root->setProperty("ready", true);
    QMetaObject::invokeMethod(root, "walk");
    QVERIFY(root->property("shown").toBool());
}

void TestStillScreen::cleanup()
{
    delete m_view;
    m_view = nullptr;
}

QImage TestStillScreen::grab(const QString &name)
{
    // Shaders are built on the first frames that need them
    QImage image;
    for (int frame = 0; frame < 3; ++frame) {
        QTest::qWait(30);
        image = m_view->grabWindow();
    }
    const QByteArray dumpDir = qgetenv("CLAY_TEST_IMAGE_DIR");
    if (!dumpDir.isEmpty())
        image.save(QString::fromLocal8Bit(dumpDir) + QStringLiteral("/stillscreen_") + name
                   + QLatin1Char('_') + QString::fromLatin1(qgetenv("QSG_RHI_BACKEND"))
                   + QStringLiteral(".png"));
    return image.convertToFormat(QImage::Format_RGB32);
}

QColor TestStillScreen::at(const QImage &image, double x, double y, double depth)
{
    const double focal = image.height() / 2.0 / std::tan(qDegreesToRadians(30.0));
    return QColor(image.pixel(int(image.width() / 2.0 + x / depth * focal),
                              int(image.height() / 2.0 - y / depth * focal)));
}

void TestStillScreen::redAboveBlueBelow(const QImage &image)
{
    const QColor above = at(image, 0, 8), below = at(image, 0, -8);
    const QString seen = QStringLiteral("above %1, below %2").arg(above.name(), below.name());
    QVERIFY2(above.red() > above.blue() + 60 && above.red() > above.green() + 60, qPrintable(seen));
    QVERIFY2(below.blue() > below.red() + 60 && below.blue() > below.green() + 60, qPrintable(seen));
}

void TestStillScreen::showsWhatTheStandInSees()
{
    const QImage image = grab(QStringLiteral("plain"));
    redAboveBlueBelow(image);
    if (QTest::currentTestFailed())
        return;
    // As the same red looks in the room
    const QColor screen = at(image, 0, 8), room = at(image, -45, 0);
    QVERIFY2(qAbs(screen.red() - room.red()) <= 3 && qAbs(screen.green() - room.green()) <= 3
                 && qAbs(screen.blue() - room.blue()) <= 3,
             qPrintable(QStringLiteral("on the screen %1, in the room %2")
                            .arg(screen.name(), room.name())));
    // 60 wide and 16 to 9 high, so it ends 30 to the side and 16.9 up
    QCOMPARE(at(image, 0, 19), QColor(at(image, 0, 25)));
    QVERIFY(at(image, 0, 15) != at(image, 0, 19));
    QVERIFY(at(image, 28, 5) != at(image, 32, 5));

    // Why the screen has a shader of its own: on OpenGL, Qt's material shows
    // a view's picture upside down. If this fails, Qt has mended it.
    m_view->rootObject()->setProperty("plainMaterial", true);
    const QImage plain = grab(QStringLiteral("qt_material"));
    const QColor above = at(plain, 30, -32), below = at(plain, 30, -48);
    const bool upright = above.red() > above.blue();
    QVERIFY2(upright != (below.red() > below.blue()),
             qPrintable(above.name() + QStringLiteral(" over ") + below.name()));
    QCOMPARE(upright, qgetenv("QSG_RHI_BACKEND") != "opengl");
}

void TestStillScreen::staysBrightInADimmedRoom()
{
    const QColor before = at(grab(QStringLiteral("bright_room")), 0, 8);
    m_view->rootObject()->setProperty("dimmed", true);
    const QImage image = grab(QStringLiteral("dimmed"));
    QCOMPARE(at(image, 0, 8), before);
    const QColor room = at(image, -45, 0);
    QVERIFY2(room.red() < before.red() * 0.6, qPrintable(room.name()));
}

void TestStillScreen::aNearWallDoesNotCoverIt()
{
    m_view->rootObject()->setProperty("nearWall", true);
    const QImage image = grab(QStringLiteral("near_wall"));
    QVERIFY2(at(image, -45, 0).green() > 200, "the wall is there");
    redAboveBlueBelow(image);
}

void TestStillScreen::fadesWithATeleport()
{
    m_view->rootObject()->setProperty("fade", 1.0);
    const QColor faded = at(grab(QStringLiteral("faded")), 0, 8);
    QVERIFY2(faded.red() < 4 && faded.green() < 4 && faded.blue() < 4, qPrintable(faded.name()));
}

void TestStillScreen::hasTheFrameOfAMonitor()
{
    // The picture is 60 x 33.75 here. The bar beside it, the bar below, the
    // light on that one; and nothing below.
    const auto parts = [](const QImage &image) {
        return QList<QColor>{ at(image, 31, 5, 98.7), at(image, 0, -19, 98.7),
                              at(image, 20, -18.98, 98.7) };
    };
    const QImage image = grab(QStringLiteral("frame"));
    const QList<QColor> bright = parts(image);
    const QString seen = QStringLiteral("side %1, below %2, light %3")
        .arg(bright[0].name(), bright[1].name(), bright[2].name());
    QCOMPARE(at(image, 0, -30), at(image, 0, 30));
    for (int i : { 0, 1 })
        QVERIFY2(bright[i].lightness() < 60, qPrintable(seen));
    QVERIFY2(bright[2].green() > 180 && bright[2].green() > bright[2].red() + 60, qPrintable(seen));

    // As bright as before when the room is not, and in front of a near wall
    m_view->rootObject()->setProperty("dimmed", true);
    QCOMPARE(parts(grab(QStringLiteral("frame_dimmed"))), bright);
    m_view->rootObject()->setProperty("nearWall", true);
    QCOMPARE(parts(grab(QStringLiteral("frame_near_wall"))), bright);
    m_view->rootObject()->setProperty("fade", 1.0);
    for (const QColor &part : parts(grab(QStringLiteral("frame_faded"))))
        QVERIFY2(part.lightness() < 4, qPrintable(part.name()));
}

void TestStillScreen::pointAt(double x, double y, double z, const QString &over)
{
    QObject *root = m_view->rootObject();
    root->setProperty("spot", QVector3D(x, y, z));
    root->setProperty("over", over);
    root->setProperty("pointing", true);
}

bool TestStillScreen::dotAt(const QImage &image, double x, double y, double z)
{
    const QColor middle = at(image, x, y, -z);
    const double focal = image.height() / 2.0 / std::tan(qDegreesToRadians(30.0));
    const QPoint spot(int(image.width() / 2.0 - x / z * focal), int(image.height() / 2.0 + y / z * focal));
    int white = 0;
    for (int dx = -8; dx <= 8; ++dx)
        for (int dy = -8; dy <= 8; ++dy) {
            const QColor c(image.pixel(spot + QPoint(dx, dy)));
            white += c.red() > 200 && c.green() > 200 && c.blue() > 200;
        }
    return middle.red() > 180 && middle.green() < 110 && middle.blue() < 110 && white > 0;
}

void TestStillScreen::theLaserIsSeenAcrossAHall()
{
    QVERIFY(!dotAt(grab(QStringLiteral("laser_off")), -1350, 900, -3000));
    pointAt(-1350, 900, -3000, QString());      // 34 m away
    const QImage image = grab(QStringLiteral("laser_far"));
    QVERIFY(dotAt(image, -1350, 900, -3000));
    // The beam, about a pixel of this window wide, is there all the way
    const QVector3D hand(20, -30, -30), end(-1350, 900, -3000);
    const double focal = image.height() / 2.0 / std::tan(qDegreesToRadians(30.0));
    for (double part = 0.3; part < 0.9; part += 0.05) {
        const QVector3D p = hand + (end - hand) * part;
        int most = 0;
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) {
                const QColor c(image.pixel(int(image.width() / 2.0 - p.x() / p.z() * focal) + dx,
                                           int(image.height() / 2.0 + p.y() / p.z() * focal) + dy));
                most = qMax(most, c.red() - c.green());
            }
        QVERIFY2(most > 40, qPrintable(QStringLiteral("at %1 of the way: %2").arg(part).arg(most)));
    }
    // A wall in front of it hides it
    m_view->rootObject()->setProperty("nearWall", true);
    QVERIFY(!dotAt(grab(QStringLiteral("laser_wall")), -1350, 900, -3000));
}

void TestStillScreen::theLaserIsOverTheScreen()
{
    pointAt(-10, 5, -100, QStringLiteral("screen"));
    QVERIFY(dotAt(grab(QStringLiteral("laser_screen")), -10, 5, -100));
    // The screen is nearer than anything of the room, so without this
    m_view->rootObject()->setProperty("over", QString());
    QVERIFY(!dotAt(grab(QStringLiteral("laser_screen_not_over")), -10, 5, -100));
    m_view->rootObject()->setProperty("over", QStringLiteral("screen"));
    m_view->rootObject()->setProperty("dimmed", true);
    QVERIFY(dotAt(grab(QStringLiteral("laser_screen_dimmed")), -10, 5, -100));
    m_view->rootObject()->setProperty("fade", 1.0);
    const QColor faded = at(grab(QStringLiteral("laser_screen_faded")), -10, 5);
    QVERIFY2(faded.lightness() < 4, qPrintable(faded.name()));
}

void TestStillScreen::theLaserIsBrightInTheDimmedRoom()
{
    m_view->rootObject()->setProperty("dimmed", true);
    pointAt(-400, 300, -1000, QStringLiteral("room"));
    QVERIFY(dotAt(grab(QStringLiteral("laser_room")), -400, 300, -1000));
    m_view->rootObject()->setProperty("over", QString());
    QVERIFY2(!dotAt(grab(QStringLiteral("laser_room_not_over")), -400, 300, -1000),
             "the cover is over what is only in the room");
}

void TestStillScreen::theLaserEndsBehindTheScreen()
{
    const QImage before = grab(QStringLiteral("laser_behind_off"));
    pointAt(-100, 50, -1000, QStringLiteral("room"));
    const QImage image = grab(QStringLiteral("laser_behind"));
    QCOMPARE(at(image, -100, 50, 1000), at(before, -100, 50, 1000));
}

void TestStillScreen::goesWithTheWalk()
{
    QObject *root = m_view->rootObject();
    QMetaObject::invokeMethod(root, "stop");
    QTRY_VERIFY(!root->property("shown").toBool());
    // The viewer now stands where the stand-in was: the wall fills the view
    const QImage image = grab(QStringLiteral("after"));
    const QColor corner = at(image, 40, 40);
    QVERIFY2(corner.red() > corner.blue() + 60 || corner == QColor(Qt::white), qPrintable(corner.name()));
}

int main(int argc, char *argv[])
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")
        && qEnvironmentVariableIsEmpty("DISPLAY")
        && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
#endif
    // Qt Quick 3D needs more than the OpenGL 2.1 macOS gives by default
    if (qgetenv("QSG_RHI_BACKEND") == "opengl") {
        QSurfaceFormat format;
        format.setVersion(4, 1);
        format.setProfile(QSurfaceFormat::CoreProfile);
        format.setDepthBufferSize(24);
        format.setStencilBufferSize(8);
        QSurfaceFormat::setDefaultFormat(format);
    }
    QGuiApplication app(argc, argv);
    TestStillScreen tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_stillscreen.moc"
