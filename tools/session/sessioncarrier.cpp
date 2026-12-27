// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "sessioncarrier.h"
#include "sandboxshare.h"

#include <utility>

namespace {
constexpr int kAtOnce = 6;          // questions on their way
constexpr int kSilenceMs = 20000;   // the host holds one back for 10 s
} // namespace

SessionCarrier::SessionCarrier(QObject* parent)
    : Carrier(parent)
{
    m_silence.setInterval(1000);
    connect(&m_silence, &QTimer::timeout, this, &SessionCarrier::lookForSilence);
}

void SessionCarrier::ask(quint64 id, const Question& question)
{
    Open open;
    open.question = question;
    m_open.insert(id, open);
    send();
}

void SessionCarrier::drop()
{
    m_open.clear();
    m_silence.stop();
}

void SessionCarrier::send()
{
    int out = 0;
    for (auto it = m_open.begin(); it != m_open.end() && out < kAtOnce; ++it) {
        ++out;
        if (it->sent)
            continue;
        it->sent = true;
        it->quiet.start();
        emit say({{"q", double(it.key())}, {"g", QString::fromUtf8(it->question.target)},
                  {"n", QString::fromUtf8(it->question.nonce)},
                  {"p", QString::fromUtf8(it->question.proof)}});
    }
    if (!m_open.isEmpty() && !m_silence.isActive())
        m_silence.start();
}

void SessionCarrier::hear(const QVariantMap& message)
{
    const quint64 id = quint64(message.value("a").toDouble());
    const auto open = m_open.find(id);
    if (open == m_open.end() || !open->sent)
        return;
    open->quiet.restart();
    if (message.contains("c")) {
        open->answer.code = message.value("c").toInt();
        open->answer.proof = message.value("p").toString().toLatin1();
        open->size = message.value("z").toLongLong();
        if (open->size < 0 || open->size > SandboxShare::kMaxBytes) {
            finish(id, {0, {}, {}, QStringLiteral("an answer too large")});
            return;
        }
        if (open->answer.code != 200) {
            finish(id, open->answer);
            return;
        }
    }
    auto& body = open->answer.body;
    // In order, as the channel is; anything else is no answer
    const QByteArray piece = QByteArray::fromBase64(message.value("d").toString().toLatin1());
    if (open->size < 0 || message.value("at").toLongLong() != body.size()
        || body.size() + piece.size() > open->size) {
        finish(id, {0, {}, {}, QStringLiteral("pieces that do not fit together")});
        return;
    }
    body += piece;
    if (body.size() == open->size) {
        finish(id, open->answer);
        return;
    }
    if (body.size() - open->askedUpTo >= qsizetype(SandboxShare::kAhead) * SandboxShare::kPiece) {
        open->askedUpTo = body.size();
        emit say({{"q", double(id)}, {"at", double(body.size())}});
    }
}

void SessionCarrier::finish(quint64 id, const Answer& answer)
{
    const Answer kept = answer;         // it may live in what is removed now
    m_open.remove(id);
    if (m_open.isEmpty())
        m_silence.stop();
    emit answered(id, kept);
    send();
}

void SessionCarrier::lookForSilence()
{
    const auto ids = m_open.keys();
    for (const quint64 id : ids) {
        const auto open = m_open.constFind(id);
        if (open != m_open.cend() && open->sent && open->quiet.elapsed() > kSilenceMs)
            finish(id, {0, {}, {}, QStringLiteral("no answer")});
    }
}
