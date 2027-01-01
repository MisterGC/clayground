// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A picture for the agent (#798) while the scene is in the headset of --xr: taken
// in the window that draws the headset's view, with the headset's eyes and the
// sky of the stage. A stand-in is the stage, and a window in place of the
// headset's draws it.

#include "agentoutcome.h"
#include "agentpicture.h"
#include "agentpresence.h"
#include "hotreloadcontainer.h"
#include "xrmode.h"

#include <agentfigure.h>

#include <QApplication>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

namespace {
// Ahead a wall that is red above and blue below, behind a green one. The one far
// away is beyond what the headset sees, and not beyond the sandbox's own camera.
const char* kSandbox = R"(import QtQuick
import QtQuick3D
Item {
    component Wall: Model {
        property color tint
        source: "#Rectangle"
        materials: PrincipledMaterial { baseColor: tint; lighting: PrincipledMaterial.NoLighting }
    }
    View3D {
        anchors.fill: parent
        camera: PerspectiveCamera { z: 600; clipFar: 20000 }
        environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#203040" }
        Wall { y: 250; z: -400; scale: Qt.vector3d(2, 2, 1); tint: "#ff0000" }
        Wall { y: 50; z: -400; scale: Qt.vector3d(2, 2, 1); tint: "#0000ff" }
        Wall { objectName: "back"; y: 150; z: 500; scale: Qt.vector3d(4, 4, 1); eulerRotation.y: 180; tint: "#00ff00" }
        Wall { z: -4000; scale: Qt.vector3d(200, 200, 1); tint: "#ff00ff" }
    }
}
)";

const char* kHeadset = R"(import QtQuick
import QtQuick3D
Item {
    property alias view: view
    View3D {
        id: view
        anchors.fill: parent
        environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: "#000000" }
        camera: PerspectiveCamera { y: 150; z: 100 }
    }
}
)";

// JPEG is not exact
bool isNear(const QColor& a, const QColor& b)
{
    return qAbs(a.red() - b.red()) < 24 && qAbs(a.green() - b.green()) < 24 && qAbs(a.blue() - b.blue()) < 24;
}
} // namespace

