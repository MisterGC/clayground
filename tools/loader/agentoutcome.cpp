// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentoutcome.h"
#include "hotreloadcontainer.h"
#include "xrmode.h"

#include <session.h>

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

namespace {
// So many different ones of one scene are kept. A scene that makes more has
// said enough.
constexpr int kMostKept = 100;

bool isSame(const SceneMistake& a, const SceneMistake& b)
{
    return a.line == b.line && a.file == b.file && a.about == b.about;
}

// Stands where the sandbox's folder was. Behind it a path is told from the text
// around it, also when it has a space.
constexpr QChar kHere(1);

QString nameIn(const QString& folder, const QString& file)
{
    QString out = file;
    // Qt writes an address with or without its marks for a space and the like. What
    // a view says of a file that does not load goes through the computer's own
    // character set, which on Windows breaks an umlaut.
    const QUrl url = QUrl::fromLocalFile(folder);
    for (const QString& start : {url.toString(), QString::fromLatin1(url.toEncoded()),
                                 QString::fromUtf8(url.toString().toLocal8Bit()), folder})
        if (!start.isEmpty())
            out.replace(start + u'/', kHere);
    // A type of Clayground, or a program's own file
    out.remove(QRegularExpression(QStringLiteral("(file|qrc):[^\\s\"']*/qml/(?=Clayground/)")));
    out.remove(QStringLiteral("qrc:/qt/qml/"));
    return out;
}
} // namespace

SceneMistake SceneMistake::read(const QString& folder, QString text, const QString& file, int line)
{
    // The first at its beginning is where it happened. Within a text it is the last
    // one: Qt goes from the file that needs another down to the one with the mistake.
    static const QString path = QStringLiteral("(\\x01[^:\\n]+?\\.(?:qml|js|mjs)(?![\\w.])|%1\\.(?:qml|js|mjs))");
    static const QRegularExpression start(
        u'^' + path.arg(QStringLiteral("[^:\\s]+")) + QStringLiteral(":(?:(-?\\d+)(?::-?\\d+)?:?)?\\s+"));
    static const QString anywhere = path.arg(QStringLiteral("[^\\s\"'(]+"));
    static const QRegularExpression within(anywhere + QStringLiteral("(?::(-?\\d+))?"));
    static const QRegularExpression withLine(anywhere + QStringLiteral(":\\d+"));
    static const QRegularExpression numbers(QStringLiteral("\\d+"));

    SceneMistake out;
    text = nameIn(folder, text).trimmed();
    const auto at = start.match(text);
    const qsizetype end = text.indexOf(u'\n');
    if (at.hasMatch() && (end < 0 || !withLine.match(text, end).hasMatch())) {
        out.file = at.captured(1);
        out.line = at.captured(2).toInt();
        // Below it Qt repeats the line of the file, and says the same without it
        // another time
        text = text.left(end < 0 ? text.size() : end).mid(at.capturedEnd());
    } else {
        QRegularExpressionMatch last;
        for (auto all = within.globalMatch(text); all.hasNext();)
            last = all.next();
        out.file = last.captured(1);
        out.line = last.captured(2).toInt();
    }
    if (out.file.isEmpty()) {
        out.file = nameIn(folder, file);
        out.line = line;
    }
    out.file.remove(kHere);
    text.remove(kHere);
    // Qt has -1 for a file that is not there
    out.line = qMax(0, out.line);
    out.text = text.trimmed().left(AgentOutcomes::kMostLetters);
    out.about = QString(out.text).replace(numbers, QStringLiteral("0"));
    return out;
}

