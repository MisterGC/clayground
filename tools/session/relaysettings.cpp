// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "relaysettings.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {
const QStringList kKeys{QStringLiteral("address"), QStringLiteral("username"), QStringLiteral("password")};

// What is wrong with it, or empty
QString wrongAddress(const QString& address)
{
    // By UDP is the only way Clayground.Network speaks to one. It would take the
    // others for it, and nobody would answer.
    static const QRegularExpression other(QStringLiteral("^turns:|[?&]transport=(?!udp$)"),
                                          QRegularExpression::CaseInsensitiveOption);
    if (other.match(address).hasMatch())
        // Not which one it has: somebody may have written the login into it
        return QStringLiteral("has an \"address\" by TLS or TCP, and a relay can only be reached by UDP. It looks "
                              "like turn:relay.example.org:3478");
    // A name, or an address as 192.0.2.1 or [2001:db8::1]
    static const QRegularExpression turn(
        QStringLiteral("^turn:([A-Za-z0-9._-]+|\\[[0-9A-Fa-f:.]+\\])(:(\\d{1,5}))?(\\?transport=udp)?$"));
    const auto match = turn.match(address);
    const QString port = match.captured(3);
    if (!match.hasMatch() || (!port.isEmpty() && (port.toInt() < 1 || port.toInt() > 65535)))
        return QStringLiteral("needs the \"address\" of a relay server, such as turn:relay.example.org:3478");
    return {};
}

bool isBelow(const QString& file, const QString& sandbox)
{
    // Not as they are written: either can be a link
    const QString folder = QFileInfo(QFileInfo(sandbox).absolutePath()).canonicalFilePath();
    return !folder.isEmpty()
        && QFileInfo(file).canonicalFilePath().startsWith(folder.endsWith(u'/') ? folder : folder + u'/');
}
} // namespace

RelaySettings RelaySettings::read(const QString& path, const QStringList& sandboxes, QString* error)
{
    const auto refuse = [&](const QString& why) {
        if (error)
            *error = QStringLiteral("--relay: %1 %2").arg(path, why);
        return RelaySettings();
    };
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return refuse(QStringLiteral("cannot be read: %1").arg(file.errorString()));
    for (const QString& sandbox : sandboxes)
        if (isBelow(path, sandbox))
            return refuse(QStringLiteral("is in the folder of the sandbox, which goes to whoever joins. Put it "
                                         "somewhere else, as it has a password in it"));
    QJsonParseError broken;
    const auto document = QJsonDocument::fromJson(file.readAll(), &broken);
    if (!document.isObject())
        return refuse(QStringLiteral("is no JSON object: %1").arg(broken.errorString()));

    const QJsonObject all = document.object();
    const auto keys = all.keys();
    for (const QString& key : keys)
        if (!kKeys.contains(key))
            return refuse(QStringLiteral("does not know \"%1\"; there is %2").arg(key, kKeys.join(QStringLiteral(", "))));
    RelaySettings out;
    out.file = QFileInfo(path).absoluteFilePath();
    out.address = all["address"].toString().trimmed();
    out.username = all["username"].toString();
    out.password = all["password"].toString();
    if (const QString why = wrongAddress(out.address); !why.isEmpty())
        return refuse(why);
    // A server without a login is anybody's relay, and none does without
    if (out.username.isEmpty() || out.password.isEmpty())
        return refuse(QStringLiteral("needs the \"username\" and the \"password\" of the relay server"));
    return out;
}
