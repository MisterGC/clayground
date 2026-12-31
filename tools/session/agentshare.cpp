// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentshare.h"

#include <clayanchor.h>

#include <QDebug>
#include <QJsonObject>
#include <algorithm>
#include <utility>

namespace {
constexpr int kMostQuestion = 1000;
constexpr int kMostAnswer = 3000;
constexpr int kMostLine = 300;
constexpr int kMostLanguage = 40;
// No screen draws more
constexpr int kMostRate = 1000;
// An answer grows with every few letters, and nobody reads that fast
constexpr int kSoonMs = 100;

// Text that is asked about goes to the agent, so only what a scene could say
QJsonValue thingIn(const QVariant& from)
{
    if (from.typeId() != QMetaType::QVariantMap)
        return {};
    const QVariantMap map = from.toMap();
    QJsonObject out;
    for (const char* part : {"name", "kind", "source"}) {
        const QString text = NoteTalk::words(map.value(QLatin1String(part)).toString(), NoteTalk::kMostName);
        if (!text.isEmpty())
            out.insert(QLatin1String(part), text);
    }
    if (const auto at = AgentPoses::place(map.value("at")))
        return ClayScene::withPlace(out, *at, AgentPoses::place(map.value("normal")).value_or(QVector3D()).normalized());
    return out;
}
} // namespace

bool AgentWords::operator==(const AgentWords& other) const
{
    return doing == other.doing && question == other.question && answer == other.answer
        && notice == other.notice && over == other.over;
}

QVariantMap AgentWords::toMap() const
{
    // Of a long answer the end, which is what is written now
    return {{"doing", doing}, {"question", question.left(kMostQuestion)}, {"answer", answer.right(kMostAnswer)},
            {"notice", notice.left(kMostLine)}, {"over", over}};
}

AgentWords AgentWords::fromMap(const QVariantMap& map)
{
    const auto text = [&map](const char* name, int most) {
        return NoteTalk::words(map.value(QLatin1String(name)).toString(), most);
    };
    return {text("doing", kMostLine), text("question", kMostQuestion), text("answer", kMostAnswer),
            text("notice", kMostLine), map.value("over").toBool()};
}

void ClosedWords::hear(const AgentWords& now)
{
    const bool asked = (!m_last.question.isEmpty() && now.question != m_last.question)
        || (m_last.over && !now.over && now.answer.isEmpty());
    const bool answered = m_last.answer.isEmpty() && !now.answer.isEmpty();
    const bool told = !now.notice.isEmpty() && now.notice != m_last.notice;
    if (asked || answered || told)
        m_closed = false;
    m_last = now;
}

// ---------------------------------------------------------------------------

QList<QVariantMap> AgentPieces::cut(const QString& what, int id, const QByteArray& body)
{
    QList<QVariantMap> out;
    for (qsizetype at = 0; at < body.size(); at += kPiece)
        out << QVariantMap{{"agent", what}, {"id", id}, {"z", body.size()}, {"at", at},
                           {"d", QString::fromLatin1(body.mid(at, kPiece).toBase64())}};
    return out;
}

void AgentPieces::Joiner::clear()
{
    whole.clear();
    m_size = -1;
}

bool AgentPieces::Joiner::take(const QVariantMap& piece)
{
    const int id = piece.value("id").toInt();
    const qsizetype at = piece.value("at").toLongLong();
    if (at == 0) {
        clear();
        m_id = id;
        m_size = piece.value("z").toLongLong();
    }
    const QByteArray part = QByteArray::fromBase64(piece.value("d").toString().toLatin1());
    // In order, as the channel is
    if (m_size <= 0 || m_size > m_most || id != m_id || at != whole.size() || part.isEmpty()
        || part.size() > m_size - whole.size()) {
        clear();
        return false;
    }
    whole += part;
    return whole.size() == m_size;
}

// ---------------------------------------------------------------------------

AgentShare::AgentShare(QObject* parent)
    : QObject(parent)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(kSoonMs);
    connect(&m_soon, &QTimer::timeout, this, &AgentShare::sendCard);
}

void AgentShare::sendCard()
{
    m_soon.stop();
    QVariantMap message = m_card.toMap();
    message.insert("agent", "card");
    toAll(message);
}

