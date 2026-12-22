// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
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

    void start();
    // The scene shown now comes from this version folder; the others can go.
    void keepOnly(const QString& versionFolder);

    bool connected() const { return m_connected; }
    bool needsInstall() const { return m_needsInstall; }

signals:
    void ready(const QString& versionFolder, const QString& entryFile);
    void connectedChanged();
    void needsInstallChanged();

private:
    void ask();
    void askLater();
    void onState(QNetworkReply* reply);
    void fetchMissing();
    void onFile(QNetworkReply* reply, const QString& hash);
    void assemble();
    void setConnected(bool on);
    QNetworkReply* get(const QString& path, const QString& query = QString());
    QString blob(const QString& hash) const { return m_folder + "/files/" + hash; }

    QNetworkAccessManager m_net;
    QUrl m_server;
    QByteArray m_word;
    QString m_folder;
    QTimer m_again;
    QString m_stamp;            // what the server was last known to have
    QString m_version;          // the version last named by ready()
    QJsonObject m_state;
    QSet<QString> m_missing;
    int m_loads = 0;
    bool m_connected = false;
    bool m_needsInstall = false;
};
