// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The picture check for ComfortVignette3D (#669): the hole's size measured in
// a rendered frame, at rest, at walking speed and during a smooth turn.
//
// The scene is a white background seen through a camera with a 120 degree
// vertical view, the vignette inside it, and a Locomotion3D that moves the
// camera's room. White, because the cover is black: a pixel's luminance is
// then exactly how clear it is, and the hole's edge - the angle off the
// centre where the cover is half drawn - is where a ray from the centre
// first drops below one half. That angle has a size in pixels the test can
// work out: focal * tan(holeAngle), with focal = (height / 2) / tan(60).
//
// The scene imports the plugin's QML sources by directory, so the test needs
// no compiled plugin.

#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QQuickView>
#include <QTemporaryDir>
#include <QTest>
#include <QtMath>

namespace {

constexpr int kViewSize = 400;
constexpr double kFieldOfView = 120.0;

double luminance(QRgb pixel)
{
    return (0.2126 * qRed(pixel) + 0.7152 * qGreen(pixel) + 0.0722 * qBlue(pixel)) / 255.0;
}

QString sceneSource()
{
    return QStringLiteral(R"(
import QtQuick
import QtQuick3D
import "%1"

Item {
    id: root
    property alias walker: walker
    property alias vignette: vignette
    property alias wall: wall

    function run(seconds) {
        const n = Math.round(seconds * 60)
        for (let i = 0; i < n; ++i) {
            walker.step(1 / 60)
            vignette.step(1 / 60)
        }
    }

    View3D {
        anchors.fill: parent
        camera: head
        environment: SceneEnvironment {
            clearColor: "white"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.NoAA
            tonemapMode: SceneEnvironment.TonemapModeNone
        }

        Node {
            id: room
            PerspectiveCamera {
                id: head
                position: walker.headPosition
                rotation: walker.headRotation
                fieldOfView: %2
                clipNear: 5
                clipFar: 1000
                ComfortVignette3D {
                    id: vignette
                    locomotion: walker
                    running: false
                }
                // A grey wall nearer to the eye than the shell, as one walked
                // along at the body's radius is; it moves with the head so a
                // walk cannot leave it behind. Hidden unless a test shows it.
                Model {
                    id: wall
                    visible: false
                    source: "#Rectangle"
                    z: -12
                    scale: Qt.vector3d(10, 10, 1)
                    materials: PrincipledMaterial {
                        baseColor: Qt.rgba(0.6, 0.6, 0.6, 1)
                        lighting: PrincipledMaterial.NoLighting
                    }
                }
            }
        }

        Locomotion3D {
            id: walker
            origin: room
            running: false
            showArc: false
        }
    }
}
)")
        .arg(QUrl::fromLocalFile(QStringLiteral(CANVAS3D_QML_DIR)).toString())
        .arg(kFieldOfView);
}

} // namespace

class TestComfortVignetteRender : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void restCoversNothing();
    void walkingNarrowsToTheStrength_data();
    void walkingNarrowsToTheStrength();
    void smoothTurnNarrowsByItsRate_data();
    void smoothTurnNarrowsByItsRate();
    void opensAgainAtRest();
    void gridLookShowsFaintLines();
    void nearWallStaysBehindTheCover();
    void fadeCoversTheWholeView_data();
    void fadeCoversTheWholeView();

private:
    QObject *walker() const;
    QObject *vignette() const;
    void run(double seconds);
    QImage grab(const QString &name);
    // Pixels from the centre along (dx, dy) until the picture drops below
    // half clear, or -1 when it never does inside the picture.
    double edgeDistance(const QImage &image, double dx, double dy) const;
    double expectedRadius(const QImage &image, double angleDeg) const;
    void checkRound(const QImage &image, double angleDeg, const char *what);

    QTemporaryDir m_dir;
    QString m_scenePath;
    QQuickView *m_view = nullptr;
};

