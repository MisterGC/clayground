// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentmode.h"
#include "agentview.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"

#include <session.h>

#include <QLayout>

AgentMode::AgentMode(const AgentSettings& settings, ClayLiveLoader* loader, HotReloadContainer* container,
                     QWidget* window, QObject* parent)
    : QObject(parent)
    , m_loader(loader)
    , m_talk(settings)
    , m_bar(new AgentBar(window))
    , m_card(new AgentCard(container))
{
    window->layout()->addWidget(m_bar);

    connect(&m_key, &TalkKey::pressed, this, &AgentMode::hold);
    connect(&m_key, &TalkKey::released, this, &AgentMode::letGo);
    connect(&m_key, &TalkKey::broken, this, &AgentMode::breakOff);

    connect(&m_sound, &AgentSound::changed, this, &AgentMode::tell);
    connect(&m_sound, &AgentSound::recorded, this, &AgentMode::ask);
    connect(&m_sound, &AgentSound::failed, this, [this](const QString& why) {
        m_sound.setQuiet(false);
        m_talk.tell(QString(why.left(1).toUpper() + why.mid(1)));
    });
    connect(&m_talk, &AgentTalk::sound, &m_sound, &AgentSound::play);
    connect(&m_talk, &AgentTalk::hushed, &m_sound, &AgentSound::hush);
    connect(&m_talk, &AgentTalk::changed, this, &AgentMode::tell);

    connect(m_bar, &AgentBar::mayChangeAsked, &m_talk, &AgentTalk::setMayChangeFiles);
    connect(m_bar, &AgentBar::pressed, this, &AgentMode::end);

    const auto enter = [this] { m_talk.enter(m_loader->sandboxUrl().toLocalFile()); };
    connect(m_loader, &ClayLiveLoader::sandboxUrlChanged, this, enter);
    // The scene that a save puts there is over the text
    connect(container, &HotReloadContainer::loadingFinished, m_card, &QWidget::raise);
    enter();
    m_talk.open();
    tell();
}

void AgentMode::hold()
{
    m_held.start();
    m_failed = false;
    // The line says which one, and nobody would hear it
    if (!m_talk.missing().isEmpty())
        return;
    // It would be in the recording. It goes on when the key was for something
    // else.
    m_sound.setQuiet(true);
    m_failed = !m_sound.record();
}

void AgentMode::letGo()
{
    if (m_held.elapsed() < kShortestMs) {
        // Also when nothing was recorded, for want of a service or a microphone.
        // But why there is none has to stay, to be read.
        m_sound.cancel();
        if (!m_failed || answers())
            end();
    } else if (m_sound.recording()) {
        m_talk.stop();
        m_sound.finish();
    }
    // Else it ended by itself after its longest time, and is asked already
    m_sound.setQuiet(false);
}

void AgentMode::breakOff()
{
    m_sound.cancel();
    m_sound.setQuiet(false);
}

void AgentMode::ask(const QByteArray& wav, qreal peak)
{
    m_talk.stop();
    m_sound.setQuiet(false);
    if (peak < kSilence) {
        m_talk.forget();
        m_talk.tell(QStringLiteral("The microphone heard nothing. The system's settings say whether this program may use it"));
        return;
    }
    const QString name = m_loader->sessionName();
    m_talk.ask(wav, name.isEmpty() ? Session::ownName() : name);
}

bool AgentMode::answers() const
{
    return m_talk.phase() != AgentTalk::Resting || m_talk.makesSound() || m_sound.playing();
}

void AgentMode::end()
{
    if (answers())
        m_talk.stop();
    else
        m_talk.forget();
}

void AgentMode::tell()
{
    const QString missing = m_talk.missing();
    if (m_sound.recording())
        m_bar->say(QStringLiteral("\u25CF Recording. Let go to ask"), AgentBar::Recording);
    else if (!missing.isEmpty())
        m_bar->say(missing, AgentBar::Trouble);
    else if (m_talk.phase() == AgentTalk::Hearing)
        m_bar->say(QStringLiteral("Turning what you said into text ..."), AgentBar::Plain);
    else if (m_talk.phase() == AgentTalk::Thinking)
        m_bar->say(QStringLiteral("The agent thinks ..."), AgentBar::Plain);
    else if (m_talk.phase() == AgentTalk::Changing)
        m_bar->say(QStringLiteral("The agent changes the scene ..."), AgentBar::Plain);
    else if (answers())
        m_bar->say(QStringLiteral("The agent answers. Tap %1 to stop it").arg(TalkKey::name()), AgentBar::Plain);
    else
        m_bar->say(QStringLiteral("Hold %1 and ask the agent something").arg(TalkKey::name()), AgentBar::Plain);
    m_bar->showMayChange(m_talk.mayChangeFiles());

    const bool text = !m_talk.question().isEmpty() || !m_talk.notice().isEmpty();
    m_bar->offer(answers() ? QStringLiteral("Stop") : text ? QStringLiteral("Hide text") : QString());
    m_card->show(m_talk.question(), m_talk.answer(), m_talk.notice());
}