class TestXrPicture : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        if (QGuiApplication::platformName() == "offscreen" || QGuiApplication::platformName() == "minimal")
            QSKIP("nothing is drawn here");
        write("Sandbox.qml", kSandbox);
        write("Headset.qml", kHeadset);
        m_container = std::make_unique<HotReloadContainer>();
        m_container->resize(300, 200);
        m_container->show();
        m_xr = std::make_unique<XrMode>(m_container.get());
        m_xr->start();
        m_presence = std::make_unique<AgentPresence>(m_figure, m_container.get(), m_xr.get(), nullptr);
        m_pictures = std::make_unique<AgentPictures>(m_container.get(), m_xr.get(), m_presence.get());
        m_container->setSource(QUrl::fromLocalFile(m_dir.filePath("Sandbox.qml")));
        QVERIFY(m_xr->inHeadset());
        m_asker.inHeadset = true;
        m_asker.look = AgentLook{{0, 150, 100}, {}};
        m_pictures->setAsker([this] { return m_asker; });
    }

    void cleanupTestCase()
    {
        m_pictures.reset();
        m_presence.reset();
        m_headset.reset();
        m_xr.reset();
        m_container.reset();
    }

    void beforeTheHeadsetDraws()
    {
        const auto reply = picture({});
        QCOMPARE(reply["failed"], QJsonValue("noScene"));
        QVERIFY(!reply.contains("data"));

        m_headset = std::make_unique<QQuickWidget>(m_xr->engine(), nullptr);
        m_headset->setResizeMode(QQuickWidget::SizeRootObjectToView);
        m_headset->resize(400, 300);
        m_headset->setSource(QUrl::fromLocalFile(m_dir.filePath("Headset.qml")));
        QVERIFY(m_headset->rootObject());
        m_headset->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_headset.get()));
        auto* view = m_headset->rootObject()->property("view").value<QObject*>();
        QVERIFY(view->setProperty("importScene", QVariant::fromValue(m_xr->stage())));
        QTRY_VERIFY(isNear(at(m_headset->grabFramebuffer(), 0.5, 0.4), "#ff0000"));
        QVERIFY(m_xr->stage()->property("_still").value<QObject*>()->setProperty(
            "canvas", QVariant::fromValue(m_headset->quickWindow()->contentItem())));
    }

    void whatTheySee()
    {
        const QImage before = m_headset->grabFramebuffer();
        const auto reply = picture({});
        const QImage seen = imageOf(reply);
        QCOMPARE(seen.size(), QSize(1024, 768));
        QVERIFY2(isNear(at(seen, 0.5, 0.4), "#ff0000"), qPrintable(at(seen, 0.5, 0.4).name()));
        QVERIFY2(isNear(at(seen, 0.5, 0.6), "#0000ff"), qPrintable(at(seen, 0.5, 0.6).name()));
        // The sky of the sandbox, and nothing beyond what the headset sees
        for (const QPointF& corner : {QPointF(0.05, 0.05), QPointF(0.95, 0.95)}) {
            const QColor sky = at(seen, corner.x(), corner.y());
            QVERIFY2(isNear(sky, "#203040"), qPrintable(sky.name()));
        }
        QCOMPARE(reply["from"], QJsonValue(QJsonArray{0, 150, 100}));
        QCOMPARE(reply["way"], QJsonValue(QJsonArray{0, 0, -1}));
        // The headset's own picture is as it was, and nothing stays in its window
        QCOMPARE(m_headset->grabFramebuffer(), before);
        QCOMPARE(m_headset->quickWindow()->contentItem()->childItems().size(), 1);

        m_asker.look->gaze = QQuaternion::fromEulerAngles(0, 180, 0);
        const QImage behind = imageOf(picture({}));
        QVERIFY(isNear(at(behind, 0.5, 0.5), "#00ff00"));
        m_asker.look->gaze = {};
    }

    void aPlaceAndAThing()
    {
        const auto named = picture({{"from", QJsonArray{0, 150, 0}}, {"at", "back"}});
        QVERIFY2(isNear(at(imageOf(named), 0.5, 0.5), "#00ff00"), qPrintable(named["message"].toString()));
        // Farther away than the headset sees
        const QImage distant = imageOf(picture({{"from", QJsonArray{0, 250, 2000}}, {"at", QJsonArray{0, 250, -400}}}));
        QVERIFY2(isNear(at(distant, 0.5, 0.5), "#ff0000"), qPrintable(at(distant, 0.5, 0.5).name()));
    }

    // What the agent is told after a change (#799): the headset's pictures are
    // counted, as the window shows nothing of the scene
    void howManyPicturesTheHeadsetHas()
    {
        AgentOutcomes outcomes(m_container.get(), m_xr.get(), nullptr);
        QJsonObject told;
        connect(&outcomes, &AgentOutcomes::told, this, [&](const QString&, const QJsonObject& outcome) { told = outcome; });
        write("Sandbox.qml", QByteArray(kSandbox).replace("y: 250", "y: 260"));
        outcomes.changed("q1", "Sandbox.qml");
        m_container->hotReload();
        QTRY_VERIFY_WITH_TIMEOUT(!told.isEmpty(), 10000);
        QVERIFY(m_xr->inHeadset());
        QCOMPARE(told["result"], QJsonValue("loaded"));
        const auto rate = told["rate"].toObject();
        QVERIFY(rate["headset"].toInt() > 10);
        QVERIFY(!rate.contains("window"));
    }

private:
    void write(const char* name, const char* qml)
    {
        QFile file(m_dir.filePath(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(qml) < 0)
            qFatal("cannot write %s", name);
    }
    QJsonObject picture(const QJsonObject& wish)
    {
        QJsonObject out;
        m_pictures->take(wish, {}, [&](const QJsonObject& reply) { out = reply; });
        [[maybe_unused]] const bool came = QTest::qWaitFor([&] { return !out.isEmpty(); }, 10000);
        return out;
    }
    static QImage imageOf(const QJsonObject& reply)
    {
        return QImage::fromData(QByteArray::fromBase64(reply["data"].toString().toLatin1()));
    }
    // In parts of its size
    static QColor at(const QImage& image, double x, double y)
    {
        return image.pixelColor(int(image.width() * x), int(image.height() * y));
    }

    QTemporaryDir m_dir;
    AgentFigure m_figure;
    AgentPresence::Asker m_asker;
    std::unique_ptr<HotReloadContainer> m_container;
    std::unique_ptr<XrMode> m_xr;
    std::unique_ptr<AgentPresence> m_presence;
    std::unique_ptr<AgentPictures> m_pictures;
    std::unique_ptr<QQuickWidget> m_headset;
};

int main(int argc, char** argv)
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && qEnvironmentVariableIsEmpty("DISPLAY")
        && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QApplication app(argc, argv);
    TestXrPicture test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_xrpicture.moc"
