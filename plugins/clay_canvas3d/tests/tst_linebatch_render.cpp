// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// LineBatch3D with lines that pass the camera, measured in a rendered frame (#806).
//
// A point behind the camera has no place on the screen, but the shader worked one
// out and took the line's direction and the scale of its dashes from it. Here such
// a line is held against its set width, against the same line that begins at the
// camera's clipNear, and against where its dashes lie in the scene.
//
// Run with the platform's own graphics API and with OpenGL, which a Quest uses:
// they differ in where the clip space begins.

#include <QGuiApplication>
#include <QImage>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTest>
#include <QVector3D>
#include <QtMath>
#include <rhi/qrhi.h>
#include <cmath>

namespace {

constexpr int kSize = 600;          // of the picture
constexpr double kAside = 300;      // the lines run so far to the left of the camera
constexpr double kBelow = 150;      // and so far below it, along its view
constexpr double kFar = 4000;       // to that far away

const char *kScene = R"(
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
Item {
    id: root
    property real from: 4000        // z of the first point, the camera is at 0
    property real to: -4000
    property real near: 1
    property bool inScene: false    // the width in the scene's units
    property real lineWidth: 8
    property var style: ({ dash: [0, 0] })
    property var points: []         // in place of from and to
    property bool second: false     // the line that begins in front of the camera
    View3D {
        id: view
        anchors.fill: parent
        renderMode: View3D.Underlay
        // No multisampling: Qt crashes on it with the OpenGL 4.1 of a Mac
        environment: SceneEnvironment { clearColor: "#000000"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera { fieldOfView: 45; clipNear: root.near; clipFar: 10000 }
        LineBatch3D {
            widthUnits: root.inScene ? LineBatch3D.World : LineBatch3D.Pixel
            viewportSize: Qt.vector2d(view.width, view.height)
            styles: [root.style]
            lines: {
                const all = [{ points: root.points.length ? root.points
                                       : [Qt.vector3d(-300, -150, root.from), Qt.vector3d(-300, -150, root.to)],
                               color: "#00ff00", width: root.lineWidth, styleId: 0 }];
                if (root.second)
                    all.push({ points: [Qt.vector3d(300, -150, -10), Qt.vector3d(300, -150, -4000)],
                               color: "#ff0000", width: root.lineWidth, styleId: 0 });
                return all;
            }
        }
    }
}
)";

// The lines meet the middle of the picture in the distance. How far from the middle,
// in units of the picture, a point of the line is that lies so deep in the scene
double awayFromMiddle(double depth)
{
    const double focal = kSize / 2.0 / std::tan(qDegreesToRadians(22.5));
    return focal * std::hypot(kAside, kBelow) / depth;
}

// Whether a line covers the point so far from the middle along it and so far beside it
bool covered(const QImage &image, double away, double beside = 0, bool right = false)
{
    const double scale = double(image.width()) / kSize, length = std::hypot(kAside, kBelow);
    const double dx = (right ? 1 : -1) * kAside / length, dy = kBelow / length;
    const int x = int(std::floor((kSize / 2.0 + away * dx - beside * dy) * scale));
    const int y = int(std::floor((kSize / 2.0 + away * dy + beside * dx) * scale));
    if (!image.valid(x, y))
        return false;
    const QRgb c = image.pixel(x, y);
    return (right ? qRed(c) : qGreen(c)) > 128;
}

// Where a point of the scene is in the picture, from its middle
QPointF inPicture(const QVector3D &p)
{
    const double focal = kSize / 2.0 / std::tan(qDegreesToRadians(22.5));
    return QPointF(p.x(), -p.y()) * focal / -p.z();
}

// How much of the green line lies across the direction there
double widthAcross(const QImage &image, const QPointF &at, const QPointF &direction)
{
    constexpr double step = 0.05;
    const double scale = double(image.width()) / kSize;
    const QPointF across = QPointF(-direction.y(), direction.x()) / std::hypot(direction.x(), direction.y());
    int found = 0;
    for (double beside = -60; beside <= 60; beside += step) {
        const QPointF p = (at + across * beside + QPointF(kSize / 2.0, kSize / 2.0)) * scale;
        const QPoint pixel(int(std::floor(p.x())), int(std::floor(p.y())));
        found += image.valid(pixel) && qGreen(image.pixel(pixel)) > 40;
    }
    return found * step;
}

double widthAt(const QImage &image, double away, bool right = false)
{
    constexpr double step = 0.05;
    int found = 0;
    for (double beside = -60; beside <= 60; beside += step)
        found += covered(image, away, beside, right);
    return found * step;
}

struct Edge { double depth; bool begins; };

// Where in the scene dashes begin and end, from near to far, as far as they are
// long enough in the picture to be measured
QList<Edge> edges(const QImage &image)
{
    QList<Edge> found;
    bool last = covered(image, awayFromMiddle(750));
    for (double depth = 751; depth < 2200; depth += 1) {
        const bool now = covered(image, awayFromMiddle(depth));
        if (now != last)
            found << Edge{depth, now};
        last = now;
    }
    return found;
}

// The mean length of the whole dashes in the scene, 0 when there are too few. Each far
// dash has an error of its own in it, see dashAndGapLength()
double dashLength(const QList<Edge> &all)
{
    double sum = 0;
    int dashes = 0;
    for (int i = 0; i + 1 < all.size(); ++i) {
        if (all[i].begins) {
            sum += all[i + 1].depth - all[i].depth;
            ++dashes;
        }
    }
    return dashes < 2 ? 0 : sum / dashes;
}

// The mean length of dashes and the equally long gaps between them, in the scene, 0
// when there are too few. It does not tell a longer dash from a longer gap, but is the
// finer measure: an edge is only known to the pixel, and with one pixel for each unit of
// the picture, as on GitHub's Windows, that is 2 units of the scene at a depth of 750
// but 20 at 2200. The mean of single dashes was 4 % too long there though every edge was
// in its pixel (#853). Here only the two outer edges count, and all share their error
double dashAndGapLength(const QList<Edge> &all)
{
    return all.size() < 6 ? 0 : (all.last().depth - all.first().depth) / (all.size() - 1);
}

} // namespace

