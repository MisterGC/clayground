// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "clayinspector.h"
#include "claycontrols.h"
#include "hotreloadcontainer.h"
#include <clayanchor.h>
#include <clayannotations.h>
#include <clayscenecapture.h>
#include <clayinspect.h>
#include <clayscenequery.h>
#include <claysettle.h>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QMetaObject>
#include <QMetaProperty>
#include <QQmlExpression>
#include <QQmlContext>
#include <QQuickItemGrabResult>
#include <QSaveFile>
#include <QThread>
#include <QDateTime>
#include <QDebug>
#include <QTimer>
#include <QEventLoop>
#include <QJSValue>
#include <QRegularExpression>
#include <QtMath>
#include <QUuid>
#include <QVector2D>
#include <QVector3D>

static ClayInspector* g_currentInspector = nullptr;

// Event log is capped by a one-level rotation. When the active file grows past
// this size, it is renamed to events.rotated.jsonl (overwriting any previous
// rotation) and a fresh active file is started. Total on-disk usage is
// therefore bounded at ~2x this value.
static constexpr qint64 EVENT_LOG_ROTATE_BYTES = 5LL * 1024 * 1024;

// How often the current root's view state is saved for a restart. The dojo
// kills its child to restart it, so nothing is saved on the way out: what a
// restart loses is at most this much of the learner's work.
static constexpr int VIEW_SAVE_INTERVAL_MS = 2000;

// Qt/QML diagnostics carry their origin inline ("file:///a/Sandbox.qml:80:12:
// TypeError: ..."). Pulling it out is best effort by design: a message without
// a location keeps an empty file and line 0 rather than a guessed one.
// Replaces path with data through QSaveFile, retrying a commit that fails.
// On Windows the rename that replaces the file fails while another process
// has it open, and a driver polls state.json and response.json many times a
// second: a lost "ready" is never written again, a lost response is a request
// that times out (#301). Ten attempts 10 ms apart outlast any single read.
// A retry that worked is the design doing its job, so it says so only at
// debug level: lab_check fails a lab on any warning, and one such retry
// failed lab_check_sensor-fusion-101 on Windows (#625). Only a replace that
// failed every attempt warns, with the reason of the last one.
bool ClayInspector::replaceFile(const QString& path, const QByteArray& data,
                                const std::function<bool(QSaveFile&)>& commit)
{
    constexpr int kAttempts = 10;
    QString lastError;
    for (int attempt = 1; attempt <= kAttempts; ++attempt) {
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(data);
            if (commit ? commit(file) : file.commit()) {
                if (attempt > 1)
                    qDebug() << "ClayInspector: replacing" << path << "took"
                             << attempt << "attempts";
                return true;
            }
        }
        lastError = file.errorString();
        QThread::msleep(10);
    }
    qWarning().noquote() << "ClayInspector: could not replace" << path
                         << "after" << kAttempts << "attempts:" << lastError;
    return false;
}

// The view state as a reader sees it: a lab's carries a whole Lab.snapshot()
// for the reload (#568) - every probe sample and the model's state, hundreds
// of KB for a lab that has run a minute - and a running lesson's checkpoints,
// one lab view per step (#569). They are for applyViewState, not for an agent
// reading a snapshot response or a flag, so those leave them out.
static QJsonObject withoutReloadPayload(QJsonObject o)
{
    o.remove(QStringLiteral("snapshot"));
    if (o.value(QStringLiteral("flows")).isObject()) {
        QJsonObject flows = o.value(QStringLiteral("flows")).toObject();
        for (auto it = flows.begin(); it != flows.end(); ++it) {
            if (!it->isObject())
                continue;
            QJsonObject f = it->toObject();
            f.remove(QStringLiteral("checkpoints"));
            *it = f;
        }
        o[QStringLiteral("flows")] = flows;
    }
    return o;
}

static QJsonValue viewStateToShow(QJsonValue vs)
{
    if (!vs.isObject())
        return vs;
    QJsonObject o = withoutReloadPayload(vs.toObject());
    if (o.value(QStringLiteral("lab")).isObject())
        o[QStringLiteral("lab")] = withoutReloadPayload(o.value(QStringLiteral("lab")).toObject());
    return o;
}

// Whether the root carries its own view state: only with both functions.
// Capture and restore ask this one question, so a root with only one of
// them never has its view state handed to the SceneState parts by name, or
// the parts' state to an applyViewState() that did not make it (#647).
static bool rootCarriesViewState(QQuickItem* root)
{
    return ClayScene::hasFunction(root, QStringLiteral("viewState"))
           && ClayScene::hasFunction(root, QStringLiteral("applyViewState"));
}

// What a reload carries: the root's viewState() when the root has both
// functions - such a root decides alone, as it always did - otherwise the
// state the scene declares in SceneState parts (#647). Null when there is
// neither.
static QJsonValue captureViewState(QQuickItem* root)
{
    if (rootCarriesViewState(root))
        return ClayScene::callJsonFunction(root, QStringLiteral("viewState"));
    return ClayScene::captureDeclaredState(root);
}

// Whether `v` holds, at any depth, `name` with exactly `part` as its value:
// a root that put Clayground.captureState() into its viewState() - directly
// or through Lab.viewState() - has it there, captured in the same turn and
// through the same JSON.stringify, so it compares equal.
static bool holdsPart(const QJsonValue& v, const QString& name, const QJsonValue& part)
{
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (o.value(name) == part)
            return true;
        for (auto it = o.begin(); it != o.end(); ++it)
            if (holdsPart(it.value(), name, part))
                return true;
    } else if (v.isArray()) {
        for (const QJsonValue& e : v.toArray())
            if (holdsPart(e, name, part))
                return true;
    }
    return false;
}

// The declared SceneState parts that a root carrying its own view state left
// out of `viewState`: that root decides alone, so they start fresh after the
// reload (#656). Empty for a root the loader hands the parts to itself.
static QStringList partsLeftOut(QQuickItem* root, const QJsonValue& viewState)
{
    QStringList lost;
    if (!rootCarriesViewState(root))
        return lost;
    const QJsonValue declared = ClayScene::captureDeclaredState(root);
    if (!declared.isObject())
        return lost;
    const QJsonObject parts = declared.toObject();
    for (auto it = parts.begin(); it != parts.end(); ++it)
        if (!holdsPart(viewState, it.key(), it.value()))
            lost << it.key();
    return lost;
}

static void parseDiagnosticLocation(const QString& msg, QString& file, int& line)
{
    static const QRegularExpression re(
        QStringLiteral("(\\S+\\.(?:qml|js|mjs)):(\\d+)"));
    auto m = re.match(msg);
    if (!m.hasMatch())
        return;
    file = m.captured(1);
    line = m.captured(2).toInt();
}

// A crop arrives either as raw viewport pixels ([x, y, w, h]) or as the thing
// the caller actually means ({"objectName": "player"}). Resolving the second
// form here is the point: "show me this" is the intent, and a pixel rectangle
// is only how it had to be expressed before.
static QRect resolveCrop(const QJsonValue& value, QQuickItem* root,
                         QString* error)
{
    if (value.isArray()) {
        const auto a = value.toArray();
        if (a.size() != 4) {
            *error = QStringLiteral("crop: array wants [x, y, width, height]");
            return {};
        }
        return QRect(a.at(0).toInt(), a.at(1).toInt(),
                     a.at(2).toInt(), a.at(3).toInt());
    }

    if (value.isObject()) {
        const auto o = value.toObject();
        if (o.contains("objectName")) {
            // One implementation, shared with clayrender's --crop: two ways to
            // work out where a named thing is would be two ways to get the
            // device pixel ratio wrong.
            QString why;
            const QRect r = ClayScene::itemRect(
                root, o.value("objectName").toString(), &why);
            if (r.isNull()) {
                *error = QStringLiteral("crop: %1").arg(why);
                return {};
            }
            return r;
        }
        if (o.contains("x") && o.contains("y"))
            return QRect(o.value("x").toInt(), o.value("y").toInt(),
                         o.value("width").toInt(), o.value("height").toInt());
    }

    *error = QStringLiteral(
        "crop: give [x, y, width, height] or {\"objectName\": \"...\"}");
    return {};
}

ClayInspector* ClayInspector::current()
{
    return g_currentInspector;
}

ClayInspector::ClayInspector(HotReloadContainer* container, QObject* parent)
    : QObject(parent)
    , m_container(container)
    , m_host(std::make_unique<LoaderSceneHost>(container))
    , m_runId(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8))
    , m_startedAt(QDateTime::currentDateTime())
{
    connect(&m_watcher, &QFileSystemWatcher::fileChanged,
            this, &ClayInspector::onRequestFileChanged);
    m_requestPoll.setInterval(10);
    connect(&m_requestPoll, &QTimer::timeout, this, [this]() {
        const QString path = m_inspectDir + "/request.json";
        const QFileInfo fi(path);
        if (fi.lastModified() != m_requestSeenAt || fi.size() != m_requestSeenSize)
            onRequestFileChanged(path);
    });
    // Read from the root on the loader's own thread, like a capture before a
    // reload; what it costs is reported with the restart restore (#569).
    m_viewSaveTimer.setInterval(VIEW_SAVE_INTERVAL_MS);
    connect(&m_viewSaveTimer, &QTimer::timeout, this, [this]() {
        if (m_phase != Phase::Ready || !sceneRoot())
            return;
        QJsonValue vs = captureViewState(sceneRoot());
        if (!vs.isNull())
            saveViewState(vs);
    });
    m_viewSaveTimer.start();
    g_currentInspector = this;
}

ClayInspector::~ClayInspector()
{
    m_phase = Phase::Stopped;
    if (!m_inspectDir.isEmpty())
        writeState();
    if (g_currentInspector == this)
        g_currentInspector = nullptr;
}

QQuickItem* ClayInspector::sceneRoot() const
{
    return m_host ? m_host->rootObject() : nullptr;
}

QString ClayInspector::phaseName(Phase p)
{
    switch (p) {
    case Phase::Starting:   return QStringLiteral("starting");
    case Phase::Reloading:  return QStringLiteral("reloading");
    case Phase::Ready:      return QStringLiteral("ready");
    case Phase::LoadError:  return QStringLiteral("load_error");
    case Phase::Stopped:    return QStringLiteral("stopped");
    }
    return QStringLiteral("unknown");
}

