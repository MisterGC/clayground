// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "cadstore.h"

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrlQuery>
#include <QVariantMap>
#include <functional>

// The host's side of a session's sandbox (#743): which files go, and an answer
// to each question about them from somebody who has the word. It speaks what
// tools/quest-run/live_server.py speaks on the cable, in messages instead of
// HTTP:
//
//   {q, g, n, p}      question q for the target g, with its nonce and proof
//   {q, at}           go on with the answer to q from there
//   {a, c, p, z}      answer to q: code, proof, size, and with
//   {.., at, d}       a piece of the body in base64
//
// No CAD file goes (#856): no .dxf, no .dwg and nothing else a CadFile of the scene
// reads. What goes for it is what was read of it, ready to draw, as cadstore.h
// says it. One that is too large stays here as well, with a line why in its place.
//
// What goes is a snapshot: the files as they were when the host's own dojo had
// loaded them. A save that does not load changes nothing of it.
class SandboxShare : public QObject
{
    Q_OBJECT

public:
    static constexpr int kMaxFiles = 500;
    static constexpr qint64 kMaxBytes = 50'000'000;
    static constexpr int kPiece = 32 * 1024;
    // Pieces sent before the other side has to ask for more
    static constexpr int kAhead = 4;

    explicit SandboxShare(QObject* parent = nullptr);

    // Where the files that are ready to draw come from: for the CAD files of the
    // scene, and for these, which are in its folder. Without it none go.
    using Ready = std::function<QList<CadStore::Kept>(const QStringList& alsoThese)>;
    void setReady(const Ready& ready) { m_ready = ready; }
    // Asks for them once more, and leaves the rest of the snapshot as it is
    void takeReady();
    // The CAD files the others do not get, a line each
    const QStringList& left() const { return m_left; }
    // How many they get ready to draw
    int readyCount() const { return m_readyCount; }

    // Takes the snapshot of the folder this file is in. False when nothing of
    // it may go, and why; what went before is then not given any more either.
    bool take(const QString& entry, QString* why = nullptr);
    // Nothing to give: another sandbox has not loaded yet
    void clear();

    QString folder() const { return m_folder; }
    // Paths from the folder, sorted
    QStringList paths() const { return m_files.keys(); }
    qint64 bytes() const;
    // What the others know this snapshot by; empty for none
    QString version() const { return m_state.value("version").toString(); }
    // What the last snapshot has that the one before it had not
    QStringList added() const { return m_added; }
    // Imports that leave the folder, as "Sandbox.qml imports ../kits": they
    // stay here, so the scene is not complete for the others
    QStringList outside() const { return m_outside; }

    // Goes with every answer about the state: who the host is, and so on
    void setAbout(const QJsonObject& about) { m_about = about; }
    // And what is only for the one who asks, by what they ask with
    using AboutFor = std::function<QJsonObject(const QString& peer, const QUrlQuery& query)>;
    void setAboutFor(const AboutFor& about) { m_aboutFor = about; }

    // A connection and the word it has to prove. Without one, no answer.
    void admit(const QString& peer, const QByteArray& word);
    void dismiss(const QString& peer);
    bool isProven(const QString& peer) const { return m_peers.value(peer).proven; }

    void hear(const QString& peer, const QVariantMap& message);

    // Whether a file of that name stays here whatever git says. With `stored`, where
    // it is on this computer, by what is in it as well. The one who gets a scene
    // refuses by the same rule.
    static bool staysHere(const QString& path, const QString& stored = {});

signals:
    void say(const QString& peer, const QVariantMap& message);
    // The peer has the word; the query is what it says of itself
    void proven(const QString& peer, const QUrlQuery& query);
    // The peer asked with a proof that is not right
    void wrongProof(const QString& peer);

private:
    struct File
    {
        qint64 changed = 0;
        qint64 size = 0;
        QString sha256;
    };
    struct Peer
    {
        QByteArray word;
        QByteArray turn;
        bool proven = false;
    };
    struct Question
    {
        QString peer;
        double id = 0;
        QByteArray nonce;
        QByteArray target;
        int waited = 0;
    };
    struct Sending
    {
        QByteArray body;
    };

    static QStringList list(const QString& folder, QStringList* cad, QString* why);
    void findOutside();
    void addReady();
    void publish();
    void question(const QString& peer, const QVariantMap& message);
    void answerState(const Question& question);
    void answer(const Question& question, int code, const QByteArray& body = {});
    void sendPieces(const QString& peer, double id, qsizetype from, QVariantMap first = {});
    void tellNews();
    void tick();

    QString m_folder;
    QMap<QString, File> m_files;
    QHash<QString, QByteArray> m_content;       // by checksum
    Ready m_ready;
    QString m_entry;
    QStringList m_cad;          // CAD files in the folder, and those ready to draw
    QStringList m_left;
    int m_readyCount = 0;
    QHash<QString, File> m_readyKnown;      // as they were last read, by path
    QStringList m_added;
    QStringList m_outside;
    QJsonObject m_about;
    AboutFor m_aboutFor;
    QJsonObject m_state;
    QHash<QString, Peer> m_peers;
    QList<Question> m_waiting;
    QHash<QString, QHash<double, Sending>> m_sending;
    QTimer m_tick;
    int m_versions = 0;
};