class TestLineBatch : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void aLineKeepsItsWidth_data();
    void aLineKeepsItsWidth();
    void aLineBehindTheCameraIsNotDrawn();
    void anArrowWhoseTipIsCutOffHasNoHead_data();
    void anArrowWhoseTipIsCutOffHasNoHead();
    void anArrowWhoseStartIsCutOffKeepsItsHead();
    void screenDashesAreAsLongAsFromClipNear_data();
    void screenDashesAreAsLongAsFromClipNear();
    void sceneDashesStayWhereTheyAre_data();
    void sceneDashesStayWhereTheyAre();

private:
    QImage look(const QVariantMap &scene);

    QTemporaryDir m_dir;
    QQmlEngine m_engine;
    QQuickView *m_view = nullptr;
    int m_looks = 0;
};

void TestLineBatch::initTestCase()
{
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("lines can only be checked in a real render - this platform plugin has no GPU "
              "surface and draws View3D content blank");
    m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    QFile file(m_dir.filePath("scene.qml"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(kScene);
    file.close();

    m_view = new QQuickView(&m_engine, nullptr);
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(kSize, kSize);
    m_view->setColor(Qt::black);
    m_view->setSource(QUrl::fromLocalFile(file.fileName()));
    QStringList messages;
    for (const QQmlError &error : m_view->errors())
        messages << error.toString();
    QVERIFY2(m_view->status() == QQuickView::Ready, qPrintable(messages.join('\n')));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view));
    m_view->grabWindow();

    // All lines are instances of one model. The OpenGL of a computer without a
    // graphics card, as GitHub's for Windows, cannot draw them
    const auto *rhi = static_cast<QRhi *>(m_view->rendererInterface()->getResource(m_view, QSGRendererInterface::RhiResource));
    QVERIFY(rhi);
    if (!rhi->isFeatureSupported(QRhi::Instancing))
        QSKIP(qPrintable(QStringLiteral("%1 on %2 draws no instances, which lines are")
                             .arg(QString::fromLatin1(rhi->backendName()), QString::fromUtf8(rhi->driverInfo().deviceName))));
}

void TestLineBatch::cleanupTestCase() { delete m_view; }

QImage TestLineBatch::look(const QVariantMap &scene)
{
    QVariantMap all{{"from", kFar}, {"to", -kFar}, {"near", 1}, {"inScene", false}, {"lineWidth", 8},
                    {"style", QVariantMap{{"dash", QVariantList{0, 0}}}}, {"second", false}, {"points", QVariantList()}};
    all.insert(scene);
    for (auto it = all.cbegin(); it != all.cend(); ++it)
        m_view->rootObject()->setProperty(qPrintable(it.key()), it.value());
    QImage image;
    for (int frame = 0; frame < 3; ++frame) {
        QTest::qWait(20);
        image = m_view->grabWindow();
    }
    image = image.convertToFormat(QImage::Format_RGB32);
    // For a look at what a failed check has seen
    const QByteArray dumpDir = qgetenv("CLAY_TEST_IMAGE_DIR");
    if (!dumpDir.isEmpty())
        image.save(QString::fromLocal8Bit(dumpDir) + QStringLiteral("/lines_%1.png").arg(m_looks++));
    return image;
}

