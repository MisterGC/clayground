// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "pushtotalk.h"
#include "agentsound.h"

PushToTalk::PushToTalk(AgentSound* sound, QObject* parent)
    : QObject(parent)
    , m_sound(sound)
{
    connect(m_sound, &AgentSound::recorded, this, &PushToTalk::onRecorded);
    connect(m_sound, &AgentSound::failed, this, [this] { m_sound->setQuiet(false); });
}

void PushToTalk::hold(bool records)
{
    m_held.start();
    m_failed = false;
    if (!records)
        return;
    // The answer would be in the recording. It goes on when this was for
    // something else.
    m_sound->setQuiet(true);
    m_failed = !m_sound->record();
}

void PushToTalk::letGo()
{
    if (m_held.isValid() && m_held.elapsed() < kShortestMs) {
        m_sound->cancel();
        emit tapped(m_failed);
    } else if (m_sound->recording()) {
        m_sound->finish();
    }
    // Else it ended by itself after its longest time, and is asked already
    m_sound->setQuiet(false);
}

void PushToTalk::breakOff()
{
    m_sound->cancel();
    m_sound->setQuiet(false);
}

void PushToTalk::onRecorded(const QByteArray& wav, qreal peak)
{
    // Both end the answer that went on meanwhile, so it is heard again after them
    if (peak < kSilence)
        emit silent();
    else
        emit spoken(wav);
    m_sound->setQuiet(false);
}
