// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "utilityfunctions.h"
#include "clayliveloader.h"
#include "clayinspector.h"
#include "mainwindow.h"
#include <claylifeline.h>
#include <clayutf8.h>
#include <session.h>
#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QQmlDebuggingEnabler>
#include <QQuickStyle>
#include <QtGlobal>

void applyCliArgsToLoader(QCommandLineParser& parser, ClayLiveLoader& loader)
{

    auto const isMessageMode = parser.isSet(MESSAGE_ARG);
    auto const sessionError = sessionArgsError(parser);
    if (!sessionError.isEmpty()) {
        ClayUtf8::printErr(sessionError);
        ::exit(1);
    }
    auto const isSbxMode = parser.isSet(DYN_IMPORT_DIR_ARG) ||
                     parser.isSet(SBX_ARG) ||
                     parser.isSet(JOIN_ARG) ||
                     parser.isSet(DYN_PLUGIN_ARG);
    if (isMessageMode) {
        auto const msg = parser.value(MESSAGE_ARG);
        loader.setAltMessage(msg);
    }
    else if (isSbxMode)
    {
        if (parser.isSet(DYN_IMPORT_DIR_ARG))
            loader.addDynImportDirs(parser.values(DYN_IMPORT_DIR_ARG));

        if (parser.isSet(SBX_ARG))
            loader.addSandboxes(parser.values(SBX_ARG));

        if (parser.isSet(WATCH_DIR_ARG))
            loader.addWatchDirs(parser.values(WATCH_DIR_ARG));

        if (parser.isSet(DYN_PLUGIN_ARG)) {
            for (auto const& val: parser.values(DYN_PLUGIN_ARG))
            {
                auto const dynPlugDirs = val.split(",");
                if (dynPlugDirs.length() != 2 || !QDir(dynPlugDirs[1]).exists())
                    parser.showHelp(1);
                loader.addDynPluginDir(dynPlugDirs[1]);
            }
        }

        auto const idx = parser.value(SBX_INDEX_ARG).toInt();
        if (!parser.isSet(JOIN_ARG))
            loader.setSbxIndex(idx == USE_FIRST_SBX_IDX ? 0 : idx);

        if (parser.isSet(INSTANCE_ARG))
            loader.setInstanceName(parser.value(INSTANCE_ARG));

        loader.setRestoreView(parser.isSet(RESTORE_VIEW_ARG));
        loader.setStartPaused(parser.isSet(PAUSED_ARG));
        loader.setXr(parser.isSet(XR_ARG));
        loader.setShares(parser.isSet(SHARE_ARG));
        loader.setSharesOverInternet(parser.isSet(INTERNET_ARG));
        if (parser.isSet(RELAY_ARG)) {
            QString error;
            loader.setRelay(RelaySettings::read(parser.value(RELAY_ARG), parser.values(SBX_ARG), &error));
            if (!error.isEmpty()) {
                ClayUtf8::printErr(error);
                ::exit(1);
            }
        }
        loader.setJoins(parser.isSet(JOIN_ARG));
        loader.setSessionName(parser.value(AS_ARG));
        if (parser.isSet(AGENT_ARG)) {
            QString error;
            loader.setAgent(AgentSettings::read(parser.value(AGENT_ARG), &error));
            if (!error.isEmpty()) {
                ClayUtf8::printErr(error);
                ::exit(1);
            }
        }

        if (parser.isSet(LAB_SRC_ARG)) {
            QString error;
            auto const importDir = labSourceImportDir(&error);
            if (importDir.isEmpty()) {
                ClayUtf8::printErr(error);
                ::exit(1);
            }
            loader.setLabSource(importDir, labSourceDir());
        }
    }
    else
        parser.showHelp(1);
}

class MsgHandlerWrapper {

public:
    static ClayLiveLoader* theLoader;

    static void customHandler(QtMsgType type, const QMessageLogContext &context, const QString &rawMsg)
    {
        const QString msg = HotReloadContainer::withoutReloadMarker(rawMsg);
        // UTF-8, as the dojo reads it, whatever the computer's language (#783)
        const QByteArray text = msg.toUtf8();
        auto* inspector = ClayInspector::current();

        switch (type) {
        case QtDebugMsg:
        {
            QString fileN(context.file);
            fileN = fileN.split("/").last().split(".").first();
            fprintf(stderr, "%s (%s::%s)\n", text.constData(), fileN.toUtf8().data(), context.function);
            theLoader->postMessage(msg);
            if (inspector) inspector->addLogMessage(msg, context.category);
        } break;
        case QtInfoMsg:
        {
            fprintf(stderr, "%s\n", text.constData());
            theLoader->postMessage(msg);
            if (inspector) inspector->addLogMessage(msg, context.category);
        } break;
        case QtWarningMsg:
            fprintf(stderr, "WARNING  %s (%s:%u, %s)\n", text.constData(), context.file, context.line, context.function);
            if (inspector) inspector->addWarning(msg, context.category);
            break;
        case QtCriticalMsg:
            fprintf(stderr, "ERROR  %s (%s:%u, %s)\n", text.constData(), context.file, context.line, context.function);
            if (inspector) inspector->addError(msg, context.category);
            break;
        case QtFatalMsg:
            fprintf(stderr, "FATAL  %s (%s:%u, %s)\n", text.constData(), context.file, context.line, context.function);
            abort();
        }
    }
};
ClayLiveLoader* MsgHandlerWrapper::theLoader = nullptr;

int main(int argc, char *argv[])
{
    ClayUtf8::setUp();
    ClayLifeline::follow();

    // Ensure that we don't use any cache for the QML files
    // as it is one of the main purposes of the live loader
    // to always use the source content
    qputenv("QML_DISABLE_DISK_CACHE", "1");

    // Fallback path for GPU timestamp collection so QQuick3DRenderStats can
    // report lastCompletedGpuTime even where the per-window graphics
    // configuration is not honored. Must be set before the RHI is created.
    qputenv("QSG_RHI_PROFILE", "1");
  
    QQmlDebuggingEnabler::enableDebugging(true);

    QApplication app(argc, argv);
    QCoreApplication::setApplicationName("ClayLiveLoader");
    QCoreApplication::setApplicationVersion(Session::build());

    QCommandLineParser parser;
    addCommonArgs(parser);
    parser.process(app);

    // Style needs to be set before any QML is loaded
    if (parser.isSet(GUI_STYLE_ARG)) {
        QQuickStyle::setStyle(parser.value(GUI_STYLE_ARG));
    }

    ClayLiveLoader liveLoader;
    MsgHandlerWrapper::theLoader = &liveLoader;
    qInstallMessageHandler(MsgHandlerWrapper::customHandler);

    applyCliArgsToLoader(parser, liveLoader);
    
    // Create and show the main window
    MainWindow mainWindow(&liveLoader);
    mainWindow.show();

    return app.exec();
}