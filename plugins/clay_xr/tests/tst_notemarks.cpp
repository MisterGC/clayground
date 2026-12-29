// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What is drawn of the notes in a scene (#735), measured in a rendered frame
// without a headset: a mark that is found 20 m away, a text that can be read a
// metre away, and both on the still screen, which draws the scene with a second
// view.
//
// Run with the platform's own graphics API and with OpenGL, which a Quest uses.

#include <QGuiApplication>
#include <QImage>
#include <QLibraryInfo>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QRegularExpression>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTest>
#include <QVersionNumber>
#include <QtMath>

namespace {

// The viewer looks along -Z over a grey nothing, 14 pixels a degree, about half
// of what a Quest 3 has. The stand-in
// that walks for them on the still screen is far to the side.
const char *kScene = R"(
import QtQuick
import QtQuick3D
import Clayground.Xr

Item {
    id: root
    property string folder: ""
    property bool wall: false
    property bool ready: false
    property alias notes: list
    property alias marks: drawn
    function leave(x, y, z, text) { return list.add(Qt.vector3d(x, y, z), text, Qt.vector3d(0, 0, 1)); }
    function walk() {
        walker.walking = true;
        still.standIn.position = Qt.vector3d(5000, 0, 0);
        drawn.eye = Qt.vector3d(5000, 0, 0);
        drawn._choose();
    }
    SceneNotes { id: list; folder: root.folder; scene: "pictures"; on: true }
    QtObject {
        id: walker
        property bool walking: false
        function groundPosition() {
            const p = still.shown ? still.standIn.position : room.position;
            return Qt.vector3d(p.x, p.y, p.z);
        }
    }
    Node {
        id: scene
        Node {
            id: room
            PerspectiveCamera { id: head; fieldOfView: 40; clipNear: 5; clipFar: 10000 }
        }
        Model {
            visible: root.wall
            source: "#Rectangle"; z: -500; scale: Qt.vector3d(20, 20, 1)
            materials: PrincipledMaterial { lighting: PrincipledMaterial.NoLighting; baseColor: "#204080" }
        }
        NoteMarks { id: drawn; notes: list }
        StillScreen {
            id: still
            scene: scene; room: room; head: head; walker: walker
            viewerNodes: [room, still]
            canvas: root.ready ? root : null
            environment: main.environment
            wanted: root.ready
            width: 60; distance: 100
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

// Of the notes' colour, in one of its shades
bool isMark(const QColor &c) { return c.red() > 90 && c.blue() < 30 && c.red() > c.green() * 1.3; }
bool isPage(const QColor &c) { return c.red() < 50 && c.green() < 60 && c.blue() < 80 && c.blue() > c.red(); }
// The strokes are thinner than a pixel, and on a screen without a Mac's density few
// of them are quite white
bool isLetter(const QColor &c) { return c.red() > 170 && c.green() > 170 && c.blue() > 170; }

} // namespace

class TestNoteMarks : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup() { delete m_view; m_view = nullptr; }

    void aMarkIsFoundTwentyMetresAway();
    void aWallHidesAMark();
    void aTextIsReadAMetreAway();
    void farTextsStayAway();
    void theStillScreenShowsBoth();

private:
    int leave(double x, double y, double z, const QString &text);
    QImage grab(const QString &name);
    QPoint spot(double x, double y, double z) const;
    // How many pixels around a point are of a kind
    static int count(const QImage &image, QPoint middle, int dx, int dy, bool (*kind)(const QColor &));

    QTemporaryDir m_dir;
    QQmlEngine m_engine;
    QQuickView *m_view = nullptr;
    int m_runs = 0;
};

void TestNoteMarks::initTestCase()
{
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("marks can only be checked in a real render - this platform plugin has no GPU "
              "surface and draws View3D content blank");
    QVERIFY(m_dir.isValid());
    m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    QFile file(m_dir.filePath("scene.qml"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(kScene);
}

void TestNoteMarks::init()
{
    QTest::failOnWarning(QRegularExpression(QStringLiteral("Item2D is not initialized")));
    m_view = new QQuickView(&m_engine, nullptr);
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(600, 600);
    m_view->setColor(QColor("#808080"));
    m_view->setInitialProperties({{"folder", m_dir.filePath(QString::number(++m_runs))}});
    m_view->setSource(QUrl::fromLocalFile(m_dir.filePath("scene.qml")));
    QStringList messages;
    for (const QQmlError &error : m_view->errors())
        messages << error.toString();
    QVERIFY2(m_view->status() == QQuickView::Ready, qPrintable(messages.join('\n')));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view));
}

int TestNoteMarks::leave(double x, double y, double z, const QString &text)
{
    QVariant id;
    QMetaObject::invokeMethod(m_view->rootObject(), "leave", Q_RETURN_ARG(QVariant, id), Q_ARG(QVariant, x),
                              Q_ARG(QVariant, y), Q_ARG(QVariant, z), Q_ARG(QVariant, text));
    return id.toInt();
}

QImage TestNoteMarks::grab(const QString &name)
{
    QImage image;
    for (int frame = 0; frame < 4; ++frame) {
        QTest::qWait(30);
        // Qt readies a 2D item in a 3D scene when the window says this, before
        // each picture of its own and in a headset. grabWindow() does not say it:
        // a page made since the last picture would be left out, for good.
        emit m_view->afterAnimating();
        image = m_view->grabWindow();
    }
    const QByteArray dumpDir = qgetenv("CLAY_TEST_IMAGE_DIR");
    if (!dumpDir.isEmpty())
        image.save(QString::fromLocal8Bit(dumpDir) + "/notes_" + name + '_'
                   + QString::fromLatin1(qgetenv("QSG_RHI_BACKEND")) + ".png");
    // One pixel a unit of the window, whatever the screen's density
    return image.scaled(600, 600, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_RGB32);
}

QPoint TestNoteMarks::spot(double x, double y, double z) const
{
    const double focal = 300 / std::tan(qDegreesToRadians(20.0));
    return QPoint(qRound(300 - x / z * focal), qRound(300 + y / z * focal));
}

int TestNoteMarks::count(const QImage &image, QPoint middle, int dx, int dy, bool (*kind)(const QColor &))
{
    int found = 0;
    for (int x = middle.x() - dx; x <= middle.x() + dx; ++x)
        for (int y = middle.y() - dy; y <= middle.y() + dy; ++y)
            found += image.rect().contains(x, y) && kind(QColor(image.pixel(x, y)));
    return found;
}

void TestNoteMarks::aMarkIsFoundTwentyMetresAway()
{
    const QPoint at = spot(400, 300, -2000);
    QCOMPARE(count(grab("none"), at, 300, 300, isMark), 0);
    leave(400, 300, -2000, "x");
    const QImage image = grab("far");
    const int seen = count(image, at, 12, 12, isMark);
    // Some 10 x 10 pixels, about twice as many each way in the headset: to be
    // found, and hiding next to nothing
    QVERIFY2(seen >= 60 && seen <= 160, qPrintable(QString::number(seen)));
    QCOMPARE(count(image, at, 300, 300, isMark), seen);
}

void TestNoteMarks::aWallHidesAMark()
{
    leave(400, 300, -2000, "x");
    QVERIFY(count(grab("free"), spot(400, 300, -2000), 12, 12, isMark) > 0);
    m_view->rootObject()->setProperty("wall", true);
    QCOMPARE(count(grab("wall"), spot(400, 300, -2000), 12, 12, isMark), 0);
}

void TestNoteMarks::aTextIsReadAMetreAway()
{
    leave(0, 0, -100, QStringLiteral("Tr\u00e4ger zu tief"));
    const QImage image = grab("near");
    QVERIFY(count(image, spot(0, 0, -100), 20, 20, isMark) > 40);
    // The page over the mark, and letters on it
    const QPoint above = spot(0, 8, -100);
    const int page = count(image, above, 120, 25, isPage), letters = count(image, above, 120, 25, isLetter);
    QVERIFY2(page > 500 && letters > 40, qPrintable(QStringLiteral("page %1, letters %2").arg(page).arg(letters)));
}

void TestNoteMarks::farTextsStayAway()
{
    const int id = leave(100, 100, -1000, "far");
    QCOMPARE(count(grab("mark_only"), spot(100, 100, -1000), 100, 100, isPage), 0);
    m_view->rootObject()->property("marks").value<QObject *>()->setProperty("pointed", id);
    const QImage image = grab("pointed");
    QVERIFY2(count(image, spot(100, 100, -1000), 60, 60, isPage) > 60, "pointed at, it can be read");
    QCOMPARE(count(image, spot(100, 100, -1000), 100, 100, isMark), 0);     // white then
}

void TestNoteMarks::theStillScreenShowsBoth()
{
    if (QLibraryInfo::version() < QVersionNumber(6, 11))
        QSKIP("the screen needs Node.layers, which Qt has from 6.11 on");
    leave(5000, 0, -150, "ask");
    QCOMPARE(count(grab("before_walk"), QPoint(300, 300), 300, 300, isMark), 0);
    m_view->rootObject()->setProperty("ready", true);
    QMetaObject::invokeMethod(m_view->rootObject(), "walk");
    QCOMPARE(m_view->rootObject()->property("marks").value<QObject *>()->property("_shown").toList().size(), 1);
    grab("monitor_first");
    const QImage image = grab("monitor");
    QVERIFY(count(image, spot(0, 0, -150), 20, 20, isMark) > 20);
    QVERIFY(count(image, spot(0, 12, -150), 60, 30, isPage) > 100);
    const int letters = count(image, spot(0, 12, -150), 60, 30, isLetter);
    QVERIFY2(letters > 10, qPrintable(QString::number(letters)));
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
    TestNoteMarks tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_notemarks.moc"
