// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentlink.h"
#include "agentreference.h"

#include <QFile>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkRequest>

#ifdef CLAY_AGENT_WEBSOCKETS
#include <QWebSocket>
#endif

AgentLink::AgentLink(const AgentSettings& settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    m_again.setSingleShot(true);
    m_again.setInterval(settings.againMs);
    connect(&m_again, &QTimer::timeout, this, &AgentLink::open);
    m_patience.setSingleShot(true);
    m_patience.setInterval(kPatienceMs);
    connect(&m_patience, &QTimer::timeout, this, [this] {
        lose(QStringLiteral("what answers there is no service for an agent"));
    });
}

void AgentLink::begin(const Instructions& instructions, const QString& folder)
{
    m_instructions = instructions;
    m_folder = folder;
    m_wanted = true;
    if (m_there)
        start();
}

void AgentLink::start()
{
    m_talks = true;
    m_told.clear();
    m_asked = false;
    m_toldLanguage = m_language;
    QString instructions = m_instructions.general;
    if (m_canSearch)
        instructions += m_instructions.web;
    if (m_canPicture)
        instructions += m_instructions.pictures;
    if (m_hearsOutcomes)
        instructions += m_instructions.outcomes;
    if (m_looksUp)
        instructions += m_instructions.reference;
    instructions += m_instructions.scene;
    if (!m_language.isEmpty())
        instructions += QStringLiteral("\nThey have chosen %1. Answer in %1, also when a question is in another language "
                                       "or has words of one, until a line in round brackets below a question says "
                                       "otherwise.\n").arg(m_language);
    QJsonObject message{{"type", "start"}, {"instructions", instructions},
                        {"folder", m_folder}, {"mayChangeFiles", m_may}};
    if (m_canSearch)
        message.insert("maySearchWeb", m_maySearch);
    if (m_canPicture)
        message.insert("mayTakePictures", m_mayPicture);
    send(message);
}

void AgentLink::setMayChangeFiles(bool may)
{
    if (m_may == may)
        return;
    m_may = may;
    // Without a conversation the next start says it
    if (m_there && m_talks)
        send({{"type", "permit"}, {"mayChangeFiles", may}});
}

void AgentLink::setLanguage(const QString& language)
{
    if (m_language == language)
        return;
    m_language = language;
    // Nothing was said yet, so nothing is lost. A scene says its language only
    // when it is there, which is after the conversation began.
    if (m_there && m_talks && !m_asked)
        start();
}

void AgentLink::setMaySearchWeb(bool may)
{
    if (m_maySearch == may || !m_canSearch)
        return;
    m_maySearch = may;
    if (m_there && m_talks)
        send({{"type", "permit"}, {"maySearchWeb", may}});
}

void AgentLink::setMayTakePictures(bool may)
{
    if (m_mayPicture == may || !m_canPicture)
        return;
    m_mayPicture = may;
    if (m_there && m_talks)
        send({{"type", "permit"}, {"mayTakePictures", may}});
}

QString AgentLink::ask(const QString& text, const QString& asker, const QJsonValue& pointsAt,
                       const QStringList& things, const QString& language, const QJsonValue& from)
{
    // The one before was closed, for instance for a login that is there now
    if (!m_talks)
        start();
    const QString id = QStringLiteral("q%1").arg(++m_count);
    m_open << id;
    // In the text: a service does not have to know that a scene has things
    QString said = text;
    m_asked = true;
    if (language != m_toldLanguage) {
        m_toldLanguage = language;
        said += language.isEmpty() ? QStringLiteral("\n\n(From now on answer in the language of the question.)")
                                   : QStringLiteral("\n\n(From now on answer in %1.)").arg(language);
    }
    if (things != m_told) {
        m_told = things;
        said += things.isEmpty()
            ? QStringLiteral("\n\n[Nothing in the scene has a name any more.]")
            : QStringLiteral("\n\n[What has a name in the scene: %1]").arg(things.join(QStringLiteral(", ")));
    }
    QJsonObject message{{"type", "ask"}, {"id", id}, {"text", said}, {"asker", asker}};
    if (pointsAt.isObject())
        message.insert("pointsAt", pointsAt);
    if (from.isArray())
        message.insert("from", from);
    send(message);
    return id;
}

