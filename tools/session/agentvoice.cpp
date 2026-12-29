// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentvoice.h"

#include <QtEndian>
#include <algorithm>
#include <climits>
#include <cmath>

namespace {
constexpr qsizetype kHeader = 44;
// Of a second, from 8 bit at 4 kHz to eight channels of 16 bit at 192 kHz. What
// says anything else is no speech.
constexpr quint32 kFewestBytes = 4000;
constexpr quint32 kMostBytes = 192000 * 16;
// Quieter than this part of the loudest moment the mouth is shut
constexpr double kShut = 0.06;
} // namespace

AgentVoice::AgentVoice(QObject* parent)
    : QObject(parent)
{
    m_end.setSingleShot(true);
    m_end.setTimerType(Qt::PreciseTimer);
    connect(&m_end, &QTimer::timeout, this, &AgentVoice::next);
    m_pointsOn.setSingleShot(true);
    m_pointsOn.setInterval(kPointsOnMs);
    connect(&m_pointsOn, &QTimer::timeout, this, [this] {
        m_pointsTo.reset();
        emit changed();
    });
}

int AgentVoice::lengthMs(const QByteArray& wav)
{
    if (wav.size() <= kHeader || !wav.startsWith("RIFF"))
        return 0;
    const auto perSecond = qFromLittleEndian<quint32>(wav.constData() + 28);
    if (perSecond < kFewestBytes || perSecond > kMostBytes)
        return 0;
    return int(qMin<qint64>(1000 * qint64(wav.size() - kHeader) / perSecond, INT_MAX));
}

QList<AgentVoice::Mouth> AgentVoice::mouthsOf(const QByteArray& wav)
{
    const int ms = lengthMs(wav);
    const int bytes = wav.size() > kHeader ? qFromLittleEndian<quint16>(wav.constData() + 32) : 0;
    const int bits = wav.size() > kHeader ? qFromLittleEndian<quint16>(wav.constData() + 34) : 0;
    const qsizetype count = ms / kStepMs;
    // Of another kind it opens and shuts without knowing when
    if (count < 1 || bits != 16 || bytes < 2)
        return {};
    const qsizetype frames = (wav.size() - kHeader) / bytes;
    struct Part { double loud = 0, hiss = 0; };
    QList<Part> parts;
    double loudest = 0;
    for (qsizetype i = 0; i < count; ++i) {
        const qsizetype from = frames * i / count, to = frames * (i + 1) / count;
        double sum = 0;
        int turns = 0, before = 0;
        for (qsizetype f = from; f < to; ++f) {
            const int value = qFromLittleEndian<qint16>(wav.constData() + kHeader + f * bytes);
            sum += double(value) * value;
            turns += (value < 0) != (before < 0);
            before = value;
        }
        const double n = std::max<double>(1, double(to - from));
        // How often it goes through 0 tells an "s" from an "o"
        const Part part{std::sqrt(sum / n), turns * 1000.0 / kStepMs / 2};
        loudest = std::max(loudest, part.loud);
        parts << part;
    }
    QList<Mouth> out;
    for (const Part& part : std::as_const(parts)) {
        const double loud = loudest > 0 ? part.loud / loudest : 0;
        Mouth mouth;
        if (loud > kShut) {
            // Quiet speech is seen as well
            mouth.open = std::pow(loud, 0.6);
            const double bright = std::clamp((part.hiss - 300) / 1500, 0.0, 1.0);
            mouth.wide = bright * 0.8;
            mouth.round = (1 - bright) * 0.5;
            // Between the teeth
            if (part.hiss > 2500)
                mouth.open *= 0.3;
        }
        out << mouth;
    }
    return out;
}

void AgentVoice::say(const QByteArray& wav, const std::optional<QVector3D>& pointsTo)
{
    m_waiting << Sentence{lengthMs(wav), mouthsOf(wav), pointsTo};
    if (!m_speaks)
        next();
}

void AgentVoice::next()
{
    if (m_waiting.isEmpty()) {
        m_speaks = false;
        m_now = {};
        if (m_pointsTo)
            m_pointsOn.start();
        emit changed();
        return;
    }
    m_now = m_waiting.dequeue();
    m_speaks = true;
    m_pointsOn.stop();
    if (m_now.pointsTo && m_pointsTo != m_now.pointsTo) {
        m_pointsTo = m_now.pointsTo;
        m_pointsSince.start();
    }
    m_since.start();
    m_end.start(m_now.ms);
    emit changed();
}

void AgentVoice::hush()
{
    m_waiting.clear();
    m_end.stop();
    m_pointsOn.stop();
    if (!m_speaks && !m_pointsTo)
        return;
    m_speaks = false;
    m_now = {};
    m_pointsTo.reset();
    emit changed();
}

int AgentVoice::pointsAgainIn() const
{
    if (!m_speaks)
        return -1;
    int ms = qMax(0, m_now.ms - int(m_since.elapsed()));
    for (const Sentence& sentence : m_waiting) {
        if (sentence.pointsTo && sentence.pointsTo != m_pointsTo)
            return ms;
        ms += sentence.ms;
    }
    return -1;
}

AgentVoice::Mouth AgentVoice::mouth() const
{
    if (!m_speaks)
        return {};
    const double at = double(m_since.elapsed()) / kStepMs;
    if (m_now.mouths.isEmpty())
        return {0.4 + 0.4 * std::sin(at * 0.7), 0.2, 0.2};
    // From one to the next, or it would tremble
    const auto one = [this](qsizetype i) {
        return i >= 0 && i < m_now.mouths.size() ? m_now.mouths[i] : Mouth();
    };
    const auto i = qsizetype(at);
    const double part = at - double(i);
    const Mouth a = one(i), b = one(i + 1);
    return {a.open + (b.open - a.open) * part, a.wide + (b.wide - a.wide) * part,
            a.round + (b.round - a.round) * part};
}
