// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QStringList>
#include <QQuickItem>
#include <QRectF>
#include <QSet>
#include <QVariantMap>
#include <QElapsedTimer>
#include <functional>
#include <memory>

#include "clayanchorresolver.h"
#include "loggedat.h"
#include "loaderscenehost.h"

class QSaveFile;

class QTimer;
class QFile;
class QImage;

class HotReloadContainer;
class ClayTimeControl;
class ClayInputControl;

class ClayInspector : public QObject, public ClayAnchorResolver
{
    Q_OBJECT

public:
    explicit ClayInspector(HotReloadContainer* container, QObject* parent = nullptr);
    ~ClayInspector();

    // Process-wide accessor used by the Qt message handler to route logs,
    // warnings and errors without having to be wired up after construction.
    // Returns nullptr before an inspector exists.
    static ClayInspector* current();
    // What the Qt message handler does with each message; nothing without one
    static void take(QtMsgType type, const QMessageLogContext& context, const QString& msg);

    // Replaces \a path with \a data atomically, retrying a failed commit
    // (Windows refuses the rename while a reader holds the file). Warns only
    // when every attempt failed. \a commit stands in for QSaveFile::commit
    // in a test.
    static bool replaceFile(const QString& path, const QByteArray& data,
                            const std::function<bool(QSaveFile&)>& commit = {});

    enum class Phase {
        Starting,
        Reloading,
        Ready,
        LoadError,
        Stopped
    };

    // A QML warning or error, tagged with the load generation it belongs to
    // and (when the message carries one) the file/line it came from. Plain
    // strings would not let the 'errors' action answer "what broke since the
    // scene I edited?".
    struct Diagnostic {
        int generation = 0;
        QDateTime ts;
        QString text;
        QString file;   // empty when the message carries no location
        int line = 0;
        QString category;
        // When it was logged, by loggedNow(): one from another thread arrives later
        qint64 loggedAt = 0;
    };

    void setSandboxDir(const QString& dir);
    // The folder is going away: nothing more is written into it or read (#743)
    void leaveSandbox();
    // Who writes the scene as a CAD file (#857): the window, which knows whose
    // it is and has the converter for a DWG. It gets the request with the
    // whole path in it and returns the response.
    void setCadSaver(std::function<QJsonObject(const QJsonObject& request)> save) { m_saveCad = std::move(save); }
    void setControls(ClayTimeControl* timeCtrl, ClayInputControl* inputCtrl);
    // Must be called before setSandboxDir. A non-empty name scopes the
    // inspect dir to .clay/inspect/i/<name>/ so several instances of the
    // same sandbox (e.g. networked games) don't race on request/response.
    void setInstanceName(const QString& name);
    // Must be called before setSandboxDir. On, the first load comes back
    // where the last process left the sandbox: the view state it saved to
    // .clay/inspect/view-state.json (#569). The dojo turns it on for every
    // child after its first - a rebuild or a crash then keeps the place.
    void setRestoreViewOnStart(bool on);
    // With --xr (#700): where the 3D scene shows, "headset" or "window".
    void setXrState(const QString& state);
    // Safe to call from any thread: a call from another thread is carried out
    // on the inspector's own thread, later.
    void addLogMessage(const QString& msg, const QString& category = QString());
    // `file` and `line` are where QML or JS called console.warn(), for a message
    // that names no place itself (#799).
    void addWarning(const QString& msg, const QString& category = QString(),
                    const QString& file = QString(), int line = 0, qint64 loggedAt = loggedNow());
    void addError(const QString& msg, const QString& category = QString(),
                  const QString& file = QString(), int line = 0, qint64 loggedAt = loggedNow());
    void clearLogs();

    // Phase transitions. Each call rewrites .clay/inspect/state.json atomically.
    void markReloading();
    void markReady();
    void markLoadError();

    void startFlag();
    void completeFlag(const QString& annotation);
    void cancelFlag();

    // --- Annotations (issue #182) -------------------------------------------
    // The overlay's seam into the anchor/crop/store machinery. Invokable so
    // the annotation surface - which is QML in the loader's overlay layer -
    // can call it after it has written its own fields; expose this object to
    // that overlay's context as `ClayAnnotations`.
    //
    // Everything here is best-effort and says so in its answer: an annotation
    // whose anchor did not resolve, or whose crop could not be taken, is still
    // a valid annotation with a rect and a note.

    // What the rect is about, plus the crop, in one call - the creation-side
    // entry point. `rect` is in the loaded scene root's coordinates (logical
    // viewport pixels). Patches `anchor` and `crop` into the entry with this
    // id, leaving every field the overlay owns untouched. Returns
    // {anchor, crop, cropClipped, cropError, stored, storeError}.
    Q_INVOKABLE QVariantMap attachAnnotation(const QString& id,
                                            const QRectF& rect) override;
    // The anchor alone - for a live preview of "what am I framing" before the
    // annotation exists.
    Q_INVOKABLE QVariantMap resolveAnchor(const QRectF& rect) const;
    // Where a stored anchor is on screen NOW: the call that lets a marker
    // follow its object across a camera move, a reload or a restart.
    Q_INVOKABLE QVariantMap reprojectAnchor(const QVariantMap& anchor) const override;
    // How many annotations are still open - for the dojo's badge.
    Q_INVOKABLE int openAnnotationCount() const;

