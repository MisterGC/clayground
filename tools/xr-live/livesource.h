// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QUrl>

class QNetworkReply;

// Keeps a copy of the sandbox that quest-run --sbx serves on the Mac (#676).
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
    LiveSource(const QUrl& server, const QByteArray& word, const QString& folder,
               QObject* parent = nullptr);

    // Only this device's own address: what an app loads from there it runs.
    static bool isAllowed(const QUrl& server);
    // Whether a name from the server stays below the folder it is written to.
    static bool isSafePath(const QString& path);

    static QByteArray proof(const QByteArray& word, const QList<QByteArray>& parts);

    void start();
    // The scene shown now comes from this version folder; the others can go.
    void keepOnly(const QString& versionFolder);

    bool connected() const { return m_connected; }
    bool needsInstall() const { return m_needsInstall; }
    // The name of the sandbox, the same for all of its versions, whose folders
    // here are not. For what is kept of it on this device (#735).
    QString scene() const { return m_state.value("scene").toString(); }

signals:
    void ready(const QString& versionFolder, const QString& entryFile);
    void connectedChanged();
    void needsInstallChanged();

private:
    void ask();
    void askForTurn();
    void askLater();
    void giveUp(QNetworkReply* reply);
    void onState(QNetworkReply* reply);
    void fetchMissing();
    void onFile(QNetworkReply* reply, const QString& hash);
    void assemble();
    void setConnected(bool on);
    QNetworkReply* get(const QString& path, const QString& query = QString());
    // The content, null when it is not what the server with the word answered
    QByteArray contentOf(QNetworkReply* reply) const;
    QString blob(const QString& hash) const { return m_folder + "/files/" + hash; }

    QNetworkAccessManager m_net;
    QUrl m_server;
    QByteArray m_word;
    QString m_folder;
    QTimer m_again;
    QByteArray m_turn;          // the server's, goes into every question
    QSet<QNetworkReply*> m_open;
    QString m_stamp;            // what the server was last known to have
    QString m_version;          // the version last named by ready()
    QJsonObject m_state;
    QSet<QString> m_missing;
    int m_loads = 0;
    bool m_connected = false;
    bool m_needsInstall = false;
};
