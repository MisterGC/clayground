// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentlistener.h"
#include "agentsound.h"
#include "pushtotalk.h"
#include "session.h"

#include <clayanchor.h>

#include <QJSValue>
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
    m_foreseen.setSingleShot(true);
    m_foreseen.setInterval(kForeseenMs);
    connect(&m_foreseen, &QTimer::timeout, this, [this] { m_figure.foresee({}); });
    m_settles.setSingleShot(true);
    m_settles.setInterval(kSettleMs);
    connect(&m_settles, &QTimer::timeout, this, [this] {
        m_rate.ofHeadset(m_engine, [this](int rate) { sayDrawn(rate, {}); });
    });
    connect(&m_figure, &AgentFigure::heardFrom, this, [this](qreal pan, qreal volume) {
        if (m_sound)
            m_sound->setPlace(pan, volume);
    });
    connect(&m_figure, &AgentFigure::showsWordsChanged, this, [this] {
        m_guest->setWordsAtFigure(m_figure.showsWords());
    });
    connect(&m_figure, &AgentFigure::wordsClosed, this, &AgentListener::closeWords, Qt::QueuedConnection);
    connect(&m_figure, &AgentFigure::carried, this, &AgentListener::carry);
    connect(&m_figure, &AgentFigure::letGo, this, [this] {
        // The last place is where it stays
        sayCarry();
        m_carried.invalidate();
        m_guest->sayAgent({{"agent", "move"}});
    });
    connect(m_guest, &Session::wordsClosed, this, &AgentListener::closeWords, Qt::QueuedConnection);
    connect(m_guest, &GuestSession::agentSaid, this, &AgentListener::hear);
    connect(m_guest, &Session::changed, this, [this] {
        if (m_guest->phase() == GuestSession::Inside)
            return;
        // What has come of the answer is still played, and nothing more is asked
        setAgent(false, false, {});
        m_figure.show({});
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
            // Nobody listens to a microphone that broke off
            if (!m_sound->recording() && m_figure.doing() == AgentPose::Listening)
                foresee({});
            tellHere(QString(text.left(1).toUpper() + text.mid(1)));
        });
        connect(m_talk.get(), &PushToTalk::spoken, this, &AgentListener::ask);
        connect(m_talk.get(), &PushToTalk::silent, this, [this] {
            foresee({});
            tellHere(QStringLiteral("The microphone heard nothing"));
        });
        connect(m_talk.get(), &PushToTalk::tapped, this, [this](bool failed) {
            foresee({});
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
    // Decided by the host as well; for everybody else a pull goes through it
    m_figure.setMovable(mine);
    if (m_talk && (!on || !mine) && m_sound->recording())
        breakOff();
    if (isNew) {
        tellHere(QStringLiteral("This is %1's headset now. Hold %2, speak and let go to ask the agent. What you say "
                                "goes to %1's computer.").arg(m_guest->hostName(), m_button));
        sceneSays(m_language, false);
        sayShows();
    }
    emit changed();
}

void AgentListener::carry(const QVector3D& from, const QVector3D& way)
{
    m_carry = {{"agent", "move"}, {"from", AgentPoses::list(from)}, {"way", AgentPoses::list(way)}};
    if (!m_carried.isValid() || m_carried.elapsed() >= kCarriesMs)
        sayCarry();
}

void AgentListener::sayCarry()
{
    if (m_carry.isEmpty())
        return;
    m_guest->sayAgent(m_carry);
    m_carry.clear();
    m_carried.start();
}

void AgentListener::sceneSays(const QString& language, bool switched)
{
    m_language = language;
    if (m_mine)
        m_guest->sayAgent({{"agent", "scene"}, {"l", language}, {"s", switched}});
}

void AgentListener::sceneCame(const QString& version, const QString& why)
{
    m_version = version;
    m_whyNot = why;
    sayShows();
    count();
}

void AgentListener::sayShows()
{
    if (m_mine)
        m_guest->sayAgent({{"agent", "shows"}, {"why", m_whyNot}});
}

// Once it is the version the host asks about. When it never comes here, the host
// does not wait for ever.
void AgentListener::count()
{
    m_settles.stop();
    m_rate.stop();
    if (!m_countId || m_version != m_countOf)
        return;
    if (m_whyNot.isEmpty())
        m_settles.start();
    else
        sayDrawn(0, m_whyNot);
}

void AgentListener::sayDrawn(int rate, const QString& why)
{
    if (const int id = std::exchange(m_countId, 0))
        m_guest->sayAgent({{"agent", "drawn"}, {"id", id}, {"rate", rate}, {"why", why}});
}

void AgentListener::hear(const QVariantMap& message)
{
    const QString what = message.value("agent").toString();
    if (what == QLatin1String("count")) {
        if (!m_mine)
            return;
        m_countId = message.value("id").toInt();
        m_countOf = message.value("v").toString();
        count();
        return;
    }
    if (what == QLatin1String("is")) {
        setAgent(message.value("on").toBool(), message.value("mine").toBool(),
                 NoteTalk::words(message.value("why").toString(), 300));
        return;
    }
    if (what == QLatin1String("figure")) {
        const auto pose = AgentPose::fromMap(message);
        // From here on the host knows of it
        if (pose.doing >= AgentPose::Thinking) {
            m_foreseen.stop();
            m_figure.foresee({});
        }
        m_figure.show(pose);
        return;
    }
    // Nothing is about an agent that never was
    if (!m_sound)
        return;
    if (what == QLatin1String("card")) {
        m_card = AgentWords::fromMap(message);
        m_closed.hear(m_card);
        m_away = false;
        m_stays.stop();
        show();
    } else if (what == QLatin1String("sound")) {
        if (message.value("at").toInt() == 0)
            m_pointsTo = AgentPoses::place(message.value("to"));
        if (!m_piece.take(message))
            return;
        m_figure.say(m_piece.whole, m_pointsTo);
        m_sound->play(m_piece.whole);
        m_piece.clear();
    } else if (what == QLatin1String("hush")) {
        m_piece.clear();
        m_figure.hush();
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
    if (m_sound->recording())
        foresee(AgentPose::Listening);
}

// Told to the host as well, whose character is everybody's
void AgentListener::foresee(std::optional<AgentPose::Doing> doing)
{
    m_foreseen.stop();
    m_figure.foresee(doing);
    if (doing == AgentPose::Thinking)
        // The recording tells it
        m_foreseen.start();
    else
        m_guest->sayAgent({{"agent", "speaks"}, {"on", doing.has_value()}});
}

void AgentListener::letGo()
{
    if (m_mine && m_on)
        m_talk->letGo();
}

void AgentListener::breakOff()
{
    if (!m_talk)
        return;
    m_talk->breakOff();
    foresee({});
}

void AgentListener::ask(const QByteArray& wav)
{
    // What it is on at the end of the question, else at its beginning
    const QJsonValue now = m_pointsAt ? m_pointsAt() : QJsonValue();
    const QJsonValue on = now.isNull() ? m_pointedAt : now;
    // The answer that goes on is not wanted any more, and the host says so to
    // everybody once it has this
    m_piece.clear();
    m_figure.hush();
    m_sound->hush();
    foresee(AgentPose::Thinking);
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

void AgentListener::closeWords()
{
    m_closed.close();
    // What was said here goes with it
    tellHere({});
}

void AgentListener::show()
{
    AgentWords card = m_away || m_closed.isClosed() ? AgentWords() : m_card;
    if (!m_notice.isEmpty())
        card.notice = m_notice;
    m_figure.setWords(card);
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
    m_closed = {};
    m_notice.clear();
    m_noticeStays.stop();
    m_piece.clear();
    m_stays.stop();
    m_figure.hush();
    if (m_sound)
        m_sound->hush();
    m_figure.setWords({});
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
    // Plain data, and in the engine of the stage
    const QVariant part = laser->property("part");
    const QString name = (part.metaType() == QMetaType::fromType<QJSValue>() ? part.value<QJSValue>().toVariant() : part)
                             .toMap().value("name").toString();
    // It meets something, whatever it is
    return ClayScene::withPlace(!name.trimmed().isEmpty() ? ClayScene::partTold(name) : thing ? ClayScene::pointedAt(thing) : QJsonValue(QJsonObject()),
                                laser->property("position").value<QVector3D>(),
                                laser->property("normal").value<QVector3D>());
}
