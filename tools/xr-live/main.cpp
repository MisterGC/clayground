// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The app on the headset that shows a sandbox from the Mac and changes it when
// a file is saved there (#676). quest-run --sbx builds, installs and starts it.
//
// Started without it, from the headset's library, it joins the session of a dojo
// on the same Wi-Fi (#743), or over the internet (#796): joining.h.
//
// It runs whatever it is sent. So it is an app of its own, never for testers
// (DEVELOPMENT in clay_app). Over the cable it takes files from this device's own
// address only, where adb brings them, and only with the word quest-run started
// it with; in a session only from who has the code, and after a question.

#include "joining.h"
#include "livescene.h"
#include "livesource.h"

#include <clayground_app_cfg.h>

#include <QCommandLineParser>
#include <QDebug>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QStandardPaths>
#include <memory>

int main(int argc, char* argv[])
{
    // Every version is new to Qt; keeping what it compiled only fills the disk
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    QGuiApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.addOption({QStringLiteral("live"), QStringLiteral("The address quest-run serves at."),
                      QStringLiteral("url")});
    parser.addOption({QStringLiteral("word"), QStringLiteral("What the server wants to hear; else "
                      "from CLAY_LIVE_WORD, where a process list does not show it."),
                      QStringLiteral("word")});
    // As the Dojo has them from its surroundings, which an app in a headset has
    // not (#796)
    parser.addOption({QStringLiteral("meeting"), QStringLiteral("The meeting server of sessions over the "
                      "internet, in place of the usual one."), QStringLiteral("url")});
    parser.addOption({QStringLiteral("stun"), QStringLiteral("The STUN server for them, or none."),
                      QStringLiteral("address")});
    parser.addOption({QStringLiteral("network-log"), QStringLiteral("Write what the connection library does "
                      "into the log, with the addresses and keys of the connection (#869).")});
    parser.parse(app.arguments());
    if (parser.isSet(QStringLiteral("meeting")))
        qputenv("CLAY_SESSION_MEETING", parser.value(QStringLiteral("meeting")).toUtf8());
    if (parser.isSet(QStringLiteral("stun")))
        qputenv("CLAY_SESSION_STUN", parser.value(QStringLiteral("stun")).toUtf8());
    if (parser.isSet(QStringLiteral("network-log")))
        qputenv("CLAY_NETWORK_LOG", "1");

    QQmlEngine engine;
    engine.addImportPath(QStringLiteral(":/"));
#ifndef Q_OS_ANDROID
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
#endif
    QQmlComponent component(&engine, QStringLiteral("xr_live"), QStringLiteral("LiveStage"));
    if (!component.isReady()) {
        qCritical().noquote() << component.errorString();
        return 1;
    }
    // The automatic test of every app: it is all there, and no headset is asked
    if (QGuiApplication::platformName() == QLatin1String("minimal"))
        return 0;

    std::unique_ptr<QObject> stage(component.create());
    if (!stage) {
        qCritical().noquote() << component.errorString();
        return 1;
    }
    QVariant works;
    QMetaObject::invokeMethod(stage.get(), "works", Q_RETURN_ARG(QVariant, works));
    if (!works.toBool()) {
        qCritical() << "xr-live: no VR runtime answers";
        return 1;
    }

    qInfo().noquote() << "xr-live: Clayground" << Session::build();
    const QUrl server(parser.value(QStringLiteral("live")));
    const QString kept = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (!parser.isSet(QStringLiteral("live"))) {
        LiveScene scene(stage.get());
        Joining joining(stage.get(), &engine, &scene, kept + QStringLiteral("/session"));
        const int code = app.exec();
        scene.clear();
        return code;
    }
    const QByteArray word = parser.isSet(QStringLiteral("word"))
        ? parser.value(QStringLiteral("word")).toUtf8() : qgetenv("CLAY_LIVE_WORD");
    if (!HttpCarrier::isAllowed(server) || word.isEmpty()) {
        qWarning() << "xr-live: not started by quest-run --sbx";
        stage->setProperty("message", QStringLiteral(
            "This app shows a sandbox from your computer. Start it there:\n\n"
            "tools/quest-run/quest-run --sbx path/Sandbox.qml"));
        return app.exec();
    }

    LiveScene scene(stage.get());
    HttpCarrier carrier(server);
    LiveSource source(&carrier, word, kept + QStringLiteral("/sandbox"));

    // The most pressing thing first
    QString problem;
    auto tell = [&] {
        QString text = problem;
        if (!source.connected())
            text = scene.root() ? QStringLiteral("The computer does not answer. This is the last scene "
                                                 "that came over.")
                                : QStringLiteral("Waiting for the sandbox from your computer.");
        else if (source.needsInstall())
            text = QStringLiteral("Clayground's own code changed, and it is built into this app. End "
                                  "quest-run and start it again: it installs a new one.") + (problem.isEmpty() ? QString() : "\n\n" + problem);
        stage->setProperty("message", text);
    };
    QObject::connect(&source, &LiveSource::ready, &scene, [&](const QString& folder, const QString& entry) {
        scene.setName(source.scene());
        scene.load(folder, entry);
    });
    QObject::connect(&source, &LiveSource::connectedChanged, &scene, tell);
    QObject::connect(&source, &LiveSource::needsInstallChanged, &scene, tell);
    QString shown;
    QObject::connect(&scene, &LiveScene::shown, &source, [&](const QString& folder) {
        shown = folder;
        problem.clear();
        source.keepOnly(shown);
        tell();
    });
    QObject::connect(&scene, &LiveScene::failed, &source, [&](const QString& why) {
        problem = why + (scene.root() ? QStringLiteral("\n\nThis is the last scene that worked.")
                                      : QString());
        source.keepOnly(shown);
        tell();
    });

    tell();
    source.start();
    const int code = app.exec();
    scene.clear();
    return code;
}
