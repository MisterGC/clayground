// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <functional>

#include "carrier.h"

// Keeps a copy of a sandbox that somebody else has: quest-run --sbx on the Mac
// (#676), or the host of a session (#743). How its questions get there is the
// carrier's business.
//
// Every version gets a folder of its own, complete before ready() names it: a
// connection that breaks halfway leaves no half scene, and Qt never takes a
// changed file for the one it compiled before. Only what is new is fetched.
//
// The word it was started with never goes over. Each question and each answer
// carries a checksum made with it; an answer without the right one is none.
// tools/quest-run/live_server.py describes it.
class LiveSource : public QObject
{
    Q_OBJECT

public:
    // Everything below `folder` belongs to this object: it is emptied at the
    // start, and versions nobody needs any more are deleted.
    LiveSource(Carrier* carrier, const QByteArray& word, const QString& folder,
               QObject* parent = nullptr);

    // Whether a name from the server stays below the folder it is written to.
    static bool isSafePath(const QString& path);

    static QByteArray proof(const QByteArray& word, const QList<QByteArray>& parts);

    void start();
    // Asks nothing more until the next start(). What was fetched stays.
    void stop();
    // For the next start(): a session has another word for each connection.
    void setWord(const QByteArray& word) { m_word = word; }
    // Added to every question for news: "&as=Anna". The one who serves a cable
    // does not look at it.
    void setIntroduction(const QString& query) { m_introduction = query; }

    // Whether somebody has to agree before the first file is fetched (#743).
    // offered() then says that there is something, and nothing goes on until
    // accept(). Everything after that comes without another question.
    void setAsksFirst(bool on) { m_asksFirst = on; }
    void accept();
    // The next version needs another answer, whatever was agreed to before.
    void askAgain();
    // A file for which this says yes is refused, as a name that leaves the folder
    // is, and the whole version with it. Asked by the name before anything is
    // fetched, and with where the content is stored before it gets that name.
    using Refuses = std::function<bool(const QString& path, const QString& stored)>;
    void setRefuses(const Refuses& refuses) { m_refuses = refuses; }
    // Another sandbox may come next, from somebody else: agreed to anew, and
    // fetched whole.
    void forget();

    // The scene shown now comes from this version folder; the others can go.
    void keepOnly(const QString& versionFolder);

    bool connected() const { return m_connected; }
    // Whether a version was named by ready()
    bool hasVersion() const { return !m_version.isEmpty(); }
    bool needsInstall() const { return m_needsInstall; }
    // The name of the sandbox, the same for all of its versions, whose folders
    // here are not. For what is kept of it on this device (#735).
    QString scene() const { return m_state.value("scene").toString(); }
    // All of what was last answered, proven to come from who has the word.
    QJsonObject state() const { return m_state; }

signals:
    void offered();
    // state() is another answer, before anything is done with it
    void told();
    // A question got no answer from somebody with the word
    void unanswered();
    void ready(const QString& versionFolder, const QString& entryFile);
    void connectedChanged();
    void needsInstallChanged();

private:
    using Taker = std::function<void(const Carrier::Answer&)>;

    void ask();
    void askForTurn();
    void askLater();
    void giveUp(const Carrier::Answer& answer);
    void onState(const Carrier::Answer& answer);
    void fetchMissing();
    void onFile(const Carrier::Answer& answer, const QString& hash);
    void assemble();
    void setConnected(bool on);
    void get(const QByteArray& target, const Taker& take);
    void drop();
    bool isRefused(const QString& path, const QString& stored = {}) const;
    QString blob(const QString& hash) const { return m_folder + "/files/" + hash; }

    struct Open
    {
        QByteArray nonce;       // what the answer's proof is made over
        QByteArray target;
        Taker take;
    };

    Carrier* m_carrier = nullptr;
    Refuses m_refuses;
    QByteArray m_word;
    QString m_folder;
    QTimer m_again;
    QByteArray m_turn;          // the server's, goes into every question
    QHash<quint64, Open> m_open;
    quint64 m_lastId = 0;
    QString m_introduction;
    QString m_stamp;            // what the server was last known to have
    QString m_version;          // the version last named by ready()
    QJsonObject m_state;
    QSet<QString> m_missing;
    int m_loads = 0;
    bool m_connected = false;
    bool m_needsInstall = false;
    bool m_asksFirst = false;
    bool m_accepted = false;
    bool m_running = false;
};
