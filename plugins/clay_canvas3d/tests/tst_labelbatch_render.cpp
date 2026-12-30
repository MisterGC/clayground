// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// LabelBatch3D with a plate behind its text, measured in a rendered frame.
//
// Text and plate lie in one plane. They were two draw calls once, kept apart by
// depth. A fixed step of the depth range was less than one pixel's worth near a
// label (#736), and with a larger one a Quest 3 still left out triangles of
// whichever came second (#748). That cannot be seen on a Mac, so what is held
// here is that there is one draw call and that it writes no depth, and that
// labels, walls and panes of glass hide each other as before.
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
#include <rhi/qrhi.h>
#include <cmath>

namespace {

const char *kScene = R"(
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
Item {
    id: root
    property real away: 150
    property real aside: 0
    property real before: 0     // a wall that much nearer than the label, 0 for none
    property bool second: false
    property int behind: 0      // so many labels hidden by the first
    property bool fromBehind: false
    property bool twoBatches: false // the one behind in a batch of its own
    property bool writesDepth: false
    property color ink: "#ffffff"
    property color plate: "#00ff00"
    property real letter: 12    // how large, at 1.5 m
    property real glass: 0      // how far a red pane is, 0 for none
    property real glassBias: 0
    readonly property int drawCalls: view.renderStats.drawCallCount
    // Out of the scene and in again before the first picture, as XrStage takes a
    // scene over: Qt goes through what lies in it the other way round then
    property bool turned: false
    property string words: "HHHHHHHH"
    property real opening: 90   // of the camera, in degrees
    property bool pill: true
    property alias weight: batch.font.weight
    property real minViewAngle: 0
    Component.onCompleted: {
        view.renderStats.extendedDataCollectionEnabled = true;
        if (!turned) return;
        const p = batch.parent;
        batch.parent = null;
        batch.parent = p;
    }
    function show() {
        const s = away / 150;
        const all = [{ position: Qt.vector3d(0, 0, -away), text: words, color: ink, size: letter * s }];
        if (second) all.push({ position: Qt.vector3d(0, 0, -away * 1.1), text: "HHHHHHHH", color: "#ff0000", size: 13 * s });
        // Near and far mixed, more than fit into one row of the table of glyphs
        for (let i = 0; i < behind; ++i) {
            const n = (i * 7) % behind;
            all.push({ position: Qt.vector3d(0, 0, -away * (1.1 + n / behind)), text: "HHHHHHHH".slice(n % 8),
                       color: "#ff0000", size: 9 * s });
        }
        // Far off to the side: Qt takes the middle of a batch for its distance, and
        // this puts it behind that of the other one
        if (twoBatches) all.push({ position: Qt.vector3d(0, away * 20, -away * 20), text: "H", color: ink, size: letter });
        batch.setLabels(all);
        other.setLabels(twoBatches ? [{ position: Qt.vector3d(0, 0, -away * 2), text: "HHHHHHHH", color: "#ff0000", size: 26 * s }] : []);
    }
    View3D {
        id: view
        anchors.fill: parent
        // Into the window itself: from a picture of its own a half-transparent
        // label would let the window's colour through
        renderMode: View3D.Underlay
        // No multisampling: Qt crashes on it with the OpenGL 4.1 of a Mac
        environment: SceneEnvironment { clearColor: "#0000ff"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera {
            fieldOfView: root.opening; clipNear: 5; clipFar: 10000
            z: root.fromBehind ? -root.away * 3.1 : 0
            eulerRotation.y: root.aside + (root.fromBehind ? 180 : 0)
        }
        LabelBatch3D {
            id: batch
            sizeMode: LabelBatch3D.World
            minViewAngle: root.minViewAngle
            writesDepth: root.writesDepth
            pill: root.pill; pillColor: root.plate; halo: false; pillPadding: 14
            // As the examples write it. show() puts others in their place.
            labels: [{ position: Qt.vector3d(0, 0, -150), text: "HHHHHHHH", size: 12 }]
        }
        LabelBatch3D {
            id: other
            visible: root.twoBatches
            sizeMode: LabelBatch3D.World
            writesDepth: root.writesDepth
            pill: true; pillColor: root.plate; halo: false; pillPadding: 14
        }
        Model {
            visible: root.glass > 0
            source: "#Rectangle"
            z: -root.glass
            depthBias: root.glassBias
            scale: Qt.vector3d(root.glass / 25, root.glass / 25, 1)
            materials: PrincipledMaterial { lighting: PrincipledMaterial.NoLighting; baseColor: "#80ff0000"; alphaMode: PrincipledMaterial.Blend }
        }
        Model {
            visible: root.before > 0
            source: "#Rectangle"
            z: -root.away + root.before
            scale: Qt.vector3d(root.away / 25, root.away / 25, 1)
            materials: PrincipledMaterial { lighting: PrincipledMaterial.NoLighting; baseColor: "#0000ff" }
        }
    }
}
)";

bool isText(QRgb c) { return qRed(c) > 200 && qGreen(c) > 200 && qBlue(c) > 200; }
bool isPlate(QRgb c) { return qGreen(c) > 200 && qRed(c) < 60; }
bool isNear(QRgb c, int r, int g, int b)
{
    return std::abs(qRed(c) - r) < 14 && std::abs(qGreen(c) - g) < 14 && std::abs(qBlue(c) - b) < 14;
}
// Letters that let half of the light through, over a plate that does, before blue
bool isTextOverPlate(QRgb c) { return isNear(c, 128, 191, 191); }
bool isPlateOverPlate(QRgb c) { return isNear(c, 0, 192, 64); }
// Whatever isText() counts, halfway to red: the same pixels at the rim of a letter,
// which are more of them the fewer pixels a screen has
bool isTextBehindGlass(QRgb c) { return qRed(c) > 224 && qGreen(c) > 96 && qBlue(c) > 96; }
bool isPlateBehindGlass(QRgb c) { return isNear(c, 128, 128, 0); }
bool isSecondText(QRgb c) { return qRed(c) > 150 && qGreen(c) < 90; }

} // namespace