void AgentShare::setAgent(bool on, const QString& why)
{
    if (m_on == on && m_why == why)
        return;
    m_on = on;
    m_why = why;
    m_was = m_was || on;
    for (const Guest& guest : std::as_const(m_guests))
        tell(guest);
}

void AgentShare::show(const AgentWords& card)
{
    if (m_card == card)
        return;
    // An answer grows and can wait. That a question or a notice went and the same
    // came again has to be heard: it opens a text that was closed (#811).
    const bool other = m_card.question != card.question || m_card.notice != card.notice;
    m_card = card;
    if (other)
        sendCard();
    else if (!m_soon.isActive())
        m_soon.start();
}

void AgentShare::showFigure(const AgentPose& pose)
{
    if (m_pose == pose)
        return;
    m_pose = pose;
    m_was = m_was || pose.shown;
    QVariantMap message = pose.toMap();
    message.insert("agent", "figure");
    toAll(message);
}

void AgentShare::play(const QByteArray& sound, const std::optional<QVector3D>& pointsTo)
{
    if (sound.size() > AgentPieces::kMostSound) {
        qWarning() << "Session: a sentence of" << sound.size() << "bytes is too long to be sent";
        return;
    }
    auto pieces = AgentPieces::cut(QStringLiteral("sound"), ++m_sounds, sound);
    if (!pieces.isEmpty() && pointsTo)
        pieces.first().insert("to", AgentPoses::list(*pointsTo));
    for (const QVariantMap& piece : std::as_const(pieces))
        toAll(piece);
}

void AgentShare::hush()
{
    toAll({{"agent", "hush"}});
}

void AgentShare::count(const QString& version)
{
    const QString node = mine();
    m_isCounting = !node.isEmpty();
    if (m_isCounting)
        emit say(node, {{"agent", "count"}, {"id", ++m_counts}, {"v", version}});
}

QString AgentShare::mine() const
{
    if (!m_mine.isEmpty())
        for (const Guest& guest : m_guests)
            if (guest.canAsk && guest.who == m_mine)
                return guest.node;
    return {};
}

QList<AgentShare::Headset> AgentShare::headsets() const
{
    QList<Headset> out;
    const QString own = mine();
    for (const Guest& guest : m_guests) {
        if (!guest.canAsk)
            continue;
        const auto before = std::count_if(out.cbegin(), out.cend(), [&](const Headset& one) {
            return one.name == guest.name || one.name.startsWith(guest.name + QStringLiteral(" ("));
        });
        out << Headset{guest.node, before ? QStringLiteral("%1 (%2)").arg(guest.name).arg(before + 1) : guest.name,
                       guest.node == own};
    }
    return out;
}

void AgentShare::setMine(const QString& node)
{
    const Guest* guest = find(node);
    const QString who = guest && guest->canAsk ? guest->who : QString();
    if (who == m_mine)
        return;
    m_mine = who;
    m_whyNotShown.clear();
    m_voice.clear();
    setAsks(Nothing);
    endCarry();
    qInfo().noquote() << "Session:" << (who.isEmpty() ? QStringLiteral("no headset is the host's")
                                                      : guest->name + QStringLiteral(" is the host's headset"));
    for (const Guest& one : std::as_const(m_guests))
        tell(one);
    emit headsetsChanged();
}

AgentShare::Guest* AgentShare::find(const QString& node)
{
    const auto it = std::find_if(m_guests.begin(), m_guests.end(), [&](const Guest& one) { return one.node == node; });
    return it == m_guests.end() ? nullptr : &*it;
}

void AgentShare::come(const QString& node, const QString& name, const QString& who, bool canAsk)
{
    if (find(node))
        return;
    Guest guest;
    guest.node = node;
    guest.name = name;
    guest.who = who.isEmpty() ? node : who;
    guest.canAsk = canAsk;
    m_guests << guest;
    emit headsetsChanged();
}

void AgentShare::away(const QString& node)
{
    if (mine() == node)
        endCarry();
}