void ClayInspector::markReloading()
{
    if (m_phase == Phase::Reloading)
        return;

    // The outgoing root is still alive here (hotReload comes after) - the
    // last chance to ask it where the user is. Null captures (load-error
    // page, no viewState() on root) keep the previous capture alive.
    // A fresh reload asked for none of it: the next root starts where its
    // sandbox says, not where this one stood (#566).
    if (!m_freshReload) {
        // Said once per reload, not on every 2 s save: half of the pair
        // carries nothing, which is easy to miss.
        auto* root = sceneRoot();
        if (!rootCarriesViewState(root)
            && (ClayScene::hasFunction(root, QStringLiteral("viewState"))
                || ClayScene::hasFunction(root, QStringLiteral("applyViewState"))))
            qWarning() << "ClayInspector: the sandbox root has only one of"
                       << "viewState() and applyViewState(), so its view state is"
                       << "not carried - define both, or declare SceneState parts";
        QJsonValue vs = captureViewState(root);
        // Once per part and loader run: a part the root's own view state
        // leaves out is lost on every reload, and saying so each time would
        // bury the rest of the log.
        QStringList newlyLost;
        for (const QString& name : partsLeftOut(root, vs))
            if (!m_warnedLostParts.contains(name)) {
                m_warnedLostParts.insert(name);
                newlyLost << QStringLiteral("\"%1\"").arg(name);
            }
        if (!newlyLost.isEmpty())
            qWarning().noquote()
                << "ClayInspector: the sandbox root's viewState() does not carry"
                << "the SceneState part" << newlyLost.join(QStringLiteral(", "))
                << "of its scene, so it starts fresh after a reload - put"
                << "Clayground.captureState() into viewState() and pass it to"
                << "Clayground.applyState() in applyViewState(), as Lab.viewState() does";
        if (!vs.isNull()) {
            m_capturedViewState = vs;
            m_viewSource = QStringLiteral("reload");
            appendEvent("view_state_captured");
            // a reload that crashes the loader still leaves the place on disk
            saveViewState(vs);
        }
    }

    m_phase = Phase::Reloading;
    ++m_reloadCount;
    m_autoFlagged = false;
    writeState();
    QJsonObject payload;
    payload["phase"] = phaseName(m_phase);
    payload["reloadCount"] = m_reloadCount;
    appendEvent("phase_change", payload);
}

void ClayInspector::markReady()
{
    m_phase = Phase::Ready;
    m_lastReadyAt = QDateTime::currentDateTime();
    // Generation counts *successful* loads, which is what lets an agent tell
    // "the scene I am measuring is the one I edited" - a reload that never
    // produced a root must not advance it. m_reloadCount counts attempts.
    ++m_generation;
    if (m_host)
        m_host->setGeneration(m_generation);
    if (m_savedViewPending)
        loadSavedViewState();
    // "ready" goes out before the view is back, and says that it is coming
    m_viewRestore = m_capturedViewState.isNull() ? QString()
                                                 : QStringLiteral("restoring");
    writeState();
    QJsonObject payload;
    payload["phase"] = phaseName(m_phase);
    appendEvent("phase_change", payload);

    QString scenario = !m_pendingScenario.isEmpty() ? m_pendingScenario
                                                    : m_rearmScenario;
    m_pendingScenario.clear();
    if (!scenario.isEmpty())
        applyScenarioToRoot(scenario);

    // View state restores after the scenario so a sandbox that encodes
    // scenario + sim time in its viewState gets the last word.
    if (!m_capturedViewState.isNull()) {
        QJsonValue state = m_capturedViewState;
        m_capturedViewState = QJsonValue::Null;
        QElapsedTimer took;
        took.start();
        const bool ok = applyViewStateToRoot(state);
        m_viewRestore = ok ? QStringLiteral("restored") : QStringLiteral("failed");
        m_viewRestoredGeneration = m_generation;
        writeState();
        QJsonObject restored;
        restored["ok"] = ok;
        restored["generation"] = m_generation;
        restored["source"] = m_viewSource;
        restored["ms"] = static_cast<qint64>(took.elapsed());
        appendEvent("view_state_restored", restored);
    }
}

void ClayInspector::markLoadError()
{
    m_phase = Phase::LoadError;
    m_lastLoadErrorAt = QDateTime::currentDateTime();
    writeState();
    QJsonObject payload;
    payload["phase"] = phaseName(m_phase);
    QJsonArray errs;
    int start = qMax(0, m_errorBuffer.size() - 5);
    for (int i = start; i < m_errorBuffer.size(); ++i)
        errs.append(m_errorBuffer.at(i).text);
    if (!errs.isEmpty())
        payload["errorsTail"] = errs;
    appendEvent("phase_change", payload);
}

void ClayInspector::resetEventLog()
{
    if (m_inspectDir.isEmpty()) return;
    QFile::remove(m_inspectDir + "/events.jsonl");
    QFile::remove(m_inspectDir + "/events.rotated.jsonl");
    QFile::remove(m_inspectDir + "/log.jsonl");
    QFile::remove(m_inspectDir + "/log.rotated.jsonl");
}

