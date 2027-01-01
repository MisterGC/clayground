// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "utilityfunctions.h"
#include "claydojo.h"
#include "claylifeline.h"
#include "claystorage.h"
#include "clayutf8.h"
#include "quitonsignal.h"
#include "relaysettings.h"
#include "session.h"
#include "sessioncode.h"
#include <agentsettings.h>
#include <QTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QFontDatabase>
#include <QDir>
#include <QCoreApplication>
#include <QDebug>
#include <QCommandLineParser>

// Returns false when the command line is unusable. The dojo forwards its own
// arguments verbatim to clayliveloader, so anything it accepts here but does
// not understand fails in the child instead - which used to mean a child that
// printed usage to stdout, exited 0, and got respawned with backoff forever
// while the HUD reported all systems up (issue #166). Fail at the front door.
bool processCmdLineArgs(const QGuiApplication& app, ClayDojo& restarter)
{
    QCommandLineParser parser;
    addCommonArgs(parser);
    parser.process(app);

    auto const stray = parser.positionalArguments();
    if (!stray.isEmpty()) {
        ClayUtf8::printErr("ClayDojo: unexpected argument '" + stray.first() + "'.");
        if (stray.first().endsWith(".qml", Qt::CaseInsensitive))
            ClayUtf8::printErr(QString("ClayDojo: a sandbox is registered with --")
                               + SBX_ARG + " " + stray.first());
        ClayUtf8::printErr(parser.helpText());
        return false;
    }

    auto const sessionError = sessionArgsError(parser);
    if (!sessionError.isEmpty()) {
        ClayUtf8::printErr("ClayDojo: " + sessionError);
        return false;
    }
    // Here, and not only in the loader it is handed on to, which would be
    // started again and again (#166)
    if (parser.isSet(AGENT_ARG)) {
        QString error;
        AgentSettings::read(parser.value(AGENT_ARG), &error);
        if (!error.isEmpty()) {
            ClayUtf8::printErr("ClayDojo: " + error);
            return false;
        }
    }
    if (parser.isSet(RELAY_ARG)) {
        QString error;
        RelaySettings::read(parser.value(RELAY_ARG), parser.values(SBX_ARG), &error);
        if (!error.isEmpty()) {
            ClayUtf8::printErr("ClayDojo: " + error);
            return false;
        }
    }
    // One code for as long as the dojo runs: a loader it starts again, after a
    // rebuild or a crash, takes the friends back in (#743)
    if (parser.isSet(SHARE_ARG)) {
        const auto given = SessionCode::read(qEnvironmentVariable("CLAY_SESSION_CODE"));
        QString code = given.code.isEmpty() ? SessionCode::make() : given.code;
        if (parser.isSet(INTERNET_ARG))
            code.prepend(given.find.isEmpty() ? SessionCode::makeFind() : given.find);
        qputenv("CLAY_SESSION_CODE", code.toLatin1());
        qputenv("CLAY_SESSION_SECRET", SessionCode::makeTag().toLatin1());
    }

    if (parser.isSet(DYN_PLUGIN_ARG)) {
        for (auto const& val: parser.values(DYN_PLUGIN_ARG))
        {
            qDebug() << "Found dynplugin" << val;
            auto const dynPlugDirs = val.split(",");
            if (dynPlugDirs.length() != 2) parser.showHelp();
            restarter.addDynPluginDepedency(dynPlugDirs[0], dynPlugDirs[1]);
        }
    }
    if (parser.isSet(SBX_ARG)) {
        for (auto const& sbx: parser.values(SBX_ARG)) {
            // A sandbox that isn't there registers no directory, so the dojo
            // would supervise nothing and write no dojo.json - invisible from
            // the outside. Say it here instead.
            if (!restarter.addSandboxDir(sbx)) {
                ClayUtf8::printErr("ClayDojo: sandbox file not found: " + sbx);
                return false;
            }
        }
    }
    return true;
}

int main(int argc, char *argv[])
{
    ClayUtf8::setUp();
    ClayLifeline::hold();

    // Fallback path for GPU timestamp collection; inherited by the spawned
    // clayliveloader child so QQuick3DRenderStats can report GPU times.
    qputenv("QSG_RHI_PROFILE", "1");

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("ClayDojo");
    QGuiApplication::setApplicationVersion(Session::build());
    quitOnSignal();

    // Declared before the engine so it outlives it: the engine's QML binds to
    // it until the engine is gone, and a dojo destroyed first turned every
    // ClayDojo binding into a TypeError on shutdown (#408).
    ClayDojo dojo;
    QQmlApplicationEngine engine;
    // Absolute, off the binary rather than off the working directory. The
    // relative form below only resolves when the dojo is launched from
    // build/bin, so every documented invocation - all of which run it from
    // the repo root - found no Clayground modules at all and loaded a blank
    // white sandbox. clayrender always did it this way; these did not.
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    engine.addImportPath("qml");
    ClayScene::applyStorageDir(&engine);

    if (!processCmdLineArgs(app, dojo))
        return 1;
    engine.rootContext()->setContextProperty("ClayDojo", &dojo);
    // Instead of "Monospace", which macOS does not have (#408).
    engine.rootContext()->setContextProperty("ClayFixedFont", QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
    engine.load(QUrl("qrc:/clayground/main.qml"));

    QTimer::singleShot(0, &dojo, SLOT(run()));

    return app.exec();
}
