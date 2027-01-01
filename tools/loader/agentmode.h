// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentmouse.h"
#include "agentoutcome.h"
#include "agentpicture.h"
#include "agentpresence.h"
#include "talkkey.h"

#include <agentfigure.h>
#include <agentshare.h>
#include <agentsound.h>
#include <agenttalk.h>
#include <languagechoice.h>
#include <pushtotalk.h>
#include <scenelanguage.h>

#include <QJsonValue>
#include <QObject>
#include <QTimer>

class AgentBar;
class AgentCard;
class ClayLiveLoader;
class HostSession;
class HotReloadContainer;
class QWidget;
class XrMode;

// --agent (#761): whoever sits at this window holds a key, asks something about
// the sandbox and hears the answer.
//
// All of it lives beside the sandbox and not in it: a save replaces the scene
// and its engine and nothing here. Made only with --agent; without it no key is
// looked at, nothing is connected and no microphone is opened.
class AgentMode : public QObject
{
    Q_OBJECT

public:
    // The line goes into the layout of `window`, the text over `container`.
    // `xr` is null without --xr, `host` without --share. In a session everybody
    // hears the answer, and one headset can be marked to ask from (#762).
    AgentMode(const AgentSettings& settings, ClayLiveLoader* loader, HotReloadContainer* container,
              XrMode* xr, HostSession* host, QWidget* window, QObject* parent = nullptr);

    AgentTalk* talk() { return &m_talk; }
    AgentSound* sound() { return &m_sound; }
    // The character in the scene (#763)
    AgentFigure* figure() { return &m_figure; }
    AgentPresence* presence() { return m_presence; }
    AgentPictures* pictures() { return m_pictures; }
    // What goes wrong in the scene is told to it (#799)
    AgentOutcomes* outcomes() { return m_outcomes; }

    // For the tests: a question as it comes from a headset
    Q_INVOKABLE void askAbout(const QByteArray& wav, const QJsonValue& pointsAt) { ask(wav, pointsAt); }

private:
    void share();
    void ask(const QByteArray& wav, const QJsonValue& pointsAt);
    void hear(const QByteArray& wav, const QString& pointsTo);
    // What the character does, for everybody
    void tellFigure();
    AgentPose::Doing doing() const;
    // Who asked last, or whose headset it is
    AgentPresence::Asker asker() const;
    // Whether the answer is to be heard from this computer
    bool soundHere() const;
    QJsonValue pointsAt() const;
    // Ends the answer; and when there is none, takes the text away
    void end();
    bool answers() const;
    void tell();
    // Something went wrong, perhaps as it did before
    void complain(const QString& notice);
    void closeWords();
    // What the headset of --xr shows
    void showWords(const AgentWords& words);

    ClayLiveLoader* m_loader;
    HotReloadContainer* m_container;
    XrMode* m_xr;
    HostSession* m_host;
    AgentTalk m_talk;
    LanguageChoice m_language;
    SceneLanguage m_scene;
    AgentSound m_sound;
    AgentFigure m_figure;
    AgentPresence* m_presence;
    AgentMouse* m_mouse;            // that takes hold of the character (#810)
    AgentPictures* m_pictures;
    AgentOutcomes* m_outcomes;
    PushToTalk m_button;
    TalkKey m_key;
    AgentBar* m_bar;
    AgentCard* m_card;
    QJsonValue m_pointedAt;     // when the key went down
    // How long the others still hear what they were sent
    QTimer m_elsewhere;
    // With --xr --share they read it in the headset, where nothing puts it away
    AgentWords m_words;
    // Closed by whoever sits here, or in the headset of --xr (#811)
    ClosedWords m_closed;
    bool m_wasClosed = false;
    QTimer m_stays;
    // The line says for a moment that a picture was taken (#798)
    QTimer m_taken;
    int m_pictureCount = 0;
    // Where the last question pointed, for an answer about "this"
    std::optional<QVector3D> m_asked;
    QString m_askedName;
    bool m_fromHeadset = false;     // the last question, or the one that is spoken
    bool m_hasMine = false;
    bool m_heard = false;           // some of this answer
    // The way to who asked last, until it is somewhere else at once: it stays
    // turned to them when it is done
    struct Facing { int arrival = 0; float yaw = 0; };
    std::optional<Facing> m_facing;
    QTimer m_watches;               // who asks may walk
};
