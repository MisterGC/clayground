// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "talkkey.h"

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

private:
    void share();
    void ask(const QByteArray& wav, const QJsonValue& pointsAt);
    void hear(const QByteArray& wav);
    // Whether the answer is to be heard from this computer
    bool soundHere() const;
    QJsonValue pointsAt() const;
    // Ends the answer; and when there is none, takes the text away
    void end();
    bool answers() const;
    void tell();

    ClayLiveLoader* m_loader;
    HotReloadContainer* m_container;
    XrMode* m_xr;
    HostSession* m_host;
    AgentTalk m_talk;
    LanguageChoice m_language;
    SceneLanguage m_scene;
    AgentSound m_sound;
    PushToTalk m_button;
    TalkKey m_key;
    AgentBar* m_bar;
    AgentCard* m_card;
    QJsonValue m_pointedAt;     // when the key went down
    // How long the others still hear what they were sent
    QTimer m_elsewhere;
    // With --xr --share they read it in the headset, where nothing puts it away
    AgentWords m_words;
    QTimer m_stays;
};