class TestLabelBatch : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanupTestCase();
    void declaredLabelsHaveTheirText_data();
    void declaredLabelsHaveTheirText();
    void textIsOverItsPlate_data();
    void textIsOverItsPlate();
    void allLettersShowFromTheSide();
    void aWallInFrontHidesBoth_data();
    void aWallInFrontHidesBoth();
    void labelsAreOneDrawThatWritesNoDepth();
    void aNearLabelHidesOneBehindIt();
    void aNearLabelHidesAllBehindIt();
    void glassInFrontTintsBothAndBehindNeither();
    void aPlateOneSeesThroughShowsTheLabelBehindIt();
    void withWritesDepthThePlateHidesWhatIsDrawnLater();
    void withWritesDepthANearLabelHidesOneOfAnotherBatch();
    void aFarLabelStaysAsLargeAsAsked_data();
    void aFarLabelStaysAsLargeAsAsked();
    void farTextIsSteady_data();
    void farTextIsSteady();

private:
    void show(bool turned);
    QImage look(double away, double aside, double before, bool second = false);
    QImage picture();
    static int count(const QImage &image, bool (*kind)(QRgb));

    QTemporaryDir m_dir;
    QQmlEngine m_engine;
    QQuickView *m_view = nullptr;
    int m_looks = 0;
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

    // All labels are instances of one model. The OpenGL of a computer without a
    // graphics card, as GitHub's for Windows, cannot draw them
    show(false);
    m_view->grabWindow();
    const auto *rhi = static_cast<QRhi *>(m_view->rendererInterface()->getResource(m_view, QSGRendererInterface::RhiResource));
    QVERIFY(rhi);
    if (!rhi->isFeatureSupported(QRhi::Instancing))
        QSKIP(qPrintable(QStringLiteral("%1 on %2 draws no instances, which labels are")
                             .arg(QString::fromLatin1(rhi->backendName()), QString::fromUtf8(rhi->driverInfo().deviceName))));
}

void TestLabelBatch::init() { show(false); }

void TestLabelBatch::cleanupTestCase() { delete m_view; }