bool SceneMistake::isOne(const QString& text, const QString& category, const QString& file)
{
    // The Dojo's own windows
    if (text.contains(QLatin1String("qrc:/clayground/")) || file.startsWith(QLatin1String("qrc:/clayground/"))
        || text.contains(QLatin1String("qrc:/claysession/")) || file.startsWith(QLatin1String("qrc:/claysession/")))
        return false;
    if (!file.isEmpty())
        return true;
    if (category.startsWith(QLatin1String("qt."))) {
        for (const char* one : {"qt.qml", "qt.quick", "qt.scenegraph", "qt.shadertools", "qt.multimedia", "qt.svg"})
            if (category.startsWith(QLatin1String(one)))
                return true;
        return false;
    }
    // The Dojo's own words, and those of a session's network. A plugin's are the
    // scene's: a sound that cannot be read, for instance.
    static const QRegularExpression own(QStringLiteral(
        "^(agent|Session|XR|--xr|--watch|live|xr-live|speech|clay_sound|Clay\\w+|Local\\w+|PeerJS\\w*"
        "|LanRooms|\\[PeerJS\\w*\\])\\s*:|^QML loading failed|^Cannot create overlays|^Failed to load \\w+Overlay"));
    return !own.match(text).hasMatch();
}

QList<bool> SceneMistake::old(const QList<SceneMistake>& now, const QList<SceneMistake>& before)
{
    QList<bool> out(now.size(), false);
    QList<SceneMistake> left = before;
    const auto match = [&](auto same) {
        for (qsizetype i = 0; i < now.size(); ++i) {
            if (out[i])
                continue;
            const auto it = std::find_if(left.begin(), left.end(), [&](const SceneMistake& one) { return same(now[i], one); });
            if (it == left.end())
                continue;
            out[i] = true;
            left.erase(it);
        }
    };
    match(isSame);
    match([](const SceneMistake& a, const SceneMistake& b) { return a.file == b.file && a.about == b.about; });
    return out;
}

// ---------------------------------------------------------------------------

AgentOutcomes::AgentOutcomes(HotReloadContainer* container, XrMode* xr, HostSession* host, QObject* parent)
    : QObject(parent)
    , m_container(container)
    , m_xr(xr)
    , m_host(host)
{
    for (auto* timer : {&m_reload, &m_load, &m_settle, &m_quiet, &m_later})
        timer->setSingleShot(true);
    m_reload.setInterval(kReloadMs);
    m_load.setInterval(kLoadMs);
    m_settle.setInterval(kSettleMs);
    m_later.setInterval(kQuietMs);
    connect(&m_reload, &QTimer::timeout, this, [this] {
        // An earlier one of the changes was loaded, and that is still to be told
        if (m_wasLoaded) {
            watch();
            return;
        }
        m_lateFiles = m_files;
        m_late.start();
        tell(QStringLiteral("unchanged"));
    });
    connect(&m_load, &QTimer::timeout, this, [this] { tell(QStringLiteral("unfinished")); });
    connect(&m_settle, &QTimer::timeout, this, &AgentOutcomes::count);
    connect(&m_quiet, &QTimer::timeout, this, &AgentOutcomes::tryToTell);
    connect(&m_later, &QTimer::timeout, this, &AgentOutcomes::tellLater);

    connect(container, &HotReloadContainer::sourceChanged, this, &AgentOutcomes::forget);
    connect(container, &HotReloadContainer::loadingStarted, this, &AgentOutcomes::onLoadingStarted);
    // Until the new scene is there it is the old one that is heard, or what comes
    // of its end, and nobody has to know of either. What the new one put off until
    // after its load runs later (#859).
    connect(container, &HotReloadContainer::candidateRead, this, [this] {
        m_hears = Nobody;
        m_readTo = loggedNow();
    });
    connect(container, &HotReloadContainer::rootAboutToShow, this, &AgentOutcomes::onShown);
    connect(container, &HotReloadContainer::loadSucceeded, this, &AgentOutcomes::onLoaded);
    connect(container, &HotReloadContainer::loadFailed, this, &AgentOutcomes::onFailed);
    if (m_host)
        connect(&m_host->agent(), &AgentShare::drawn, this, [this](int rate, const QString& why) {
            if (m_step != Watching)
                return;
            m_asksHeadset = false;
            m_headset = rate;
            m_headsetSays = why;
            tryToTell();
        });
}