void TestComfortVignetteRender::initTestCase()
{
    // Without a GPU surface a View3D draws nothing, and an empty frame would
    // read as "nothing covered" - say so and stop instead.
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("the vignette can only be measured in a real render - this platform plugin "
              "has no GPU surface and draws View3D content blank");

    QVERIFY(m_dir.isValid());
    m_scenePath = m_dir.filePath(QStringLiteral("scene.qml"));
    QFile file(m_scenePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(sceneSource().toUtf8());
}

void TestComfortVignetteRender::init()
{
    m_view = new QQuickView;
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setColor(Qt::white);
    m_view->resize(kViewSize, kViewSize);
    m_view->setSource(QUrl::fromLocalFile(m_scenePath));
    QStringList messages;
    for (const QQmlError &error : m_view->errors())
        messages << error.toString();
    QVERIFY2(m_view->status() == QQuickView::Ready,
             qPrintable(QStringLiteral("scene would not build: ") + messages.join('\n')));
    m_view->show();
    QVERIFY2(QTest::qWaitForWindowExposed(m_view),
             "the render window was never exposed - no window system?");
}

void TestComfortVignetteRender::cleanup()
{
    delete m_view;
    m_view = nullptr;
}

QObject *TestComfortVignetteRender::walker() const
{
    return m_view->rootObject()->property("walker").value<QObject *>();
}

QObject *TestComfortVignetteRender::vignette() const
{
    return m_view->rootObject()->property("vignette").value<QObject *>();
}

void TestComfortVignetteRender::run(double seconds)
{
    QMetaObject::invokeMethod(m_view->rootObject(), "run", Q_ARG(QVariant, seconds));
}

QImage TestComfortVignetteRender::grab(const QString &name)
{
    // Qt Quick 3D builds shaders and uploads the mesh on the frames it
    // renders, so the first grab is not the one to trust.
    QImage image;
    for (int frame = 0; frame < 3; ++frame) {
        QTest::qWait(30);
        image = m_view->grabWindow();
    }
    // Point CLAY_TEST_IMAGE_DIR at a directory to keep what was drawn.
    const QByteArray dumpDir = qgetenv("CLAY_TEST_IMAGE_DIR");
    if (!dumpDir.isEmpty())
        image.save(QString::fromLocal8Bit(dumpDir) + QStringLiteral("/vignette_") + name
                   + QStringLiteral(".png"));
    return image.convertToFormat(QImage::Format_RGB32);
}

double TestComfortVignetteRender::edgeDistance(const QImage &image, double dx, double dy) const
{
    const double len = std::hypot(dx, dy);
    dx /= len;
    dy /= len;
    const double cx = image.width() / 2.0;
    const double cy = image.height() / 2.0;
    double previous = 1.0;
    for (double t = 0.0;; t += 1.0) {
        const int x = int(std::floor(cx + dx * t));
        const int y = int(std::floor(cy + dy * t));
        if (x < 0 || y < 0 || x >= image.width() || y >= image.height())
            return -1.0;
        const double l = luminance(image.pixel(x, y));
        if (l < 0.5) {
            // Between this pixel and the last, where it crossed one half.
            const double f = (previous - 0.5) / qMax(1e-6, previous - l);
            return t - 1.0 + f;
        }
        previous = l;
    }
}

double TestComfortVignetteRender::expectedRadius(const QImage &image, double angleDeg) const
{
    const double focal = (image.height() / 2.0) / std::tan(qDegreesToRadians(kFieldOfView / 2));
    return focal * std::tan(qDegreesToRadians(angleDeg));
}

void TestComfortVignetteRender::checkRound(const QImage &image, double angleDeg, const char *what)
{
    const double expected = expectedRadius(image, angleDeg);
    // Two pixels of the picture's own scale: a high-DPI grab has twice as many.
    const double tolerance = 2.0 * image.height() / kViewSize;
    const struct { double dx, dy; const char *name; } rays[] = {
        { 1, 0, "right" }, { -1, 0, "left" }, { 0, 1, "down" }, { 0, -1, "up" },
        { 1, 1, "lower right" }, { -1, -1, "upper left" }
    };
    for (const auto &ray : rays) {
        const double measured = edgeDistance(image, ray.dx, ray.dy);
        QVERIFY2(measured > 0,
                 qPrintable(QStringLiteral("%1: towards the %2 the picture never drops below half "
                                           "clear - the hole should end %3 px from the centre")
                                .arg(what, ray.name).arg(expected, 0, 'f', 1)));
        QVERIFY2(std::abs(measured - expected) <= tolerance,
                 qPrintable(QStringLiteral("%1: towards the %2 the hole ends %3 px from the "
                                           "centre, expected %4 px (%5 degrees)")
                                .arg(what, ray.name)
                                .arg(measured, 0, 'f', 1)
                                .arg(expected, 0, 'f', 1)
                                .arg(angleDeg)));
    }
}

void TestComfortVignetteRender::restCoversNothing()
{
    run(0.5);
    QCOMPARE(vignette()->property("narrowing").toDouble(), 0.0);
    const QImage image = grab(QStringLiteral("rest"));
    double darkest = 1.0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            darkest = qMin(darkest, luminance(image.pixel(x, y)));
    QVERIFY2(darkest > 0.97,
             qPrintable(QStringLiteral("at rest something is covered: darkest pixel %1")
                            .arg(darkest)));
}

void TestComfortVignetteRender::walkingNarrowsToTheStrength_data()
{
    QTest::addColumn<QString>("strength");
    QTest::addColumn<double>("angle");
    QTest::newRow("low") << "low" << 55.0;
    QTest::newRow("medium") << "medium" << 45.0;
    QTest::newRow("high") << "high" << 35.0;
}

void TestComfortVignetteRender::walkingNarrowsToTheStrength()
{
    QFETCH(QString, strength);
    QFETCH(double, angle);
    vignette()->setProperty("strength", strength);
    walker()->setProperty("moveStick", QVariant::fromValue(QVector2D(0, 1)));
    run(0.5);
    const QImage image = grab(QStringLiteral("walk_") + strength);

    // The render happened at all: the corner is fully covered.
    QVERIFY2(luminance(image.pixel(1, 1)) < 0.05,
             qPrintable(QStringLiteral("walking at full speed, the corner of the view is not "
                                       "covered (luminance %1) - was the shell drawn?")
                            .arg(luminance(image.pixel(1, 1)))));
    checkRound(image, angle, qPrintable(QStringLiteral("walking, ") + strength));
}

void TestComfortVignetteRender::smoothTurnNarrowsByItsRate_data()
{
    QTest::addColumn<double>("stick");
    QTest::addColumn<double>("angle");
    // 90 degrees a second narrows as far as walking at full speed; half the
    // rate (0.575 on the stick, with speed by stick) half as far.
    QTest::newRow("full rate") << 1.0 << 35.0;
    QTest::newRow("half rate") << 0.575 << 55.0;
}

void TestComfortVignetteRender::smoothTurnNarrowsByItsRate()
{
    QFETCH(double, stick);
    QFETCH(double, angle);
    vignette()->setProperty("strength", QStringLiteral("high"));
    walker()->setProperty("turnMode", QStringLiteral("smooth"));
    walker()->setProperty("speedByStick", true);
    walker()->setProperty("turnStick", stick);
    run(0.5);
    const QImage image = grab(QStringLiteral("turn_%1").arg(stick));
    checkRound(image, angle, qPrintable(QStringLiteral("smooth turn, stick %1").arg(stick)));
}

void TestComfortVignetteRender::opensAgainAtRest()
{
    walker()->setProperty("moveStick", QVariant::fromValue(QVector2D(0, 1)));
    run(0.5);
    walker()->setProperty("moveStick", QVariant::fromValue(QVector2D(0, 0)));
    // A third of the 300 ms it takes to open: two thirds narrowed, so the
    // hole is a third of the way from 45 to the open 75 degrees.
    run(0.1);
    checkRound(grab(QStringLiteral("opening")), 55.0, "a third open");
    run(0.2);
    const QImage image = grab(QStringLiteral("opened"));
    QVERIFY2(luminance(image.pixel(1, 1)) > 0.97,
             qPrintable(QStringLiteral("300 ms after stopping the corner is still covered "
                                       "(luminance %1)")
                            .arg(luminance(image.pixel(1, 1)))));
}

void TestComfortVignetteRender::gridLookShowsFaintLines()
{
    walker()->setProperty("moveStick", QVariant::fromValue(QVector2D(0, 1)));
    vignette()->setProperty("strength", QStringLiteral("high"));

    // In the fully covered part only: past the hole and its soft edge.
    const auto coveredStats = [this](const QImage &image, double *brightest, double *lineShare) {
        const double inner = expectedRadius(image, 35.0 + 10.0 / 2 + 2);
        const double cx = image.width() / 2.0, cy = image.height() / 2.0;
        int covered = 0, lines = 0;
        *brightest = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (std::hypot(x + 0.5 - cx, y + 0.5 - cy) < inner)
                    continue;
                const double l = luminance(image.pixel(x, y));
                ++covered;
                if (l > 0.08)
                    ++lines;
                *brightest = qMax(*brightest, l);
            }
        }
        *lineShare = covered ? double(lines) / covered : 0;
    };

    run(0.5);
    double brightest, share;
    coveredStats(grab(QStringLiteral("black")), &brightest, &share);
    QVERIFY2(brightest < 0.03,
             qPrintable(QStringLiteral("the black look is not black: brightest covered pixel %1")
                            .arg(brightest)));

    vignette()->setProperty("look", QStringLiteral("grid"));
    coveredStats(grab(QStringLiteral("grid")), &brightest, &share);
    QVERIFY2(brightest > 0.15 && brightest < 0.6,
             qPrintable(QStringLiteral("the grid's lines should be faint: brightest covered "
                                       "pixel %1, expected between 0.15 and 0.6")
                            .arg(brightest)));
    QVERIFY2(share > 0.01 && share < 0.3,
             qPrintable(QStringLiteral("the grid should be lines on black: %1 of the covered "
                                       "pixels are lit, expected between 1 and 30 percent")
                            .arg(share * 100, 0, 'f', 1)));
}

