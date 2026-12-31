// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentsettings.h"

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

class QWebSocket;

// The connection to the agent's service (#761). What the two say to each other
// is in docs/docs/manual/agent.md, "What the agent's service has to understand".
//
// It connects again by itself, and begins the conversation anew then. A
// question gets exactly one ended(), also when the connection is lost.
class AgentLink : public QObject
{
    Q_OBJECT

public:
    static constexpr int kProtocol = 1;
    // For the first message of a service that was reached
    static constexpr int kPatienceMs = 5000;
    // Of one message, either way
    static constexpr qsizetype kMostMessage = 1024 * 1024;

    // What a conversation begins with: always the first and the last, and between
    // them what is only for an agent that can do it
    struct Instructions
    {
        QString general;
        QString web;
        QString pictures;
        QString outcomes;
        QString reference;
        QString scene;
    };

    explicit AgentLink(const AgentSettings& settings, QObject* parent = nullptr);
    ~AgentLink() override;

    void open();
    bool isThere() const { return m_there; }
    // Why not, for a person to read
    QString why() const { return m_why; }

    // A new conversation, which knows nothing of the one before
    void begin(const Instructions& instructions, const QString& folder);
    // From the next question on, and the conversation goes on
    void setMayChangeFiles(bool may);
    bool mayChangeFiles() const { return m_may; }
    // The same for the web (#768). Never with a service that cannot search it;
    // one that has gone counts as it was.
    void setMaySearchWeb(bool may);
    bool maySearchWeb() const { return m_maySearch; }
    bool canSearchWeb() const { return m_canSearch; }
    // And for pictures of the scene (#798), which the service asks for
    void setMayTakePictures(bool may);
    bool mayTakePictures() const { return m_mayPicture; }
    bool canTakePictures() const { return m_canPicture; }
    // Whether the service wants to hear what came of the agent's changes (#799),
    // and one of these. It can be about a question that is over.
    bool hearsOutcomes() const { return m_hearsOutcomes; }
    void tellOutcome(const QString& id, const QJsonObject& outcome);
    // Whether it looks up what Clayground offers (#801)
    bool looksThingsUp() const { return m_looksUp; }

    // The language they chose, by its English name, or empty for as spoken. The
    // instructions say it. It is no part of a question: what a service makes of
    // one, the name of a change for instance, would have it too (#771).
    void setLanguage(const QString& language);

    // The id of the question. Only while the service is there. `pointsAt` is
    // null for nothing, else an object with `name`, `kind`, `source`, `at` and
    // `normal`, each only when it is known. `from` is where their eyes are, [x, y, z],
    // or null (#800). `things` are the names in the scene (#763): they
    // go with the text the first time and whenever they are others. So does
    // `language` when this conversation was told another one.
    QString ask(const QString& text, const QString& asker, const QJsonValue& pointsAt = {},
                const QStringList& things = {}, const QString& language = {}, const QJsonValue& from = {});
    void stop(const QString& id);

    // The answer to requested(), once for each. False when nothing went: the
    // question it was for is over.
    bool reply(const QString& request, const QJsonObject& answer);
    // The same when there is nothing to give: `failed` is one word for the service,
    // `why` is for the agent to read
    void refuse(const QString& request, const QString& failed, const QString& why);

signals:
    void changed();
    // "thinking", "writing", "changing" or "searching"
    void stateCame(const QString& id, const QString& state);
    void textCame(const QString& id, const QString& text);
    void sentenceCame(const QString& id, const QString& sentence);
    void fileChanged(const QString& id, const QString& path);
    // `result` is "answered", "stopped" or "failed", then with `why`
    void ended(const QString& id, const QString& result, const QString& why);
    // The service wants something of the Dojo for this question (#798): `what` it
    // is, and all of the message, which says more about it
    void requested(const QString& id, const QString& request, const QString& what, const QJsonObject& wish);
    // The agent may change files and cannot
    void cannotChangeFiles(const QString& why);

private:
    void lose(const QString& why);
    void hear(const QString& message);
    void send(const QJsonObject& message);
    void start();
    // A page of AgentReference, or all their names
    void lookUp(const QString& request, const QJsonValue& about);

    AgentSettings m_settings;
    QWebSocket* m_socket = nullptr;
    QTimer m_again;
    QTimer m_patience;
    bool m_there = false;
    QString m_why;
    Instructions m_instructions;
    QString m_folder;
    bool m_may = false;
    bool m_canSearch = false;
    bool m_maySearch = false;
    bool m_canPicture = false;
    bool m_mayPicture = false;
    bool m_hearsOutcomes = false;
    bool m_looksUp = false;
    bool m_wanted = false;      // a conversation, as soon as the service is there
    bool m_talks = false;       // there is one, or it was asked for
    int m_count = 0;
    QSet<QString> m_open;       // asked, and not ended
    QHash<QString, QString> m_requests; // not replied to, and the question of each
    bool m_asked = false;       // something, in this conversation
    QStringList m_told;         // the names this conversation knows
    QString m_language;
    QString m_toldLanguage;     // and the language
};