QString AgentOutcomes::headsetSays() const
{
    return m_host ? m_host->agent().whyNotShown() : QString();
}

QString AgentOutcomes::folder() const
{
    return QFileInfo(m_container->source().toLocalFile()).absolutePath();
}

// Another sandbox
void AgentOutcomes::forget()
{
    for (auto* timer : {&m_reload, &m_load, &m_settle, &m_quiet, &m_later})
        timer->stop();
    m_rate.stop();
    m_step = Idle;
    m_files.clear();
    m_lateFiles.clear();
    m_shown.clear();
    m_candidate.clear();
    m_refused.clear();
    m_beforeLoad.clear();
    m_loadBegan = {};
    m_headsetBeforeLoad.clear();
    m_follows = false;
    // The first load is made in place of the scene, and not beside it
    m_readFrom = loggedNow();
    m_hears = Candidate;
}

void AgentOutcomes::changed(const QString& id, const QString& path)
{
    const QFileInfo file(QDir(folder()).absoluteFilePath(path));
    // The service may say it when the scene is loaded already
    const bool loaded = m_loadBegan.isValid() && file.exists() && file.lastModified() < m_loadBegan;
    if (m_step == Idle) {
        // What went wrong with the one before is no part of this one
        if (m_later.isActive())
            tellLater();
        m_before = loaded ? m_beforeLoad : known();
        m_headsetBefore = loaded ? m_headsetBeforeLoad : headsetSays();
        m_files.clear();
        m_wasLoaded = false;
    }
    if (!m_files.contains(path))
        m_files << path;
    m_id = id;
    m_lateFiles.clear();
    m_wasLoaded = m_wasLoaded || loaded;
    if (m_step == Loading || (loaded && m_step == Watching))
        return;
    if (loaded) {
        watch();
        return;
    }
    m_settle.stop();
    m_quiet.stop();
    m_rate.stop();
    m_step = Waiting;
    m_reload.start();
}

void AgentOutcomes::hear(const QString& text, const QString& category, const QString& file, int line, const Logged& logged)
{
    // Qt reads files on a thread of its own, and what it says there comes a moment
    // after the scene was read, or after it is there or has failed (#859)
    const bool read = logged.at >= m_readFrom && (m_hears == Candidate || logged.at <= m_readTo);
    // Between that and the moment the scene is there, its engine reads the part of
    // an asynchronous Loader, and the one before may still read, too. That one's
    // thread has ended by now.
    const bool between = logged.at > m_readTo && logged.at < m_shownFrom;
    const bool shown = m_hears == Shown && (between ? !logged.threadEnded() : logged.at >= m_shownFrom);
    if ((!read && !shown) || !SceneMistake::isOne(text, category, file))
        return;
    const auto mistake = SceneMistake::read(folder(), text, file, line);
    if (read && m_hears != Shown)
        add(m_candidate, mistake);
    else if (read && m_readFailed)
        refuse(mistake);
    else
        add(m_shown, mistake);
}

// The same was logged, perhaps with a broken name of the file
void AgentOutcomes::refuse(const SceneMistake& mistake)
{
    if (std::none_of(m_refused.cbegin(), m_refused.cend(),
                     [&](const auto& known) { return known.line == mistake.line && known.about == mistake.about; }))
        add(m_refused, mistake);
}

void AgentOutcomes::add(QList<SceneMistake>& to, const SceneMistake& mistake)
{
    // The same one comes with every picture, perhaps
    if (to.size() >= kMostKept || std::any_of(to.cbegin(), to.cend(), [&](const auto& one) { return isSame(one, mistake); }))
        return;
    to << mistake;
    if (m_hears != Shown)
        return;
    if (m_step == Watching && m_refused.isEmpty() && m_since.elapsed() < kMostMs)
        m_quiet.start(kQuietMs);
    else if (m_step == Idle && m_follows && !m_later.isActive())
        m_later.start();
}

