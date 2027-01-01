// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The picture test of CadView3D (#664): tests/data/scene.dxf drawn in a real
// window, compared with the stored picture tests/data/scene.png, then layers
// switched off and on and the draw calls counted.
//
//   CLAY_CAD3D_UPDATE_PICTURE=1  writes scene.png anew from this machine's
//                                render instead of comparing - look at it
//                                before committing it
//   CLAY_TEST_IMAGE_DIR=<dir>    keeps what was drawn, and the difference
//   CLAY_CAD3D_BENCH=1           also runs the 200,000 triangle measurement
//
// The scene imports the built modules from bin/qml.

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QMutex>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtMath>

#include <algorithm>
#include <memory>
#include <vector>

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 240;

QString sceneSource()
{
    return QStringLiteral(R"(
import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d

Item {
    id: root
    property url source
    property bool framed: false
    property bool spin: false
    // Qt's default tone mapping, which writes sRGB; off for the stored picture.
    property bool linearTonemap: false
    property alias drawing: drawing
    property alias stats: view.renderStats

    // The colour alone: the meshes without the light on them.
    function unlit() { drawing._material.lighting = PrincipledMaterial.NoLighting }
    // As copies, where a shape stands this often
    function copies(from) { drawing.copiesFrom = from }
    readonly property int pieces: drawing._drawn.pieces.length

    View3D {
        id: view
        anchors.fill: parent
        camera: cam
        renderStats.extendedDataCollectionEnabled: true
        environment: SceneEnvironment {
            clearColor: "#1e1e1e"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.NoAA
            tonemapMode: root.linearTonemap ? SceneEnvironment.TonemapModeLinear
                                            : SceneEnvironment.TonemapModeNone
        }

        PerspectiveCamera { id: cam; fieldOfView: 45; eulerRotation: Qt.vector3d(-28, 35, 0) }
        DirectionalLight { eulerRotation: Qt.vector3d(-45, 25, 0) }
        DirectionalLight { eulerRotation: Qt.vector3d(-20, -150, 0); brightness: 0.35 }

        CadView3D {
            id: drawing
            file: CadFile { source: root.source }
            viewportSize: Qt.vector2d(view.width, view.height)
            onReady: { frame(cam); root.framed = true }
            NumberAnimation on eulerRotation.y {
                running: root.spin
                from: 0; to: 360; duration: 6000; loops: Animation.Infinite
            }
        }
    }
}
)");
}

// Hue classes of the fixture's colours, lit: what is left of a layer when it
// is switched off is counted by its colour.
bool isRed(QRgb p) { return qRed(p) > 60 && qRed(p) > 2 * qGreen(p) && qRed(p) > 2 * qBlue(p); }
bool isMagenta(QRgb p)
{
    return qRed(p) > 60 && qBlue(p) > 60 && 2 * qGreen(p) < qMin(qRed(p), qBlue(p));
}

// The grey value most pixels of a picture have, leaving out the background.
int commonGrey(const QImage &image, int *pixels)
{
    std::vector<int> histogram(256, 0);
    *pixels = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const int g = qGray(image.pixel(x, y));
            if (g > 70) {
                ++histogram[size_t(g)];
                ++*pixels;
            }
        }
    return int(std::max_element(histogram.begin(), histogram.end()) - histogram.begin());
}

int count(const QImage &image, bool (*test)(QRgb))
{
    int n = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            n += test(image.pixel(x, y)) ? 1 : 0;
    return n;
}

