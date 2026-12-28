// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentlistener.h"
#include "agentsound.h"
#include "pushtotalk.h"
#include "session.h"

#include <clayanchor.h>

#include <QJsonObject>

AgentListener::AgentListener(GuestSession* guest, QObject* parent)
    : QObject(parent)
    , m_guest(guest)
{
    m_stays.setSingleShot(true);
    m_stays.setInterval(kStaysMs);
    connect(&m_stays, &QTimer::timeout, this, [this] {
        m_away = true;
        show();
    });
    m_noticeStays.setSingleShot(true);
    m_noticeStays.setInterval(kNoticeMs);
    connect(&m_noticeStays, &QTimer::timeout, this, [this] { tellHere({}); });
    connect(m_guest, &GuestSession::agentSaid, this, &AgentListener::hear);
    connect(m_guest, &Session::changed, this, [this] {
        if (m_guest->phase() == GuestSession::Inside)
            return;
        // What has come of the answer is still played, and nothing more is asked
        setAgent(false, false, {});
        if (!m_card.over) {
            // Nobody will say how it goes on
            m_card.over = true;
            m_card.doing.clear();
            show();
        }
        if (m_guest->phase() == GuestSession::Entering)
            forget();
    });
}

AgentListener::~AgentListener()
{
    disconnect(m_guest, nullptr, this, nullptr);
}

void AgentListener::setAgent(bool on, bool mine, const QString& why)
{
    if (on && !m_sound) {
        m_sound = std::make_unique<AgentSound>();
        m_talk = std::make_unique<PushToTalk>(m_sound.get());
        connect(m_sound.get(), &AgentSound::changed, this, &AgentListener::show);
        connect(m_sound.get(), &AgentSound::failed, this, [this](const QString& text) {
            tellHere(QString(text.left(1).toUpper() + text.mid(1)));
        });
        connect(m_talk.get(), &PushToTalk::spoken, this, &AgentListener::ask);
        connect(m_talk.get(), &PushToTalk::silent, this, [this] {
            tellHere(QStringLiteral("The microphone heard nothing"));
        });
        connect(m_talk.get(), &PushToTalk::tapped, this, [this](bool failed) {
            if (failed && m_card.over)
                return;
            tellHere({});
            m_guest->sayAgent({{"agent", "tap"}});
        });
    }
    if (m_on == on && m_mine == mine && m_why == why)
        return;
    const bool isNew = mine && !m_mine;
    m_on = on;
    m_mine = mine;
    m_why = why;
    if (m_talk && (!on || !mine) && m_sound->recording())
        m_talk->breakOff();
    if (isNew) {
        tellHere(QStringLiteral("This is %1's headset now. Hold %2, speak and let go to ask the agent. What you say "
                                "goes to %1's computer.").arg(m_guest->hostName(), m_button));
        sceneSays(m_language, false);
    }
    emit changed();
}

void AgentListener::sceneSays(const QString& language, bool switched)
{
    m_language = language;
    if (m_mine)
        m_guest->sayAgent({{"agent", "scene"}, {"l", language}, {"s", switched}});
}

void AgentListener::hear(const QVariantMap& message)
{
    const QString what = message.value("agent").toString();
    if (what == QLatin1String("is")) {
        setAgent(message.value("on").toBool(), message.value("mine").toBool(),
                 NoteTalk::words(message.value("why").toString(), 300));
        return;
    }
    // Nothing is about an agent that never was
    if (!m_sound)
        return;
    if (what == QLatin1String("card")) {
        m_card = AgentWords::fromMap(message);
        m_away = false;
        m_stays.stop();
        show();
    } else if (what == QLatin1String("sound")) {
        if (!m_piece.take(message))
            return;
        m_sound->play(m_piece.whole);
        m_piece.clear();
    } else if (what == QLatin1String("hush")) {
        m_piece.clear();
        m_sound->hush();
    } else if (what == QLatin1String("no")) {
        refuse();
    }
}

void AgentListener::refuse()
{
    if (m_on)
        tellHere(QStringLiteral("Only %1 can ask the agent.").arg(m_guest->hostName()));
}

void AgentListener::hold()
{
    if (!m_mine) {
        refuse();
        return;
    }
    if (!m_on) {
        tellHere(m_why);
        return;
    }
    m_pointedAt = m_pointsAt ? m_pointsAt() : QJsonValue();
    tellHere({});
    m_talk->hold(true);
}

void AgentListener::letGo()
{
    if (m_mine && m_on)
        m_talk->letGo();
}

void AgentListener::breakOff()
{
    if (m_talk)
        m_talk->breakOff();
}

void AgentListener::ask(const QByteArray& wav)
{
    // What it is on at the end of the question, else at its beginning
    const QJsonValue now = m_pointsAt ? m_pointsAt() : QJsonValue();
    const QJsonValue on = now.isNull() ? m_pointedAt : now;
    // The answer that goes on is not wanted any more, and the host says so to
    // everybody once it has this
    m_piece.clear();
    m_sound->hush();
    auto pieces = AgentPieces::cut(QStringLiteral("voice"), ++m_asks, wav);
    if (!pieces.isEmpty() && on.isObject())
        pieces.first().insert("on", on.toObject().toVariantMap());
    for (const QVariantMap& piece : std::as_const(pieces))
        m_guest->sayAgent(piece);
}

void AgentListener::tellHere(const QString& notice)
{
    m_notice = notice;
    if (notice.isEmpty())
        m_noticeStays.stop();
    else
        m_noticeStays.start();
    show();
}

void AgentListener::show()
{
    AgentWords card = m_away ? AgentWords() : m_card;
    if (!m_notice.isEmpty())
        card.notice = m_notice;
    m_guest->setAgentWords(card);
    const bool over = m_card.over && !(m_sound && m_sound->playing());
    if (!over)
        m_stays.stop();
    else if (!m_away && !m_card.isEmpty() && !m_stays.isActive())
        m_stays.start();
}

void AgentListener::forget()
{
    m_card = {};
    m_notice.clear();
    m_noticeStays.stop();
    m_piece.clear();
    m_stays.stop();
    if (m_sound)
        m_sound->hush();
    m_guest->setAgentWords({});
}

QJsonValue pointedByLaser(const QObject* stage)
{
    const auto* laser = stage ? stage->property("laser").value<QObject*>() : nullptr;
    if (!laser || !laser->property("shown").toBool() || !laser->property("hit").toBool())
        return {};
    const auto* thing = laser->property("object").value<QObject*>();
    if (!thing)
        thing = laser->property("item").value<QObject*>();
    // It meets something, whatever it is
    return thing ? ClayScene::pointedAt(thing) : QJsonValue(QJsonObject());
}