void AgentOutcomes::onLoadingStarted()
{
    m_loadBegan = QDateTime::currentDateTime();
    m_readFrom = loggedNow();
    m_beforeLoad = known();
    m_headsetBeforeLoad = headsetSays();
    m_candidate.clear();
    m_hears = Candidate;
    m_later.stop();
    if (m_step == Idle && !m_lateFiles.isEmpty() && m_late.elapsed() < kLateMs) {
        m_files = m_lateFiles;
        m_before = m_beforeLoad;
        m_headsetBefore = m_headsetBeforeLoad;
        m_step = Waiting;
    }
    m_lateFiles.clear();
    // Else somebody saves who is not the agent
    m_follows = false;
    if (m_step == Idle)
        return;
    m_reload.stop();
    m_settle.stop();
    m_quiet.stop();
    m_rate.stop();
    m_step = Loading;
    m_wasLoaded = true;
    m_load.start();
}

void AgentOutcomes::onShown()
{
    m_shown = std::exchange(m_candidate, {});
    m_refused.clear();
    m_shownFrom = loggedNow();
    // The first load has no candidateRead()
    if (m_hears == Candidate)
        m_readTo = m_shownFrom;
    m_readFailed = false;
    m_hears = Shown;
}

void AgentOutcomes::onLoaded()
{
    if (m_step == Loading)
        watch();
}

void AgentOutcomes::onFailed(const QStringList& errors)
{
    if (m_hears == Candidate)
        m_readTo = loggedNow();
    m_readFailed = true;
    m_refused.clear();
    m_hears = Nobody;
    for (const QString& error : errors)
        add(m_refused, SceneMistake::read(folder(), error));
    const auto logged = std::exchange(m_candidate, {});
    for (const SceneMistake& one : logged)
        refuse(one);
    m_hears = Shown;
    if (m_step != Loading)
        return;
    // A file can be loaded while it is written, and once more when it is whole
    m_load.stop();
    m_step = Watching;
    m_since.start();
    m_quiet.start(kQuietMs);
}

// The scene is there, or the one before when the last save did not load
void AgentOutcomes::watch()
{
    m_load.stop();
    m_step = Watching;
    m_window.reset();
    m_headset.reset();
    m_headsetSays.clear();
    m_asksHeadset = false;
    m_since.start();
    m_settle.start();
    m_quiet.start(kQuietMs);
}

void AgentOutcomes::count()
{
    if (!m_refused.isEmpty()) {
        // Nothing is drawn of it, and m_quiet may have come before this
        tryToTell();
        return;
    }
    if (m_xr && m_xr->inHeadset()) {
        m_rate.ofHeadset(m_xr->engine(), [this](int rate) {
            m_headset = rate;
            tryToTell();
        });
        return;
    }
    // By now the session has the files that were loaded
    m_asksHeadset = m_host && m_host->agent().hasMine();
    if (m_asksHeadset)
        m_host->agent().count(m_host->files().version());
    auto* root = m_container->rootObject();
    m_rate.ofWindow(root ? root->window() : nullptr, [this](int rate) {
        m_window = rate;
        tryToTell();
    });
}

void AgentOutcomes::tryToTell()
{
    if (m_step != Watching || m_settle.isActive() || m_rate.counts())
        return;
    const int since = int(m_since.elapsed());
    if (!m_refused.isEmpty()) {
        if (!m_quiet.isActive())
            tell(QStringLiteral("failed"));
        return;
    }
    if (m_quiet.isActive() && since < kMostMs)
        return;
    if (m_asksHeadset && since < kHeadsetMs) {
        m_quiet.start(qMin(kQuietMs, kHeadsetMs - since));
        return;
    }
    tell(QStringLiteral("loaded"));
}