void ClayInspector::appendJsonlLine(const QString& fileName, QJsonObject line)
{
    if (m_inspectDir.isEmpty()) return;

    QString path = m_inspectDir + "/" + fileName;

    // Rotate once we pass the size cap so the active file stays tail-friendly
    // and total disk usage remains bounded.
    QFileInfo fi(path);
    if (fi.exists() && fi.size() > EVENT_LOG_ROTATE_BYTES) {
        QString rotated = path;
        rotated.replace(".jsonl", ".rotated.jsonl");
        QFile::remove(rotated);
        QFile::rename(path, rotated);
    }

    line["ts"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);

    QFile f(path);
    if (!f.open(QIODevice::Append | QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(line).toJson(QJsonDocument::Compact));
    f.write("\n");
    f.close();
}

void ClayInspector::appendEvent(const QString& type, const QJsonObject& payload)
{
    QJsonObject ev;
    ev["type"] = type;
    if (!payload.isEmpty())
        ev["data"] = payload;
    appendJsonlLine("events.jsonl", ev);
}

void ClayInspector::appendLogLine(const QString& level, const QString& msg,
                                  const QString& category)
{
    QJsonObject line;
    line["level"] = level;
    line["text"] = msg;
    if (!category.isEmpty() && category != "default")
        line["category"] = category;
    appendJsonlLine("log.jsonl", line);
}

void ClayInspector::writeState()
{
    if (m_inspectDir.isEmpty())
        return;

    QJsonObject state;
    // v3 adds the status envelope on every response and the 'errors' action.
    state["protocolVersion"] = 3;
    state["runId"] = m_runId;
    state["pid"] = static_cast<qint64>(QCoreApplication::applicationPid());
    state["sandbox"] = QFileInfo(m_sandboxDir).absoluteFilePath();
    if (!m_instanceName.isEmpty())
        state["instanceId"] = m_instanceName;
    state["phase"] = phaseName(m_phase);
    state["reloadCount"] = m_reloadCount;
    state["generation"] = m_generation;
    state["startedAt"] = m_startedAt.toString(Qt::ISODateWithMs);
    if (m_lastReadyAt.isValid())
        state["lastReadyAt"] = m_lastReadyAt.toString(Qt::ISODateWithMs);
    if (m_lastLoadErrorAt.isValid())
        state["lastLoadErrorAt"] = m_lastLoadErrorAt.toString(Qt::ISODateWithMs);
    if (!m_rearmScenario.isEmpty())
        state["rearmedScenario"] = m_rearmScenario;
    if (!m_viewRestore.isEmpty()) {
        state["viewRestore"] = m_viewRestore;
        state["viewRestoredGeneration"] = m_viewRestoredGeneration;
    }
    if (!m_xrState.isEmpty())
        state["xr"] = m_xrState;
    // How many remarks are still waiting. Here rather than only behind an
    // action so the dojo's badge - a different process - and an agent glancing
    // at state.json both see them without asking.
    state["openAnnotations"] = openAnnotationCount();
    state["updatedAt"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);

    // a failure warns inside replaceFile
    replaceFile(m_inspectDir + "/state.json",
                QJsonDocument(state).toJson(QJsonDocument::Indented));
}

void ClayInspector::setSandboxDir(const QString& dir)
{
    if (dir.isEmpty())
        return;

    stopWatching();
    // A captured view state belongs to the previous sandbox - never carry
    // it across a switch.
    m_capturedViewState = QJsonValue::Null;
    m_sandboxDir = dir;
    m_inspectDir = dir + "/.clay/inspect";
    if (!m_instanceName.isEmpty())
        m_inspectDir += "/i/" + m_instanceName;
    m_crewDir = dir + "/.clay/crew";
    ensureInspectDir();
    // A relaunch under the same instance name must not let drivers latch
    // onto the previous run: drop the dead run's state/response before the
    // fresh state (with this process' runId) goes out (issue #141).
    {
        QFile staleState(m_inspectDir + "/state.json");
        if (staleState.exists()) {
            QJsonDocument doc;
            if (staleState.open(QIODevice::ReadOnly)) {
                doc = QJsonDocument::fromJson(staleState.readAll());
                staleState.close();
            }
            auto pid = static_cast<qint64>(doc.object().value("pid").toDouble());
            if (pid != QCoreApplication::applicationPid()) {
                staleState.remove();
                QFile::remove(m_inspectDir + "/response.json");
            }
        }
    }
    startWatching();
    resetEventLog();
    writeState();
    QJsonObject payload;
    payload["pid"] = static_cast<qint64>(QCoreApplication::applicationPid());
    payload["sandbox"] = QFileInfo(m_sandboxDir).absoluteFilePath();
    appendEvent("session_start", payload);

    m_lastSavedView.clear();
    m_savedViewPending = m_restoreViewOnStart;
}

void ClayInspector::leaveSandbox()
{
    stopWatching();
    m_capturedViewState = QJsonValue::Null;
    m_sandboxDir.clear();
    m_inspectDir.clear();
    m_crewDir.clear();
}

// The place the last process saved, for the first load to come back to. Read
// at that load's ready, not before: until the container has its source the
// sandbox file is not known, and only a file saved for this sandbox counts -
// one directory can hold several.
void ClayInspector::loadSavedViewState()
{
    m_savedViewPending = false;
    if (!m_capturedViewState.isNull())
        return;
    QFile saved(viewStatePath());
    if (!saved.open(QIODevice::ReadOnly))
        return;
    const QJsonObject doc = QJsonDocument::fromJson(saved.readAll()).object();
    if (doc.value("sandbox").toString() != sandboxPath()
        || !doc.value("viewState").isObject())
        return;
    m_capturedViewState = doc.value("viewState");
    m_viewSource = QStringLiteral("restart");
    QJsonObject from;
    from["savedAt"] = doc.value("savedAt");
    appendEvent("view_state_loaded", from);
}

void ClayInspector::setInstanceName(const QString& name)
{
    m_instanceName = name;
}

void ClayInspector::setXrState(const QString& state)
{
    if (m_xrState == state)
        return;
    m_xrState = state;
    writeState();
}

void ClayInspector::setRestoreViewOnStart(bool on)
{
    m_restoreViewOnStart = on;
}

QString ClayInspector::viewStatePath() const
{
    return m_inspectDir + QStringLiteral("/view-state.json");
}

void ClayInspector::saveViewState(const QJsonValue& state)
{
    if (m_inspectDir.isEmpty() || !state.isObject())
        return;
    const QByteArray view = QJsonDocument(state.toObject()).toJson(QJsonDocument::Compact);
    if (view == m_lastSavedView)
        return;
    QJsonObject doc;
    doc["sandbox"] = sandboxPath();
    doc["savedAt"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    doc["generation"] = m_generation;
    doc["viewState"] = state;
    if (replaceFile(viewStatePath(), QJsonDocument(doc).toJson(QJsonDocument::Compact)))
        m_lastSavedView = view;
}

void ClayInspector::setControls(ClayTimeControl* timeCtrl,
                                ClayInputControl* inputCtrl)
{
    m_timeCtrl = timeCtrl;
    m_inputCtrl = inputCtrl;
}

// mkpath until the directory is there. Instances started together create
// the shared .clay/inspect/i/ at the same moment, and on Windows the loser of
// that race gets false back - unchecked, an instance never had a directory,
// never wrote state.json and never answered (#301)
static void makePath(const QString& path)
{
    for (int attempt = 0; attempt < 10; ++attempt) {
        if (QDir().mkpath(path) || QDir(path).exists())
            return;
        QThread::msleep(10);
    }
    qWarning() << "ClayInspector: cannot create" << path;
}

void ClayInspector::ensureInspectDir()
{
    makePath(m_inspectDir);
}

void ClayInspector::ensureCrewDir()
{
    makePath(m_crewDir);
}

void ClayInspector::startWatching()
{
    if (m_inspectDir.isEmpty())
        return;

    QString requestPath = m_inspectDir + "/request.json";

    // Create the file if it doesn't exist so we can watch it
    if (!QFile::exists(requestPath)) {
        QFile f(requestPath);
        if (f.open(QIODevice::WriteOnly))
            f.close();
    }

    m_watcher.addPath(requestPath);

    // The watcher alone answers late on macOS: Qt watches through FSEvents
    // there, and it reported a write to request.json 466-537 ms after it
    // happened in 20 of 20 round trips. Every inspector round trip paid that
    // half second, and a driver like the net gym makes hundreds - it was
    // most of the full test suite's time (#384). Looking at the file's size
    // and mtime every 10 ms answers in milliseconds on every platform; the
    // watcher stays for the writes the look misses (two writes of one size
    // within a millisecond), and a request seen by both is carried out once
    // (processRequest's id check).
    const QFileInfo fi(requestPath);
    m_requestSeenAt = fi.lastModified();
    m_requestSeenSize = fi.size();
    m_requestPoll.start();
}

void ClayInspector::stopWatching()
{
    m_requestPoll.stop();
    auto paths = m_watcher.files();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);
}

bool ClayInspector::deferToOwnThread(const std::function<void()>& add)
{
    // The loader's message handler calls the add* functions on whichever
    // thread logged - the QML type loader's thread logs while the main thread
    // is building the scene - and two threads growing one list corrupt the
    // heap. clayrender had the same race (#179); here it showed as a crash
    // inside malloc on the QML loader thread during a reload (#565). A call
    // from another thread is handed to this object's thread instead, so the
    // buffers, the log file and the auto-flag are only ever touched there.
    if (QThread::currentThread() == thread())
        return false;
    QMetaObject::invokeMethod(this, add, Qt::QueuedConnection);
    return true;
}

void ClayInspector::take(QtMsgType type, const QMessageLogContext& context, const QString& msg)
{
    auto* inspector = current();
    if (!inspector)
        return;
    if (type == QtDebugMsg || type == QtInfoMsg) {
        inspector->addLogMessage(msg, context.category);
        return;
    }
    // Of a console.warn(): where it stands. A C++ file is of no use to whoever
    // writes a sandbox.
    QString place = HotReloadContainer::withoutReloadMarker(QString::fromUtf8(context.file));
    if (!place.endsWith(".qml") && !place.endsWith(".js") && !place.endsWith(".mjs"))
        place.clear();
    const int line = place.isEmpty() ? 0 : context.line;
    if (type == QtWarningMsg)
        inspector->addWarning(msg, context.category, place, line);
    else if (type == QtCriticalMsg)
        inspector->addError(msg, context.category, place, line);
}

void ClayInspector::addLogMessage(const QString& msg, const QString& category)
{
    if (deferToOwnThread([this, msg, category] { addLogMessage(msg, category); }))
        return;
    m_logBuffer.append(msg);
    while (m_logBuffer.size() > MAX_LOG_ENTRIES)
        m_logBuffer.removeFirst();
    appendLogLine("log", msg, category);
}

ClayInspector::Diagnostic ClayInspector::makeDiagnostic(const QString& msg, const QString& category,
                                                       const QString& file, int line, const Logged& logged) const
{
    Diagnostic d;
    d.generation = currentLoadGeneration();
    d.ts = QDateTime::currentDateTime();
    d.text = msg;
    d.category = category;
    d.logged = logged;
    parseDiagnosticLocation(msg, d.file, d.line);
    if (d.file.isEmpty()) {
        d.file = file;
        d.line = line;
    }
    return d;
}

void ClayInspector::addWarning(const QString& msg, const QString& category, const QString& file, int line,
                               const Logged& logged)
{
    if (deferToOwnThread([=] { addWarning(msg, category, file, line, logged); }))
        return;
    const Diagnostic said = makeDiagnostic(msg, category, file, line, logged);
    m_warningBuffer.append(said);
    while (m_warningBuffer.size() > MAX_LOG_ENTRIES)
        m_warningBuffer.removeFirst();
    appendLogLine("warning", msg, category);
    // Unhandled QML/JS exceptions (TypeError, ReferenceError, ...) surface
    // as warnings, not criticals — they are runtime errors for our purposes.
    if (!m_autoFlagged && msg.contains("Error"))
        scheduleAutoFlag(msg);
    emit diagnosed(said);
}

void ClayInspector::addError(const QString& msg, const QString& category, const QString& file, int line,
                               const Logged& logged)
{
    if (deferToOwnThread([=] { addError(msg, category, file, line, logged); }))
        return;
    const Diagnostic said = makeDiagnostic(msg, category, file, line, logged);
    m_errorBuffer.append(said);
    while (m_errorBuffer.size() > MAX_LOG_ENTRIES)
        m_errorBuffer.removeFirst();
    appendLogLine("error", msg, category);
    if (!m_autoFlagged)
        scheduleAutoFlag(msg);
    emit diagnosed(said);
}

void ClayInspector::clearLogs()
{
    m_logBuffer.clear();
    m_warningBuffer.clear();
    m_errorBuffer.clear();
}

void ClayInspector::onRequestFileChanged(const QString& path)
{
    // QFileSystemWatcher may drop the watch after a change, re-add it
    if (!m_watcher.files().contains(path))
        m_watcher.addPath(path);

    const QFileInfo seen(path);
    m_requestSeenAt = seen.lastModified();
    m_requestSeenSize = seen.size();

    QByteArray data;
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        data = file.readAll();
        file.close();
    }

    // The stamp is the file that was read only if nothing wrote in between:
    // a client truncates, then writes, and a request read whole under the
    // truncated file's stamp was carried out again at the next look at the
    // written file - a reload without an id reloaded twice on a loaded
    // Linux runner (#386). Changed under the read: look again.
    const QFileInfo after(path);
    const bool settled = after.lastModified() == seen.lastModified()
                         && after.size() == seen.size() && seen.size() == data.size();

    QJsonParseError parseError{};
    QJsonDocument doc;
    if (!data.trimmed().isEmpty())
        doc = QJsonDocument::fromJson(data, &parseError);
    const bool parsed = !data.trimmed().isEmpty() && parseError.error == QJsonParseError::NoError;
    if (!settled || !parsed) {
        // Caught mid-write - a client truncates, then writes - or still held
        // by the writer on Windows. The notification for the rest of the
        // write can be folded into this one, and waiting for one that never
        // comes left a request unanswered (#301): look again shortly. A
        // request read twice is carried out once (the handled stamp below,
        // and processRequest's id check).
        if (m_requestRereads++ < 10) {
            QTimer::singleShot(20, this, [this, path]() { onRequestFileChanged(path); });
            return;
        }
        if (!parsed) {
            m_requestRereads = 0;
            if (!data.trimmed().isEmpty())
                qWarning() << "ClayInspector: invalid request JSON:" << parseError.errorString();
            return;
        }
    }
    m_requestRereads = 0;

    // Already carried out: the watcher reports a write the look found long
    // ago (on macOS 0.5 s later). The id check in processRequest catches
    // that too, but only for a request that has an id - one without (e.g.
    // tst_inspector_dojo's) was carried out twice, a reload reloaded again.
    if (seen.lastModified() == m_requestHandledAt && seen.size() == m_requestHandledSize)
        return;
    m_requestHandledAt = seen.lastModified();
    m_requestHandledSize = seen.size();

    processRequest(doc.object());
}

QJsonObject ClayInspector::dispatchAction(const QString& action,
                                          const QJsonObject& request)
{
    QJsonObject response;
    if (action == "snapshot")
        response = handleSnapshot(request);
    else if (action == "eval")
        response = handleEval(request);
    else if (action == "tree")
        response = handleTree(request);
    else if (action == "inspect")
        response = handleInspect(request);
    else if (action == "project")
        response = handleProject(request);
    else if (action == "pick")
        response = handlePick(request);
    else if (action == "trace")
        response = handleTrace(request);
    else if (action == "reload")
        response = handleReload(request);
    else if (action == "waitForRoot")
        response = handleWaitForRoot(request);
    else if (action == "time")
        response = handleTime(request);
    else if (action == "input")
        response = handleInput(request);
    else if (action == "errors")
        response = handleErrors(request);
    else if (action == "saveCad")
        response = handleSaveCad(request);
    else if (action == "annotations")
        response = handleAnnotations(request);
    else if (action == "annotate")
        response = handleAnnotate(request);
    else if (action == "batch")
        response = handleBatch(request);
    else
        response["error"] = QString("Unknown action: %1").arg(action);
    return response;
}

