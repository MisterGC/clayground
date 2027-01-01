// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A Limb3D in a rendered frame (#803). The mesh itself is held by
// tst_limb3dgeometry; what is held here is that it gets to the renderer: a limb
// that bends is seen and picked where it is now, and not where it was.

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

// The trunk of the manual, seen from its side: +z, its front, is to the left
const char *kScene = R"(
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
Item {
    id: root
    property real lift: 0
    function met(y, z) {
        return view.rayPick(Qt.vector3d(300, y, z), Qt.vector3d(-1, 0, 0)).objectHit === trunk;
    }
    function onScreen(y, z) {
        const p = view.mapFrom3DScene(Qt.vector3d(0, y, z));
        return Qt.point(p.x, p.y);
    }
    View3D {
        id: view
        anchors.fill: parent
        renderMode: View3D.Underlay
        environment: SceneEnvironment { clearColor: "#0000ff"; backgroundMode: SceneEnvironment.Color }
        camera: PerspectiveCamera { position: Qt.vector3d(400, 110, 50); eulerRotation.y: 90 }
        DirectionalLight { eulerRotation.y: 90 }
        // Qt's own, with the limb's material: what a computer without a graphics
        // card does not show of this one says nothing about the limb
        Model {
            source: "#Sphere"
            position: Qt.vector3d(0, 110, -80)
            scale: Qt.vector3d(0.3, 0.3, 0.3)
            materials: PrincipledMaterial { baseColor: "#ff0000"; roughness: 0.9 }
        }
        Limb3D {
            id: trunk
            points: [Qt.vector3d(0, 200, 0), Qt.vector3d(0, 160, 15), Qt.vector3d(0, 110, 20),
                     Qt.vector3d(0, 60, 20), Qt.vector3d(0, 20, 25)]
            radii: [28, 22, 16, 12, 9]
            bend: [Qt.vector3d(-30 * root.lift, 0, 0), Qt.vector3d(-35 * root.lift, 0, 0),
                   Qt.vector3d(-35 * root.lift, 0, 0), Qt.vector3d(-30 * root.lift, 0, 0)]
            pickable: true
            color: "#ff0000"
        }
    }
}
)";

} // namespace

class TestLimb3DRender : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void isSeenAndPickedWhereItIsBentTo();
    void cleanupTestCase() { delete m_view; }

private:
    bool met(double y, double z);
    QColor colorAt(const QImage &image, double y, double z);
    static bool isRed(const QColor &c) { return c.red() > 100 && c.blue() < 100; }

    QTemporaryDir m_dir;
    QQmlEngine m_engine;
    QQuickView *m_view = nullptr;
};

void TestLimb3DRender::initTestCase()
{
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("what is drawn can only be checked in a real render - this platform plugin has no "
              "GPU surface and draws View3D content blank");
    m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    QFile file(m_dir.filePath("scene.qml"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(kScene);
    file.close();
    m_view = new QQuickView(&m_engine, nullptr);
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(600, 600);
    m_view->setColor(QColor(0, 0, 255));
    m_view->setSource(QUrl::fromLocalFile(file.fileName()));
    QStringList messages;
    for (const QQmlError &error : m_view->errors())
        messages << error.toString();
    QVERIFY2(m_view->status() == QQuickView::Ready, qPrintable(messages.join('\n')));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view));
}

bool TestLimb3DRender::met(double y, double z)
{
    QVariant hit;
    QMetaObject::invokeMethod(m_view->rootObject(), "met", Q_RETURN_ARG(QVariant, hit),
                              Q_ARG(QVariant, y), Q_ARG(QVariant, z));
    return hit.toBool();
}

QColor TestLimb3DRender::colorAt(const QImage &image, double y, double z)
{
    QVariant at;
    QMetaObject::invokeMethod(m_view->rootObject(), "onScreen", Q_RETURN_ARG(QVariant, at),
                              Q_ARG(QVariant, y), Q_ARG(QVariant, z));
    const QPoint pixel = (at.toPointF() * image.width() / m_view->width()).toPoint();
    return image.pixelColor(pixel);
}

void TestLimb3DRender::isSeenAndPickedWhereItIsBentTo()
{
    // Height and way to the front of a place on the trunk as it hangs, and of one
    // on it when it is lifted; there and back, as an animal does it
    bool drawn = true;
    for (const double lift : {0.0, 1.0, 0.0}) {
        m_view->rootObject()->setProperty("lift", lift);
        QImage image;
        for (int frame = 0; frame < 3; ++frame) {
            QTest::qWait(20);
            image = m_view->grabWindow();
        }
        const bool up = lift > 0;
        const QByteArray at = up ? "lifted" : "hanging";
        QVERIFY2(met(170, 90) == up, at + ": a ray, in front");
        QVERIFY2(met(60, 20) == !up, at + ": a ray, below");

        const QColor sphere = colorAt(image, 110, -80), front = colorAt(image, 170, 90), below = colorAt(image, 60, 20);
        const QByteArray colors = QStringLiteral(": in front %1, below %2, the sphere %3")
                                      .arg(front.name(), below.name(), sphere.name()).toUtf8();
        if (!isRed(sphere)) {
            drawn = false;
            qInfo().noquote() << "Qt's own sphere is not seen -" << at + colors;
            continue;
        }
        QVERIFY2(isRed(front) == up && isRed(below) == !up, at + colors);
    }
    if (!drawn)
        QSKIP("the rays met the limb where it is, and the picture says nothing: this graphics API "
              "does not show Qt's own sphere with the same material and light");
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
    TestLimb3DRender tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_limb3d_render.moc"