QJsonArray AgentOutcomes::list(const QList<SceneMistake>& mistakes, const QList<bool>& old) const
{
    QJsonArray out;
    // What is new first: there may be more than are told
    for (const bool isOld : {false, true}) {
        for (qsizetype i = 0; i < mistakes.size() && out.size() < kMostMistakes; ++i) {
            if (old[i] != isOld)
                continue;
            const SceneMistake& one = mistakes[i];
            QString file = one.file;
            // The empty room leaves the folder out
            if (!file.contains(u'/') && !QFileInfo::exists(folder() + u'/' + file))
                for (const QString& path : m_files)
                    if (QFileInfo(path).fileName() == file)
                        file = QDir(folder()).relativeFilePath(QDir(folder()).absoluteFilePath(path));
            QJsonObject said{{"text", one.text}};
            if (!file.isEmpty())
                said["file"] = file;
            if (one.line > 0)
                said["line"] = one.line;
            if (isOld)
                said["old"] = true;
            out << said;
        }
    }
    return out;
}

void AgentOutcomes::tell(const QString& result)
{
    for (auto* timer : {&m_reload, &m_load, &m_settle, &m_quiet})
        timer->stop();
    m_rate.stop();
    m_step = Idle;
    const bool loaded = result == QLatin1String("loaded");
    const auto mistakes = result == QLatin1String("failed") ? m_refused : loaded ? m_shown : QList<SceneMistake>();
    const auto old = SceneMistake::old(mistakes, m_before);
    QJsonArray listed = list(mistakes, old);
    QJsonObject outcome{{"result", result}, {"files", QJsonArray::fromStringList(m_files)}};
    if (mistakes.size() > listed.size())
        outcome["more"] = mistakes.size() - listed.size();
    qsizetype news = old.count(false);
    if (!m_headsetSays.isEmpty() && loaded) {
        // It has a copy of the files, in a folder of its own
        const auto there = SceneMistake::read({}, m_headsetSays);
        QJsonObject said{{"text", there.text}, {"where", "headset"}};
        if (!there.file.isEmpty())
            said["file"] = there.file;
        if (there.line > 0)
            said["line"] = there.line;
        if (SceneMistake::old({there}, {SceneMistake::read({}, m_headsetBefore)}).first()) {
            said["old"] = true;
            listed.append(said);
        } else {
            ++news;
            listed.prepend(said);
        }
    }
    outcome["mistakes"] = listed;
    QJsonObject rate;
    if (loaded && m_window.value_or(0) > 0)
        rate["window"] = *m_window;
    if (loaded && m_headset.value_or(0) > 0)
        rate["headset"] = *m_headset;
    if (!rate.isEmpty())
        outcome["rate"] = rate;
    qInfo().noquote() << QStringLiteral("agent: told what came of the change: %1, %2 new mistakes, %3 pictures a second")
                             .arg(result).arg(news)
                             .arg(rate.isEmpty() ? QStringLiteral("unknown")
                                                 : QString::number(rate.contains("headset") ? rate["headset"].toInt() : rate["window"].toInt()));
    if (loaded) {
        m_follows = true;
        m_laterCount = 0;
        m_toldNow = m_shown;
    } else if (m_follows && m_shown.size() > m_toldNow.size()) {
        // Nothing was loaded, and the scene before went on
        m_later.start();
    }
    emit told(m_id, outcome);
}

void AgentOutcomes::tellLater()
{
    m_later.stop();
    if (!m_follows || m_laterCount >= kMostLater)
        return;
    const auto old = SceneMistake::old(m_shown, m_before);
    QList<SceneMistake> news;
    for (qsizetype i = m_toldNow.size(); i < m_shown.size(); ++i)
        if (!old[i])
            news << m_shown[i];
    m_toldNow = m_shown;
    if (news.isEmpty())
        return;
    ++m_laterCount;
    const auto listed = list(news, QList<bool>(news.size(), false));
    QJsonObject outcome{{"result", "loaded"}, {"later", true}, {"mistakes", listed}};
    if (news.size() > listed.size())
        outcome["more"] = news.size() - listed.size();
    qInfo().noquote() << "agent: told of" << news.size() << "mistakes that showed later";
    emit told(m_id, outcome);
}