void AgentLink::stop(const QString& id)
{
    if (!m_there || !m_open.contains(id))
        return;
    send({{"type", "stop"}, {"id", id}});
    // Whoever waits for something is told that it does not come
    const auto requests = m_requests.keys(id);
    for (const QString& request : requests)
        refuse(request, QStringLiteral("over"), QStringLiteral("The question was stopped."));
}

bool AgentLink::reply(const QString& request, const QJsonObject& answer)
{
    if (!m_requests.remove(request))
        return false;
    QJsonObject message = answer;
    message.insert("type", "reply");
    message.insert("request", request);
    send(message);
    return true;
}

void AgentLink::refuse(const QString& request, const QString& failed, const QString& why)
{
    reply(request, {{"failed", failed}, {"message", why}});
}

void AgentLink::lookUp(const QString& request, const QJsonValue& about)
{
    QJsonObject answer{{"what", "reference"}};
    if (about.isUndefined()) {
        answer.insert("text", AgentReference::overview());
    } else if (!about.isString()) {
        answer.insert("failed", "notUnderstood");
        answer.insert("message", "\"about\" is the name of a page.");
    } else if (const QString page = AgentReference::page(about.toString()); !page.isEmpty()) {
        answer.insert("about", about);
        answer.insert("text", page);
    } else {
        answer.insert("failed", "notFound");
        answer.insert("message", AgentReference::instead(about.toString()));
    }
    reply(request, answer);
}

void AgentLink::tellOutcome(const QString& id, const QJsonObject& outcome)
{
    if (!m_there || !m_talks || !m_hearsOutcomes)
        return;
    QJsonObject message = outcome;
    message.insert("type", "outcome");
    message.insert("id", id);
    send(message);
}

void AgentLink::hear(const QString& message)
{
    const QJsonObject said = QJsonDocument::fromJson(message.toUtf8()).object();
    const QString type = said["type"].toString();
    const QString id = said["id"].toString();
    // In the service's own words, else by the reason
    const auto why = [&said] {
        const QString words = said["message"].toString();
        return words.isEmpty() ? said["reason"].toString() : words;
    };

    if (!m_there) {
        if (type != QLatin1String("hello"))
            return;
        const int protocol = said["protocol"].toInt();
        if (protocol != kProtocol) {
            lose(QStringLiteral("it speaks version %1 of the messages, and this Dojo version %2")
                     .arg(protocol).arg(kProtocol));
            return;
        }
        m_patience.stop();
        m_there = true;
        m_why.clear();
        const QJsonObject agent = said["agent"].toObject();
        m_canSearch = agent["canSearchWeb"].toBool();
        // It may be another service than before
        m_maySearch = m_maySearch && m_canSearch;
        m_canPicture = agent["canTakePictures"].toBool();
        m_mayPicture = m_mayPicture && m_canPicture;
        m_hearsOutcomes = agent["hearsOutcomes"].toBool();
        m_looksUp = agent["looksThingsUp"].toBool();
        qInfo().noquote() << "agent: connected to" << agent["name"].toString() << agent["model"].toString();
        if (m_wanted)
            start();
        emit changed();
        return;
    }
    if (type == QLatin1String("started") || type == QLatin1String("permitted")) {
        if (m_may && said["mayChangeFiles"].toBool() && !said["filesUsable"].toBool(true))
            emit cannotChangeFiles(why());
    } else if (type == QLatin1String("closed")) {
        m_talks = false;
        qInfo().noquote() << "agent: no conversation -" << why();
    } else if (type == QLatin1String("error")) {
        qWarning().noquote() << "agent: a message was refused -" << why();
    } else if (type == QLatin1String("request")) {
        const QString request = said["request"].toString();
        if (request.isEmpty() || m_requests.contains(request))
            return;
        m_requests.insert(request, id);
        // It is not about the scene, so no question has to be open for it
        if (said["what"].toString() == QLatin1String("reference"))
            lookUp(request, said["about"]);
        else if (m_open.contains(id))
            emit requested(id, request, said["what"].toString(), said);
        else
            refuse(request, QStringLiteral("over"), QStringLiteral("This question is over."));
    } else if (!m_open.contains(id)) {
        return;
    } else if (type == QLatin1String("state")) {
        emit stateCame(id, said["state"].toString());
    } else if (type == QLatin1String("text")) {
        emit textCame(id, said["text"].toString());
    } else if (type == QLatin1String("sentence")) {
        emit sentenceCame(id, said["text"].toString());
    } else if (type == QLatin1String("changed")) {
        emit fileChanged(id, said["path"].toString());
    } else if (type == QLatin1String("end")) {
        m_open.remove(id);
        const auto requests = m_requests.keys(id);
        for (const QString& request : requests)
            m_requests.remove(request);
        emit ended(id, said["result"].toString(), why());
    }
}

