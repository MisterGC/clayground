// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentsound.h"
#include "talkkey.h"

#include <agenttalk.h>

#include <QElapsedTimer>
#include <QObject>

class AgentBar;
class AgentCard;
class ClayLiveLoader;
class HotReloadContainer;
class QWidget;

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
    // Let go sooner, it was no question. That ends an answer instead.
    static constexpr int kShortestMs = 300;
    // Of the loudest moment, in dBFS: below it nobody spoke
    static constexpr qreal kSilence = -60;

    // The line goes into the layout of `window`, the text over `container`
    AgentMode(const AgentSettings& settings, ClayLiveLoader* loader, HotReloadContainer* container,
              QWidget* window, QObject* parent = nullptr);

    AgentTalk* talk() { return &m_talk; }
    AgentSound* sound() { return &m_sound; }

private:
    void hold();
    void letGo();
    void breakOff();
    void ask(const QByteArray& wav, qreal peak);
    // Ends the answer; and when there is none, takes the text away
    void end();
    bool answers() const;
    void tell();

    ClayLiveLoader* m_loader;
    AgentTalk m_talk;
    AgentSound m_sound;
    TalkKey m_key;
    AgentBar* m_bar;
    AgentCard* m_card;
    QElapsedTimer m_held;
    bool m_failed = false;      // the microphone did not open for this press
};