void TestLabelBatch::show(bool turned)
{
    delete m_view;
    m_view = new QQuickView(&m_engine, nullptr);
    m_view->setInitialProperties({{"turned", turned}});
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(600, 600);
    m_view->setColor(QColor(0, 0, 255));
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
    return picture();
}

QImage TestLabelBatch::picture()
{
    QImage image;
    for (int frame = 0; frame < 3; ++frame) {
        QTest::qWait(20);
        image = m_view->grabWindow();
    }
    // The colours as they are in the window, whatever alpha was left there
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    image.reinterpretAsFormat(QImage::Format_RGB32);
    // For a look at what a failed check has seen
    const QByteArray dumpDir = qgetenv("CLAY_TEST_IMAGE_DIR");
    if (!dumpDir.isEmpty())
        image.save(QString::fromLocal8Bit(dumpDir) + QStringLiteral("/labels_%1.png").arg(m_looks++));
    return image;
}

int TestLabelBatch::count(const QImage &image, bool (*kind)(QRgb))
{
    int found = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            found += kind(image.pixel(x, y));
    return found;
}

// A list in the QML is there before the font is, and the font empties the atlas
// of letters: the plate was drawn and no text on it (#789).
void TestLabelBatch::declaredLabelsHaveTheirText_data()
{
    QTest::addColumn<bool>("pill");
    QTest::newRow("on a plate") << true;
    QTest::newRow("by itself") << false;
}

void TestLabelBatch::declaredLabelsHaveTheirText()
{
    QFETCH(bool, pill);
    QObject *root = m_view->rootObject();
    root->setProperty("pill", pill);
    const int bold = count(picture(), isText);
    QVERIFY2(bold > 500, qPrintable(QString::number(bold)));
    root->setProperty("weight", 400);
    const int normal = count(picture(), isText);
    QVERIFY2(normal > 200 && normal < bold, qPrintable(QStringLiteral("%1 of %2").arg(normal).arg(bold)));
}

// Letters and a plate that let half of the light through tell which came first.
// A scene taken over is gone through the other way round (XrStage).
void TestLabelBatch::textIsOverItsPlate_data()
{
    QTest::addColumn<bool>("turned");
    QTest::newRow("as it was made") << false;
    QTest::newRow("taken over") << true;
}

void TestLabelBatch::textIsOverItsPlate()
{
    QFETCH(bool, turned);
    show(turned);
    QObject *root = m_view->rootObject();
    root->setProperty("ink", QColor(255, 255, 255, 128));
    root->setProperty("plate", QColor(0, 255, 0, 128));
    root->setProperty("letter", 26);
    for (const double aside : {-31.0, 0.0, 24.0}) {
        const int seen = count(look(150, aside, 0), isTextOverPlate);
        QVERIFY2(seen > 1000, qPrintable(QStringLiteral("%1 aside: %2").arg(aside).arg(seen)));
    }
}

// From as near as one stands to a label to as far as one reads it. The label is
// as large in the picture each time.
void TestLabelBatch::allLettersShowFromTheSide()
{
    const int letters = count(look(150, 0, 0), isText);
    QVERIFY2(letters > 500, qPrintable(QString::number(letters)));
    for (const double away : {60.0, 150.0, 900.0}) {
        for (const double aside : {-30.0, -17.0, 0.0, 9.0, 24.0, 31.0}) {
            // Towards the edge of the picture everything gets larger
            const int seen = count(look(away, aside, 0), isText);
            QVERIFY2(seen > letters * 0.95, qPrintable(QStringLiteral("%1 away, %2 aside: %3 of %4")
                                                           .arg(away).arg(aside).arg(seen).arg(letters)));
        }
    }
}

void TestLabelBatch::aWallInFrontHidesBoth_data()
{
    QTest::addColumn<double>("away");
    QTest::newRow("60 cm") << 60.0;
    QTest::newRow("1.5 m") << 150.0;
    QTest::newRow("9 m") << 900.0;
}

// No depth is written, but it is tested: 1 % of the way is enough of a step
void TestLabelBatch::aWallInFrontHidesBoth()
{
    QFETCH(double, away);
    const QImage image = look(away, 0, away * 0.01);
    QCOMPARE(count(image, isText), 0);
    QCOMPARE(count(image, isPlate), 0);
}

