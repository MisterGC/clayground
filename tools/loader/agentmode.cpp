// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentmode.h"
#include "agentview.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"

#include <clayanchor.h>
#include <session.h>

#include <QApplication>
#include <QCursor>
#include <QLayout>
#include <QQuickItem>
#include <QQuickWidget>

AgentMode::AgentMode(const AgentSettings& settings, ClayLiveLoader* loader, HotReloadContainer* container,
                     QWidget* window, QObject* parent)
    : QObject(parent)
    , m_loader(loader)
    , m_container(container)
    , m_talk(settings)
    , m_button(&m_sound)
    , m_bar(new AgentBar(window))
    , m_card(new AgentCard(container))
{
    window->layout()->addWidget(m_bar);

    // Without a service the line says which one, and nobody would hear it
    connect(&m_key, &TalkKey::pressed, this, [this] {
        m_pointedAt = pointsAt();
        m_button.hold(m_talk.missing().isEmpty());
    });
    connect(&m_key, &TalkKey::released, &m_button, &PushToTalk::letGo);
    connect(&m_key, &TalkKey::broken, &m_button, &PushToTalk::breakOff);
    connect(&m_button, &PushToTalk::spoken, this, &AgentMode::ask);
    connect(&m_button, &PushToTalk::silent, this, [this] {
        m_talk.stop();
        m_talk.forget();
        m_talk.tell(QStringLiteral("The microphone heard nothing. The system's settings say whether this program may use it"));
    });
    // Also when nothing was recorded, for want of a service or a microphone.
    // But why there is none has to stay, to be read.
    connect(&m_button, &PushToTalk::tapped, this, [this](bool failed) {
        if (!failed || answers())
            end();
    });

    connect(&m_sound, &AgentSound::changed, this, &AgentMode::tell);
    connect(&m_sound, &AgentSound::failed, this, [this](const QString& why) {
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

void AgentMode::ask(const QByteArray& wav)
{
    const QString name = m_loader->sessionName();
    // What it is on at the end of the question, else at its beginning
    const QJsonValue now = pointsAt();
    m_talk.ask(wav, name.isEmpty() ? Session::ownName() : name, now.isNull() ? m_pointedAt : now);
}

// What the mouse is on. Not when something else is over the scene there.
QJsonValue AgentMode::pointsAt() const
{
    const QPoint place = QCursor::pos();
    auto* scene = qobject_cast<QQuickWidget*>(QApplication::widgetAt(place));
    if (!scene || !scene->rootObject() || scene->rootObject() != m_container->rootObject())
        return {};
    return ClayScene::pointedAt(scene->rootObject(), scene->mapFromGlobal(QPointF(place)));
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
