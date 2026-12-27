// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What XrStage takes over is drawn (#700), measured in a rendered frame without
// a headset: a plain view shows the stage's scene in place of the headset's,
// and rays meet it.
// The scenes come from windows and engines of their own, as the loader's do,
// and each is shown right after the handover, which draws it at once. Box3D
// and what hangs on the camera are the two things that went missing when the
// handover came too late or left the view's hold on its camera in place.

#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

namespace {

const char *kStage = R"(
import QtQuick
import QtQuick3D
import Clayground.Xr
Item {
    property alias stage: stage
    function meets(x, y) { return headset.pick(x, y).objectHit !== null; }
    XrStage { id: stage; comfort.storeName: ""; askAtFirstStart: false }
    View3D {
        id: headset
        anchors.fill: parent
        importScene: stage
        camera: eye
        environment: SceneEnvironment { clearColor: "black"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera { id: eye; z: 200; fieldOfView: 60 }
    }
}
)";

// A box to the left and, on the camera, a box to the right
const char *kSandbox = R"(
import QtQuick
import QtQuick3D
import Clayground.Canvas3D
Item {
    property alias view: view
    View3D {
        id: view
        anchors.fill: parent
        camera: cam
        environment: SceneEnvironment { clearColor: "white" }
        DirectionalLight { brightness: 1.0 }
        Box3D { x: -50; y: -25; width: 50; height: 50; depth: 50; color: "%1"; showEdges: false; pickable: true }
        Node {
            PerspectiveCamera {
                id: cam
                z: 200
                Box3D {
                    position: Qt.vector3d(50, -25, -200)
                    width: 50; height: 50; depth: 50; color: "%1"; showEdges: false; pickable: true
                }
            }
        }
    }
}
)";

} // namespace

class TestHandover : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void eachSceneShowsInTurn();

private:
    QString write(const QString &name, const QString &qml);
    std::unique_ptr<QQuickView> load(const QString &file);
    QTemporaryDir m_dir;
};

void TestHandover::initTestCase()
{
    // Without a GPU surface a View3D draws nothing
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("the handover can only be checked in a real render - this platform plugin has no "
              "GPU surface and draws View3D content blank");
    QVERIFY(m_dir.isValid());
}

QString TestHandover::write(const QString &name, const QString &qml)
{
    QFile file(m_dir.filePath(name));
    if (!file.open(QIODevice::WriteOnly))
        qFatal("cannot write %s", qPrintable(file.fileName()));
    file.write(qml.toUtf8());
    return file.fileName();
}

std::unique_ptr<QQuickView> TestHandover::load(const QString &file)
{
    auto view = std::make_unique<QQuickView>();
    view->engine()->addImportPath(QStringLiteral(QML_IMPORT_DIR));
    view->setResizeMode(QQuickView::SizeRootObjectToView);
    view->resize(400, 400);
    view->setSource(QUrl::fromLocalFile(file));
    for (const QQmlError &error : view->errors())
        qWarning() << error.toString();
    return view;
}

void TestHandover::eachSceneShowsInTurn()
{
    auto headset = load(write(QStringLiteral("stage.qml"), QString::fromLatin1(kStage)));
    QCOMPARE(headset->status(), QQuickView::Ready);
    auto *stage = headset->rootObject()->property("stage").value<QObject *>();
    QVERIFY(stage);
    headset->show();
    QVERIFY(QTest::qWaitForWindowExposed(headset.get()));

    std::unique_ptr<QQuickView> shown;
    const QStringList colors{QStringLiteral("red"), QStringLiteral("blue"), QStringLiteral("red")};
    for (int i = 0; i < colors.size(); ++i) {
        const QString text = QString::fromLatin1(kSandbox).arg(colors[i]);
        auto next = load(write(QStringLiteral("scene%1.qml").arg(i), text));
        QCOMPARE(next->status(), QQuickView::Ready);
        // The order of the loader: the old scene goes, the new one moves in,
        // and only then its window draws
        QVERIFY(QMetaObject::invokeMethod(stage, "letGo"));
        shown.reset();
        shown = std::move(next);
        QVERIFY(QMetaObject::invokeMethod(
            stage, "takeOver", Q_ARG(QVariant, shown->rootObject()->property("view")),
            Q_ARG(QVariant, i == 0)));
        shown->show();
        QVERIFY(QTest::qWaitForWindowExposed(shown.get()));

        QImage image;
        for (int frame = 0; frame < 3; ++frame) {
            QTest::qWait(30);
            image = headset->grabWindow().convertToFormat(QImage::Format_RGB32);
        }
        const QByteArray dumpDir = qgetenv("CLAY_TEST_IMAGE_DIR");
        if (!dumpDir.isEmpty())
            image.save(QString::fromLocal8Bit(dumpDir) + QStringLiteral("/handover_%1.png").arg(i));
        // 50 to the side at 200 ahead, in a view of 60 degrees
        const int off = int(image.width() * 0.2165);
        const int middle = image.height() / 2;
        const QColor box(image.pixel(image.width() / 2 - off, middle));
        const QColor held(image.pixel(image.width() / 2 + off, middle));
        const bool red = colors[i] == QLatin1String("red");
        for (const QColor &c : {box, held}) {
            const int own = red ? c.red() : c.blue(), other = red ? c.blue() : c.red();
            QVERIFY2(own > other + 60,
                     qPrintable(QStringLiteral("scene %1 is %2: the box is %3, what the camera carries %4")
                                    .arg(i).arg(colors[i], box.name(), held.name())));
        }
        // Rays, too: a teleport and the walls depend on them
        const int half = headset->width() / 2, side = int(headset->width() * 0.2165);
        for (const int x : {half - side, half + side}) {
            QVariant meets;
            QVERIFY(QMetaObject::invokeMethod(headset->rootObject(), "meets",
                                              Q_RETURN_ARG(QVariant, meets), Q_ARG(QVariant, x),
                                              Q_ARG(QVariant, headset->height() / 2)));
            QVERIFY2(meets.toBool(), qPrintable(QStringLiteral("a ray at %1 of %2 meets nothing in scene %3")
                                                    .arg(x).arg(headset->width()).arg(i)));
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
    QGuiApplication app(argc, argv);
    TestHandover tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_handover.moc"