#ifdef CLAY_AGENT_WEBSOCKETS

namespace {
QString refusal(const QString& error)
{
    // Qt says the status in its text and nowhere else, and for 401 only that
    // the service named no way to log in
    if (error.contains(QLatin1String("401")) || error.contains(QLatin1String("WWW-Authenticate")))
        return QStringLiteral("it refused the token; \"tokenFile\" in the settings names the file with it");
    if (error.contains(QLatin1String("409")))
        return QStringLiteral("another program talks to it");
    return error;
}
} // namespace

AgentLink::~AgentLink()
{
    if (m_socket)
        m_socket->disconnect(this);
}

void AgentLink::open()
{
    m_again.stop();
    if (m_socket)
        return;
    QNetworkRequest request(m_settings.agent);
    if (!m_settings.tokenFile.isEmpty()) {
        QFile file(m_settings.tokenFile);
        if (!file.open(QIODevice::ReadOnly)) {
            lose(QStringLiteral("its token cannot be read from %1").arg(m_settings.tokenFile));
            return;
        }
        request.setRawHeader("Authorization", "Bearer " + file.readAll().trimmed());
    }
    m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    m_socket->setProxy(QNetworkProxy::NoProxy);
    m_socket->setMaxAllowedIncomingFrameSize(quint64(kMostMessage));
    m_socket->setMaxAllowedIncomingMessageSize(quint64(kMostMessage));
    connect(m_socket, &QWebSocket::textMessageReceived, this, &AgentLink::hear);
    // Both lead to lose(), and the first one has the reason
    connect(m_socket, &QWebSocket::errorOccurred, this, [this] { lose(refusal(m_socket->errorString())); });
    connect(m_socket, &QWebSocket::disconnected, this, [this] {
        lose(m_there ? QStringLiteral("it ended the connection") : refusal(m_socket->errorString()));
    });
    m_patience.start();
    m_socket->open(request);
}

void AgentLink::send(const QJsonObject& message)
{
    if (m_socket)
        m_socket->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

void AgentLink::lose(const QString& why)
{
    m_patience.stop();
    if (m_socket) {
        // It may be the one calling
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    const bool news = m_there || m_why != why;
    if (news)
        qInfo().noquote() << "agent: the service is not there -" << why;
    m_there = false;
    m_talks = false;
    m_requests.clear();
    m_why = why;
    m_again.start();
    if (news)
        emit changed();
    const auto open = std::exchange(m_open, {});
    for (const QString& id : open)
        emit ended(id, QStringLiteral("failed"), QStringLiteral("the connection to the agent's service was lost"));
}

#else

// AgentSettings::read() refuses before anybody comes here
AgentLink::~AgentLink() = default;
void AgentLink::open() {}
void AgentLink::send(const QJsonObject&) {}
void AgentLink::lose(const QString&) {}

#endif