// A wall nearer to the eye than the shell - 12 units against a radius of 20 -
// must still be covered: the cover is what hides the side of the view, and a
// viewer sliding along a wall has it right there (#669 review).
void TestComfortVignetteRender::nearWallStaysBehindTheCover()
{
    QObject *wall = m_view->rootObject()->property("wall").value<QObject *>();
    QVERIFY(wall);
    wall->setProperty("visible", true);
    QVERIFY2(vignette()->property("radius").toDouble() > 12.0,
             "the wall has to be nearer than the shell for this to mean anything");
    walker()->setProperty("moveStick", QVariant::fromValue(QVector2D(0, 1)));
    run(0.5);
    const QImage image = grab(QStringLiteral("near_wall"));
    const double centre = luminance(image.pixel(image.width() / 2, image.height() / 2));
    QVERIFY2(centre > 0.2 && centre < 0.8,
             qPrintable(QStringLiteral("the grey wall is not in the hole (centre luminance %1), "
                                       "so this case says nothing").arg(centre)));
    // Medium narrows to 45 degrees with a 10 degree soft edge, so from 50
    // degrees out the view is covered. The wall cuts the shell at
    // acos(12 / 20) = 53 degrees: a cover that the wall can draw over shows
    // grey wall between 50 and 53 degrees, and the corners stay black.
    const double r = expectedRadius(image, 51.0);
    const double cx = image.width() / 2.0, cy = image.height() / 2.0;
    const struct { double dx, dy; } rays[] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (const auto &ray : rays) {
        const QPoint p(int(cx + ray.dx * r), int(cy + ray.dy * r));
        QVERIFY2(luminance(image.pixel(p)) < 0.05,
                 qPrintable(QStringLiteral("a wall 12 units from the eye shows over the cover 51 "
                                           "degrees off the centre, at (%1, %2): luminance %3")
                                .arg(p.x()).arg(p.y()).arg(luminance(image.pixel(p)))));
    }
}

