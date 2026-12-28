// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "speechservice.h"

#include <QHttpMultiPart>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkProxy>
#include <QNetworkReply>

namespace {
// What the service itself says about a request it refused
QString reasonIn(const QByteArray& body)
{
    const QJsonObject answer = QJsonDocument::fromJson(body).object();
    for (const QJsonValue& value : {answer["error"].toObject().value("message"), answer["error"], answer["detail"]})
        if (value.isString())
            return value.toString().simplified().left(200);
    return {};
}
} // namespace

SpeechService::SpeechService(const AgentSettings& settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    // It is on this computer, whatever the system's settings say
    m_network.setProxy(QNetworkProxy::NoProxy);
    m_look.setProxy(QNetworkProxy::NoProxy);
    m_again.setSingleShot(true);
    m_again.setInterval(settings.againMs);
    connect(&m_again, &QTimer::timeout, this, &SpeechService::look);
    connect(&m_look, &QTcpSocket::connected, this, [this] {
        m_look.abort();
        setThere(true);
    });
    connect(&m_look, &QTcpSocket::errorOccurred, this, [this] { setThere(false); });
}

void SpeechService::open()
{
    look();
}

// Only that something listens there: no call that every such service has costs
// nothing
void SpeechService::look()
{
    m_look.abort();
    m_look.connectToHost(m_settings.speech.host(), quint16(m_settings.speech.port(80)));
}

void SpeechService::setThere(bool there)
{
    if (!there)
        m_again.start();
    if (m_there == there)
        return;
    m_there = there;
    emit changed();
}

QNetworkRequest SpeechService::request(const QString& call) const
{
    QUrl url = m_settings.speech;
    QString path = url.path();
    while (path.endsWith(u'/'))
        path.chop(1);
    url.setPath(path + call);
    QNetworkRequest out(url);
    out.setTransferTimeout(kPatienceMs);
    // Not to another address than the one in the settings
    out.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    return out;
}

void SpeechService::await(QNetworkReply* reply, std::function<void(const QByteArray&, const QString&)> then)
{
    connect(reply, &QNetworkReply::finished, this, [this, reply, then, turn = m_turn] {
        reply->deleteLater();
        if (turn != m_turn)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (status == 200 && reply->error() == QNetworkReply::NoError) {
            setThere(true);
            then(body, {});
            return;
        }
        if (reply->error() == QNetworkReply::ConnectionRefusedError)
            setThere(false);
        QString why = status ? reasonIn(body) : reply->errorString();
        if (status)
            why = why.isEmpty() ? QStringLiteral("status %1").arg(status)
                                : QStringLiteral("status %1, %2").arg(status).arg(why);
        then({}, why);
    });
}

void SpeechService::drop()
{
    ++m_turn;
    const auto replies = m_network.findChildren<QNetworkReply*>();
    for (auto* reply : replies)
        reply->abort();
}

void SpeechService::hear(const QByteArray& wav, const QString& language, std::function<void(const Heard&)> then)
{
    auto* form = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    const auto field = [form](const char* name, const QByteArray& value) {
        QHttpPart part;
        part.setHeader(QNetworkRequest::ContentDispositionHeader,
                       QStringLiteral("form-data; name=\"%1\"").arg(QLatin1String(name)));
        part.setBody(value);
        form->append(part);
    };
    QHttpPart file;
    file.setHeader(QNetworkRequest::ContentTypeHeader, "audio/wav");
    file.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"file\"; filename=\"question.wav\"");
    file.setBody(wav);
    form->append(file);
    field("model", m_settings.hearModel.toUtf8());
    // The one form that says the language, too
    field("response_format", "verbose_json");
    if (!language.isEmpty())
        field("language", language.toUtf8());
    auto* reply = m_network.post(request(QStringLiteral("/v1/audio/transcriptions")), form);
    form->setParent(reply);
    await(reply, [then](const QByteArray& body, const QString& error) {
        const QJsonObject answer = QJsonDocument::fromJson(body).object();
        Heard heard;
        heard.error = error;
        if (error.isEmpty() && !answer["text"].isString())
            heard.error = QStringLiteral("no text in its answer");
        // Through UTF-8, so that no half character is left in it
        heard.text = QString::fromUtf8(answer["text"].toString().toUtf8()).simplified();
        heard.language = languageCode(answer["language"].toString());
        then(heard);
    });
}

void SpeechService::say(const QString& text, const QString& voice,
                        std::function<void(const QByteArray&, const QString&)> then)
{
    auto asked = request(QStringLiteral("/v1/audio/speech"));
    asked.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonObject body{{"model", m_settings.sayModel}, {"voice", voice}, {"input", text},
                           {"response_format", "wav"}};
    await(m_network.post(asked, QJsonDocument(body).toJson(QJsonDocument::Compact)),
          [then](const QByteArray& sound, const QString& error) {
              then(sound, error.isEmpty() && sound.isEmpty() ? QStringLiteral("an empty sound") : error);
          });
}

QString SpeechService::languageCode(const QString& name)
{
    const QString plain = name.trimmed().toLower();
    if (plain.isEmpty())
        return {};
    // Some say "german"
    for (int i = QLocale::C + 1; i <= QLocale::LastLanguage; ++i) {
        const auto language = QLocale::Language(i);
        if (QLocale::languageToString(language).toLower() == plain)
            return QLocale::languageToCode(language);
    }
    const auto language = QLocale::codeToLanguage(plain.section(u'-', 0, 0).section(u'_', 0, 0));
    return language == QLocale::AnyLanguage ? QString() : QLocale::languageToCode(language);
}