void TestLabelBatch::labelsAreOneDrawThatWritesNoDepth()
{
    QObject *root = m_view->rootObject();
    root->setProperty("behind", 153);
    look(150, 0, 0);
    QTRY_COMPARE(root->property("drawCalls").toInt(), 1);

    root->setProperty("behind", 0);
    const QImage free = look(150, 0, 0);
    // A pane behind the label that is drawn after it: with depth written it would
    // be hidden
    root->setProperty("glass", 200);
    root->setProperty("glassBias", -1e6);
    const QImage image = look(150, 0, 0);
    QVERIFY(count(image, isTextBehindGlass) > count(free, isText) * 0.95);
    QVERIFY(count(image, isPlateBehindGlass) > count(free, isPlate) * 0.95);
}

void TestLabelBatch::aNearLabelHidesOneBehindIt()
{
    const int letters = count(look(150, 0, 0), isText);
    const QImage image = look(150, 0, 0, true);
    QVERIFY(count(image, isText) > letters * 0.95);
    QCOMPARE(count(image, isSecondText), 0);
}

// Given in any order, seen from either end of the row
void TestLabelBatch::aNearLabelHidesAllBehindIt()
{
    const QImage free = look(150, 0, 0);
    QObject *root = m_view->rootObject();
    root->setProperty("behind", 153);
    const QImage image = look(150, 0, 0);
    QCOMPARE(count(image, isSecondText), 0);
    QCOMPARE(count(image, isText), count(free, isText));
    QCOMPARE(count(image, isPlate), count(free, isPlate));
    root->setProperty("fromBehind", true);
    const QImage other = look(150, 0, 0);
    QCOMPARE(count(other, isText), 0);
    QVERIFY(count(other, isSecondText) > 200);
}

void TestLabelBatch::glassInFrontTintsBothAndBehindNeither()
{
    const QImage free = look(150, 0, 0);
    const int letters = count(free, isText), plate = count(free, isPlate);
    m_view->rootObject()->setProperty("glass", 100);
    const QImage before = look(150, 0, 0);
    QCOMPARE(count(before, isText), 0);
    QVERIFY(count(before, isTextBehindGlass) > letters * 0.95);
    QVERIFY(count(before, isPlateBehindGlass) > plate * 0.95);
    m_view->rootObject()->setProperty("glass", 200);
    const QImage behind = look(150, 0, 0);
    QVERIFY(count(behind, isText) > letters * 0.95);
    QVERIFY(count(behind, isPlate) > plate * 0.95);
}

void TestLabelBatch::aPlateOneSeesThroughShowsTheLabelBehindIt()
{
    m_view->rootObject()->setProperty("plate", QColor(0, 255, 0, 128));
    const int letters = count(look(150, 0, 0), isText);
    const QImage image = look(150, 0, 0, true);
    QVERIFY(count(image, isPlateOverPlate) > 1000);
    QVERIFY(count(image, isText) > letters * 0.95);
    QCOMPARE(count(image, isSecondText), 0);
}

void TestLabelBatch::withWritesDepthThePlateHidesWhatIsDrawnLater()
{
    QObject *root = m_view->rootObject();
    const QImage free = look(150, 0, 0);
    root->setProperty("writesDepth", true);
    root->setProperty("glass", 200);
    root->setProperty("glassBias", -1e6);
    for (const double away : {60.0, 150.0, 180.0}) {
        const QImage image = look(away, 0, 0);
        const int text = count(image, isText), plate = count(image, isPlate);
        QVERIFY2(text > count(free, isText) * 0.9 && plate > count(free, isPlate) * 0.9,
                 qPrintable(QStringLiteral("%1 away: %2 and %3").arg(away).arg(text).arg(plate)));
    }
}

// Qt sorts batches as a whole, so without depth the one behind would be on top here
void TestLabelBatch::withWritesDepthANearLabelHidesOneOfAnotherBatch()
{
    QObject *root = m_view->rootObject();
    root->setProperty("writesDepth", true);
    const int letters = count(look(150, 0, 0), isText);
    root->setProperty("twoBatches", true);
    const QImage image = look(150, 0, 0);
    QVERIFY2(count(image, isText) > letters * 0.95, qPrintable(QString::number(count(image, isText))));
    QCOMPARE(count(image, isSecondText), 0);
}