void TestLineBatch::aLineKeepsItsWidth_data()
{
    QTest::addColumn<double>("from");
    QTest::addColumn<double>("to");
    QTest::addColumn<double>("near");
    QTest::newRow("from behind the camera") << kFar << -kFar << 1.0;
    QTest::newRow("to behind the camera") << -kFar << kFar << 1.0;
    QTest::newRow("from beside the camera") << 0.0 << -kFar << 1.0;
    QTest::newRow("from before clipNear") << -50.0 << -kFar << 100.0;
}

// The second line begins in front of the camera and was always right
void TestLineBatch::aLineKeepsItsWidth()
{
    QFETCH(double, from);
    QFETCH(double, to);
    QFETCH(double, near);
    const QImage image = look({{"from", from}, {"to", to}, {"near", near}, {"second", true}});
    // From the far end to the edge of the picture
    for (double away = 70; away <= 320; away += 25) {
        for (const bool right : {false, true}) {
            const double width = widthAt(image, away, right);
            QVERIFY2(std::abs(width - 8) < 1, qPrintable(QStringLiteral("%1 wide, %2 from the middle, %3 line")
                                                             .arg(width).arg(away).arg(right ? "second" : "first")));
        }
    }
}

void TestLineBatch::aLineBehindTheCameraIsNotDrawn()
{
    const QImage image = look({{"from", kFar}, {"to", 10}});
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            QVERIFY2(qGreen(image.pixel(x, y)) < 20, qPrintable(QStringLiteral("at %1, %2").arg(x).arg(y)));
}

void TestLineBatch::anArrowWhoseTipIsCutOffHasNoHead_data()
{
    QTest::addColumn<QVector3D>("tip");
    QTest::newRow("before clipNear") << QVector3D(30, 10, -60);
    QTest::newRow("behind the camera") << QVector3D(30, 10, 50);
}

// The line meets the near plane inside the picture and ends there as a plain one
void TestLineBatch::anArrowWhoseTipIsCutOffHasNoHead()
{
    QFETCH(QVector3D, tip);
    const QVector3D start(-30, -10, -140);
    const float near = 100;
    const QImage image = look({{"near", near}, {"lineWidth", 16},
                               {"points", QVariantList{start, tip}},
                               {"style", QVariantMap{{"dash", QVariantList{0, 0}}, {"head", QVariantList{4, 4}}}}});
    const QPointF first = inPicture(start);
    const QPointF cut = inPicture(start + (tip - start) * ((-near - start.z()) / (tip.z() - start.z())));
    const QPointF along = (cut - first) / std::hypot((cut - first).x(), (cut - first).y());
    for (const double before : {4.0, 8.0, 12.0, 16.0, 20.0}) {
        const double width = widthAcross(image, cut - along * before, along);
        QVERIFY2(std::abs(width - 16) < 1.5, qPrintable(QStringLiteral("%1 wide, %2 before the cut").arg(width).arg(before)));
    }
    // At the cut itself and beyond it, where not even a faint rest may be
    for (double beyond = -2; beyond <= 70; beyond += 0.25) {
        const double width = widthAcross(image, cut + along * beyond, along);
        QVERIFY2(width < (beyond < 2 ? 17.5 : 0.1), qPrintable(QStringLiteral("%1 wide, %2 beyond the cut").arg(width).arg(beyond)));
    }
}

void TestLineBatch::anArrowWhoseStartIsCutOffKeepsItsHead()
{
    const QVector3D start(30, 10, -60), tip(-30, -10, -140);
    const QImage image = look({{"near", 100}, {"lineWidth", 16},
                               {"points", QVariantList{start, tip}},
                               {"style", QVariantMap{{"dash", QVariantList{0, 0}}, {"head", QVariantList{4, 4}}}}});
    const QPointF end = inPicture(tip);
    const double width = widthAcross(image, end * (1 - 40 / std::hypot(end.x(), end.y())), end);
    QVERIFY2(width > 24, qPrintable(QStringLiteral("%1 wide, 40 before the tip").arg(width)));
}