// A file of 200,000 triangles and 1,000 circles, millimetres, Z up: four
// layers of 250 x 100 quads of rolling ground, each its own MESH, and the
// circles on a fifth layer.
QByteArray benchFile()
{
    QByteArray out;
    out.reserve(40 * 1024 * 1024);
    auto g = [&out](int code, const QByteArray &value) {
        out += QByteArray::number(code).rightJustified(3, ' ') + '\n' + value + '\n';
    };
    auto f = [&g](int code, double v) { g(code, QByteArray::number(v, 'g', 9)); };
    g(0, "SECTION"); g(2, "HEADER");
    g(9, "$INSUNITS"); g(70, "4");
    g(0, "ENDSEC");
    g(0, "SECTION"); g(2, "TABLES"); g(0, "TABLE"); g(2, "LAYER"); g(70, "5");
    const char *names[] = {"Ground1", "Ground2", "Ground3", "Ground4", "Marks"};
    for (int i = 0; i < 5; ++i) {
        g(0, "LAYER"); g(2, names[i]); g(70, "0"); g(62, QByteArray::number(i + 1));
    }
    g(0, "ENDTAB"); g(0, "ENDSEC");
    g(0, "SECTION"); g(2, "ENTITIES");
    const int nx = 250, ny = 100;
    const double step = 10.0;
    for (int layer = 0; layer < 4; ++layer) {
        const double ox = (layer % 2) * nx * step, oy = (layer / 2) * ny * step;
        g(0, "MESH"); g(8, names[layer]); g(100, "AcDbSubDMesh");
        g(71, "2"); g(72, "0"); g(91, "0");
        g(92, QByteArray::number((nx + 1) * (ny + 1)));
        for (int y = 0; y <= ny; ++y)
            for (int x = 0; x <= nx; ++x) {
                const double px = ox + x * step, py = oy + y * step;
                f(10, px); f(20, py);
                f(30, 60 * std::sin(px / 140) * std::cos(py / 90));
            }
        g(93, QByteArray::number(nx * ny * 5));
        for (int y = 0; y < ny; ++y)
            for (int x = 0; x < nx; ++x) {
                const int a = y * (nx + 1) + x;
                g(90, "4");
                g(90, QByteArray::number(a)); g(90, QByteArray::number(a + 1));
                g(90, QByteArray::number(a + nx + 2)); g(90, QByteArray::number(a + nx + 1));
            }
        g(94, "0"); g(95, "0"); g(90, "0");
    }
    for (int i = 0; i < 1000; ++i) {
        g(0, "CIRCLE"); g(8, "Marks");
        f(10, (i % 40) * 125.0); f(20, (i / 40) * 80.0); f(30, 80.0); f(40, 30.0);
    }
    g(0, "ENDSEC"); g(0, "EOF");
    return out;
}

} // namespace

class TestCadViewRender : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    void matchesStoredPicture();
    void switchingLayersChangesThePicture();
    void oneDrawCallForMeshesAndOneForLines();
    void copiesLookLikeCells();
    void meshAndLinesShowTheSameColour();
    void bench200kTriangles_data();
    void bench200kTriangles();

private:
    void show(const QUrl &source, int width, int height);
    QObject *drawing() const;
    quint64 drawCalls();
    QImage grab(const QString &name);
    void keep(const QImage &image, const QString &name) const;

    QTemporaryDir m_dir;
    QString m_scenePath;
    QQuickView *m_view = nullptr;
};

