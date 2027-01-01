// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentpose.h"
#include "notetalk.h"

#include <QByteArray>
#include <QHash>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVariantMap>

// What people see of a talk with the agent, wherever they are (#762)
struct AgentWords
{
    QString doing;          // what goes on, while it does
    QString question;
    QString answer;
    QString notice;
    bool over = true;       // nothing is asked, written or spoken any more

    bool isEmpty() const { return doing.isEmpty() && question.isEmpty() && answer.isEmpty() && notice.isEmpty(); }
    bool operator==(const AgentWords& other) const;
    QVariantMap toMap() const;
    // Cleaned: it comes from somebody else's device
    static AgentWords fromMap(const QVariantMap& map);
};

// Whether somebody has closed the text of a talk on their device (#811). It
// stays closed while the answer they closed goes on, and is there again with
// something new: a question, the first words of an answer, a notice.
class ClosedWords
{
public:
    void close() { m_closed = true; }
    // For what is said again in the same words
    void open() { m_closed = false; }
    // To be told of every change, closed or not
    void hear(const AgentWords& now);
    bool isClosed() const { return m_closed; }

private:
    AgentWords m_last;
    bool m_closed = false;
};

// A recording or a sentence in pieces, as a message holds no more:
//   {agent, id, z, at, d}       size, place of this piece, and it in base64
namespace AgentPieces {
constexpr int kPiece = 32 * 1024;
// A minute of what SpeechRecorder records
constexpr qsizetype kMostVoice = 2'000'000;
constexpr qsizetype kMostSound = 8'000'000;

QList<QVariantMap> cut(const QString& what, int id, const QByteArray& body);

// Puts them together again. What does not fit together is no recording.
class Joiner
{
public:
    explicit Joiner(qsizetype most) : m_most(most) {}
    // True when this was the last one, and `whole` is there
    bool take(const QVariantMap& piece);
    void clear();
    QByteArray whole;

private:
    qsizetype m_most;
    int m_id = 0;
    qsizetype m_size = -1;
};
} // namespace AgentPieces

// The host's side of the agent in a session (#762). The agent is the host's: one
// headset can be marked as theirs, and only what is said there is asked.
// Everybody gets the text and each sentence once, and plays it themselves.
//
// "agent" names the message:
//   guest to host
//     who                          is there an agent, and tell me from now on
//     voice {id, z, at, d, on}     a piece of a recording; `on` is what they
//                                  point at, with the first one
//     speaks {on}                  the button is held, before there is a
//                                  recording to send; or it was for nothing
//     tap                          the answer is not wanted any more
//     scene {l, s}                 the language the scene there has, and whether
//                                  it was switched to it just now; from the
//                                  headset of the host alone (#768)
//     move {from, way}             they have hold of the character and point
//                                  there; without the two they let go of it.
//                                  From the headset of the host alone (#810)
//     drawn {id, rate, why}        the answer to "count": pictures a second, or
//                                  why the scene did not load there
//     shows {why}                  whenever another version came to the headset
//                                  of the host, and when it becomes theirs: why
//                                  it did not load there, empty when it did
//   host to guest
//     is {on, mine, why}           whether it can be asked, whether this is the
//                                  headset of the host, and why it cannot
//     card {doing, question, answer, notice, over}
//     sound {id, z, at, d, to}     a piece of a sentence; `to` is the place the
//                                  character points at with it, with the first
//     figure {...}                 the character, as AgentPose has it (#763)
//     hush                         what was not played yet is not wanted
//     no                           only the host can ask
//     count {id, v}                to the headset of the host alone: how many
//                                  pictures a second it draws of this version
//                                  of the scene, once it shows it (#799)
//
// Until there was an agent once, no guest is told anything.
class AgentShare : public QObject
{
    Q_OBJECT

public:
    struct Headset
    {
        QString node;
        QString name;       // "Quest 3", and "Quest 3 (2)" for the next one
        bool mine = false;
        bool operator==(const Headset& other) const
        {
            return node == other.node && name == other.name && mine == other.mine;
        }
    };

    // What the host's headset does about a question
    enum Asks {
        Nothing,
        Speaks,         // the button is held
        Sent            // it was let go, and the recording is on its way
    };

    explicit AgentShare(QObject* parent = nullptr);

    void setAgent(bool on, const QString& why = {});
    void show(const AgentWords& card);
    // Nobody hears of a character before there was one
    void showFigure(const AgentPose& pose);
    void play(const QByteArray& sound, const std::optional<QVector3D>& pointsTo = {});
    void hush();
    // Asks the host's headset how it draws this version of the scene (#799).
    // drawn() has the answer, and there may never be one.
    void count(const QString& version);
    // Why the version that came last does not show in the host's headset; empty
    // when it does, or when there is none
    QString whyNotShown() const { return m_whyNotShown; }

    // Those who can ask when they are marked, in the order they came
    QList<Headset> headsets() const;
    // One of them, or none for "". The mark stays with the headset while the
    // session lasts, also when its connection is lost and comes back.
    void setMine(const QString& node);
    // Whether the host's headset is here
    bool hasMine() const { return !mine().isEmpty(); }
    // Its node; empty for none
    QString mine() const;
    Asks asks() const { return m_asks; }

    // From the session. `who` stays the same when somebody comes back.
    void come(const QString& node, const QString& name, const QString& who, bool canAsk);
    // The connection is lost and their place is held (#325): nobody holds on that long
    void away(const QString& node);
    void go(const QString& node);
    void hear(const QString& node, const QVariantMap& message);
    // The session is over
    void close();

signals:
    void say(const QString& node, const QVariantMap& message);
    void headsetsChanged();
    // From the host's headset; `pointsAt` with its place and the way that faces, as
    // ClayScene::pointedAt() has it
    void asked(const QByteArray& wav, const QJsonValue& pointsAt);
    void asksChanged();
    void tapped();
    // Somebody in it has hold of the character, and lets go of it. That comes, too,
    // when it is not the host's any more, away or gone.
    void carried(const QVector3D& from, const QVector3D& way);
    void putDown();
    // The language of the scene in it, whenever that headset says it
    void sceneSaid(const QString& language, bool switched);
    // To the last count(), once: pictures a second, 0 for none, or `why` the
    // scene did not load in the headset
    void drawn(int rate, const QString& why);

private:
    struct Guest
    {
        QString node;
        QString name;
        QString who;
        bool canAsk = false;
        bool listens = false;
        NoteTalk::Budget budget;
    };
    void setAsks(Asks asks);
    void endCarry();
    Guest* find(const QString& node);
    void tell(const Guest& guest);
    void toAll(const QVariantMap& message);
    void sendCard();

    QList<Guest> m_guests;
    QString m_mine;             // who
    bool m_was = false;
    bool m_on = false;
    QString m_why;
    AgentWords m_card;
    AgentPose m_pose;
    Asks m_asks = Nothing;
    bool m_carries = false;
    QTimer m_soon;
    int m_sounds = 0;
    int m_counts = 0;
    bool m_isCounting = false;
    QString m_whyNotShown;
    AgentPieces::Joiner m_voice{AgentPieces::kMostVoice};
    QJsonValue m_pointsAt;
};
