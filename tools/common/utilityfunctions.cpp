// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "utilityfunctions.h"

#include <QFileInfo>

void addCommonArgs(QCommandLineParser &parser)
{
    parser.addVersionOption();
    parser.addOption({DYN_PLUGIN_ARG, DYN_PLUGIN_ARG_DESCR, "directory-pair"});
    parser.addOption({DYN_IMPORT_DIR_ARG, DYN_IMPORT_DIR_ARG_DESCR, "directory", "<working directory>"});
    parser.addOption({WATCH_DIR_ARG, WATCH_DIR_ARG_DESCR, "directory"});
    parser.addOption({SBX_ARG, SBX_ARG_DESCR, "file-path", "<none>"});
    parser.addOption({SBX_INDEX_ARG, SBX_INDEX_ARG_DESCR, "index", QString::number(USE_FIRST_SBX_IDX)});
    parser.addOption({MESSAGE_ARG, MESSAGE_ARG_DESCR, "N/A"});
    parser.addOption({GUI_STYLE_ARG, STYLE_ARG_DESCR, "style-name"});
    parser.addOption({INSTANCE_ARG, INSTANCE_ARG_DESCR, "name"});
    parser.addOption({LAB_SRC_ARG, LAB_SRC_ARG_DESCR});
    parser.addOption({RESTORE_VIEW_ARG, RESTORE_VIEW_ARG_DESCR});
    parser.addOption({PAUSED_ARG, PAUSED_ARG_DESCR});
    parser.addOption({XR_ARG, XR_ARG_DESCR});
    parser.addOption({SHARE_ARG, SHARE_ARG_DESCR});
    parser.addOption({INTERNET_ARG, INTERNET_ARG_DESCR});
    parser.addOption({RELAY_ARG, RELAY_ARG_DESCR, "file"});
    parser.addOption({JOIN_ARG, JOIN_ARG_DESCR});
    parser.addOption({AS_ARG, AS_ARG_DESCR, "name"});
    parser.addOption({AGENT_ARG, AGENT_ARG_DESCR, "file"});
}

QString sessionArgsError(const QCommandLineParser &parser)
{
    if (parser.isSet(JOIN_ARG) && (parser.isSet(SBX_ARG) || parser.isSet(SHARE_ARG)))
        return QStringLiteral("--join shows somebody else's sandbox: leave out --sbx and --share");
    if (parser.isSet(SHARE_ARG) && !parser.isSet(SBX_ARG))
        return QStringLiteral("--share needs the sandbox to share: --sbx <file>");
    if (parser.isSet(INTERNET_ARG) && !parser.isSet(SHARE_ARG))
        return QStringLiteral("--internet goes with --share. Whoever joins needs no option: the code says it");
    if (parser.isSet(RELAY_ARG) && !parser.isSet(INTERNET_ARG))
        return QStringLiteral("--relay goes with --share --internet. Whoever joins needs none of their own");
    // The agent would work in a folder of somebody else's files
    if (parser.isSet(AGENT_ARG) && parser.isSet(JOIN_ARG))
        return QStringLiteral("--agent talks about your own sandbox: it does not go with --join");
    return {};
}

QString labSourceImportDir(QString* error)
{
    const QString dir = QStringLiteral(CLAY_LAB_SRC_IMPORT_DIR);
    if (!QFileInfo::exists(dir + QStringLiteral("/Clayground/Lab/qmldir"))) {
        if (error)
            *error = QStringLiteral("--lab-src: no %1/Clayground/Lab/qmldir - "
                                    "build the ClayLabSource target (part of "
                                    "the default build)").arg(dir);
        return {};
    }
    return dir;
}

QString labSourceDir()
{
    return QStringLiteral(CLAY_LAB_SRC_DIR);
}
