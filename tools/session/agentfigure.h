// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentpose.h"
#include "agentshare.h"
#include "agentvoice.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <QVector3D>
#include <memory>
#include <optional>

class QQmlEngine;
class QQuickItem;

// The character that stands in the scene for the agent, on this device (#763).
//
// It is made in an engine that no reload replaces and stands in whatever scene
// is shown, so a save changes nothing about it and no sandbox knows of it.
// Until the host says that it is shown, nothing is made at all.
// AgentCharacter.qml draws it and reads the properties here.
class AgentFigure : public QObject
{
    Q_OBJECT
    // Here and now, which is a moment behind what the host says while it glides
    Q_PROPERTY(QVector3D at READ at NOTIFY moved)
    Q_PROPERTY(qreal yaw READ yaw NOTIFY changed)
    Q_PROPERTY(qreal size READ size NOTIFY moved)
    Q_PROPERTY(bool glides READ glides NOTIFY moved)
    // AgentPose::Doing
    Q_PROPERTY(int doing READ doing NOTIFY changed)
    // Places in the scene, or null: the eyes of who asks, and what it shows
    Q_PROPERTY(QVariant sees READ sees NOTIFY changed)
    Q_PROPERTY(QVariant pointsTo READ pointsTo NOTIFY changed)
    // In a headset it carries the text
    Q_PROPERTY(QVariantMap words READ words NOTIFY changed)
    Q_PROPERTY(bool inHeadset READ inHeadset CONSTANT)
    // The XrStage it is on, or null at a window
    Q_PROPERTY(QObject* stage READ stage CONSTANT)
    // Whether this person can take hold of it and put it somewhere else (#810)
    Q_PROPERTY(bool movable READ movable NOTIFY movableChanged)
    // It has not been seen here yet
    Q_PROPERTY(bool arrives READ arrives CONSTANT)
    // New with every picture
    Q_PROPERTY(QVector3D eyes READ eyes NOTIFY pictured)
    Q_PROPERTY(bool speaks READ speaks NOTIFY pictured)
    Q_PROPERTY(qreal mouthOpen READ mouthOpen NOTIFY pictured)
    Q_PROPERTY(qreal mouthWide READ mouthWide NOTIFY pictured)
    Q_PROPERTY(qreal mouthRound READ mouthRound NOTIFY pictured)

public:
    explicit AgentFigure(QObject* parent = nullptr);
    ~AgentFigure() override;

    // Into the scene of this View3D, or onto this XrStage. The engine has to
    // outlive it. What is drawn of it stays behind in the window it was drawn
    // in, so it is made anew for each.
    void enterView(QQmlEngine* engine, QQuickItem* view);
    void enterStage(QQmlEngine* engine, QObject* stage);
    // Before that scene is destroyed
    void leaveScene();

    // What the host says
    void show(const AgentPose& pose);
    const AgentPose& pose() const { return m_pose; }
    // What is known here before the host says it: that the button is held, and
    // that it was let go. Nothing for what the host says.
    void foresee(std::optional<AgentPose::Doing> doing);
    void setWords(const AgentWords& words);
    // A sentence that begins to play when those before it have ended
    void say(const QByteArray& wav, const std::optional<QVector3D>& pointsTo = {});
    void hush();

    // Whether the text stands beside it in this person's headset. Not from far
    // away, and not what is said about this device alone.
    bool showsWords() const { return m_showsWords; }
    // Where the text belongs in this window, over its head, in the coordinates
    // of the scene's widget. Nothing while it is not in the picture.
    std::optional<QPointF> overHead() const { return m_overHead; }

    QVector3D at() const { return m_at; }
    qreal yaw() const { return m_pose.yaw; }
    qreal size() const { return m_size; }
    bool glides() const { return m_glides; }
    int doing() const;
    QVariant sees() const;
    QVariant pointsTo() const;
    QVariantMap words() const { return m_showsWords ? m_words.toMap() : QVariantMap(); }
    bool inHeadset() const { return m_stage != nullptr; }
    QObject* stage() const { return m_stage; }
    bool movable() const { return m_movable; }
    void setMovable(bool movable);
    bool arrives() const { return m_arrives; }
    QVector3D eyes() const { return m_look ? m_look->eyes : QVector3D(); }
    // Where the person at this device looks from, now; nothing while it is not known
    std::optional<AgentLook> lookNow() const;
    bool speaks() const { return m_voice.speaks(); }
    qreal mouthOpen() const { return m_mouth.open; }
    qreal mouthWide() const { return m_mouth.wide; }
    qreal mouthRound() const { return m_mouth.round; }

    // How far along this way, which is 1 long, it is met; -1 where it is not, and 0
    // for a hand that is in it (#810). As it stands, whatever its arms do.
    Q_INVOKABLE qreal meets(const QVector3D& from, const QVector3D& way) const;

    // From AgentCharacter.qml, once a picture
    Q_INVOKABLE void look();
    // And when this person has read enough (#811)
    Q_INVOKABLE void closeWords() { emit wordsClosed(); }

    // Somebody in this headset has hold of it and points there now, 1 long; and they
    // let go of it
    Q_INVOKABLE void carry(const QVector3D& from, const QVector3D& way) { emit carried(from, way); }
    Q_INVOKABLE void putDown() { emit letGo(); }

    // Whether its body is about a thing: from when it is to be shown until its arm
    // is down again. What the voice points at lasts longer, as long as it goes on
    // about that.
    bool shows() const;

    // AgentVoice has it
    Q_INVOKABLE int pointsAgainIn() const { return m_voice.pointsAgainIn(); }

    // For the tests
    QObject* character() const { return m_character.get(); }

signals:
    void changed();
    void moved();
    void pictured();
    // Where the voice comes from for this person: -1 left to 1 right, 0 to 1
    void heardFrom(qreal pan, qreal volume);
    void showsWordsChanged();
    void movableChanged();
    void carried(const QVector3D& from, const QVector3D& way);
    void letGo();
    // Takes the text away: connect it queued, as it is still being asked
    void wordsClosed();

private:
    void put();
    void drop();
    void glide();
    void hearFrom();
    void placeWords();

    QPointer<QQmlEngine> m_engine;
    QPointer<QQuickItem> m_view;
    QPointer<QObject> m_stage;
    std::unique_ptr<QObject> m_character;
    std::unique_ptr<QObject> m_gone;    // until the next turn: it may be calling
    AgentPose m_pose;
    std::optional<AgentPose::Doing> m_here;
    AgentWords m_words;
    AgentVoice m_voice;
    AgentVoice::Mouth m_mouth;
    bool m_arrives = true;
    bool m_movable = false;
    std::optional<AgentLook> m_look;
    QVector3D m_at;
    QVector3D m_speed;
    float m_size = 125;
    bool m_glides = false;
    QElapsedTimer m_lastPicture;
    qreal m_pan = 0;
    qreal m_volume = 1;
    bool m_showsWords = false;
    std::optional<QPointF> m_overHead;
};
