// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentfigure.h"
#include "agentshare.h"
#include "picturerate.h"

#include <QElapsedTimer>
#include <QJsonValue>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>
#include <functional>
#include <memory>

class AgentSound;
class GuestSession;
class PushToTalk;
class QQmlEngine;

// The guest's side of the agent in a session (#762): plays the answer on this
// device and has its text, and in the host's own headset takes the question from
// the microphone here. A guest talks to the host and to no service.
//
// It is beside the scene, so a save cuts nothing off. Until the host has said
// that there is an agent it does nothing at all: no microphone and no player
// are made, and no button is looked at.
class AgentListener : public QObject
{
    Q_OBJECT

public:
    // The text goes by itself: a headset has nothing to put it away with
    static constexpr int kStaysMs = 15000;
    // What was said about this device alone, whatever the answer does meanwhile
    static constexpr int kNoticeMs = 10000;
    // The character thinks here as soon as the button is let go. When the host
    // has said nothing of it by then, it never will.
    static constexpr int kForeseenMs = 4000;
    // So often the host hears where the character is to go: it looks as often itself
    static constexpr int kCarriesMs = 40;
    // What a new scene needs once, its shaders for instance, says nothing about
    // how it is drawn from then on
    static constexpr int kSettleMs = 500;

    explicit AgentListener(GuestSession* guest, QObject* parent = nullptr);
    ~AgentListener() override;

    // What this person points at, as ClayScene::pointedAt() says it
    void setPointsAt(const std::function<QJsonValue()>& pointsAt) { m_pointsAt = pointsAt; }
    // What to call the button in what is said about it
    void setButton(const QString& name) { m_button = name; }

    // The language of the scene that is shown here (#768). The host hears it from
    // their own headset only.
    void sceneSays(const QString& language, bool switched);

    // For a headset: its stage was made in this engine, and this version of the
    // scene is on it now, or did not load, and why (#799). The host asks their own
    // headset how it is drawn.
    void setEngine(QQmlEngine* engine) { m_engine = engine; }
    void sceneCame(const QString& version, const QString& why = {});

    // Whether the host's agent can be asked, and whether from here
    bool isThere() const { return m_on; }
    bool isMine() const { return m_mine; }

    void hold();
    void letGo();
    void breakOff();
    // Somebody else than the host wants to ask
    void refuse();

    // Null while there was no agent
    AgentSound* sound() const { return m_sound.get(); }
    // Whoever made this puts it into the scene that is shown (#763)
    AgentFigure& figure() { return m_figure; }

    // This person has read enough. Nobody else hears of it (#811).
    void closeWords();

signals:
    void changed();

private:
    void hear(const QVariantMap& message);
    void setAgent(bool on, bool mine, const QString& why);
    void ask(const QByteArray& wav);
    void tellHere(const QString& notice);
    void show();
    void forget();
    void foresee(std::optional<AgentPose::Doing> doing);
    void carry(const QVector3D& from, const QVector3D& way);
    void sayCarry();
    void sayShows();
    void count();
    void sayDrawn(int rate, const QString& why);

    GuestSession* m_guest;
    AgentFigure m_figure;
    std::unique_ptr<AgentSound> m_sound;
    std::unique_ptr<PushToTalk> m_talk;
    std::function<QJsonValue()> m_pointsAt;
    QJsonValue m_pointedAt;     // when the button went down
    QString m_button;
    QString m_language;         // of the scene here
    bool m_on = false;
    bool m_mine = false;
    QString m_why;
    AgentWords m_card;           // the host's
    QString m_notice;           // from here
    bool m_away = false;        // the card has been there long enough
    ClosedWords m_closed;       // or was closed here
    QTimer m_stays;
    QTimer m_noticeStays;
    int m_asks = 0;
    AgentPieces::Joiner m_piece{AgentPieces::kMostSound};
    std::optional<QVector3D> m_pointsTo;    // with the sentence that is coming
    QTimer m_foreseen;
    QVariantMap m_carry;        // where it is to go, until that is told
    QElapsedTimer m_carried;
    QQmlEngine* m_engine = nullptr;
    QString m_version;          // of the scene that came last
    QString m_whyNot;           // it did not load
    int m_countId = 0;          // what the host asked, 0 for nothing
    QString m_countOf;
    QTimer m_settles;
    PictureRate m_rate;
};

// What the laser pointer of a headset's stage is on
QJsonValue pointedByLaser(const QObject* stage);