void TestCadViewRender::initTestCase()
{
    // Without a GPU surface a View3D draws nothing, and an empty frame would
    // compare as "the file is missing" - say so and stop instead.
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("a CAD file can only be pictured in a real render - this platform plugin has "
              "no GPU surface and draws View3D content blank");

    QVERIFY(m_dir.isValid());
    m_scenePath = m_dir.filePath(QStringLiteral("scene.qml"));
    QFile file(m_scenePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(sceneSource().toUtf8());
}

void TestCadViewRender::show(const QUrl &source, int width, int height)
{
    m_view = new QQuickView;
    m_view->engine()->addImportPath(QStringLiteral(CLAY_QML_IMPORT_DIR));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(width, height);
    m_view->setSource(QUrl::fromLocalFile(m_scenePath));
    QStringList messages;
    for (const QQmlError &error : m_view->errors())
        messages << error.toString();
    QVERIFY2(m_view->status() == QQuickView::Ready,
             qPrintable(QStringLiteral("scene would not build: ") + messages.join('\n')));
    m_view->show();
    QVERIFY2(QTest::qWaitForWindowExposed(m_view),
             "the render window was never exposed - no window system?");
    if (!source.isEmpty()) {
        m_view->rootObject()->setProperty("source", source);
        QTRY_VERIFY2(m_view->rootObject()->property("framed").toBool(),
                     "the view never said it was ready");
    }
}

void TestCadViewRender::cleanup()
{
    delete m_view;
    m_view = nullptr;
}

QObject *TestCadViewRender::drawing() const
{
    return m_view->rootObject()->property("drawing").value<QObject *>();
}

quint64 TestCadViewRender::drawCalls()
{
    // The count is the last frame's; let a few frames pass after a change. Grabbed,
    // as each is drawn then: one that is only asked for with update() does not come
    // in time on a busy machine. Qt says the count a moment later, so ask for it with
    // QTRY_COMPARE (#811).
    for (int i = 0; i < 4; ++i) {
        m_view->grabWindow();
        QTest::qWait(30);
    }
    return m_view->rootObject()->property("stats").value<QObject *>()->property("drawCallCount")
        .toULongLong();
}

QImage TestCadViewRender::grab(const QString &name)
{
    // Qt Quick 3D builds shaders and uploads meshes on the frames it renders,
    // so the first grab is not the one to trust.
    QImage image;
    for (int frame = 0; frame < 3; ++frame) {
        QTest::qWait(30);
        image = m_view->grabWindow();
    }
    // A high-DPI window grabs at twice the size: compare at the logical size.
    image = image.convertToFormat(QImage::Format_RGB32)
                .scaled(kWidth, kHeight, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    keep(image, name);
    return image;
}

void TestCadViewRender::keep(const QImage &image, const QString &name) const
{
    const QByteArray dir = qgetenv("CLAY_TEST_IMAGE_DIR");
    if (!dir.isEmpty())
        image.save(QString::fromLocal8Bit(dir) + QStringLiteral("/cad3d_") + name
                   + QStringLiteral(".png"));
}

void TestCadViewRender::matchesStoredPicture()
{
    show(QUrl::fromLocalFile(QStringLiteral(CLAY_CAD3D_TEST_DATA "/scene.dxf")), kWidth, kHeight);
    const QImage actual = grab(QStringLiteral("scene"));
    const QString referencePath = QStringLiteral(CLAY_CAD3D_TEST_DATA "/scene.png");

    if (!qEnvironmentVariableIsEmpty("CLAY_CAD3D_UPDATE_PICTURE")) {
        QVERIFY(actual.save(referencePath));
        QSKIP(qPrintable(QStringLiteral("wrote the stored picture %1 - look at it before "
                                        "committing it")
                             .arg(referencePath)));
    }

    QImage reference(referencePath);
    QVERIFY2(!reference.isNull(), qPrintable(QStringLiteral("no stored picture at ") + referencePath));
    reference = reference.convertToFormat(QImage::Format_RGB32);
    QCOMPARE(reference.size(), actual.size());

    // Graphics cards and drivers round lighting and edges differently, so a
    // pixel counts as different only when a channel is off by more than 40
    // of 255, and the picture matches while at most 1 % of its pixels are.
    // A missing layer, a wrong colour, a flipped up axis or another framing
    // changes far more than that.
    QImage diff(actual.size(), QImage::Format_RGB32);
    int different = 0;
    for (int y = 0; y < actual.height(); ++y) {
        for (int x = 0; x < actual.width(); ++x) {
            const QRgb a = actual.pixel(x, y), r = reference.pixel(x, y);
            const int d = qMax(qAbs(qRed(a) - qRed(r)),
                               qMax(qAbs(qGreen(a) - qGreen(r)), qAbs(qBlue(a) - qBlue(r))));
            const bool off = d > 40;
            different += off ? 1 : 0;
            diff.setPixel(x, y, off ? qRgb(255, 0, 255) : qRgb(qGray(a) / 3, qGray(a) / 3, qGray(a) / 3));
        }
    }
    const double share = double(different) / (actual.width() * actual.height());
    if (share > 0.01) {
        const QString kept = m_dir.filePath(QStringLiteral("scene_actual.png"));
        actual.save(kept);
        diff.save(m_dir.filePath(QStringLiteral("scene_diff.png")));
        m_dir.setAutoRemove(false);
        QFAIL(qPrintable(QStringLiteral("%1 % of the pixels differ from the stored picture "
                                        "(at most 1 % may); what was drawn is %2, the "
                                        "difference in magenta beside it")
                             .arg(share * 100, 0, 'f', 2)
                             .arg(kept)));
    }
    keep(diff, QStringLiteral("scene_diff"));
}

void TestCadViewRender::switchingLayersChangesThePicture()
{
    show(QUrl::fromLocalFile(QStringLiteral(CLAY_CAD3D_TEST_DATA "/scene.dxf")), kWidth, kHeight);
    const QImage before = grab(QStringLiteral("all"));
    const int red = count(before, isRed);
    QVERIFY2(red > 1000, qPrintable(QStringLiteral("the red housing covers %1 pixels").arg(red)));
    // Cover is switched off in the file. Where the red housing meets the blue
    // roof, a few edge pixels blend to purple: a handful, not a cover.
    const int magentaBefore = count(before, isMagenta);
    QVERIFY2(magentaBefore < kWidth * kHeight / 100,
             qPrintable(QStringLiteral("with Cover off, %1 pixels are magenta").arg(magentaBefore)));

    QMetaObject::invokeMethod(drawing(), "setLayerVisible", Q_ARG(QVariant, QStringLiteral("Housing")),
                              Q_ARG(QVariant, false));
    const int redAfter = count(grab(QStringLiteral("no_housing")), isRed);
    QVERIFY2(redAfter < red / 20,
             qPrintable(QStringLiteral("with Housing off, %1 of %2 red pixels are left")
                            .arg(redAfter)
                            .arg(red)));

    QMetaObject::invokeMethod(drawing(), "setLayerVisible", Q_ARG(QVariant, QStringLiteral("Cover")),
                              Q_ARG(QVariant, true));
    const int magenta = count(grab(QStringLiteral("cover")), isMagenta);
    QVERIFY2(magenta > kWidth * kHeight / 5,
             qPrintable(QStringLiteral("with Cover on, only %1 pixels are magenta").arg(magenta)));
}

void TestCadViewRender::oneDrawCallForMeshesAndOneForLines()
{
    show({}, kWidth, kHeight);
    const quint64 empty = drawCalls();
    QCOMPARE(empty, quint64(0));

    m_view->rootObject()->setProperty(
        "source", QUrl::fromLocalFile(QStringLiteral(CLAY_CAD3D_TEST_DATA "/scene.dxf")));
    QTRY_VERIFY(m_view->rootObject()->property("framed").toBool());
    // Housing, Tower and Roof are meshes, Outline is line work, Cover is off.
    QTRY_COMPARE(drawCalls(), quint64(2));
    QMetaObject::invokeMethod(drawing(), "setLayerVisible", Q_ARG(QVariant, QStringLiteral("Outline")),
                              Q_ARG(QVariant, false));
    QTRY_COMPARE(drawCalls(), quint64(1));
    for (const char *layer : {"Housing", "Tower", "Roof"})
        QMetaObject::invokeMethod(drawing(), "setLayerVisible", Q_ARG(QVariant, QString::fromLatin1(layer)),
                                  Q_ARG(QVariant, false));
    QTRY_COMPARE(drawCalls(), quint64(0));
}

// Blocks turned, scaled another way in each direction, and mirrored: as copies of
// one mesh they look as they do merged into cells
void TestCadViewRender::copiesLookLikeCells()
{
    const QUrl plant = QUrl::fromLocalFile(QStringLiteral(CLAY_CAD_TEST_DATA "/plant-small.dxf"));
    show(plant, kWidth, kHeight);
    const int cells = m_view->rootObject()->property("pieces").toInt();
    const QImage merged = grab(QStringLiteral("plant_cells"));
    QObject *root = m_view->rootObject();
    root->setProperty("framed", false);
    root->setProperty("source", QUrl());
    QMetaObject::invokeMethod(root, "copies", Q_ARG(QVariant, 2));
    root->setProperty("source", plant);
    QTRY_VERIFY(root->property("framed").toBool());
    QVERIFY(root->property("pieces").toInt() > cells + 5);
    const QImage copied = grab(QStringLiteral("plant_copies"));
    int drawn = 0, different = 0;
    for (int y = 0; y < merged.height(); ++y)
        for (int x = 0; x < merged.width(); ++x) {
            const QRgb a = merged.pixel(x, y), b = copied.pixel(x, y);
            drawn += qGray(a) > 40 ? 1 : 0;
            different += qMax(qAbs(qRed(a) - qRed(b)), qMax(qAbs(qGreen(a) - qGreen(b)),
                                                            qAbs(qBlue(a) - qBlue(b)))) > 24 ? 1 : 0;
        }
    QVERIFY2(drawn > 2000, qPrintable(QString::number(drawn)));
    QVERIFY2(different < drawn / 100, qPrintable(QStringLiteral("%1 of %2").arg(different).arg(drawn)));
}

void TestCadViewRender::meshAndLinesShowTheSameColour()
{
    // grey.dxf: a square on GreyMesh and a line on GreyLines, both 128, 128,
    // 128. With Qt's default tone mapping, which turns linear light into the
    // sRGB a screen shows, both have to come out as the file's grey - the
    // mesh unlit, so only its colour counts. Unconverted, the mesh was 188.
    show({}, kWidth, kHeight);
    QObject *root = m_view->rootObject();
    root->setProperty("linearTonemap", true);
    root->setProperty("source", QUrl::fromLocalFile(QStringLiteral(CLAY_CAD3D_TEST_DATA "/grey.dxf")));
    QTRY_VERIFY(root->property("framed").toBool());
    QMetaObject::invokeMethod(root, "unlit");
    drawing()->setProperty("lineWidth", 8.0);

    const auto only = [this](const QString &shown, const QString &hidden) {
        QMetaObject::invokeMethod(drawing(), "setLayerVisible", Q_ARG(QVariant, shown),
                                  Q_ARG(QVariant, true));
        QMetaObject::invokeMethod(drawing(), "setLayerVisible", Q_ARG(QVariant, hidden),
                                  Q_ARG(QVariant, false));
    };
    int meshPixels = 0, linePixels = 0;
    only(QStringLiteral("GreyMesh"), QStringLiteral("GreyLines"));
    const int mesh = commonGrey(grab(QStringLiteral("grey_mesh")), &meshPixels);
    only(QStringLiteral("GreyLines"), QStringLiteral("GreyMesh"));
    const int line = commonGrey(grab(QStringLiteral("grey_lines")), &linePixels);

    qInfo().noquote() << QStringLiteral("grey 128: mesh %1 (%2 pixels), line %3 (%4 pixels)")
                             .arg(mesh).arg(meshPixels).arg(line).arg(linePixels);
    QVERIFY2(meshPixels > 2000 && linePixels > 100,
             qPrintable(QStringLiteral("the mesh covers %1 pixels, the line %2").arg(meshPixels)
                            .arg(linePixels)));
    QVERIFY2(qAbs(mesh - 128) <= 4 && qAbs(line - 128) <= 4 && qAbs(mesh - line) <= 4,
             qPrintable(QStringLiteral("the file's grey 128 is drawn as %1 on the mesh and %2 "
                                       "on the line").arg(mesh).arg(line)));
}

void TestCadViewRender::bench200kTriangles_data()
{
    // The fixture is the baseline: what the same window and the same
    // measurement give for a file of 88 triangles.
    QTest::addColumn<QString>("which");
    QTest::addColumn<int>("triangles");
    QTest::newRow("200k triangles") << QStringLiteral("bench") << 200000;
    QTest::newRow("fixture") << QStringLiteral("fixture") << 88;
}

void TestCadViewRender::bench200kTriangles()
{
    if (qEnvironmentVariableIsEmpty("CLAY_CAD3D_BENCH"))
        QSKIP("the 200,000 triangle measurement runs with CLAY_CAD3D_BENCH=1");
    QFETCH(QString, which);
    QFETCH(int, triangles);

    QString path = QStringLiteral(CLAY_CAD3D_TEST_DATA "/scene.dxf");
    if (which == QLatin1String("bench")) {
        path = m_dir.filePath(QStringLiteral("bench.dxf"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(benchFile());
    }
    show({}, 1280, 800);
    QSignalSpy swapped(m_view, &QQuickWindow::frameSwapped);

    // Load: from setting the source - reading, building the meshes and the
    // line batches all happen in that call - to the first frame shown after
    // the view said it was ready.
    QElapsedTimer timer;
    timer.start();
    m_view->rootObject()->setProperty("source", QUrl::fromLocalFile(path));
    const qint64 built = timer.elapsed();
    QTRY_VERIFY(m_view->rootObject()->property("framed").toBool());
    swapped.clear();
    QTRY_VERIFY_WITH_TIMEOUT(swapped.count() > 0, 10000);
    const qint64 shown = timer.elapsed();

    QObject *file = drawing()->property("file").value<QObject *>();
    QCOMPARE(file->property("triangleCount").toInt(), triangles);

    // Frames: the file turns on its own for five seconds, so every frame is
    // a new picture, and the time between two shown frames is measured.
    m_view->rootObject()->setProperty("spin", true);
    QTest::qWait(500);

    // frameSwapped comes from the render thread. The time is taken there, as
    // the frame is shown, into state the connection shares: a queued call
    // would stamp it whenever the main thread gets round to it, and could
    // still arrive after this function has returned.
    struct Frames
    {
        QMutex mutex;
        QElapsedTimer clock;
        std::vector<qint64> stamps;
    };
    auto frames = std::make_shared<Frames>();
    frames->stamps.reserve(2000);
    frames->clock.start();
    // What a frame cost, as View3D's statistics say, read on the main thread;
    // the receiver goes before the sums do, and calls queued for it with it.
    double renderSum = 0, renderMax = 0, gpuSum = 0, gpuMax = 0;
    int sampled = 0;
    QObject *stats = m_view->rootObject()->property("stats").value<QObject *>();
    auto receiver = std::make_unique<QObject>();
    const auto stamp = connect(m_view, &QQuickWindow::frameSwapped, m_view, [frames] {
        QMutexLocker lock(&frames->mutex);
        frames->stamps.push_back(frames->clock.nsecsElapsed());
    }, Qt::DirectConnection);
    connect(m_view, &QQuickWindow::frameSwapped, receiver.get(), [&] {
        const double render = stats->property("renderTime").toDouble();
        const double gpu = stats->property("lastCompletedGpuTime").toDouble();
        renderSum += render;
        renderMax = qMax(renderMax, render);
        gpuSum += gpu;
        gpuMax = qMax(gpuMax, gpu);
        ++sampled;
    }, Qt::QueuedConnection);
    QTest::qWait(5000);
    disconnect(stamp);
    receiver.reset();
    m_view->rootObject()->setProperty("spin", false);
    std::vector<qint64> stamps;
    {
        QMutexLocker lock(&frames->mutex);
        stamps = frames->stamps;
    }

    QVERIFY(stamps.size() > 10);
    std::vector<double> gaps;
    for (size_t i = 1; i < stamps.size(); ++i)
        gaps.push_back((stamps[i] - stamps[i - 1]) / 1e6);
    const double seconds = (stamps.back() - stamps.front()) / 1e9;
    const double fps = (stamps.size() - 1) / seconds;
    std::vector<double> sorted = gaps;
    std::sort(sorted.begin(), sorted.end());
    const double median = sorted[sorted.size() / 2];
    const double p99 = sorted[size_t(sorted.size() * 0.99)];
    const double worst = sorted.back();
    const auto slow = std::count_if(gaps.begin(), gaps.end(), [](double g) { return g > 25.0; });

    qInfo().noquote() << QStringLiteral(
        "bench, %17: %1 triangles, %2 line pieces; built in %3 ms, first frame at %4 ms; "
        "%5 frames in %6 s = %7 fps, frame gap median %8 ms, 99th percentile %9 ms, worst %10 ms, "
        "%11 gaps over 25 ms; render %18 ms a frame (worst %19), GPU %20 ms (worst %21); "
        "draw calls %12; %13 at %14 Hz, window %15 x %16")
                             .arg(triangles)
                             .arg(file->property("segmentCount").toInt())
                             .arg(built)
                             .arg(shown)
                             .arg(gaps.size())
                             .arg(seconds, 0, 'f', 2)
                             .arg(fps, 0, 'f', 1)
                             .arg(median, 0, 'f', 2)
                             .arg(p99, 0, 'f', 2)
                             .arg(worst, 0, 'f', 2)
                             .arg(slow)
                             .arg(stats->property("drawCallCount").toULongLong())
                             .arg(stats->property("graphicsApiName").toString())
                             .arg(m_view->screen()->refreshRate(), 0, 'f', 0)
                             .arg(m_view->width())
                             .arg(m_view->height())
                             .arg(QString::fromLatin1(QTest::currentDataTag()))
                             .arg(renderSum / qMax(1, sampled), 0, 'f', 2)
                             .arg(renderMax, 0, 'f', 2)
                             .arg(gpuSum / qMax(1, sampled), 0, 'f', 2)
                             .arg(gpuMax, 0, 'f', 2);

    // The issue's bar: loaded in under two seconds, and 60 pictures a second
    // held - 59 over five seconds allows the odd frame the system takes.
    QVERIFY2(shown < 2000, qPrintable(QStringLiteral("loading took %1 ms").arg(shown)));
    QVERIFY2(fps >= 59.0, qPrintable(QStringLiteral("%1 pictures per second").arg(fps)));
}

// Hand-rolled instead of QTEST_MAIN so the no-display case degrades to a skip
// rather than an abort, as in tst_poly3dwireframe.
int main(int argc, char *argv[])
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")
        && qEnvironmentVariableIsEmpty("DISPLAY")
        && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
#endif
    QGuiApplication app(argc, argv);
    TestCadViewRender tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_cadview3d_render.moc"
