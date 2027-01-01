// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "sessioncode.h"
#include "cpace.h"
#include "livesource.h"

#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace {
constexpr int kRounds = 200000;
constexpr int kKeyBytes = 32;

QString digits(int count)
{
    QString out;
    for (int i = 0; i < count; ++i)
        out += QChar(u'0' + QRandomGenerator::system()->bounded(10));
    return out;
}
} // namespace

QString SessionCode::make() { return digits(kDigits); }
QString SessionCode::makeFind() { return digits(kFindDigits); }

SessionCode::Typed SessionCode::read(const QString& text)
{
    QString digits;
    for (const QChar c : text) {
        if (c >= u'0' && c <= u'9')
            digits += c;
        else if (!c.isSpace() && c != u'-')
            return {};
    }
    if (digits.size() == kFindDigits + kDigits)
        return {digits.mid(kFindDigits), 0, digits.left(kFindDigits)};
    const int more = digits.size() - kDigits;
    if (more < 0 || more > 3)
        return {};
    const int number = digits.mid(kDigits).toInt();
    if (more > 0 && (number < 1 || number > 254))
        return {};
    return {digits.left(kDigits), number, {}};
}

QString SessionCode::spoken(const QString& code)
{
    QStringList groups;
    for (int i = 0; i < code.size(); i += 3)
        groups << code.mid(i, 3);
    return groups.join(u' ');
}

QString SessionCode::makeTag()
{
    quint32 random[4];
    QRandomGenerator::system()->fillRange(random);
    return QString::fromLatin1(
        QByteArray(reinterpret_cast<const char*>(random), sizeof random).toHex());
}

bool SessionCode::isTag(const QString& text)
{
    static const QRegularExpression tag(QStringLiteral("^[0-9a-f]{32}$"));
    return tag.match(text).hasMatch();
}

QByteArray SessionCode::key(const QString& code, const QString& tag)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, code.toLatin1(),
                                              tag.toLatin1(), kRounds, kKeyBytes);
}

QString SessionCode::door(const QByteArray& key)
{
    return QString::fromLatin1(LiveSource::proof(key, {"door"}));
}

QByteArray SessionCode::word(const QByteArray& key, const QString& fingerprints)
{
    if (key.isEmpty() || fingerprints.isEmpty())
        return {};
    return LiveSource::proof(key, {"word", fingerprints.toLatin1()});
}

QString SessionCode::meetingName(const QString& find)
{
    return QStringLiteral("clayground-session-") + find;
}

SessionCode::Agreement::Agreement(Side side, const QString& code, const QString& fingerprints)
    : m_side(side)
    , m_run(fingerprints.toLatin1())
    , m_scalar(CPace::scalar())
    , m_own(CPace::multiply(m_scalar, CPace::generator(code.toLatin1(), "org.clayground.session", m_run)))
{
}

QByteArray SessionCode::Agreement::key(const QByteArray& others) const
{
    const QByteArray other = QByteArray::fromHex(others);
    const QByteArray shared = CPace::multiply(m_scalar, other);
    // Without fingerprints it would hold on any connection
    if (shared.isEmpty() || m_run.isEmpty())
        return {};
    return m_side == Guest ? CPace::key(m_run, shared, m_own, "guest", other, "host")
                           : CPace::key(m_run, shared, other, "guest", m_own, "host");
}

QByteArray SessionCode::hostProof(const QByteArray& word)
{
    return LiveSource::proof(word, {"host"});
}

QString SessionCode::token(const QString& secret, const QString& guest)
{
    return QString::fromLatin1(LiveSource::proof(secret.toLatin1(), {"guest", guest.toLatin1()}));
}

QString SessionCode::tokenProof(const QString& token, const QByteArray& word)
{
    return QString::fromLatin1(LiveSource::proof(token.toLatin1(), {"again", word}));
}