void TestLineBatch::screenDashesAreAsLongAsFromClipNear_data()
{
    QTest::addColumn<bool>("inScene");
    QTest::addColumn<double>("from");
    QTest::addColumn<double>("to");
    for (const bool inScene : {false, true}) {
        const char *width = inScene ? "width in the scene" : "width in pixels";
        QTest::addRow("%s, from behind the camera", width) << inScene << kFar << -kFar;
        QTest::addRow("%s, to behind the camera", width) << inScene << -kFar << kFar;
        QTest::addRow("%s, from before clipNear", width) << inScene << -50.0 << -kFar;
    }
}

void TestLineBatch::screenDashesAreAsLongAsFromClipNear()
{
    QFETCH(bool, inScene);
    QFETCH(double, from);
    QFETCH(double, to);
    const double near = 100, pixels = 120;
    // Dashes that could flow, but no time passes: plain ones are always measured in
    // the scene
    QVariantMap scene{{"near", near}, {"inScene", inScene}, {"lineWidth", inScene ? 20 : 8},
                      {"style", QVariantMap{{"dash", QVariantList{pixels, pixels}}, {"patternUnits", "screen"}, {"flow", 1}}}};
    scene["from"] = -near;
    const QList<Edge> fromClipNear = edges(look(scene));
    const double expected = dashAndGapLength(fromClipNear);
    // So many pixels of the whole line, which lie evenly in the scene. With a width
    // in pixels the round far end, which is drawn beyond it, stretches them a little
    const double inPixels = dashLength(fromClipNear) * (awayFromMiddle(near) - awayFromMiddle(kFar)) / (kFar - near);
    QVERIFY2(std::abs(inPixels - pixels) < 0.08 * pixels, qPrintable(QString::number(inPixels)));
    scene["from"] = from;
    scene["to"] = to;
    const double dashes = dashAndGapLength(edges(look(scene)));
    // An edge is found up to 0.7 pixels off. With one pixel for each unit of the picture
    // that is up to 1.6 units of the scene for the first and 14 for the last, shared by
    // six dashes and gaps: 2.6, and as much again for the expected length, of about 200
    QVERIFY2(std::abs(dashes - expected) < 0.03 * expected,
             qPrintable(QStringLiteral("%1 instead of %2").arg(dashes).arg(expected)));
}

void TestLineBatch::sceneDashesStayWhereTheyAre_data()
{
    QTest::addColumn<bool>("inScene");
    QTest::addColumn<bool>("back");
    QTest::newRow("width in pixels") << false << false;
    QTest::newRow("width in pixels, to behind the camera") << false << true;
    QTest::newRow("width in the scene") << true << false;
    QTest::newRow("width in the scene, to behind the camera") << true << true;
}

void TestLineBatch::sceneDashesStayWhereTheyAre()
{
    QFETCH(bool, inScene);
    QFETCH(bool, back);
    // A dash of 150 and a gap of 250, counted from the first point. Ten of both lie
    // between a point behind the camera and clipNear, so the line that begins there
    // has them at the same places. With a width in pixels its round near end shifts
    // them a little, and a line that is cut off there has none
    const double near = 100, period = 400, dash = 150, behind = 10 * period - near;
    const auto dashes = [&](double end) {
        return edges(look({{"from", back ? -kFar : end}, {"to", back ? end : -kFar}, {"near", near},
                           {"inScene", inScene}, {"lineWidth", inScene ? 20 : 8},
                           {"style", QVariantMap{{"dash", QVariantList{dash, period - dash}}}}}));
    };
    const QList<Edge> expected = dashes(-near), found = dashes(behind);
    QVERIFY(expected.size() >= 6);
    QCOMPARE(found.size(), expected.size());
    for (int i = 0; i < found.size(); ++i) {
        QCOMPARE(found[i].begins, expected[i].begins);
        const double off = awayFromMiddle(found[i].depth) - awayFromMiddle(expected[i].depth);
        QVERIFY2(std::abs(off) < (inScene ? 1 : 2.5), qPrintable(QStringLiteral("%1 instead of %2 deep")
                                                   .arg(found[i].depth).arg(expected[i].depth)));
        // With a width in pixels the round far end, 5 pixels beyond it, shifts them
        // by up to as much, on every line
        const double phase = std::fmod(back ? kFar - found[i].depth : found[i].depth - near, period);
        const double first = found[i].begins == back ? dash : 0;
        const double wrong = std::remainder(phase - first, period);
        const double pixels = awayFromMiddle(found[i].depth) - awayFromMiddle(found[i].depth + std::abs(wrong));
        QVERIFY2(pixels < (inScene ? 1.5 : 6.5), qPrintable(QStringLiteral("%1 deep is %2 off")
                                                                .arg(found[i].depth).arg(wrong)));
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
    TestLineBatch tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_linebatch_render.moc"
