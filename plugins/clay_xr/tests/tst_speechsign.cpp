// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The sign that the microphone is open (#760), in a rendered frame without a
// headset: a red dot that nothing covers, and words beside it. The volume's
// words stand there without a dot.
//
// Run with the platform's own graphics API and with OpenGL, which a Quest uses.

#include <QGuiApplication>
#include <QImage>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTest>
#include <QtMath>

namespace {

const char *kScene = R"(
import QtQuick
import QtQuick3D
import Clayground.Xr

Item {
    property alias sign: shown
    property bool wall: false
    View3D {
        anchors.fill: parent
        renderMode: View3D.Underlay
        camera: head
        environment: SceneEnvironment { clearColor: "#808080"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera {
            id: head; fieldOfView: 60; clipNear: 5; clipFar: 10000
            SpeechSign { id: shown }
        }
        // Nearer than the sign
        Model {
            visible: parent && root.wall
            source: "#Rectangle"; z: -30; scale: Qt.vector3d(20, 20, 1)
            materials: PrincipledMaterial { lighting: PrincipledMaterial.NoLighting; baseColor: "#204080" }
        }
    }
    id: root
}
)";

bool isDot(const QColor &c) { return c.red() > 200 && c.green() < 90 && c.blue() < 90; }
// The strokes are thinner than a pixel, and on a screen without a Mac's density few
// of them are quite white
bool isLetter(const QColor &c) { return c.red() > 170 && c.green() > 170 && c.blue() > 170; }

} // namespace

class TestSpeechSign : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void nothingShowsAtRest();
    void recordingShowsADotAndAWord();
    void aWallDoesNotHideTheDot();
    void theVolumeIsReadWithoutADot();

private:
    QImage grab(const QString &name);
    static int count(const QImage &image, bool (*kind)(const QColor &));
    void set(const char *name, bool on) { m_sign->setProperty(name, on); }

    QTemporaryDir m_dir;
    std::unique_ptr<QQuickView> m_view;
    QObject *m_sign = nullptr;
};

void TestSpeechSign::initTestCase()
{
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("needs a real render - this platform plugin has no GPU surface");
    QFile file(m_dir.filePath("scene.qml"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(kScene);
    file.close();
    m_view = std::make_unique<QQuickView>();
    m_view->engine()->addImportPath(QStringLiteral(QML_IMPORT_DIR));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(600, 600);
    m_view->setColor(QColor("#808080"));
    m_view->setSource(QUrl::fromLocalFile(file.fileName()));
    QStringList messages;
    for (const QQmlError &error : m_view->errors())
        messages << error.toString();
    QVERIFY2(m_view->status() == QQuickView::Ready, qPrintable(messages.join('\n')));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    m_sign = m_view->rootObject()->property("sign").value<QObject *>();
    QVERIFY(m_sign);
}

QImage TestSpeechSign::grab(const QString &name)
{
    QImage image;
    for (int frame = 0; frame < 4; ++frame) {
        QTest::qWait(30);
        // A 2D item in a 3D scene is readied by this, see tst_notemarks.cpp
        emit m_view->afterAnimating();
        image = m_view->grabWindow();
    }
    const QByteArray dumpDir = qgetenv("CLAY_TEST_IMAGE_DIR");
    if (!dumpDir.isEmpty())
        image.save(QString::fromLocal8Bit(dumpDir) + "/sign_" + name + '_'
                   + QString::fromLatin1(qgetenv("QSG_RHI_BACKEND")) + ".png");
    return image.scaled(600, 600, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_RGB32);
}

int TestSpeechSign::count(const QImage &image, bool (*kind)(const QColor &))
{
    int found = 0;
    for (int x = 0; x < image.width(); ++x)
        for (int y = 0; y < image.height(); ++y)
            found += kind(QColor(image.pixel(x, y)));
    return found;
}

void TestSpeechSign::nothingShowsAtRest()
{
    const QImage image = grab("rest");
    QCOMPARE(count(image, isDot), 0);
    QCOMPARE(count(image, isLetter), 0);
}

void TestSpeechSign::recordingShowsADotAndAWord()
{
    set("recording", true);
    const QImage image = grab("recording");
    const int dot = count(image, isDot), letters = count(image, isLetter);
    // 1.7 degrees across at 10 pixels a degree
    QVERIFY2(dot > 120 && dot < 400, qPrintable(QString::number(dot)));
    QVERIFY2(letters > 40, qPrintable(QString::number(letters)));
    set("recording", false);
    QCOMPARE(count(grab("over"), isDot), 0);
}

void TestSpeechSign::aWallDoesNotHideTheDot()
{
    set("recording", true);
    const int free = count(grab("free"), isDot);
    m_view->rootObject()->setProperty("wall", true);
    const QImage image = grab("wall");
    QCOMPARE(count(image, isLetter), 0);        // the wall is there
    // Its soft rim takes on what is behind it
    const int dot = count(image, isDot);
    QVERIFY2(qAbs(dot - free) < free / 5, qPrintable(QStringLiteral("%1 of %2").arg(dot).arg(free)));
    m_view->rootObject()->setProperty("wall", false);
    set("recording", false);
}

void TestSpeechSign::theVolumeIsReadWithoutADot()
{
    set("silenced", true);
    set("playing", true);
    const QImage image = grab("volume");
    QCOMPARE(count(image, isDot), 0);
    const int letters = count(image, isLetter);
    QVERIFY2(letters > 150, qPrintable(QString::number(letters)));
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
    TestSpeechSign tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_speechsign.moc"
