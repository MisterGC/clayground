// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentlink.h"
#include "speechservice.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QQueue>
#include <QString>

// One conversation with an agent about the scene that is shown (#761): what was
// recorded goes in at ask(), and the answer comes out as text() and, sentence
// by sentence, as sound(). Where it was recorded and who plays it is not known
// here, so a question from somewhere else takes the same way.
//
// It has nothing of the scene but its file, so a save changes nothing in it.
class AgentTalk : public QObject
{
    Q_OBJECT

public:
    enum Phase {
        Resting,        // nothing is asked, or the answer is there
        Hearing,        // the speech service turns the question into text
        Thinking,
        Writing,
        Changing,       // a file of the scene
        Searching       // the web
    };
    Q_ENUM(Phase)

    // What a scene has to say to the agent itself, beside its file
    static constexpr const char* kOwnInstructions = "agent.md";
    static constexpr qint64 kMostInstructions = 100 * 1024;
    // A speech service may refuse a longer piece
    static constexpr int kMostSpoken = 400;

    explicit AgentTalk(const AgentSettings& settings, QObject* parent = nullptr);

    void open();

    // The scene with this file is shown now. Another one than before begins a
    // new conversation.
    void enter(const QString& sandbox);

    // `pointsAt` and `from` as AgentLink::ask() has them
    void ask(const QByteArray& wav, const QString& asker, const QJsonValue& pointsAt = {}, const QJsonValue& from = {});
    // What has a name in the scene, for the questions from now on (#763)
    void setThings(const QStringList& names) { m_things = names; }
    // The answer ends where it is, its sound and its text; the agent remembers
    // the question
    void stop();
    // Nothing of the last question is to be seen any more
    void forget();
    // Something about a question that was never asked
    void tell(const QString& notice);

    // The language they talk in, by its code, or empty for as spoken (#768). It
    // counts from the next question on.
    void setLanguage(const QString& language);
    QString language() const { return m_chosen; }
    // Those there is a voice for
    QStringList languages() const { return m_settings.voices.keys(); }
    // As the settings file has them now. Each question does it as well.
    void readVoices();

    // Off at first, and only this switches it
    void setMayChangeFiles(bool may);
    bool mayChangeFiles() const { return m_link.mayChangeFiles(); }
    // So is this (#768), and it stays off with a service that cannot search
    void setMaySearchWeb(bool may);
    bool maySearchWeb() const { return m_link.maySearchWeb(); }
    bool canSearchWeb() const { return m_link.canSearchWeb(); }
    // And this (#798), with a service that asks for no pictures. Off, it is at
    // once: none is taken, and one that is being taken does not go.
    void setMayTakePictures(bool may);
    bool mayTakePictures() const { return m_link.mayTakePictures(); }
    bool canTakePictures() const { return m_link.canTakePictures(); }
    // The answer to pictureWanted(): the fields of the reply, with `data` in it for
    // a picture and `failed` for none
    void givePicture(const QString& request, const QJsonObject& picture);
    // What came of the agent's changes, for the question they were made for
    // (#799); the fields are the manual's. Not with a service that knows nothing of it.
    bool hearsOutcomes() const { return m_link.hearsOutcomes(); }
    void tellOutcome(const QString& id, const QJsonObject& outcome) { m_link.tellOutcome(id, outcome); }
    // How many the agent got for the last question
    int pictures() const { return m_pictures; }

    Phase phase() const { return m_phase; }
    // Whether some of the answer is still to be turned into sound
    bool makesSound() const { return m_saying || !m_toSay.isEmpty(); }
    QString question() const { return m_question; }
    QString answer() const { return m_answer; }
    // What went wrong with it, or what else there is to say
    QString notice() const { return m_notice; }
    bool agentIsThere() const { return m_link.isThere(); }
    // What is wrong with the settings file, for whoever starts the Dojo with it.
    // It goes once the file is in order.
    QString settingsNotice() const { return m_settingsNotice; }
    // Which service is not there, and why; empty when both are
    QString missing() const;

    // What every agent is told at least
    static QString instructionsFor(const QString& sandbox);
    // A sentence as it is said: no marks of Markdown, in pieces that are not
    // too long
    static QStringList spoken(const QString& sentence);

signals:
    void changed();
    // The agent wants to see the scene, and may: `wish` says from where, as the
    // manual has it. Each wants one givePicture().
    void pictureWanted(const QString& request, const QJsonObject& wish);
    // The agent has changed this file for this question, and the scene will show it
    // in a moment
    void fileChanged(const QString& id, const QString& path);
    // The next piece of the answer, after all before it, and what the agent
    // points at from then on, by its name; empty for nothing new (#763)
    void sound(const QByteArray& wav, const QString& pointsTo);
    // What of the answer is not played yet is not wanted any more
    void hushed();

private:
    static AgentLink::Instructions instructions(const QString& sandbox);
    static QString ownInstructions(const QString& sandbox);
    void go(Phase phase);
    void understood(const SpeechService::Heard& heard, const QString& language, const QString& asker,
                    const QJsonValue& pointsAt, const QJsonValue& from);
    void sayNext();
    void refusePicture(const QString& request);
    QString voice() const;

    AgentSettings m_settings;
    AgentLink m_link;
    SpeechService m_speech;
    QString m_sandbox;
    Phase m_phase = Resting;
    QString m_id;               // of the question that is open
    QString m_question;
    QString m_answer;
    QString m_written;          // the same with its marks
    QString m_notice;
    QString m_settingsNotice;
    QString m_chosen;
    QString m_language;         // of the question, or of the last one that had a voice
    struct Piece { QString text; QString pointsTo; };
    QQueue<Piece> m_toSay;
    QString m_pointsTo;         // marked, and nothing is said about it yet
    QStringList m_things;
    int m_pictures = 0;
    bool m_saying = false;
    bool m_silent = false;      // the rest of this answer has no sound
    bool m_first = false;       // no sound of this answer yet
    QElapsedTimer m_since;      // the question was there
};
