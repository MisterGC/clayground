// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "sessioncode.h"
#include "livesource.h"

#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace {
constexpr int kRounds = 200000;
constexpr int kKeyBytes = 32;
} // namespace

QString SessionCode::make()
{
    QString code;
    for (int i = 0; i < kDigits; ++i)
        code += QChar(u'0' + QRandomGenerator::system()->bounded(10));
    return code;
}

SessionCode::Typed SessionCode::read(const QString& text)
{
    QString digits;
    for (const QChar c : text) {
        if (c >= u'0' && c <= u'9')
            digits += c;
        else if (!c.isSpace() && c != u'-')
            return {};
    }
    const int more = digits.size() - kDigits;
    if (more < 0 || more > 3)
        return {};
    const int number = digits.mid(kDigits).toInt();
    if (more > 0 && (number < 1 || number > 254))
        return {};
    return {digits.left(kDigits), number};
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

QString SessionCode::token(const QString& secret, const QString& guest)
{
    return QString::fromLatin1(LiveSource::proof(secret.toLatin1(), {"guest", guest.toLatin1()}));
}

QString SessionCode::tokenProof(const QString& token, const QByteArray& word)
{
    return QString::fromLatin1(LiveSource::proof(token.toLatin1(), {"again", word}));
}
