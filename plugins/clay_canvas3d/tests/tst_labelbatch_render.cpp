// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// LabelBatch3D with a plate behind its text, measured in a rendered frame.
//
// Text and plate lie in one plane, and only the depth they are drawn with keeps
// the letters in front (#736). A fixed step of the depth range is, for a near
// label seen from the side, less than one pixel's worth. So the test measures how
// far the text is ahead: a wall in front of the plate by 1 % of the way to the
// eye has to be behind the text.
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

namespace {

// The label is `away` ahead of the eye, which looks `aside` degrees past it. The
// wall is turned to the eye like the label, `before` times the way in front.
const char *kScene = R"(
import QtQuick
import QtQuick3D
import Clayground.Canvas3D

Item {
    id: root
    property real away: 150
    property real aside: 0
    property real before: 0
    property bool second: false
    function show() {
        const s = away / 150;
        const all = [{ position: Qt.vector3d(0, 0, -away), text: "HHHHHHHH", color: "#ffffff", size: 12 * s }];
        if (second) all.push({ position: Qt.vector3d(0, 0, -away * 1.1), text: "HHHHHHHH", color: "#ff0000", size: 13 * s });
        batch.setLabels(all);
    }
    View3D {
        anchors.fill: parent
        // No multisampling: Qt crashes on it with the OpenGL 4.1 of a Mac
        environment: SceneEnvironment { clearColor: "#0000ff"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera { fieldOfView: 90; clipNear: 5; clipFar: 10000; eulerRotation.y: root.aside }
        LabelBatch3D {
            id: batch
            sizeMode: LabelBatch3D.World
            pill: true; pillColor: "#00ff00"; halo: false; pillPadding: 14
        }
        Model {
            visible: root.before > 0
            source: "#Rectangle"
            z: -root.away * (1 - root.before)
            scale: Qt.vector3d(root.away / 50, root.away / 50, 1)
            materials: PrincipledMaterial { lighting: PrincipledMaterial.NoLighting; baseColor: "#808080" }
        }
    }
}
)";

bool isText(QRgb c) { return qRed(c) > 200 && qGreen(c) > 200 && qBlue(c) > 200; }
bool isPlate(QRgb c) { return qGreen(c) > 200 && qRed(c) < 60; }
bool isSecondText(QRgb c) { return qRed(c) > 150 && qGreen(c) < 90; }

} // namespace

class TestLabelBatch : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase() { delete m_view; }

    void textIsAheadOfItsPlate_data();
    void textIsAheadOfItsPlate();
    void aWallInFrontHidesBoth();
    void aNearLabelHidesOneBehindIt();
    void allLettersShowFromTheSide();

private:
    QImage look(double away, double aside, double before, bool second = false);
    static int count(const QImage &image, bool (*kind)(QRgb));

    QTemporaryDir m_dir;
    QQmlEngine m_engine;
    QQuickView *m_view = nullptr;
};

void TestLabelBatch::initTestCase()
{
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("labels can only be checked in a real render - this platform plugin has no GPU "
              "surface and draws View3D content blank");
    m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    QFile file(m_dir.filePath("scene.qml"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(kScene);
    file.close();
    m_view = new QQuickView(&m_engine, nullptr);
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(600, 600);
    m_view->setSource(QUrl::fromLocalFile(m_dir.filePath("scene.qml")));
    QStringList messages;
    for (const QQmlError &error : m_view->errors())
        messages << error.toString();
    QVERIFY2(m_view->status() == QQuickView::Ready, qPrintable(messages.join('\n')));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view));
}

QImage TestLabelBatch::look(double away, double aside, double before, bool second)
{
    QObject *root = m_view->rootObject();
    root->setProperty("away", away);
    root->setProperty("aside", aside);
    root->setProperty("before", before);
    root->setProperty("second", second);
    QMetaObject::invokeMethod(root, "show");
    QImage image;
    for (int frame = 0; frame < 3; ++frame) {
        QTest::qWait(20);
        image = m_view->grabWindow();
    }
    return image.convertToFormat(QImage::Format_RGB32);
}

int TestLabelBatch::count(const QImage &image, bool (*kind)(QRgb))
{
    int found = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            found += kind(image.pixel(x, y));
    return found;
}

// From as near as one stands to a label to as far as one reads it. The label is
// as large in the picture each time.
void TestLabelBatch::textIsAheadOfItsPlate_data()
{
    QTest::addColumn<double>("away");
    QTest::newRow("60 cm") << 60.0;
    QTest::newRow("1.5 m") << 150.0;
    QTest::newRow("9 m") << 900.0;
}

void TestLabelBatch::textIsAheadOfItsPlate()
{
    QFETCH(double, away);
    const QImage free = look(away, 0, 0);
    const int letters = count(free, isText);
    QVERIFY2(letters > 500 && count(free, isPlate) > 500, qPrintable(QString::number(letters)));
    const QImage between = look(away, 0, 0.01);
    QCOMPARE(count(between, isPlate), 0);
    const int left = count(between, isText);
    QVERIFY2(left > letters * 0.9, qPrintable(QStringLiteral("%1 of %2").arg(left).arg(letters)));
}

void TestLabelBatch::aWallInFrontHidesBoth()
{
    const QImage image = look(150, 0, 0.05);
    QCOMPARE(count(image, isText), 0);
    QCOMPARE(count(image, isPlate), 0);
}

void TestLabelBatch::aNearLabelHidesOneBehindIt()
{
    const int letters = count(look(150, 0, 0), isText);
    const QImage image = look(150, 0, 0, true);
    QVERIFY(count(image, isText) > letters * 0.95);
    QCOMPARE(count(image, isSecondText), 0);
}

void TestLabelBatch::allLettersShowFromTheSide()
{
    for (const double away : {60.0, 150.0, 900.0}) {
        const int letters = count(look(away, 0, 0), isText);
        for (const double aside : {-30.0, -17.0, 9.0, 24.0, 31.0}) {
            // Towards the edge of the picture everything gets larger
            const int seen = count(look(away, aside, 0), isText);
            QVERIFY2(seen > letters * 0.95, qPrintable(QStringLiteral("%1 away, %2 aside: %3 of %4")
                                                           .arg(away).arg(aside).arg(seen).arg(letters)));
        }
    }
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
    TestLabelBatch tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_labelbatch_render.moc"
