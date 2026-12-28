// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentshare.h"

#include <QJsonValue>
#include <QObject>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>

class AgentSound;
class GuestSession;
class PushToTalk;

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

    explicit AgentListener(GuestSession* guest, QObject* parent = nullptr);
    ~AgentListener() override;

    // What this person points at, as ClayScene::pointedAt() says it
    void setPointsAt(const std::function<QJsonValue()>& pointsAt) { m_pointsAt = pointsAt; }
    // What to call the button in what is said about it
    void setButton(const QString& name) { m_button = name; }

    // The language of the scene that is shown here (#768). The host hears it from
    // their own headset only.
    void sceneSays(const QString& language, bool switched);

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

signals:
    void changed();

private:
    void hear(const QVariantMap& message);
    void setAgent(bool on, bool mine, const QString& why);
    void ask(const QByteArray& wav);
    void tellHere(const QString& notice);
    void show();
    void forget();

    GuestSession* m_guest;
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
    QTimer m_stays;
    QTimer m_noticeStays;
    int m_asks = 0;
    AgentPieces::Joiner m_piece{AgentPieces::kMostSound};
};

// What the laser pointer of a headset's stage is on
QJsonValue pointedByLaser(const QObject* stage);