void AgentShare::go(const QString& node)
{
    if (mine() == node) {
        m_whyNotShown.clear();
        m_voice.clear();
        setAsks(Nothing);
        endCarry();
    }
    if (m_guests.removeIf([&](const Guest& one) { return one.node == node; }))
        emit headsetsChanged();
}

void AgentShare::close()
{
    m_guests.clear();
    m_mine.clear();
    m_whyNotShown.clear();
    m_voice.clear();
    setAsks(Nothing);
    endCarry();
    m_soon.stop();
    emit headsetsChanged();
}

void AgentShare::setAsks(Asks asks)
{
    if (m_asks == asks)
        return;
    m_asks = asks;
    emit asksChanged();
}

void AgentShare::endCarry()
{
    if (std::exchange(m_carries, false))
        emit putDown();
}

void AgentShare::tell(const Guest& guest)
{
    if (!m_was || !guest.listens)
        return;
    const bool own = guest.canAsk && guest.who == m_mine;
    // Why it cannot be asked is for whoever asks
    emit say(guest.node, {{"agent", "is"}, {"on", m_on}, {"mine", own}, {"why", own ? m_why : QString()}});
}

void AgentShare::toAll(const QVariantMap& message)
{
    if (!m_was)
        return;
    const auto guests = m_guests;
    for (const Guest& guest : guests)
        if (guest.listens)
            emit say(guest.node, message);
}

void AgentShare::hear(const QString& node, const QVariantMap& message)
{
    Guest* guest = find(node);
    if (!guest)
        return;
    const QString what = message.value("agent").toString();
    if (what == QLatin1String("who")) {
        if (!guest->budget.take())
            return;
        guest->listens = true;
        tell(*guest);
        if (m_was && !m_card.isEmpty()) {
            QVariantMap card = m_card.toMap();
            card.insert("agent", "card");
            emit say(node, card);
        }
        if (m_was && m_pose.shown) {
            QVariantMap figure = m_pose.toMap();
            figure.insert("agent", "figure");
            emit say(node, figure);
        }
        return;
    }
    if (what == QLatin1String("speaks")) {
        if (node == mine())
            setAsks(message.value("on").toBool() ? Speaks : Nothing);
        return;
    }
    if (what == QLatin1String("scene")) {
        if (node == mine())
            emit sceneSaid(NoteTalk::words(message.value("l").toString(), kMostLanguage), message.value("s").toBool());
        return;
    }
    if (what == QLatin1String("move")) {
        if (node != mine())
            return;
        const auto from = AgentPoses::place(message.value("from")), way = AgentPoses::place(message.value("way"));
        if (from && way && !way->normalized().isNull()) {
            m_carries = true;
            emit carried(*from, way->normalized());
        } else {
            endCarry();
        }
        return;
    }
    if (what == QLatin1String("shows")) {
        if (node == mine())
            m_whyNotShown = NoteTalk::words(message.value("why").toString(), kMostLine);
        return;
    }
    if (what == QLatin1String("drawn")) {
        if (node != mine() || !m_isCounting || message.value("id").toInt() != m_counts)
            return;
        m_isCounting = false;
        emit drawn(qBound(0, message.value("rate").toInt(), kMostRate),
                   NoteTalk::words(message.value("why").toString(), kMostLine));
        return;
    }
    if (what != QLatin1String("voice") && what != QLatin1String("tap"))
        return;
    // Decided here and not there: whoever joined may run another program
    if (node != mine()) {
        if (m_was && message.value("at").toInt() == 0 && guest->budget.take())
            emit say(node, {{"agent", "no"}});
        return;
    }
    if (what == QLatin1String("tap")) {
        setAsks(Nothing);
        emit tapped();
        return;
    }
    if (message.value("at").toInt() == 0) {
        m_pointsAt = thingIn(message.value("on"));
        setAsks(Sent);
    }
    if (!m_voice.take(message)) {
        // What does not fit together will never be a question
        if (m_voice.whole.isEmpty())
            setAsks(Nothing);
        return;
    }
    const QByteArray wav = m_voice.whole;
    m_voice.clear();
    if (wav.startsWith("RIFF") && wav.mid(8, 4) == "WAVE")
        emit asked(wav, m_pointsAt);
    setAsks(Nothing);
}
