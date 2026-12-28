// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentsettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace {
// A wrong key is said, not skipped: a voice that is never used would be the
// only sign of it
QString unknownKey(const QJsonObject& object, const QStringList& known, const QString& where)
{
    const auto keys = object.keys();
    for (const QString& key : keys)
        if (!known.contains(key))
            return QStringLiteral("does not know \"%1\"%2; there is %3")
                .arg(key, where, known.join(QStringLiteral(", ")));
    return {};
}

// What somebody says and the token go there without encryption, so it has to be
// this computer
QString wrongAddress(const QUrl& url, const QString& scheme, const QString& of)
{
    if (!url.isValid() || url.scheme() != scheme || url.host().isEmpty())
        return QStringLiteral("needs \"address\" in \"%1\", such as %2://127.0.0.1:8765").arg(of, scheme);
    if (url.host() != QLatin1String("localhost") && !QHostAddress(url.host()).isLoopback())
        return QStringLiteral("has %1 as the address in \"%2\"; only a service on this computer "
                              "can be used, 127.0.0.1").arg(url.host(), of);
    return {};
}
} // namespace

bool AgentSettings::possible()
{
#ifdef CLAY_AGENT_WEBSOCKETS
    return true;
#else
    return false;
#endif
}

AgentSettings AgentSettings::read(const QString& path, QString* error)
{
    const auto refuse = [&](const QString& why) {
        if (error)
            *error = QStringLiteral("--agent: %1 %2").arg(path, why);
        return AgentSettings();
    };
    if (!possible()) {
        if (error)
            *error = QStringLiteral("--agent: this build cannot do it, because its Qt has no Qt WebSockets. "
                                    "Install that module and configure again");
        return {};
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return refuse(QStringLiteral("cannot be read: %1").arg(file.errorString()));
    QJsonParseError broken;
    const auto document = QJsonDocument::fromJson(file.readAll(), &broken);
    if (!document.isObject())
        return refuse(QStringLiteral("is no JSON object: %1").arg(broken.errorString()));

    const QJsonObject all = document.object();
    const QJsonObject agent = all["agent"].toObject();
    const QJsonObject speech = all["speech"].toObject();
    const QJsonObject character = all["character"].toObject();
    for (const QString& why : {
             unknownKey(all, {"agent", "speech", "character"}, {}),
             unknownKey(agent, {"address", "tokenFile"}, QStringLiteral(" in \"agent\"")),
             unknownKey(speech, {"address", "voices", "hearModel", "sayModel"}, QStringLiteral(" in \"speech\"")),
             unknownKey(character, {"size", "ahead", "side"}, QStringLiteral(" in \"character\"")),
             wrongAddress(QUrl(agent["address"].toString()), QStringLiteral("ws"), QStringLiteral("agent")),
             wrongAddress(QUrl(speech["address"].toString()), QStringLiteral("http"), QStringLiteral("speech"))})
        if (!why.isEmpty())
            return refuse(why);

    AgentSettings out;
    out.file = QFileInfo(path).absoluteFilePath();
    out.agent = QUrl(agent["address"].toString());
    out.speech = QUrl(speech["address"].toString());
    out.tokenFile = agent["tokenFile"].toString();
    if (out.tokenFile.startsWith(QLatin1String("~/")))
        out.tokenFile = QDir::home().filePath(out.tokenFile.mid(2));
    else if (!out.tokenFile.isEmpty())
        out.tokenFile = QFileInfo(path).absoluteDir().filePath(out.tokenFile);
    out.hearModel = speech["hearModel"].toString(out.hearModel);
    out.sayModel = speech["sayModel"].toString(out.sayModel);
    for (const auto& [key, to] : {std::pair{"size", &out.characterSize}, {"ahead", &out.characterAhead},
                                  {"side", &out.characterSide}}) {
        const QJsonValue value = character[QLatin1String(key)];
        if (value.isUndefined())
            continue;
        if (!value.isDouble() || (to == &out.characterSize && value.toDouble() <= 0))
            return refuse(QStringLiteral("needs a number for \"%1\" in \"character\", such as 125")
                              .arg(QLatin1String(key)));
        *to = value.toDouble();
    }
    const QJsonObject voices = speech["voices"].toObject();
    for (auto it = voices.begin(); it != voices.end(); ++it)
        if (!it.value().toString().isEmpty())
            out.voices[it.key().toLower()] = it.value().toString();
    if (out.voices.isEmpty())
        return refuse(QStringLiteral("needs \"voices\" in \"speech\", one for each language, such as "
                                     "{ \"de\": \"anna\", \"en\": \"ben\" }"));
    return out;
}

QString AgentSettings::readVoicesAgain()
{
    QString error;
    const AgentSettings now = read(file, &error);
    if (now.isValid())
        voices = now.voices;
    return error;
}