void TestLabelBatch::aFarLabelStaysAsLargeAsAsked_data()
{
    QTest::addColumn<bool>("pill");
    QTest::newRow("with a plate") << true;
    QTest::newRow("without") << false;
}

void TestLabelBatch::aFarLabelStaysAsLargeAsAsked()
{
    QFETCH(bool, pill);
    QObject *root = m_view->rootObject();
    root->setProperty("pill", pill);
    // The size of a label is the same to the eye at any distance in this scene
    const int plain = count(look(150, 0, 0), isText);
    const double angle = qRadiansToDegrees(std::atan(12.0 / 150));
    root->setProperty("minViewAngle", angle * 0.9);
    QCOMPARE(count(look(150, 0, 0), isText), plain);
    // Twice as high is four times as many
    root->setProperty("minViewAngle", qRadiansToDegrees(std::atan(24.0 / 150)));
    for (const double away : {150.0, 900.0}) {
        const double grown = double(count(look(away, 0, 0), isText)) / plain;
        QVERIFY2(grown > 3.6 && grown < 4.8, qPrintable(QStringLiteral("%1 away: %2 times").arg(away).arg(grown)));
    }
}

// The camera turns by an eighth of a pixel at a time, at the 792 pixels a radian of
// a Quest 3. How the picture changes is compared with the same one drawn eight times
// as fine and averaged. With one look at the letters a pixel, 75 to 93 % of the change
// was not what it should have been, and the text shimmered (#748).
void TestLabelBatch::farTextIsSteady_data()
{
    QTest::addColumn<double>("away");
    QTest::addColumn<bool>("pill");
    QTest::newRow("5 m") << 500.0 << true;
    QTest::newRow("9 m") << 900.0 << true;
    QTest::newRow("14 m") << 1400.0 << true;
    QTest::newRow("9 m, no plate") << 900.0 << false;
}

void TestLabelBatch::farTextIsSteady()
{
    QFETCH(double, away);
    QFETCH(bool, pill);
    constexpr int kFiner = 8, kSteps = 12;
    m_view->resize(640, 640);
    QObject *root = m_view->rootObject();
    root->setProperty("words", "Blue 7");
    root->setProperty("letter", 10 * 150 / away);    // 10 cm, some 7 of them for a capital
    root->setProperty("plate", QColor(16, 22, 31));
    root->setProperty("pill", pill);
    const int height = look(away, 0, 0).height();
    const auto opening = [&](double perRadian) { return qRadiansToDegrees(2 * std::atan(height / 2 / perRadian)); };
    const int part = height / kFiner, from = (height - part) / 2;
    double ideal = 0, astray = 0;
    QList<double> last, lastIdeal;
    for (int step = 0; step <= kSteps; ++step) {
        const double turn = qRadiansToDegrees(double(step) / kFiner / 792);
        root->setProperty("opening", opening(792));
        const QImage image = look(away, turn, 0);
        root->setProperty("opening", opening(792 * kFiner));
        const QImage fine = look(away, turn, 0);
        QList<double> now, nowIdeal;
        for (int y = 0; y < part; ++y) {
            for (int x = 0; x < part; ++x) {
                now << qRed(image.pixel(from + x, from + y));
                double sum = 0;
                for (int v = 0; v < kFiner; ++v)
                    for (int u = 0; u < kFiner; ++u)
                        sum += qRed(fine.pixel(x * kFiner + u, y * kFiner + v));
                nowIdeal << sum / (kFiner * kFiner);
            }
        }
        for (int i = 0; step > 0 && i < now.size(); ++i) {
            const double moved = now[i] - last[i], should = nowIdeal[i] - lastIdeal[i];
            ideal += std::abs(should);
            astray += std::abs(moved - should);
        }
        last = now;
        lastIdeal = nowIdeal;
    }
    QVERIFY(ideal > 0);
    QVERIFY2(astray < 0.25 * ideal, qPrintable(QStringLiteral("%1 %").arg(100 * astray / ideal)));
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