// Hand-rolled instead of QTEST_MAIN so the no-display case degrades to a skip
// rather than an abort, as in tst_poly3dwireframe.
// The teleport's fade in a headset: the whole view, the hole included, at any
// strength, with no grid left in it (#672).
void TestComfortVignetteRender::fadeCoversTheWholeView_data()
{
    QTest::addColumn<QString>("strength");
    QTest::addColumn<bool>("walking");
    QTest::newRow("at rest") << "high" << false;
    QTest::newRow("narrowing off") << "off" << false;
    QTest::newRow("while walking") << "high" << true;
}

void TestComfortVignetteRender::fadeCoversTheWholeView()
{
    QFETCH(QString, strength);
    QFETCH(bool, walking);
    vignette()->setProperty("strength", strength);
    vignette()->setProperty("look", QStringLiteral("grid"));
    if (walking)
        walker()->setProperty("moveStick", QVariant::fromValue(QVector2D(0, 1)));
    run(0.5);

    vignette()->setProperty("fade", 0.5);
    QImage image = grab(QStringLiteral("fade_half"));
    const double centre = luminance(image.pixel(image.width() / 2, image.height() / 2));
    QVERIFY2(std::abs(centre - 0.5) < 0.03,
             qPrintable(QStringLiteral("half faded, the centre has luminance %1, expected 0.5")
                            .arg(centre)));

    vignette()->setProperty("fade", 1.0);
    image = grab(QStringLiteral("fade_full"));
    double brightest = 0.0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            brightest = qMax(brightest, luminance(image.pixel(x, y)));
    QVERIFY2(brightest < 0.01,
             qPrintable(QStringLiteral("fully faded, something still shows: brightest pixel %1")
                            .arg(brightest)));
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
    QGuiApplication app(argc, argv);
    TestComfortVignetteRender tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_comfortvignette_render.moc"
