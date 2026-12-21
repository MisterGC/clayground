// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): the probe app. Loads XrMain.qml (an XrView, for an OpenXR
// runtime: Meta's simulator, OXRSys, the Quest 3) or, with --desk, DeskMain.qml
// (the same scene in a window, one eye's size, for measuring on the Mac).
//
//   --scene card|voxel|mesh|comfort|scale|walls   which scene (default card)
//   --url <url>          load the scene from a URL instead (question 9)
//   --seconds <n>        quit after n seconds (0: run until closed)
//   --backend vulkan|opengl|metal   graphics API (question 7); Qt's default
//                        otherwise: OpenGL ES on Android, Metal on macOS
//   --unit <n>           scene units per metre for the scale scene (100 or 1)
//   --origin-scale <s>   scale of the XrOrigin (question 3)
//   --desk               window instead of XR; --size WxH, --shot <png>
//   --param <k=v>        free parameters a scene reads (repeatable)
//
// On the Quest the arguments come from the start intent:
//   adb shell am start -n <pkg>/<activity> --es applicationArguments "--scene voxel"
// Every line meant for the record starts with "xrprobe:", on stdout here and
// in logcat on Android.

#include <QtGui/QGuiApplication>
#include <QtQml/QQmlApplicationEngine>
#include <QtQml/QQmlContext>
#include <QtQuick/QQuickWindow>
#include <QtQuick/QQuickGraphicsConfiguration>
#include <QtCore/QTimer>
#include <QtCore/QVariantMap>
#include <cstdio>

class Probe : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString scene MEMBER scene CONSTANT)
    Q_PROPERTY(QString url MEMBER url CONSTANT)
    Q_PROPERTY(double seconds MEMBER seconds CONSTANT)
    Q_PROPERTY(double unit MEMBER unit CONSTANT)
    Q_PROPERTY(double originScale MEMBER originScale CONSTANT)
    Q_PROPERTY(QVariantMap params MEMBER params CONSTANT)
    Q_PROPERTY(QString backend MEMBER backend CONSTANT)
    Q_PROPERTY(QString shot MEMBER shot CONSTANT)
public:
    QString scene = "card";
    QString url;
    double seconds = 0;
    double unit = 100;
    double originScale = 1;
    QVariantMap params;
    QString backend;
    QString shot;

    Q_INVOKABLE QString param(const QString &key, const QString &fallback = {}) const
    {
        return params.value(key, fallback).toString();
    }
    Q_INVOKABLE void log(const QString &line) const
    {
        // qInfo reaches logcat on Android and stderr on the Mac
        qInfo("xrprobe: %s", qPrintable(line));
    }
    Q_INVOKABLE bool grab(QObject *windowObject, const QString &path) const
    {
        auto *w = qobject_cast<QQuickWindow *>(windowObject);
        if (!w)
            return false;
        return w->grabWindow().save(path);
    }
};

int main(int argc, char *argv[])
{
    Probe probe;
    bool desk = false;
    QSize size(1512, 1680);   // one eye of OXRSys's swapchain (#698)
    for (int i = 1; i < argc; ++i) {
        const QByteArray a = argv[i];
        auto next = [&]() -> QString { return i + 1 < argc ? QString::fromLocal8Bit(argv[++i]) : QString(); };
        if (a == "--scene") probe.scene = next();
        else if (a == "--url") probe.url = next();
        else if (a == "--seconds") probe.seconds = next().toDouble();
        else if (a == "--unit") probe.unit = next().toDouble();
        else if (a == "--origin-scale") probe.originScale = next().toDouble();
        else if (a == "--backend") probe.backend = next();
        else if (a == "--desk") desk = true;
        else if (a == "--shot") probe.shot = next();
        else if (a == "--size") {
            const QStringList wh = next().split('x');
            if (wh.size() == 2) size = QSize(wh[0].toInt(), wh[1].toInt());
        } else if (a == "--param") {
            const QString kv = next();
            const int eq = kv.indexOf('=');
            if (eq > 0) probe.params.insert(kv.left(eq), kv.mid(eq + 1));
        }
    }

    if (probe.backend == "vulkan")
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    else if (probe.backend == "opengl")
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    else if (probe.backend == "metal")
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Metal);

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName("xr_probe");
    QCoreApplication::setOrganizationName("clayground-spike");

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("Probe", &probe);
    engine.rootContext()->setContextProperty("deskSize", size);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { qInfo("xrprobe: root failed to load"); QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, &app,
                     [](const QList<QQmlError> &ws) {
                         for (const auto &w : ws)
                             qInfo("xrprobe: qml warning %s", qPrintable(w.toString()));
                     });
    qInfo("xrprobe: start scene=%s url=%s desk=%d backend=%s args=%d",
          qPrintable(probe.scene), qPrintable(probe.url), desk,
          qPrintable(probe.backend.isEmpty() ? QStringLiteral("default") : probe.backend), argc);

    engine.load(QUrl(desk ? QStringLiteral("qrc:/DeskMain.qml") : QStringLiteral("qrc:/XrMain.qml")));

    if (probe.seconds > 0)
        QTimer::singleShot(int(probe.seconds * 1000), &app, [] {
            qInfo("xrprobe: done");
            QCoreApplication::quit();
        });
    return app.exec();
}

#include "main.moc"