    void toggleTrace();
    bool isTracing() const;

signals:
    // A warning or an error, once it is in the buffers
    void diagnosed(const ClayInspector::Diagnostic& what);
    void flagReady(const QString& screenshotPath);
    void flagSaved(const QString& flagPath);
    void traceStarted();
    void traceStopped();
    // Agent-requested reload: wired to MainWindow so the standard reload
    // sequence (clearLogs -> markReloading -> hotReload) runs.
    void reloadRequested();

private slots:
    void onRequestFileChanged(const QString& path);

private:
    void ensureInspectDir();
    void ensureCrewDir();
    void processRequest(const QJsonObject& request);
    // Runs one action and returns its (un-enveloped) result. Both a top-level
    // request and a batch step go through here, so a step is literally a
    // request and never a second vocabulary.
    QJsonObject dispatchAction(const QString& action, const QJsonObject& request);
    QJsonObject handleBatch(const QJsonObject& request);
    QJsonObject handleSnapshot(const QJsonObject& request);
    QJsonObject handleEval(const QJsonObject& request);
    QJsonObject handleTree(const QJsonObject& request);
    QJsonObject handleInspect(const QJsonObject& request);
    QJsonObject handleProject(const QJsonObject& request);
    QJsonObject handlePick(const QJsonObject& request);
    QJsonObject handleTrace(const QJsonObject& request);
    QJsonObject handleReload(const QJsonObject& request);
    QJsonObject handleWaitForRoot(const QJsonObject& request);
    QJsonObject handleTime(const QJsonObject& request);
    QJsonObject handleInput(const QJsonObject& request);
    QJsonObject handleErrors(const QJsonObject& request);
    QJsonObject handleSaveCad(const QJsonObject& request);
    QJsonObject handleAnnotations(const QJsonObject& request);
    QJsonObject handleAnnotate(const QJsonObject& request);
    // Grabs the frame, crops it to `rect` and writes
    // .clay/crew/annotations/<id>.png. Returns {crop, cropClipped} or
    // {error}: a rect entirely off-screen is an error, never a clamp.
    QJsonObject writeAnnotationCrop(const QString& id, const QRectF& rect);
    void applyScenarioToRoot(const QString& name);
    bool applyViewStateToRoot(const QJsonValue& state);
    // The current root's view state on disk, so that a new process can come
    // back to it. Skipped when it has not changed since the last write.
    void saveViewState(const QJsonValue& state);
    QString viewStatePath() const;
    void loadSavedViewState();
    void attachDiagnostics(QJsonObject& response) const;
    // The snapshot capture pipeline (#167, #169): settle, grab, crop, scale,
    // write, compare - all from one request instead of five tool calls.
    void runSettle(const QJsonValue& spec, QJsonObject& response);
    void runCapture(const QJsonObject& request, QQuickItem* rootItem,
                    QJsonObject& response);
    QJsonObject diffAgainstBaseline(const QJsonValue& spec, const QImage& shot,
                                    QString* error) const;
    // Caller-supplied artifact paths: absolute ones are taken as they are,
    // relative ones resolve against the sandbox dir rather than against
    // whatever directory the loader happens to have been started from.
    QString resolveArtifactPath(const QString& path) const;
    // The status envelope that rides on every response (protocol v3).
    QJsonObject buildStatus() const;
    // The supervisor's own facts, read from <sandboxDir>/.clay/inspect/dojo.json
    // (never the instance-scoped subdir - the dojo writes one per sandbox dir).
    // Empty object when no dojo supervises this loader.
    QJsonObject readDojoState() const;
    // Absolute path of the sandbox QML file when the container knows it,
    // otherwise the sandbox directory.
    QString sandboxPath() const;
    // The generation a diagnostic arriving right now belongs to: while a load
    // is in flight that is the load being attempted, not the last one that
    // succeeded.
    int currentLoadGeneration() const;
    Diagnostic makeDiagnostic(const QString& msg, const QString& category,
                              const QString& file, int line, qint64 loggedAt) const;
    void writeState();
    static QString phaseName(Phase p);
    void appendEvent(const QString& type, const QJsonObject& payload = {});
    void appendJsonlLine(const QString& fileName, QJsonObject line);
    void appendLogLine(const QString& level, const QString& msg,
                       const QString& category);
    void resetEventLog();
    // True when the call came from another thread and was queued to ours.
    bool deferToOwnThread(const std::function<void()>& add);
    void scheduleAutoFlag(const QString& errorMsg);
    void writeAutoFlag(const QString& errorMsg);
    void cleanupOldAutoFlags();
    void onTraceTick();
    void stopTrace(const QString& reason);
    QJsonObject buildTraceSummary();

    // The sandbox root, or nullptr while nothing is loaded.
    QQuickItem* sceneRoot() const;
    void writeResponse(const QJsonObject& response);
    void cleanupOldFlags();

    void startWatching();
    void stopWatching();

