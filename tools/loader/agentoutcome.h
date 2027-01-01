// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <picturerate.h>

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <optional>

class HostSession;
class HotReloadContainer;
class XrMode;

// Something that went wrong in a scene, as the agent is told it (#799)
struct SceneMistake
{
    QString file;           // from the sandbox's folder; empty when it is not known
    int line = 0;           // 0 as well
    QString text;           // without either
    QString about;          // the text without its numbers, which a clock could be in

    // `text` as Qt or a console.warn() has it, `file` and `line` where that stands
    static SceneMistake read(const QString& folder, QString text, const QString& file = {}, int line = 0);
    // Whether a message is about the scene, and not from the Dojo itself
    static bool isOne(const QString& text, const QString& category, const QString& file);
    // For each of `now` whether it was in `before`: at its line, or at another one,
    // as an edit moves what is below it
    static QList<bool> old(const QList<SceneMistake>& now, const QList<SceneMistake>& before);
};

// What came of the agent's changes (#799): one outcome for them, once the scene
// is loaded again and has been quiet for a moment, or when that does not come;
// and after it what goes wrong later on.
//
// It keeps the mistakes of the scene that is shown, whoever changed it, as what
// was there before a change is no news.
class AgentOutcomes : public QObject
{
    Q_OBJECT

public:
    // As the pictures have it: a save is loaded within this, or nothing uses the file
    static constexpr int kReloadMs = 1500;
    // One that is loaded later than that is told all the same
    static constexpr int kLateMs = 10000;
    // What a scene needs once, its shaders for instance
    static constexpr int kSettleMs = 500;
    // Quiet: nothing new went wrong for so long ...
    static constexpr int kQuietMs = 500;
    // ... which some scenes never are
    static constexpr int kMostMs = 5000;
    // The files have to get into a headset that joined, and are loaded there
    static constexpr int kHeadsetMs = 8000;
    // Of a load that does not end
    static constexpr int kLoadMs = 15000;
    static constexpr int kMostMistakes = 20;
    static constexpr int kMostLetters = 500;
    // Messages about what went wrong later, for one scene
    static constexpr int kMostLater = 10;

    // `xr` is null without --xr, `host` without --share
    AgentOutcomes(HotReloadContainer* container, XrMode* xr, HostSession* host, QObject* parent = nullptr);

    // The agent has changed a file, by its path in the sandbox's folder or in full
    void changed(const QString& id, const QString& path);
    // A warning or an error of this process, and when it was logged, by
    // loggedNow()
    void hear(const QString& text, const QString& category, const QString& file, int line, qint64 loggedAt);

signals:
    // For the question with this id; the fields are those of the manual
    void told(const QString& id, const QJsonObject& outcome);

private:
    enum Step {
        Idle,           // nothing is to be told
        Waiting,        // for the scene to be loaded again
        Loading,
        Watching        // it is there, and may still go wrong
    };
    void onLoadingStarted();
    void onShown();
    void onLoaded();
    void onFailed(const QStringList& errors);
    void watch();
    void count();
    void tryToTell();
    void tell(const QString& result);
    void tellLater();
    void forget();
    void refuse(const SceneMistake& mistake);
    void add(QList<SceneMistake>& to, const SceneMistake& mistake);
    // Why the scene there is now does not show in the headset; empty when it does
    QString headsetSays() const;
    QList<SceneMistake> known() const { return m_shown + m_refused; }
    QJsonArray list(const QList<SceneMistake>& mistakes, const QList<bool>& old) const;
    QString folder() const;

    HotReloadContainer* m_container;
    XrMode* m_xr;
    HostSession* m_host;

    // Whose mistakes are heard now
    enum Hears { Shown, Candidate, Nobody };
    Hears m_hears = Shown;
    QList<SceneMistake> m_shown;        // of the scene that is there
    QList<SceneMistake> m_candidate;    // of the one that is loaded
    QList<SceneMistake> m_refused;      // of the last save, when it did not load
    QList<SceneMistake> m_beforeLoad;   // all that was known when the last load began
    QDateTime m_loadBegan;
    // By when a message was logged it is told whose it is: one of Qt's loading thread
    // comes later than that (#859)
    qint64 m_readFrom = 0;              // the candidate was read from here to there
    qint64 m_readTo = 0;
    qint64 m_shownFrom = 0;             // the scene that is there, since here
    bool m_readFailed = false;          // and what was read last did not load
    QString m_headsetBeforeLoad;        // as m_beforeLoad, of what the headset said

    Step m_step = Idle;
    QString m_id;
    QStringList m_files;
    bool m_wasLoaded = false;           // the scene, since the first of them
    QList<SceneMistake> m_before;       // known before the first change that is not told yet
    QString m_headsetBefore;            // and why that scene did not load in the headset
    QTimer m_reload;
    QTimer m_load;
    QTimer m_settle;
    QTimer m_quiet;
    QElapsedTimer m_since;              // the scene is there
    PictureRate m_rate;
    std::optional<int> m_window;        // pictures a second, once they are counted
    std::optional<int> m_headset;
    QString m_headsetSays;              // why it did not load there
    bool m_asksHeadset = false;         // and it has not answered

    // Told that nothing was loaded, which may still come
    QStringList m_lateFiles;
    QElapsedTimer m_late;

    // After the outcome, for as long as it is the agent's scene
    bool m_follows = false;
    QTimer m_later;
    int m_laterCount = 0;
    QList<SceneMistake> m_toldNow;      // of the scene that is there
};