void ClayInspector::processRequest(const QJsonObject& request)
{
    // A blocking action spins the event loop; the watcher can then hand us the
    // next request.json mid-flight. Answering it would interleave two payloads
    // into one response.json, and the outer write wins anyway - so drop it and
    // let the outer response say so. The dropped request keeps no answer, which
    // is honest: a caller must have its reply before sending the next request.
    if (m_inRequest) {
        ++m_reentrantDropped;
        return;
    }

    // The same request, delivered twice, must not be carried out twice.
    //
    // A single write to request.json is routinely reported more than once -
    // a writer truncates and then writes, and QFileSystemWatcher reports
    // both - so the file is read twice with identical contents. Every action
    // then ran twice, and the damage depended on the action: a reload
    // advanced the generation by two, and a request to step thirty frames
    // stepped sixty. That last one was the dangerous shape, because each
    // dispatch reset the acknowledgement counter and the answer still said
    // thirty: the caller was told exactly what it asked for while the
    // simulation had run twice as far.
    //
    // Deduplicated on the caller's own id, which the protocol already
    // requires to be unique per request and which is already echoed back as
    // requestId. A request without an id cannot be told apart from a repeat
    // of itself and is let through, which is the old behaviour.
    const QString id = request.value("id").toString();
    if (!id.isEmpty() && id == m_lastRequestId)
        return;
    m_lastRequestId = id;

    m_inRequest = true;

    QString action = request.value("action").toString("snapshot");

    // Only a handler that actually grabs an image sets this.
    m_renderedAt = QDateTime();

    QJsonObject response = dispatchAction(action, request);

    response["ts"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    response["action"] = action;
    // Echo the caller-supplied id so agents can correlate a reply to their
    // request and ignore stale responses from earlier roundtrips.
    if (request.contains("id"))
        response["requestId"] = request.value("id");
    if (m_reentrantDropped > 0) {
        response["reentrantDropped"] = m_reentrantDropped;
        m_reentrantDropped = 0;
    }

    m_inRequest = false;
    writeResponse(response);
}

QJsonObject ClayInspector::handleBatch(const QJsonObject& request)
{
    QJsonObject response;

    if (!request.value("steps").isArray()) {
        response["error"] = "batch: 'steps' must be an array of requests";
        return response;
    }
    QJsonArray steps = request.value("steps").toArray();
    if (steps.isEmpty()) {
        response["error"] = "batch: 'steps' is empty";
        return response;
    }
    // A cap, not a policy: a batch runs synchronously inside one file-watch
    // callback, so an unbounded one would freeze the UI with no way out.
    const int MAX_STEPS = 32;
    if (steps.size() > MAX_STEPS) {
        response["error"] = QString("batch: too many steps (%1 > %2)")
                                .arg(steps.size()).arg(MAX_STEPS);
        return response;
    }

    // Trace sampling is suspended for the duration. A blocking step spins the
    // event loop, so the trace timer would otherwise fire mid-batch and write
    // its completion into response.json - which the batch response then
    // overwrites, losing the summary. A batch is a synchronous burst; the
    // trace resumes (and re-checks its timeout) as soon as it returns.
    auto muteTrace = [this](bool mute) {
        if (m_traceTimer) m_traceTimer->blockSignals(mute);
    };
    muteTrace(true);

    QJsonArray results;
    int failedStep = -1;
    QString failure;

    for (int i = 0; i < steps.size(); ++i) {
        QJsonObject result;
        QString stepAction;

        if (!steps.at(i).isObject()) {
            result["error"] = "step must be an object";
        } else {
            QJsonObject step = steps.at(i).toObject();
            stepAction = step.value("action").toString();
            if (stepAction.isEmpty()) {
                // Deliberately no 'snapshot' default here: a step written as
                // {"input": {...}} would silently become a snapshot and the
                // caller would believe the key was sent.
                result["error"] = "step needs an \"action\"; a step is a whole "
                                  "request, e.g. {\"action\":\"input\","
                                  "\"key\":{\"key\":\"V\"}}";
            } else if (stepAction == "batch") {
                result["error"] = "batch steps cannot nest";
            } else {
                result = dispatchAction(stepAction, step);
                muteTrace(true);  // a trace step may have started a new timer
            }
        }

        if (!stepAction.isEmpty())
            result["action"] = stepAction;
        // Per step, not per batch: a reload landing mid-batch must be visible
        // rather than silently changing what the later steps measured.
        result["generation"] = m_generation;
        results.append(result);

        QString err = result.value("error").toString();
        if (!err.isEmpty()) {
            failedStep = i;
            failure = err;
            break;  // never continue past a failure
        }
    }

    muteTrace(false);

    response["steps"] = results;
    response["stepsRun"] = results.size();
    response["stepsTotal"] = steps.size();
    if (failedStep >= 0) {
        response["failedStep"] = failedStep;
        // Also as a plain 'error' so every existing "did it work?" check keeps
        // working on a batch response without knowing about batches.
        response["error"] = QString("batch: step %1 failed: %2")
                                .arg(failedStep).arg(failure);
    }
    return response;
}

int ClayInspector::currentLoadGeneration() const
{
    return (m_phase == Phase::Starting || m_phase == Phase::Reloading)
               ? m_generation + 1 : m_generation;
}

QString ClayInspector::sandboxPath() const
{
    if (m_container) {
        QUrl src = m_container->source();
        if (src.isLocalFile())
            return src.toLocalFile();
        if (!src.isEmpty())
            return src.toString();
    }
    return QFileInfo(m_sandboxDir).absoluteFilePath();
}

QJsonObject ClayInspector::readDojoState() const
{
    if (m_sandboxDir.isEmpty())
        return {};
    QFile f(m_sandboxDir + "/.clay/inspect/dojo.json");
    if (!f.open(QIODevice::ReadOnly))
        return {};
    auto doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    return doc.object();
}

QJsonObject ClayInspector::buildStatus() const
{
    QJsonObject st;

    // 'alive' is not a measurement — it is the fact that this process got far
    // enough to write a response. A dead inspector writes nothing at all, so
    // the value is only meaningful together with a matching requestId (or a
    // fresh 'ts'); a stale response.json on disk carries alive:true too.
    st["alive"] = true;
    st["rootLoaded"] = sceneRoot() != nullptr;
    st["generation"] = m_generation;
    st["phase"] = phaseName(m_phase);
    st["reloadCount"] = m_reloadCount;
    if (!m_viewRestore.isEmpty()) {
        st["viewRestore"] = m_viewRestore;
        st["viewRestoredGeneration"] = m_viewRestoredGeneration;
    }
    if (!m_xrState.isEmpty())
        st["xr"] = m_xrState;
    st["runId"] = m_runId;
    st["sandbox"] = sandboxPath();
    if (!m_instanceName.isEmpty())
        st["instanceId"] = m_instanceName;
    // Set only when this response carries a capture, and set to the moment the
    // image was grabbed — this is what makes "is the picture I am looking at
    // the one I just asked for?" answerable without deleting files first.
    if (m_renderedAt.isValid())
        st["renderedAt"] = m_renderedAt.toString(Qt::ISODateWithMs);

    // Supervisor facts come from the dojo's own artifact, never from a second
    // channel invented here.
    QJsonObject dojo = readDojoState();
    bool supervised = !dojo.isEmpty();
    st["supervised"] = supervised;
    // Restarts are respawns, i.e. every child after the first.
    st["restarts"] = supervised ? qMax(0, dojo.value("generation").toInt() - 1) : 0;

    // lastError: the newest of "most recent QML error" and "how the last child
    // died", so a crash loop is visible even when this loader logged nothing.
    QString lastError;
    QDateTime lastErrorAt;
    if (!m_errorBuffer.isEmpty()) {
        lastError = m_errorBuffer.last().text;
        lastErrorAt = m_errorBuffer.last().ts;
    }
    if (supervised) {
        QString phase = dojo.value("phase").toString();
        bool bad = (phase == "child_crashed" || phase == "child_exited"
                    || phase == "start_failed" || phase == "gave_up");
        if (bad) {
            QString msg;
            if (dojo.contains("reason"))
                msg = dojo.value("reason").toString();
            else if (dojo.contains("lastExitCode"))
                msg = QString("child exited %1 (%2)")
                          .arg(dojo.value("lastExitCode").toInt())
                          .arg(dojo.value("lastExitStatus").toString());
            else
                msg = QString("supervisor phase %1: %2")
                          .arg(phase, dojo.value("lastExitStatus").toString());
            auto at = QDateTime::fromString(dojo.value("updatedAt").toString(),
                                            Qt::ISODateWithMs);
            if (lastError.isEmpty() || (at.isValid() && at > lastErrorAt)) {
                lastError = msg;
                lastErrorAt = at;
            }
        }
        if (phase == "gave_up")
            st["supervisorGaveUp"] = true;
    }
    if (!lastError.isEmpty()) {
        st["lastError"] = lastError;
        if (lastErrorAt.isValid())
            st["lastErrorAt"] = lastErrorAt.toString(Qt::ISODateWithMs);
    }

    return st;
}

QJsonObject ClayInspector::handleErrors(const QJsonObject& request)
{
    QJsonObject response;

    // Absent sinceGeneration means "everything still buffered", which after a
    // reload is exactly the diagnostics of the current load: the buffers are
    // cleared before every reload.
    bool filtered = request.contains("sinceGeneration");
    int since = request.value("sinceGeneration").toInt(0);

    auto pack = [&](const QList<Diagnostic>& buf) {
        QJsonArray arr;
        for (const auto& d : buf) {
            if (filtered && d.generation < since)
                continue;
            QJsonObject o;
            o["generation"] = d.generation;
            o["ts"] = d.ts.toString(Qt::ISODateWithMs);
            o["text"] = d.text;
            if (!d.file.isEmpty()) {
                o["file"] = d.file;
                o["line"] = d.line;
            }
            arr.append(o);
        }
        return arr;
    };

    QJsonArray errors = pack(m_errorBuffer);
    QJsonArray warnings = pack(m_warningBuffer);

    // Structured here, unlike snapshot's plain string arrays of the same names
    // — this action exists precisely to carry file/line/generation.
    response["errors"] = errors;
    response["warnings"] = warnings;
    response["errorCount"] = errors.size();
    response["warningCount"] = warnings.size();
    if (filtered)
        response["sinceGeneration"] = since;
    // Buffers are capped; say so rather than let a caller assume completeness.
    response["truncated"] = (m_errorBuffer.size() >= MAX_LOG_ENTRIES
                             || m_warningBuffer.size() >= MAX_LOG_ENTRIES);
    return response;
}

// --- Annotations (issue #182) ------------------------------------------------
// The user's spatial remarks about the running scene. Additive to v3: nothing
// existing changes shape. Two actions only, and neither of them deletes -
// clearing an annotation is the user's, in their own overlay.

QJsonObject ClayInspector::handleSaveCad(const QJsonObject& request)
{
    QJsonObject response;
    const QString file = request.value("file").toString();
    if (!m_saveCad || file.isEmpty()) {
        response["ok"] = false;
        response["error"] = m_saveCad ? "saveCad: give \"file\", the .dxf or .dwg to write"
                                      : "saveCad: this host writes no CAD files";
        return response;
    }
    QJsonObject whole = request;
    whole["file"] = resolveArtifactPath(file);
    return m_saveCad(whole);
}

QJsonObject ClayInspector::handleAnnotations(const QJsonObject& request)
{
    QJsonObject response;

    const QString status = request.value("status").toString();
    if (!status.isEmpty() && status != "open" && status != "addressed"
        && status != "any") {
        response["error"] = QStringLiteral(
            "annotations: \"status\" is \"open\", \"addressed\" or \"any\"");
        return response;
    }
    // Absent means every generation; present means "since the scene I changed",
    // the same contract the 'errors' action uses.
    const int since = request.contains("sinceGeneration")
                      ? request.value("sinceGeneration").toInt(0) : -1;
    const int limit = request.value("limit").toInt(0);

    QString error;
    const QJsonArray all = ClayScene::Annotations::load(m_crewDir, &error);
    if (!error.isEmpty()) {
        response["error"] = error;
        return response;
    }

    int open = 0, addressed = 0;
    for (const auto& value : all) {
        const QString s = value.toObject().value("status").toString("open");
        if (s == "addressed") ++addressed; else ++open;
    }

    QJsonArray selected =
        ClayScene::Annotations::filter(all, status, since, limit);

    // Where the frozen crop actually is, and - on request - where the anchor
    // points NOW, so an agent does not have to re-derive either.
    const bool reproject = request.value("reproject").toBool(false);
    auto* rootItem = sceneRoot();
    QJsonArray out;
    for (const auto& value : selected) {
        QJsonObject entry = value.toObject();
        const QString crop = entry.value("crop").toString();
        if (!crop.isEmpty()) {
            const QString abs =
                ClayScene::Annotations::cropAbsolutePath(m_crewDir, crop);
            if (QFile::exists(abs))
                entry["cropPath"] = abs;
            else
                entry["cropMissing"] = true;
        }
        if (reproject && entry.value("anchor").isObject()) {
            // No root means no answer, said plainly - a missing 'now' that
            // could equally mean "the anchor is gone" would be unreadable.
            entry["now"] = rootItem
                ? ClayScene::reproject(rootItem, entry.value("anchor").toObject())
                : QJsonObject{{"resolved", false},
                              {"reason", "nothing is loaded right now"}};
        }
        out.append(entry);
    }

    response["annotations"] = out;
    response["count"] = out.size();
    response["total"] = all.size();
    response["openCount"] = open;
    response["addressedCount"] = addressed;
    response["store"] = ClayScene::Annotations::indexPath(m_crewDir);
    return response;
}

QJsonObject ClayInspector::handleAnnotate(const QJsonObject& request)
{
    QJsonObject response;

    // Not "id": that key is the caller's own request-correlation id on every
    // action, and letting the two share a name means a driver that stamps its
    // requests silently addresses an annotation named after a UUID.
    const QString id = request.value("annotationId").toString();
    if (id.isEmpty()) {
        response["error"] = QStringLiteral(
            "annotate: give the \"annotationId\" of the annotation you "
            "addressed (\"id\" is the request's own correlation id)");
        return response;
    }
    const QString note = request.value("note").toString().trimmed();
    if (note.isEmpty()) {
        // The note is the point: "addressed" without saying what was done
        // leaves the user re-deriving it from a diff.
        response["error"] = QStringLiteral(
            "annotate: give a short \"note\" saying what you did about it");
        return response;
    }
    // The action has exactly one meaning. Re-opening and deleting are the
    // user's, in the overlay - an agent that could undo its own record would
    // make the record worthless.
    if (request.contains("status")
        && request.value("status").toString() != "addressed") {
        response["error"] = QStringLiteral(
            "annotate: only marks an annotation addressed; reopening and "
            "clearing are the user's");
        return response;
    }

    QJsonObject patch;
    patch["status"] = "addressed";
    patch["addressedNote"] = note;
    patch["addressedAt"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    patch["addressedGeneration"] = m_generation;

    QString error;
    if (!ClayScene::Annotations::patchEntry(m_crewDir, id, patch, &error)) {
        response["error"] = error;
        return response;
    }

    response["annotated"] = id;
    // Not "status": the envelope owns that key on every response and would
    // overwrite this one on its way out - silently, and only outside a batch,
    // which is the worst way to find out. Same convention as reloadStatus and
    // traceStatus.
    response["annotateStatus"] = "addressed";
    response["addressedNote"] = note;
    response["addressedAt"] = patch.value("addressedAt");

    QJsonObject payload;
    payload["id"] = id;
    payload["note"] = note;
    appendEvent("annotation_addressed", payload);
    return response;
}

QJsonObject ClayInspector::writeAnnotationCrop(const QString& id,
                                               const QRectF& rect)
{
    QJsonObject result;

    auto* rootItem = sceneRoot();
    if (!rootItem) {
        result["error"] = QStringLiteral("no sandbox root to capture");
        return result;
    }
    if (rect.isEmpty()) {
        result["error"] = QStringLiteral("an empty rect has nothing to crop");
        return result;
    }

    // The overlay works in logical pixels; the grab comes back in device
    // pixels. Getting this wrong halves the crop on a retina screen.
    auto* win = rootItem->window();
    const qreal dpr = win ? win->effectiveDevicePixelRatio() : 1.0;
    const QRect device(qFloor(rect.x() * dpr), qFloor(rect.y() * dpr),
                       qCeil(rect.width() * dpr), qCeil(rect.height() * dpr));

    ClayScene::CaptureRequest req;
    req.crop = device;
    // A rect entirely off-screen is an error here, not a clamp - and for an
    // annotation that means "no crop", not "no annotation": the note and the
    // rect are still the record. A rect that only partly overlaps yields the
    // visible part, flagged, so nobody reads a half picture as the whole one.
    auto shot = ClayScene::capture(*m_host, req);
    if (!shot.ok()) {
        result["error"] = shot.error;
        return result;
    }

    const QString relative = ClayScene::Annotations::cropRelativePath(id);
    const QString path =
        ClayScene::Annotations::cropAbsolutePath(m_crewDir, relative);
    QString saveError;
    if (!ClayScene::saveImage(shot.image, path, &saveError)) {
        result["error"] = saveError;
        return result;
    }

    result["crop"] = relative;
    result["cropPath"] = path;
    if (shot.image.width() != device.width()
        || shot.image.height() != device.height())
        result["cropClipped"] = true;
    return result;
}

QVariantMap ClayInspector::attachAnnotation(const QString& id, const QRectF& rect)
{
    QJsonObject result;

    auto* rootItem = sceneRoot();
    const QJsonObject anchor = rootItem
        ? ClayScene::resolveAnchor(rootItem, rect)
        : QJsonObject{{"resolved", false}, {"reason", "no sandbox root"}};
    result["anchor"] = anchor;

    QJsonObject patch;
    patch["anchor"] = anchor;

    const QJsonObject crop = writeAnnotationCrop(id, rect);
    if (crop.contains("error")) {
        // The crop is evidence, not the record. Losing it must not lose the
        // annotation, so the failure is reported and the entry says the crop
        // is absent rather than pointing at a file that is not there.
        result["cropError"] = crop.value("error");
        patch["crop"] = QJsonValue::Null;
    } else {
        result["crop"] = crop.value("crop");
        result["cropPath"] = crop.value("cropPath");
        patch["crop"] = crop.value("crop");
        if (crop.contains("cropClipped")) {
            result["cropClipped"] = true;
            patch["cropClipped"] = true;
        }
    }

    QString error;
    const bool stored =
        ClayScene::Annotations::patchEntry(m_crewDir, id, patch, &error);
    result["stored"] = stored;
    if (!stored)
        result["storeError"] = error;
    return result.toVariantMap();
}

QVariantMap ClayInspector::resolveAnchor(const QRectF& rect) const
{
    auto* rootItem = sceneRoot();
    if (!rootItem)
        return QVariantMap{{"resolved", false}, {"reason", "no sandbox root"}};
    return ClayScene::resolveAnchor(rootItem, rect).toVariantMap();
}

QVariantMap ClayInspector::reprojectAnchor(const QVariantMap& anchor) const
{
    auto* rootItem = sceneRoot();
    if (!rootItem)
        return QVariantMap{{"resolved", false}, {"reason", "no sandbox root"}};
    return ClayScene::reproject(rootItem, QJsonObject::fromVariantMap(anchor))
        .toVariantMap();
}

int ClayInspector::openAnnotationCount() const
{
    int open = 0;
    for (const auto& value : ClayScene::Annotations::load(m_crewDir)) {
        if (value.toObject().value("status").toString("open") != "addressed")
            ++open;
    }
    return open;
}

void ClayInspector::attachDiagnostics(QJsonObject& response) const
{
    QJsonArray logTail;
    int logStart = qMax(0, m_logBuffer.size() - 50);
    for (int i = logStart; i < m_logBuffer.size(); ++i)
        logTail.append(m_logBuffer.at(i));
    response["logTail"] = logTail;

    // Plain strings, unchanged: this is the v2 shape every existing recipe
    // reads. The 'errors' action is where file/line/generation live.
    QJsonArray warnings;
    for (const auto& w : m_warningBuffer)
        warnings.append(w.text);
    response["warnings"] = warnings;

    QJsonArray errors;
    for (const auto& e : m_errorBuffer)
        errors.append(e.text);
    response["errors"] = errors;
}

QJsonObject ClayInspector::handleSnapshot(const QJsonObject& request)
{
    QJsonObject response;

    auto* rootItem = sceneRoot();
    if (!rootItem) {
        response["error"] = "No sandbox root item available";
        attachDiagnostics(response);
        return response;
    }

    // Root properties (auto-captured primitives)
    response["rootProperties"] = ClayScene::collectCustomProperties(rootItem);

    // flagInfo() if available
    QJsonValue flagInfo = ClayScene::callJsonFunction(rootItem, "flagInfo");
    if (!flagInfo.isNull())
        response["flagInfo"] = flagInfo;

    // viewState() if the sandbox supports place-keeping across reloads
    QJsonValue viewState = captureViewState(rootItem);
    if (!viewState.isNull())
        response["viewState"] = viewStateToShow(viewState);

    // scenarios() if the sandbox offers checkpoints
    QJsonValue scenarios = ClayScene::callJsonFunction(rootItem, "scenarios");
    if (scenarios.isArray())
        response["scenarios"] = scenarios.toArray();

    // Eval expressions if requested
    if (request.contains("eval")) {
        QJsonArray exprs;
        auto evalVal = request.value("eval");
        if (evalVal.isArray())
            exprs = evalVal.toArray();
        else if (evalVal.isString())
            exprs.append(evalVal.toString());
        response["eval"] = ClayScene::evalExpressions(rootItem, exprs);
    }

    // Wait for the picture to stop moving before grabbing it. Runs on its own
    // too, so "let the transition finish, then look" is one request.
    runSettle(request.value("settle"), response);

    // Screenshot and/or diff.
    runCapture(request, rootItem, response);

    attachDiagnostics(response);

    return response;
}

void ClayInspector::runSettle(const QJsonValue& spec, QJsonObject& response)
{
    const bool wanted = spec.isObject() || spec.toBool(false);
    if (!wanted)
        return;

    ClayScene::SettleRequest req;
    if (spec.isObject()) {
        const auto o = spec.toObject();
        req.timeoutMs = o.value("timeoutMs").toInt(req.timeoutMs);
        req.stableFrames = o.value("stableFrames").toInt(req.stableFrames);
        req.intervalMs = o.value("intervalMs").toInt(req.intervalMs);
        req.tolerance = o.value("tolerance").toInt(req.tolerance);
    }

    const auto res = ClayScene::settle(*m_host, req);

    // Reported in full, always: a caller has to be able to tell "quiet" from
    // "timed out while still moving". A scene in permanent motion is a fact
    // about the scene, not a failure of the request.
    QJsonObject out;
    out["settled"] = res.settled;
    out["waitedMs"] = res.waitedMs;
    out["framesCompared"] = res.framesCompared;
    out["lastDelta"] = res.lastDelta;
    if (!res.error.isEmpty())
        out["error"] = res.error;
    response["settle"] = out;
}

void ClayInspector::runCapture(const QJsonObject& request, QQuickItem* rootItem,
                               QJsonObject& response)
{
    const QJsonValue shotValue = request.value("screenshot");
    // "screenshot": true keeps its old meaning; an object carries the framing.
    const bool wantShot = shotValue.isObject() || shotValue.toBool(false);
    const bool wantDiff = request.contains("diff")
                          && !request.value("diff").isNull();
    if (!wantShot && !wantDiff)
        return;

    const QJsonObject opts = shotValue.toObject();

    ClayScene::CaptureRequest capReq;
    QString optionError;
    if (opts.contains("crop"))
        capReq.crop = resolveCrop(opts.value("crop"), rootItem, &optionError);
    capReq.scale = opts.value("scale").toDouble(1.0);
    capReq.targetWidth = opts.value("width").toInt(0);
    capReq.timeoutMs = opts.value("timeoutMs").toInt(capReq.timeoutMs);

    if (!optionError.isEmpty()) {
        response["screenshotError"] = optionError;
        return;
    }

    const auto capture = ClayScene::capture(*m_host, capReq);
    // Stamp the grab, not the write: status.renderedAt is only worth
    // anything if it is the moment the pixels were taken.
    const QDateTime grabbedAt = QDateTime::currentDateTime();
    if (!capture.ok()) {
        // A failed grab used to be indistinguishable from a stale file
        // left behind by an earlier run.
        response["screenshotError"] =
            capture.error.isEmpty() ? QStringLiteral("capture failed")
                                    : capture.error;
        return;
    }
    m_renderedAt = grabbedAt;

    // What was actually produced, not what was asked for.
    QJsonObject size;
    size["width"] = capture.image.width();
    size["height"] = capture.image.height();
    response["screenshotSize"] = size;

    if (wantShot) {
        const QString path = opts.contains("path")
            ? resolveArtifactPath(opts.value("path").toString())
            : m_inspectDir + "/screenshot.png";
        QString saveError;
        if (ClayScene::saveImage(capture.image, path, &saveError))
            response["screenshot"] = path;
        else
            response["screenshotError"] = saveError;
    }

    if (wantDiff) {
        QString diffError;
        const auto diff = diffAgainstBaseline(request.value("diff"),
                                              capture.image, &diffError);
        if (diffError.isEmpty())
            response["diff"] = diff;
        else
            response["diffError"] = diffError;
    }
}

QJsonObject ClayInspector::diffAgainstBaseline(const QJsonValue& spec,
                                               const QImage& shot,
                                               QString* error) const
{
    QString baseline;
    // Two GPU renders of the same scene are not bit-identical; a small
    // per-channel tolerance is what keeps that from reading as a regression.
    int tolerance = 2;
    if (spec.isString()) {
        baseline = spec.toString();
    } else if (spec.isObject()) {
        const auto o = spec.toObject();
        baseline = o.value("baseline").toString();
        tolerance = o.value("tolerance").toInt(tolerance);
    }
    if (baseline.isEmpty()) {
        *error = QStringLiteral("diff: give a baseline PNG path");
        return {};
    }

    const QString path = resolveArtifactPath(baseline);
    QImage before;
    if (!before.load(path)) {
        // A missing baseline that silently skips the comparison is how a
        // regression check passes forever without ever comparing anything.
        *error = QStringLiteral("diff: cannot read baseline '%1'").arg(path);
        return {};
    }

    const auto d = ClayScene::diffImages(before, shot, tolerance);
    if (!d.ok()) {
        *error = d.error;
        return {};
    }

    QJsonObject out;
    out["baseline"] = path;
    out["tolerance"] = tolerance;
    out["delta"] = d.delta;
    out["changedPixels"] = d.changedPixels;
    if (!d.changedBounds.isNull()) {
        QJsonObject b;
        b["x"] = d.changedBounds.x();
        b["y"] = d.changedBounds.y();
        b["width"] = d.changedBounds.width();
        b["height"] = d.changedBounds.height();
        out["changedBounds"] = b;
    }
    return out;
}

QString ClayInspector::resolveArtifactPath(const QString& path) const
{
    if (path.isEmpty())
        return path;
    const QFileInfo info(path);
    if (info.isAbsolute())
        return info.absoluteFilePath();
    // Relative resolves under .clay/inspect/, never the loader's cwd (that
    // ambiguity is what made the throwaway crop scripts in #169 write their
    // output somewhere nobody looked) and never the sandbox dir itself: the
    // dojo watches that whole tree and skips only .clay/, so a capture
    // written beside the sandbox triggers a RELOAD. That was not theoretical
    // - a three-step batch here captured, reloaded because of its own first
    // capture, and measured a different scene in step three (visible only
    // because per-step generation went 1 -> 2).
    return QDir(m_inspectDir).absoluteFilePath(path);
}

QJsonObject ClayInspector::handleEval(const QJsonObject& request)
{
    QJsonObject response;

    auto* rootItem = sceneRoot();
    if (!rootItem) {
        response["error"] = "No sandbox root item available";
        attachDiagnostics(response);
        return response;
    }

    QJsonArray exprs;
    auto evalVal = request.value("eval");
    if (evalVal.isArray())
        exprs = evalVal.toArray();
    else if (evalVal.isString())
        exprs.append(evalVal.toString());

    response["eval"] = ClayScene::evalExpressions(rootItem, exprs);
    return response;
}

QJsonObject ClayInspector::handleTree(const QJsonObject& request)
{
    QJsonObject response;

    auto* rootItem = sceneRoot();
    if (!rootItem) {
        response["error"] = "No sandbox root item available";
        attachDiagnostics(response);
        return response;
    }

    int maxDepth = request.value("maxDepth").toInt(-1);
    bool fullDetail = request.value("detail").toString("overview") == "full";

    // A full tree costs a few hundred ms and dumps the whole scene, which is
    // too expensive to put inside a verification loop. With a selector you
    // get just the items you are working on.
    const QString select = request.value("select").toString();
    const QString objectName = request.value("objectName").toString();
    if (!select.isEmpty() || !objectName.isEmpty()) {
        // Default depth 0 here: "show me these items", not their subtrees.
        response["items"] = ClayScene::findItems(
            rootItem, select, objectName,
            request.contains("maxDepth") ? maxDepth : 0, fullDetail,
            request.value("limit").toInt(0));
        response["select"] = select.isEmpty() ? objectName : select;
        return response;
    }

    response["tree"] = ClayScene::buildItemTree(rootItem, maxDepth, fullDetail);
    return response;
}

QJsonObject ClayInspector::handleInspect(const QJsonObject& request)
{
    QJsonObject response;

    auto* rootItem = sceneRoot();
    if (!rootItem) {
        response["error"] = "No sandbox root item available";
        attachDiagnostics(response);
        return response;
    }

    // Ask the renderer what it actually got. Every type that implements the
    // clayInspect() hook answers here; the inspector knows none of them by
    // name. "lines" is the documented shorthand for the common case.
    ClayScene::InspectSelector selector;
    selector.type = request.value("select").toString();
    if (selector.type.compare("lines", Qt::CaseInsensitive) == 0)
        selector.type = QStringLiteral("LineBatch3D");
    selector.objectName = request.value("objectName").toString();
    selector.limit = request.value("limit").toInt(0);
    selector.fullDetail = request.value("fullDetail").toBool(false);

    response["inspect"] = ClayScene::inspect(rootItem, selector);
    return response;
}

QJsonObject ClayInspector::handleProject(const QJsonObject& request)
{
    QJsonObject response;

    auto* rootItem = sceneRoot();
    if (!rootItem) {
        response["error"] = "No sandbox root item available";
        attachDiagnostics(response);
        return response;
    }

    const auto world = request.value("world").toArray();
    if (world.size() != 3) {
        response["error"] = "project: give \"world\": [x, y, z]";
        return response;
    }

    return ClayScene::project(rootItem, world.at(0).toDouble(),
                              world.at(1).toDouble(), world.at(2).toDouble(),
                              request.value("view").toString());
}

QJsonObject ClayInspector::handlePick(const QJsonObject& request)
{
    QJsonObject response;

    auto* rootItem = sceneRoot();
    if (!rootItem) {
        response["error"] = "No sandbox root item available";
        attachDiagnostics(response);
        return response;
    }

    if (!request.contains("x") || !request.contains("y")) {
        response["error"] = "pick: give x and y in viewport pixels";
        return response;
    }

    // Grab first so the reported colour is the pixel actually rendered there,
    // not an inference from the scene graph.
    const auto shot = ClayScene::capture(*m_host);
    const QImage* frame = shot.ok() ? &shot.image : nullptr;
    return ClayScene::pick(rootItem, request.value("x").toDouble(),
                           request.value("y").toDouble(),
                           request.value("view").toString(), frame);
}

QJsonObject ClayInspector::handleReload(const QJsonObject& request)
{
    QJsonObject response;

    if (request.contains("scenario")) {
        QString scenario = request.value("scenario").toString();
        m_pendingScenario = scenario;
        if (request.value("rearm").toBool(false))
            m_rearmScenario = scenario;
        response["scenario"] = scenario;
        response["rearm"] = !m_rearmScenario.isEmpty();
    }
    if (request.contains("rearm") && !request.value("rearm").toBool()) {
        m_rearmScenario.clear();
        response["rearm"] = false;
    }

    // fresh: the new root gets no view state. A lab's viewState carries its
    // scenario, sim time and parameters, and it is applied AFTER the requested
    // scenario - so without this a reload into "tunnel" from "open-sky" came
    // up in "open-sky" at the old time, with the old parameters (#566). The
    // capture already held goes too: one kept from before a load error would
    // otherwise come back on this reload.
    const bool fresh = request.value("fresh").toBool(false);
    if (fresh) {
        if (!m_capturedViewState.isNull())
            appendEvent("view_state_dropped");
        m_capturedViewState = QJsonValue::Null;
        // and the saved one: a restart must not bring back what was dropped
        QFile::remove(viewStatePath());
        m_lastSavedView.clear();
        response["fresh"] = true;
    }

    // reloadRequested reaches markReloading() synchronously (a direct
    // connection in MainWindow), so the flag covers exactly this reload and
    // not a file-watch reload that comes after it.
    m_freshReload = fresh;
    emit reloadRequested();
    m_freshReload = false;
    response["reloadStatus"] = "requested";
    response["phase"] = phaseName(m_phase);
    return response;
}

void ClayInspector::applyScenarioToRoot(const QString& name)
{
    auto* rootItem = sceneRoot();
    if (!rootItem)
        return;

    bool ok = ClayScene::hasFunction(rootItem, "applyScenario")
              && ClayScene::callVoid(rootItem,
                     QString("applyScenario(%1)")
                         .arg(ClayScene::jsStringLiteral(name)));

    QJsonObject payload;
    payload["name"] = name;
    payload["ok"] = ok;
    appendEvent("scenario_applied", payload);
    if (!ok)
        qWarning() << "ClayInspector: applying scenario" << name
                   << "failed (no applyScenario() on the sandbox root?)";
}

bool ClayInspector::applyViewStateToRoot(const QJsonValue& state)
{
    auto* rootItem = sceneRoot();
    if (!rootItem || !state.isObject())
        return false;

    // A root without both functions hands the state to the parts its scene
    // declares (#647), as a value - the same rule the capture took it by.
    if (!rootCarriesViewState(rootItem)) {
        QString why;
        const bool ok = ClayScene::applyDeclaredState(rootItem, state, &why);
        if (!ok)
            qWarning().noquote() << "ClayInspector: restoring scene state failed:" << why;
        return ok;
    }

    // Compact JSON is a valid JS object literal - inject directly.
    QString json = QString::fromUtf8(
        QJsonDocument(state.toObject()).toJson(QJsonDocument::Compact));
    bool ok = ClayScene::callVoid(rootItem, QString("applyViewState(%1)").arg(json));

    if (!ok)
        qWarning() << "ClayInspector: restoring view state failed"
                   << "(applyViewState() on the sandbox root threw)";
    return ok;
}

QJsonObject ClayInspector::handleTime(const QJsonObject& request)
{
    QJsonObject response;
    if (!m_timeCtrl) {
        response["error"] = "time control unavailable";
        return response;
    }

    if (request.contains("scale"))
        m_timeCtrl->setTimeScale(request.value("scale").toDouble(1.0));
    if (request.contains("paused"))
        m_timeCtrl->setPaused(request.value("paused").toBool());
    if (request.contains("step")) {
        // Stepping is defined relative to a frozen simulation.
        m_timeCtrl->setPaused(true);
        int frames = request.value("step").toInt(1);
        int acked = m_timeCtrl->requestStep(frames);
        response["stepped"] = acked;
        if (acked == 0)
            response["error"] =
                "step: no world consumed the step request "
                "(sandbox without a ClayWorld2d?)";
    }

    response["paused"] = m_timeCtrl->paused();
    response["scale"] = m_timeCtrl->timeScale();
    return response;
}

QJsonObject ClayInspector::handleInput(const QJsonObject& request)
{
    QJsonObject response;
    auto* root = sceneRoot();

    if (request.contains("gamepad")) {
        if (!m_inputCtrl) {
            response["error"] = "input control unavailable";
            return response;
        }
        // Every input of the full layout can be set; a nes controller
        // reads only its own. A misspelt name fails rather than leaving the
        // input neutral without a word.
        auto gp = request.value("gamepad").toObject();
        QVariantMap state;
        QStringList unknown;
        for (auto it = gp.begin(); it != gp.end(); ++it) {
            if (it.key() == QLatin1String("durationMs"))
                continue;
            if (!ClayInputControl::inputNames().contains(it.key()))
                unknown << it.key();
            else if (ClayInputControl::isButton(it.key()))
                state[it.key()] = it.value().toBool(false);
            else
                state[it.key()] = it.value().toDouble(0.0);
        }
        if (!unknown.isEmpty()) {
            response["error"] = QString("gamepad: no input %1 - inputs are %2")
                .arg(unknown.join(", "),
                     ClayInputControl::inputNames().join(", "));
            return response;
        }
        m_inputCtrl->setGamepadState(state, gp.value("durationMs").toInt(0));
        response["gamepad"] = "applied";
    }

    if (request.contains("key")) {
        if (!root) {
            response["error"] = "No sandbox root item available";
            return response;
        }
        auto k = request.value("key").toObject();
        auto seq = QKeySequence::fromString(k.value("key").toString());
        if (seq.isEmpty()) {
            response["error"] = QString("key: cannot parse '%1'")
                                    .arg(k.value("key").toString());
        } else {
            auto combo = seq[0];
            auto* win = root->window();
            QString text;
            if (combo.key() >= Qt::Key_A && combo.key() <= Qt::Key_Z
                && combo.keyboardModifiers() == Qt::NoModifier)
                text = QChar(QLatin1Char(char('a' + combo.key() - Qt::Key_A)));
            if (k.value("press").toBool(true)) {
                QKeyEvent press(QEvent::KeyPress, combo.key(),
                                combo.keyboardModifiers(), text);
                QCoreApplication::sendEvent(win, &press);
            }
            if (k.value("release").toBool(true)) {
                QKeyEvent release(QEvent::KeyRelease, combo.key(),
                                  combo.keyboardModifiers(), text);
                QCoreApplication::sendEvent(win, &release);
            }
            response["key"] = "sent";
        }
    }

    if (request.contains("click")) {
        if (!root) {
            response["error"] = "No sandbox root item available";
            return response;
        }
        auto c = request.value("click").toObject();
        QPointF scenePos;
        bool resolved = false;

        if (c.contains("objectName")) {
            auto name = c.value("objectName").toString();
            QQuickItem* target = root->objectName() == name
                ? root : root->findChild<QQuickItem*>(name);
            if (target) {
                scenePos = target->mapToScene(
                    QPointF(target->width() / 2, target->height() / 2));
                resolved = true;
            } else {
                response["error"] =
                    QString("click: no item with objectName '%1'").arg(name);
            }
        } else if (c.contains("xWu") && c.contains("yWu")) {
            // World units resolve through the sandbox's canvas — the canvas
            // owns the coordinate system, so ask it (fails cleanly when the
            // sandbox has no canvas, e.g. a plain QML app).
            QQmlExpression expr(qmlContext(root), root,
                QString("canvas.worldToScene(%1, %2)")
                    .arg(c.value("xWu").toDouble())
                    .arg(c.value("yWu").toDouble()));
            QVariant result = expr.evaluate();
            auto map = result.toMap();
            if (!expr.hasError() && map.contains("x")) {
                scenePos = QPointF(map["x"].toDouble(), map["y"].toDouble());
                resolved = true;
            } else {
                response["error"] = "click: world-unit addressing needs a "
                                    "canvas ('canvas.worldToScene' failed)";
            }
        } else if (c.contains("x") && c.contains("y")) {
            scenePos = QPointF(c.value("x").toDouble(), c.value("y").toDouble());
            resolved = true;
        } else {
            response["error"] =
                "click: give x/y, xWu/yWu, or objectName";
        }

        if (resolved) {
            auto* win = root->window();
            auto button = c.value("button").toString() == "right"
                          ? Qt::RightButton : Qt::LeftButton;
            QPointF globalPos = win->mapToGlobal(scenePos);
            QMouseEvent press(QEvent::MouseButtonPress, scenePos, globalPos,
                              button, button, Qt::NoModifier);
            QCoreApplication::sendEvent(win, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, scenePos, globalPos,
                                button, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(win, &release);
            QJsonObject clickInfo;
            clickInfo["x"] = scenePos.x();
            clickInfo["y"] = scenePos.y();
            response["click"] = clickInfo;
        }
    }

    if (response.isEmpty())
        response["error"] = "input: give gamepad, key, and/or click";
    return response;
}

QJsonObject ClayInspector::handleWaitForRoot(const QJsonObject& request)
{
    QJsonObject response;
    int timeoutMs = request.value("timeoutMs").toInt(3000);

    // Early-out on terminal states: a reload is not in progress, so waiting
    // would only ever burn the timeout. Report the current situation instead
    // and let the agent decide its next move.
    bool terminal = (m_phase == Phase::Ready || m_phase == Phase::LoadError);
    bool haveRoot = sceneRoot() != nullptr;
    if (terminal) {
        response["phase"] = phaseName(m_phase);
        response["waited"] = 0;
        response["ready"] = haveRoot;
        attachDiagnostics(response);
        return response;
    }

    // Phase is Starting or Reloading — block on the next load result.
    QEventLoop loop;
    QElapsedTimer timer;
    timer.start();

    bool loaded = false;
    auto succConn = m_container
        ? connect(m_container, &HotReloadContainer::loadSucceeded,
                  &loop, [&]() { loaded = true; loop.quit(); })
        : QMetaObject::Connection();
    auto failConn = m_container
        ? connect(m_container, &HotReloadContainer::loadFailed,
                  &loop, [&](const QStringList&) { loaded = false; loop.quit(); })
        : QMetaObject::Connection();
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);

    loop.exec();

    if (succConn) disconnect(succConn);
    if (failConn) disconnect(failConn);

    response["phase"] = phaseName(m_phase);
    response["waited"] = static_cast<int>(timer.elapsed());
    response["ready"] = loaded || (sceneRoot() != nullptr);
    if (response["waited"].toInt() >= timeoutMs && !response["ready"].toBool())
        response["timedOut"] = true;
    attachDiagnostics(response);
    return response;
}

void ClayInspector::writeResponse(const QJsonObject& response)
{
    ensureInspectDir();

    // The envelope rides on every response, whatever the action and whoever
    // wrote it (the async trace completions come through here too). An answer
    // that cannot say whether anyone was home is how a dead instance gets
    // mistaken for a working one.
    QJsonObject enveloped = response;
    enveloped["status"] = buildStatus();

    // Atomic write: QSaveFile writes to a sibling temp file and commits via
    // rename(2), so an agent reading response.json concurrently never observes
    // a half-written payload. Plain open(Truncate) briefly exposes an empty
    // file, which has been known to confuse QFileSystemWatcher-based waiters.
    QString responsePath = m_inspectDir + "/response.json";
    replaceFile(responsePath, QJsonDocument(enveloped).toJson(QJsonDocument::Indented));
}

QJsonObject ClayInspector::handleTrace(const QJsonObject& request)
{
    QJsonObject response;

    if (request.value("stop").toBool(false)) {
        if (!m_traceTimer) {
            response["error"] = "No trace is running";
            return response;
        }
        stopTrace("manual");
        response["traceStatus"] = "stopped";
        response["stoppedBy"] = "manual";
        response["samples"] = m_traceSamples;
        response["duration"] = static_cast<int>(m_traceElapsed.elapsed());
        response["file"] = m_inspectDir + "/trace.jsonl";
        response["summary"] = buildTraceSummary();
        return response;
    }

    if (request.value("start").toBool(false)) {
        if (m_traceTimer) {
            stopTrace("replaced");
        }

        auto* root = sceneRoot();
        if (!root) {
            response["error"] = "No sandbox root item available";
            return response;
        }

        m_traceWatch = request.value("watch").toArray();
        m_traceStopExpr = request.value("stopWhen").toString();
        m_traceTimeout = request.value("timeout").toInt(30000);
        m_traceSamples = 0;
        m_traceFirstSample = {};
        m_traceLastSample = {};
        m_traceMin.clear();
        m_traceMax.clear();
        m_traceChanges.clear();
        m_traceStringValues.clear();

        ensureInspectDir();
        m_traceFile = new QFile(m_inspectDir + "/trace.jsonl", this);
        if (!m_traceFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            response["error"] = "Cannot open trace file";
            delete m_traceFile;
            m_traceFile = nullptr;
            return response;
        }

        int interval = request.value("interval").toInt(200);
        m_traceTimer = new QTimer(this);
        connect(m_traceTimer, &QTimer::timeout, this, &ClayInspector::onTraceTick);
        m_traceElapsed.start();
        m_traceEpochMs = QDateTime::currentMSecsSinceEpoch();
        m_traceTimer->start(interval);

        // Meta first line: absolute time of a sample = epochMs + t, which
        // lets consumers correlate traces from multiple instances on the
        // same wall clock (issue #142).
        QJsonObject meta;
        meta["meta"] = "trace_start";
        meta["epochMs"] = m_traceEpochMs;
        meta["interval"] = interval;
        meta["watch"] = m_traceWatch;
        m_traceFile->write(QJsonDocument(meta).toJson(QJsonDocument::Compact) + "\n");
        m_traceFile->flush();

        m_traceRequestId = request.value("id");

        // Take first sample immediately
        onTraceTick();

        response["traceStatus"] = "started";
        response["watch"] = m_traceWatch;
        response["interval"] = interval;
        response["timeout"] = m_traceTimeout;
        response["epochMs"] = m_traceEpochMs;
        emit traceStarted();

        QJsonObject payload;
        payload["watch"] = m_traceWatch;
        payload["interval"] = interval;
        payload["timeout"] = m_traceTimeout;
        payload["epochMs"] = m_traceEpochMs;
        if (!m_traceStopExpr.isEmpty())
            payload["stopWhen"] = m_traceStopExpr;
        appendEvent("trace_start", payload);
        return response;
    }

    response["error"] = "Trace request must have 'start' or 'stop'";
    return response;
}

void ClayInspector::onTraceTick()
{
    auto* root = sceneRoot();
    if (!root || !m_traceFile)
        return;

    qint64 elapsed = m_traceElapsed.elapsed();

    // Check timeout
    if (elapsed > m_traceTimeout) {
        QJsonValue correlation = m_traceRequestId;
        stopTrace("timeout");
        QJsonObject response;
        response["ts"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
        response["action"] = "trace";
        response["traceStatus"] = "stopped";
        response["stoppedBy"] = "timeout";
        response["samples"] = m_traceSamples;
        response["duration"] = static_cast<int>(elapsed);
        response["file"] = m_inspectDir + "/trace.jsonl";
        response["summary"] = buildTraceSummary();
        if (!correlation.isNull() && !correlation.isUndefined())
            response["requestId"] = correlation;
        writeResponse(response);
        emit traceStopped();
        return;
    }

    // Evaluate watched expressions
    QJsonObject sample;
    sample["t"] = static_cast<int>(elapsed);

    auto* context = QQmlEngine::contextForObject(root);
    if (!context)
        return;

    for (const auto& watchVal : m_traceWatch) {
        QString expr = watchVal.toString();
        if (expr.isEmpty()) continue;

        QQmlExpression qmlExpr(context, root, expr);
        bool isUndefined = false;
        QVariant result = qmlExpr.evaluate(&isUndefined);

        QJsonValue jsonVal;
        if (qmlExpr.hasError() || isUndefined)
            jsonVal = QJsonValue::Null;
        else
            jsonVal = QJsonValue::fromVariant(result);
        sample[expr] = jsonVal;

        // Update running stats
        if (jsonVal.isDouble()) {
            double v = jsonVal.toDouble();
            if (!m_traceMin.contains(expr) || v < m_traceMin[expr])
                m_traceMin[expr] = v;
            if (!m_traceMax.contains(expr) || v > m_traceMax[expr])
                m_traceMax[expr] = v;
        }
        if (jsonVal.isString()) {
            m_traceStringValues[expr].insert(jsonVal.toString());
        }

        // Track changes
        if (m_traceLastSample.contains(expr) && m_traceLastSample[expr] != jsonVal) {
            m_traceChanges[expr] = m_traceChanges.value(expr, 0) + 1;
        }
    }

    // Write JSONL line
    QJsonDocument doc(sample);
    m_traceFile->write(doc.toJson(QJsonDocument::Compact));
    m_traceFile->write("\n");
    m_traceFile->flush();

    if (m_traceSamples == 0)
        m_traceFirstSample = sample;
    m_traceLastSample = sample;
    m_traceSamples++;

    // Check stop condition
    if (!m_traceStopExpr.isEmpty()) {
        QQmlExpression stopExpr(context, root, m_traceStopExpr);
        QVariant stopResult = stopExpr.evaluate();
        if (!stopExpr.hasError() && stopResult.toBool()) {
            int duration = static_cast<int>(m_traceElapsed.elapsed());
            QJsonValue correlation = m_traceRequestId;
            stopTrace("condition");
            QJsonObject response;
            response["ts"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
            response["action"] = "trace";
            response["traceStatus"] = "stopped";
            response["stoppedBy"] = "condition";
            response["stopCondition"] = m_traceStopExpr;
            response["samples"] = m_traceSamples;
            response["duration"] = duration;
            response["file"] = m_inspectDir + "/trace.jsonl";
            response["summary"] = buildTraceSummary();
            if (!correlation.isNull() && !correlation.isUndefined())
                response["requestId"] = correlation;
            writeResponse(response);
            emit traceStopped();
        }
    }
}

void ClayInspector::stopTrace(const QString& reason)
{
    bool wasRunning = (m_traceTimer != nullptr);
    int duration = wasRunning ? static_cast<int>(m_traceElapsed.elapsed()) : 0;

    if (m_traceTimer) {
        m_traceTimer->stop();
        delete m_traceTimer;
        m_traceTimer = nullptr;
    }
    if (m_traceFile) {
        m_traceFile->close();
        delete m_traceFile;
        m_traceFile = nullptr;
    }

    if (wasRunning) {
        QJsonObject payload;
        payload["reason"] = reason;
        payload["samples"] = m_traceSamples;
        payload["duration"] = duration;
        appendEvent("trace_stop", payload);
    }

    m_traceRequestId = QJsonValue();
}

void ClayInspector::toggleTrace()
{
    if (m_traceTimer) {
        int duration = static_cast<int>(m_traceElapsed.elapsed());
        stopTrace("manual");
        QJsonObject response;
        response["ts"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
        response["action"] = "trace";
        response["traceStatus"] = "stopped";
        response["stoppedBy"] = "manual";
        response["samples"] = m_traceSamples;
        response["duration"] = duration;
        response["file"] = m_inspectDir + "/trace.jsonl";
        response["summary"] = buildTraceSummary();
        writeResponse(response);
        emit traceStopped();
    }
    // If no trace is running, toggle has no effect (agent must configure first)
}

bool ClayInspector::isTracing() const
{
    return m_traceTimer != nullptr;
}

QJsonObject ClayInspector::buildTraceSummary()
{
    QJsonObject summary;

    for (const auto& watchVal : m_traceWatch) {
        QString expr = watchVal.toString();
        QJsonObject exprSummary;

        if (m_traceFirstSample.contains(expr))
            exprSummary["first"] = m_traceFirstSample[expr];
        if (m_traceLastSample.contains(expr))
            exprSummary["last"] = m_traceLastSample[expr];
        if (m_traceMin.contains(expr))
            exprSummary["min"] = m_traceMin[expr];
        if (m_traceMax.contains(expr))
            exprSummary["max"] = m_traceMax[expr];
        exprSummary["changes"] = m_traceChanges.value(expr, 0);

        if (m_traceStringValues.contains(expr)) {
            QJsonArray vals;
            for (const auto& s : m_traceStringValues[expr])
                vals.append(s);
            exprSummary["values"] = vals;
        }

        summary[expr] = exprSummary;
    }

    return summary;
}

void ClayInspector::startFlag()
{
    auto* root = sceneRoot();
    if (!root) {
        qWarning() << "ClayInspector: no sandbox root for flag capture";
        return;
    }

    ensureCrewDir();
    m_pendingFlagTimestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz");
    m_pendingFlagScreenshot = m_crewDir + "/flag_" + m_pendingFlagTimestamp + ".png";

    auto shot = ClayScene::capture(*m_host);
    QString saveError;
    if (!shot.ok() || !ClayScene::saveImage(shot.image, m_pendingFlagScreenshot,
                                            &saveError)) {
        qWarning() << "ClayInspector: flag capture failed:"
                   << (shot.ok() ? saveError : shot.error);
        m_pendingFlagTimestamp.clear();
        m_pendingFlagScreenshot.clear();
        return;
    }

    emit flagReady(m_pendingFlagScreenshot);
}

void ClayInspector::completeFlag(const QString& annotation)
{
    if (m_pendingFlagTimestamp.isEmpty())
        return;

    auto* root = sceneRoot();

    QJsonObject flag;
    flag["ts"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    flag["screenshot"] = m_pendingFlagScreenshot;
    flag["annotation"] = annotation;

    if (root) {
        flag["rootProperties"] = ClayScene::collectCustomProperties(root);
        QJsonValue fi = ClayScene::callJsonFunction(root, "flagInfo");
        if (!fi.isNull())
            flag["flagInfo"] = fi;
        QJsonValue vs = captureViewState(root);
        if (!vs.isNull())
            flag["viewState"] = viewStateToShow(vs);
        flag["tree"] = ClayScene::buildItemTree(root, 4, false);
    }

    QJsonArray logTail;
    int logStart = qMax(0, m_logBuffer.size() - 50);
    for (int i = logStart; i < m_logBuffer.size(); ++i)
        logTail.append(m_logBuffer.at(i));
    flag["logTail"] = logTail;

    QJsonArray warnings;
    for (const auto& w : m_warningBuffer)
        warnings.append(w.text);
    flag["warnings"] = warnings;

    QJsonArray errors;
    for (const auto& e : m_errorBuffer)
        errors.append(e.text);
    flag["errors"] = errors;

    QString flagPath = m_crewDir + "/flag_" + m_pendingFlagTimestamp + ".json";
    QFile file(flagPath);
    if (file.open(QIODevice::WriteOnly)) {
        QJsonDocument doc(flag);
        file.write(doc.toJson(QJsonDocument::Indented));
        file.close();
        emit flagSaved(flagPath);

        QJsonObject payload;
        payload["flagPath"] = flagPath;
        payload["screenshot"] = m_pendingFlagScreenshot;
        if (!annotation.isEmpty())
            payload["annotation"] = annotation;
        appendEvent("flag", payload);
    }

    cleanupOldFlags();
    m_pendingFlagTimestamp.clear();
    m_pendingFlagScreenshot.clear();
}

void ClayInspector::scheduleAutoFlag(const QString& errorMsg)
{
    // Debounce immediately (addError can fire in bursts), then build the
    // bundle from the main thread via the event loop — the message handler
    // may run on any thread and bundle building touches QML items.
    m_autoFlagged = true;
    QMetaObject::invokeMethod(this, [this, errorMsg]() {
        writeAutoFlag(errorMsg);
    }, Qt::QueuedConnection);
}

void ClayInspector::writeAutoFlag(const QString& errorMsg)
{
    if (m_inspectDir.isEmpty())
        return;

    QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz");

    QJsonObject flag;
    flag["ts"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    flag["trigger"] = errorMsg;
    flag["phase"] = phaseName(m_phase);
    flag["reloadCount"] = m_reloadCount;

    auto* root = sceneRoot();
    if (root) {
        flag["rootProperties"] = ClayScene::collectCustomProperties(root);
        QJsonValue fi = ClayScene::callJsonFunction(root, "flagInfo");
        if (!fi.isNull())
            flag["flagInfo"] = fi;
        QJsonValue vs = captureViewState(root);
        if (!vs.isNull())
            flag["viewState"] = viewStateToShow(vs);
        flag["tree"] = ClayScene::buildItemTree(root, 4, false);
    }
    attachDiagnostics(flag);

    QString flagPath = m_inspectDir + "/autoflag_" + ts + ".json";
    QFile file(flagPath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(flag).toJson(QJsonDocument::Indented));
        file.close();

        QJsonObject payload;
        payload["flagPath"] = flagPath;
        payload["trigger"] = errorMsg;
        appendEvent("auto_flag", payload);
    }

    // Screenshot is best-effort; the PNG pairs with the JSON via the shared
    // timestamp when the grab succeeds.
    if (root) {
        auto shot = ClayScene::capture(*m_host);
        if (shot.ok())
            ClayScene::saveImage(shot.image,
                                 m_inspectDir + "/autoflag_" + ts + ".png");
    }

    cleanupOldAutoFlags();
}

void ClayInspector::cleanupOldAutoFlags()
{
    static const int MAX_AUTO_FLAGS = 3;

    QDir inspectDir(m_inspectDir);
    QStringList flags = inspectDir.entryList({"autoflag_*.json"}, QDir::Files, QDir::Name);

    while (flags.size() > MAX_AUTO_FLAGS) {
        QString oldest = flags.takeFirst();
        QString baseName = oldest.chopped(5);
        inspectDir.remove(oldest);
        inspectDir.remove(baseName + ".png");
    }
}

void ClayInspector::cancelFlag()
{
    if (!m_pendingFlagScreenshot.isEmpty())
        QFile::remove(m_pendingFlagScreenshot);
    m_pendingFlagTimestamp.clear();
    m_pendingFlagScreenshot.clear();
}

void ClayInspector::cleanupOldFlags()
{
    static const int MAX_FLAGS = 5;

    QDir crewDir(m_crewDir);
    QStringList flags = crewDir.entryList({"flag_*.json"}, QDir::Files, QDir::Name);

    while (flags.size() > MAX_FLAGS) {
        QString oldest = flags.takeFirst();
        QString baseName = oldest.chopped(5); // remove ".json"
        crewDir.remove(oldest);
        crewDir.remove(baseName + ".png");
    }
}
