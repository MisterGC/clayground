// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QString>
#include <QCommandLineParser>

// HINT:
// The following arguments are processed by both the ClayDojo
// as well as the ClayLiveLoader - have a look at the description
// to better understand their purpose.

static constexpr const char* DYN_PLUGIN_ARG = "dynplugin";
static constexpr const char* DYN_PLUGIN_ARG_DESCR =
                      "Pair of directories specifying source and bin directory of the plugin."
                      "Format <src-dir>,<bin-dir>. <bin-dir> needs to be the import directory "
                      "otherwise the Sandbox won't be able to use the plugin.";

static constexpr const char* DYN_IMPORT_DIR_ARG = "import";
static constexpr const char* DYN_IMPORT_DIR_ARG_DESCR =
                      "Adds a directory that contains parts of a QML App that "
                      "may change while the app is running. This can be a part "
                      "with used QML files as well as a dir containing a plugin.";

static constexpr const char* WATCH_DIR_ARG = "watch";
static constexpr const char* WATCH_DIR_ARG_DESCR =
                      "Watches a directory the sandbox reads files from - "
                      "sounds, images, drawings - also one outside the "
                      "sandbox's own: a change to a file in it reloads the "
                      "sandbox. It is watched only, never put on the QML "
                      "import path.";

static constexpr const char* SBX_ARG = "sbx";
static constexpr const char* SBX_ARG_DESCR =
                      "Adds the specified qml file as a loadable Sandbox. "
                      "It's directory get added as an import directory if the "
                      "sandbox is activated (see sbxindex).";

static constexpr const char* SBX_INDEX_ARG = "sbxindex";
static constexpr const char* SBX_INDEX_ARG_DESCR =
                      "Specifies which of the sandboxes "
                      "should be used - if not specified, the first "
                      "import directory containing a Sandbox.qml wins."
                      "Index has to be within [0;numOfSbxs-1].";
static constexpr int  USE_FIRST_SBX_IDX = -1;
static constexpr int  USE_NONE_SBX_IDX = -2;

static constexpr const char* MESSAGE_ARG = "message";
static constexpr const char* MESSAGE_ARG_DESCR =
                      "When this arg is set, the specified message is shown instead of "
                      "of loading any Sandbox, all dynamic import directories are ignored in this case too.";

static constexpr const char* GUI_STYLE_ARG = "guistyle";
static constexpr const char* STYLE_ARG_DESCR = "Sets the GUI style of the Qt Quick App.";

static constexpr const char* INSTANCE_ARG = "instance";
static constexpr const char* INSTANCE_ARG_DESCR =
                      "Names this loader instance and scopes the inspector "
                      "protocol to .clay/inspect/i/<name>/ so several "
                      "instances of the same sandbox can run side by side.";

static constexpr const char* PAUSED_ARG = "paused";
static constexpr const char* PAUSED_ARG_DESCR =
                      "Starts with the time control paused, before the sandbox "
                      "root exists, so no frame ticker runs before the first "
                      "request: a stepped run gets a lab whose clock never "
                      "advanced, without a reload to reach one.";

static constexpr const char* XR_ARG = "xr";
static constexpr const char* XR_ARG_DESCR =
                      "Shows the sandbox's 3D scene in a VR headset and keeps "
                      "hot reload: a save changes the scene around you, and you "
                      "stay where you stand. Goes through the VR runtime "
                      "XR_RUNTIME_JSON names, else the system's. Without one the "
                      "sandbox shows in its window.";

static constexpr const char* SHARE_ARG = "share";
static constexpr const char* SHARE_ARG_DESCR =
                      "Opens a session on this Wi-Fi and shows a code of twelve "
                      "digits. Whoever you give it to sees the sandbox on their "
                      "own computer or headset, and every change you save. The "
                      "files of the sandbox's folder go to them, except hidden "
                      "ones and those git ignores.";

static constexpr const char* INTERNET_ARG = "internet";
static constexpr const char* INTERNET_ARG_DESCR =
                      "With --share: a session over the internet instead of the "
                      "Wi-Fi, with a code of eighteen digits. A meeting server "
                      "on the internet brings the two of you together and "
                      "learns the first six digits and your two addresses.";

static constexpr const char* RELAY_ARG = "relay";
static constexpr const char* RELAY_ARG_DESCR =
                      "With --share --internet: a relay server that passes the "
                      "data on where a network lets no direct connection come "
                      "about. The file says in JSON its address and your login "
                      "there. Whoever joins needs neither.";

static constexpr const char* JOIN_ARG = "join";
static constexpr const char* JOIN_ARG_DESCR =
                      "Joins somebody's session: asks for its code, says whose "
                      "it is, and shows their sandbox once you agree. It is a "
                      "program from their computer that runs here with your "
                      "rights. Takes no --sbx.";

static constexpr const char* AS_ARG = "as";
static constexpr const char* AS_ARG_DESCR =
                      "Your name in a session, instead of your login name.";

static constexpr const char* AGENT_ARG = "agent";
static constexpr const char* AGENT_ARG_DESCR =
                      "Lets you talk to an agent about the sandbox: hold Option "
                      "(Alt), ask, let go, and hear the answer. The file says in "
                      "JSON where the agent's service and a speech service on "
                      "this computer are, and which voice each language has.";

static constexpr const char* LAB_SRC_ARG = "lab-src";
static constexpr const char* LAB_SRC_ARG_DESCR =
                      "Loads Clayground.Lab from its source directory "
                      "(plugins/clay_lab) instead of the copy compiled into the "
                      "plugin, so an edit to the lab kernel is live on the next "
                      "reload - no rebuild, no restart. Needs a build tree.";

static constexpr const char* RESTORE_VIEW_ARG = "restore-view";
static constexpr const char* RESTORE_VIEW_ARG_DESCR =
                      "Comes back to the view the last loader of the sandbox "
                      "saved (.clay/inspect/view-state.json): the scenario, sim "
                      "time, running lesson, selection and camera. The dojo "
                      "passes it to every child after its first, so a rebuild "
                      "or a crash keeps the place; given to the dojo, its first "
                      "child comes back too.";

static constexpr const char* LIVE_LOADER_CAT = "ClayLiveLoad";

/** Wait this time (in ms) until reacting on file change
 *  events, so that multiple events within short time period are treated as one. */
static constexpr int RAPID_CHANGE_CATCHTIME = 50;

void addCommonArgs(QCommandLineParser &parser);
// Why --share and --join cannot be taken as they were given, or empty
QString sessionArgsError(const QCommandLineParser &parser);

// What --lab-src points at, both fixed by the build tree: the directory to put
// first on the import path (it holds Clayground/Lab/qmldir, written by
// cmake/claysourcemodule.cmake) and the kernel's source directory, which a
// live loader has to watch. Empty, with *error saying why, when the import
// directory is not there - a moved or installed binary has no source tree.
QString labSourceImportDir(QString* error = nullptr);
QString labSourceDir();
