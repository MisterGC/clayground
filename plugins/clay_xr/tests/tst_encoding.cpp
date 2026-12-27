// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// XrScene.encodesColors (#736): whether the graphics hardware makes sRGB of what
// a shader writes for a headset. A headset's picture is an sRGB texture, and Qt
// hands it on in a different way for each graphics API. This draws into such a
// texture, handed over as Qt 6.11 does it for a headset, looks at what is in it
// afterwards and holds the property to that.
//
// Run with the platform's own graphics API and with OpenGL, which a Quest uses.

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickGraphicsDevice>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTest>
#include <rhi/qrhi.h>

#include <memory>

namespace {

// Writes 0.2: 51 of 255 when it is left alone, 124 when it is encoded
const char *kScene = R"(
import QtQuick
import QtQuick3D
import Clayground.Xr

Item {
    width: 64; height: 64
    readonly property bool encodes: probe.encodes
    View3D {
        anchors.fill: parent
        environment: SceneEnvironment { clearColor: "black"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera { z: 100 }
        Model {
            source: "#Rectangle"
            scale: Qt.vector3d(10, 10, 1)
            materials: CustomMaterial { shadingMode: CustomMaterial.Unshaded; fragmentShader: "fifth.frag" }
        }
    }
    EyeProbe { id: probe }
}
)";
const char *kFragment = "void MAIN() { FRAGCOLOR = vec4(0.2, 0.2, 0.2, 1.0); }\n";

} // namespace

class TestEncoding : public QObject
{
    Q_OBJECT

private slots:
    void whatTheHardwareDoesIsWhatThePropertySays();
};

void TestEncoding::whatTheHardwareDoesIsWhatThePropertySays()
{
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
        QSKIP("needs a GPU, which this platform plugin has none of");

    QTemporaryDir dir;
    for (const auto &[name, text] : {std::pair{"scene.qml", kScene}, std::pair{"fifth.frag", kFragment}}) {
        QFile file(dir.filePath(QString::fromLatin1(name)));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }

    const QSize size(64, 64);
    QQuickRenderControl control;
    QQuickWindow window(&control);
    window.setColor(Qt::black);
    window.resize(size);

    QQmlEngine engine;
    engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
    QQmlComponent component(&engine, QUrl::fromLocalFile(dir.filePath("scene.qml")));
    const std::unique_ptr<QObject> made(component.create());
    auto *root = qobject_cast<QQuickItem *>(made.get());
    QVERIFY2(root, qPrintable(component.errorString()));
    root->setParentItem(window.contentItem());
    QVERIFY(control.initialize());

    // As a headset's runtime makes it
    QRhi *rhi = control.rhi();
    const std::unique_ptr<QRhiTexture> texture(rhi->newTexture(QRhiTexture::RGBA8, size, 1,
        QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource | QRhiTexture::sRGB));
    QVERIFY(texture->create());
    // As qopenxrgraphics_opengles.cpp and qopenxrgraphics_metal.mm hand it on:
    // OpenGL is told a format without sRGB, Metal the texture's own
    const quint64 object = texture->nativeTexture().object;
    QQuickRenderTarget target;
    switch (rhi->backend()) {
#if QT_CONFIG(opengl)
    case QRhi::OpenGLES2:
        target = QQuickRenderTarget::fromOpenGLTexture(uint(object), 0x8058 /* GL_RGBA8 */, size, 1);
        break;
#endif
#ifdef Q_OS_MACOS
    case QRhi::Metal:
        target = QQuickRenderTarget::fromMetalTexture(reinterpret_cast<MTLTexture *>(quintptr(object)),
                                                      71 /* MTLPixelFormatRGBA8Unorm_sRGB */, size, 1);
        break;
#endif
    default:
        QSKIP("a graphics API this test cannot hand a texture to");
    }
    window.setRenderTarget(target);

    QRhiReadbackResult result;
    for (int frame = 0; frame < 3; ++frame) {
        QCoreApplication::processEvents();
        control.polishItems();
        control.beginFrame();
        control.sync();
        control.render();
        QRhiResourceUpdateBatch *batch = rhi->nextResourceUpdateBatch();
        batch->readBackTexture({texture.get()}, &result);
        control.commandBuffer()->resourceUpdate(batch);
        control.endFrame();
    }
    QCOMPARE(result.data.size(), 64 * 64 * 4);
    const int written = uchar(result.data.at((32 * 64 + 32) * 4));
    QVERIFY2(std::abs(written - 51) < 4 || std::abs(written - 124) < 4, qPrintable(QString::number(written)));
    QCOMPARE(root->property("encodes").toBool(), written > 90);
    // What this is about: a Quest leaves the colours alone, Meta's simulator on
    // a Mac does not
    QCOMPARE(written > 90, rhi->backend() == QRhi::Metal);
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
    TestEncoding tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_encoding.moc"