    HotReloadContainer* m_container = nullptr;
    // Everything scene-facing goes through this: capture, queries, the item
    // tree. See tools/scene (issue #173).
    std::unique_ptr<LoaderSceneHost> m_host;
    std::function<QJsonObject(const QJsonObject&)> m_saveCad;
    ClayTimeControl* m_timeCtrl = nullptr;
    ClayInputControl* m_inputCtrl = nullptr;
    QFileSystemWatcher m_watcher;
    // Looks at request.json's size and mtime every few ms - see
    // startWatching() for why the watcher alone is not enough.
    QTimer m_requestPoll;
    QDateTime m_requestSeenAt;
    qint64 m_requestSeenSize = -1;
    // Size and mtime of the request last carried out: the look and the watcher
    // both deliver every write, and a request without an id has nothing
    // else to tell the second delivery by.
    QDateTime m_requestHandledAt;
    qint64 m_requestHandledSize = -1;
    QString m_sandboxDir;
    QString m_inspectDir;
    QString m_crewDir;
    QString m_instanceName;
    QString m_runId;
    // One auto-flag per reload generation keeps error storms from spamming
    // the inspect dir; reset whenever a new load begins.
    bool m_autoFlagged = false;
    // Scenario checkpoints: pending applies once after the next successful
    // load; rearm re-applies after every load until explicitly cleared.
    QString m_pendingScenario;
    QString m_rearmScenario;
    // View state captured from the outgoing root right before a reload and
    // re-applied once the next load succeeds, so the user keeps their place
    // (camera, params, sim time) across agent fixes. A failed capture keeps
    // the previous one alive - a fix after a load error still restores.
    QJsonValue m_capturedViewState;
    // Set for the length of a reload request that asked for a fresh root:
    // markReloading() then captures nothing.
    bool m_freshReload = false;
    // SceneState parts a root with its own viewState() left out, each named
    // in the log once per loader run, not on every reload (#656).
    QSet<QString> m_warnedLostParts;
    // Where the view of the current root stands: "" (none to restore),
    // "restoring" (ready, the view not back yet), "restored" or "failed".
    // state.json and the status envelope carry it - "ready" alone came long
    // before a lab that replays its run was back (#569).
    QString m_viewRestore;
    QString m_xrState;
    int m_viewRestoredGeneration = 0;
    // What m_capturedViewState came from: "reload" (the outgoing root) or
    // "restart" (the file the last process saved).
    QString m_viewSource;
    bool m_restoreViewOnStart = false;
    // The next ready reads the saved view first (see loadSavedViewState).
    bool m_savedViewPending = false;
    // The saved view is refreshed this often while the root is up, so a
    // crash or a dojo restart (which kills its child) loses little.
    QTimer m_viewSaveTimer;
    QByteArray m_lastSavedView;

    Phase m_phase = Phase::Starting;
    QDateTime m_startedAt;
    QDateTime m_lastReadyAt;
    QDateTime m_lastLoadErrorAt;
    // Reload *attempts* - kept as it was, counters that mix attempts and
    // successes are how "the scene I measured" gets confused with "the scene
    // I edited".
    int m_reloadCount = 0;
    // Successful loads. Pushed into the scene host so the scene layer reports
    // the same number.
    int m_generation = 0;
    // When the response currently being assembled carries a capture: the
    // moment that image was actually grabbed. Invalid otherwise.
    QDateTime m_renderedAt;

    // Re-entrancy guard. Blocking actions (waitForRoot, a settling capture)
    // spin the event loop, which lets the file watcher deliver the next
    // request.json while this one is still running. Two interleaved responses
    // share one file, so the inner answer is lost either way - drop the nested
    // request instead and report how many were dropped.
    bool m_inRequest = false;
    int m_reentrantDropped = 0;
    // The id of the last request actually carried out. A write to request.json
    // is routinely reported twice by QFileSystemWatcher, and acting on both
    // runs the action twice - see processRequest().
    QString m_lastRequestId;
    // Re-reads of a request.json that was empty or cut short (#301)
    int m_requestRereads = 0;

    QString m_pendingFlagTimestamp;
    QString m_pendingFlagScreenshot;

    // Remembered id from the most recent trace-start request, echoed back on
    // the async trace-completion response so the agent can correlate.
    QJsonValue m_traceRequestId;

    QStringList m_logBuffer;
    QList<Diagnostic> m_warningBuffer;
    QList<Diagnostic> m_errorBuffer;
    static const int MAX_LOG_ENTRIES = 200;

    // Trace state
    QTimer* m_traceTimer = nullptr;
    QFile* m_traceFile = nullptr;
    QElapsedTimer m_traceElapsed;
    qint64 m_traceEpochMs = 0;
    QJsonArray m_traceWatch;
    QString m_traceStopExpr;
    int m_traceTimeout = 0;
    int m_traceSamples = 0;
    QJsonObject m_traceFirstSample;
    QJsonObject m_traceLastSample;
    QHash<QString, double> m_traceMin;
    QHash<QString, double> m_traceMax;
    QHash<QString, int> m_traceChanges;
    QHash<QString, QSet<QString>> m_traceStringValues;
};
