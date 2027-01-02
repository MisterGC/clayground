// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <agentsettings.h>
#include <relaysettings.h>
#include <cadstore.h>
#include <claydwgconverter.h>
#include <claydwgwriter.h>
#include <clayfilesysobserver.h>
#include <dojoignore.h>
#include <utilityfunctions.h>
#include <QFileSystemWatcher>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QUrl>

class ClayLiveLoader: public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUrl sandboxUrl READ sandboxUrl NOTIFY sandboxUrlChanged)
    Q_PROPERTY(QString sandboxDir READ sandboxDir NOTIFY sandboxDirChanged)
    Q_PROPERTY(QStringList sandboxes READ sandboxes NOTIFY sandboxesChanged)
    Q_PROPERTY(QString altMessage READ altMessage NOTIFY altMessageChanged)
    // What the guide says is held to talk to the agent; empty without --agent
    Q_PROPERTY(QString talkKey READ talkKey CONSTANT)
    Q_PROPERTY(int numRestarts READ numRestarts NOTIFY restarted)

public:
    explicit ClayLiveLoader(QObject *parent = nullptr);
    ~ClayLiveLoader();

    QUrl sandboxUrl() const;
    QString sandboxDir() const;
    void setSbxIndex(int sbxIdx);
    void addSandboxes(const QStringList &sbxFiles);
    QStringList sandboxes() const;
    void addDynImportDirs(const QStringList &dirs);
    // --watch (#461): directories the sandbox reads files from, watched for
    // changes and nothing else - not put on the import path.
    void addWatchDirs(const QStringList &dirs);
    void addDynPluginDir(const QString& path);
    QString altMessage() const;
    void setAltMessage(const QString &altMessage);
    QString instanceName() const;
    void setInstanceName(const QString &name);
    // --restore-view (#569): the first load comes back to the view the last
    // process saved for the sandbox.
    bool restoreView() const { return restoreView_; }
    void setRestoreView(bool on) { restoreView_ = on; }
    // --paused (#572): the time control starts paused, before the first root
    bool startPaused() const { return startPaused_; }
    void setStartPaused(bool paused) { startPaused_ = paused; }
    // --xr (#700): the sandbox's 3D scene shows in a VR headset
    bool xr() const { return xr_; }
    void setXr(bool on) { xr_ = on; }
    // --share and --join (#743): this sandbox is shown to others, or somebody
    // else's here. --as names the person at this computer.
    bool shares() const { return shares_; }
    void setShares(bool on) { shares_ = on; }
    // --internet (#796): with the first, not only on this Wi-Fi
    bool sharesOverInternet() const { return sharesOverInternet_; }
    void setSharesOverInternet(bool on) { sharesOverInternet_ = on; }
    // --relay (#797): what whoever cannot be reached directly goes through. Not
    // valid without it.
    const RelaySettings& relay() const { return relay_; }
    void setRelay(const RelaySettings& settings) { relay_ = settings; }
    bool joins() const { return joins_; }
    void setJoins(bool on);
    QString sessionName() const { return sessionName_; }
    void setSessionName(const QString& name) { sessionName_ = name; }
    // --agent (#761): where the services are that somebody talks to an agent
    // through. Not valid without it.
    const AgentSettings& agent() const { return agent_; }
    void setAgent(const AgentSettings& settings) { agent_ = settings; }
    QString talkKey() const;
    // The one sandbox there is, or none for an empty name. Its folder is not
    // watched: whoever writes it says when it is complete.
    void showOnly(const QString& sbxFile);
    int numRestarts() const;
    // Makes a .dwg of a scene that is saved (#857)
    ClayDwgWriter& dwgWriter() { return dwgWriter_; }
    // Where CAD files are kept ready to draw (#856)
    CadStore& cadStore() { return cadStore_; }
    // --lab-src (#570): the directory put first on every engine's import path
    // and the kernel source directory watched for edits; empty when not set.
    void setLabSource(const QString& importDir, const QString& sourceDir);
    QString labSrcImportDir() const { return labSrcImportDir_; }
    QString labSrcDir() const { return labSrcDir_; }
    void postMessage(const QString& message);

public slots:
    void restartSandbox(uint8_t sbxIdx);

signals:
    void sandboxUrlChanged();
    void sandboxDirChanged();
    void sandboxesChanged();
    void altMessageChanged();
    void restarted();
    void messagePosted(const QString& message);

private slots:
    void onFileChanged(const QString& path);
    void onFileAdded(const QString& path);
    void onFileRemoved(const QString& path);
    void onTimeToRestart();

private:
    void addDynImportDir(const QString& path);
    void setSbxUrl(const QUrl &url);
    bool isQmlPlugin(const QString &path) const;
    bool restartIfDifferentSbx(const QString &path);
    // True for a path under no sandbox's folder: in a watched directory or
    // beside a .dwg
    bool isOutsideSandboxes(const QString &path) const;

private:
    void reloadIgnoreFor(const QString &sandboxDir);
    void keepCad();
    // Watch a .dwg a CadFile asked for: the file itself when it is there,
    // else the nearest folder above it that is, until it shows up.
    void watchDwg(const QString &dwg);
    void onAwaitedDirChanged();
    void bakeShaders(const QString &sandboxDir);

    ClayFileSysObserver fileObserver_;
    // Converts a .dwg a sandbox names (#665). Its program is read from the
    // environment when the loader starts, never from the sandbox.
    ClayDwgConverter dwg_;
    CadStore cadStore_;
    // The same for the other way round
    ClayDwgWriter dwgWriter_;
    // .dwg files asked for that did not exist yet, and the folders watched
    // for them - not recursively, and apart from fileObserver_, so a new file
    // there reloads only when it is one of these.
    QSet<QString> awaitedDwgs_;
    QFileSystemWatcher awaitedDirs_;
    DojoIgnore ignore_;
    // The built-in noise rules alone, for a path outside the sandbox's
    // folder - in a watched directory - where ignore_ never matches.
    DojoIgnore noise_;
    QString ignoreFile_;
    QVector<QUrl> allSbxs_;
    int sbxIdx_ = USE_NONE_SBX_IDX;
    QTimer reload_;
    QString altMessage_;
    QString instanceName_;
    bool restoreView_ = false;
    bool startPaused_ = false;
    bool xr_ = false;
    bool shares_ = false;
    bool sharesOverInternet_ = false;
    bool joins_ = false;
    QString sessionName_;
    RelaySettings relay_;
    AgentSettings agent_;
    int numRestarts_ = 0;
    QString labSrcImportDir_;
    QString labSrcDir_;
};
