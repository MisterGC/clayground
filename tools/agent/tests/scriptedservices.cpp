// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "scriptedservices.h"

#include <QDataStream>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QTcpSocket>
#include <QWebSocket>
#include <QtMath>

ScriptedAgent::ScriptedAgent(QObject* parent) : QObject(parent) {}

bool ScriptedAgent::listen()
{
    m_server = std::make_unique<QWebSocketServer>(QStringLiteral("test"), QWebSocketServer::NonSecureMode);
    connect(m_server.get(), &QWebSocketServer::newConnection, this, [this] {
        m_client = m_server->nextPendingConnection();
        m_client->setParent(this);
        authorization = m_client->request().rawHeader("Authorization");
        connect(m_client, &QWebSocket::textMessageReceived, this, [this](const QString& text) {
            heard << QJsonDocument::fromJson(text.toUtf8()).object();
            emit came();
        });
        QJsonObject agent{{"name", "test"}, {"model", "none"}, {"state", "ready"}};
        if (canSearchWeb)
            agent["canSearchWeb"] = *canSearchWeb;
        if (canTakePictures)
            agent["canTakePictures"] = *canTakePictures;
        if (hearsOutcomes)
            agent["hearsOutcomes"] = *hearsOutcomes;
        if (looksThingsUp)
            agent["looksThingsUp"] = *looksThingsUp;
        send({{"type", "hello"}, {"protocol", protocol}, {"agent", agent}});
    });
    const bool ok = m_server->listen(QHostAddress::LocalHost, m_port);
    m_port = m_server->serverPort();
    return ok;
}

void ScriptedAgent::close()
{
    if (m_client)
        m_client->abort();
    delete m_client;
    m_server.reset();
}

QList<QJsonObject> ScriptedAgent::heardOf(const QString& type) const
{
    QList<QJsonObject> out;
    for (const auto& message : heard)
        if (message["type"].toString() == type)
            out << message;
    return out;
}

void ScriptedAgent::send(const QJsonObject& message)
{
    if (m_client)
        m_client->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

void ScriptedAgent::state(const QString& state)
{
    send({{"type", "state"}, {"id", id()}, {"state", state}});
}

void ScriptedAgent::sentence(const QString& text)
{
    // In two pieces, as they come from a model
    send({{"type", "text"}, {"id", id()}, {"text", text.left(4)}});
    send({{"type", "text"}, {"id", id()}, {"text", text.mid(4) + u' '}});
    send({{"type", "sentence"}, {"id", id()}, {"index", 0}, {"text", text}});
}

void ScriptedAgent::request(const QString& name, const QString& what, const QJsonObject& more)
{
    QJsonObject message{{"type", "request"}, {"id", id()}, {"request", name}, {"what", what}};
    for (auto it = more.begin(); it != more.end(); ++it)
        message[it.key()] = it.value();
    send(message);
}

QJsonObject ScriptedAgent::replyTo(const QString& name) const
{
    const auto replies = heardOf("reply");
    for (const auto& reply : replies)
        if (reply["request"].toString() == name)
            return reply;
    return {};
}

void ScriptedAgent::changed(const QString& path)
{
    send({{"type", "changed"}, {"id", id()}, {"path", path}});
}

void ScriptedAgent::end(const QString& result, const QString& message)
{
    QJsonObject out{{"type", "end"}, {"id", id()}, {"result", result}};
    if (!message.isEmpty()) {
        out["reason"] = "limit";
        out["message"] = message;
    }
    send(out);
}

ScriptedSpeech::ScriptedSpeech(QObject* parent) : QObject(parent)
{
    connect(&m_server, &QTcpServer::newConnection, this, [this] {
        while (auto* socket = m_server.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
            connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
                m_read.remove(socket);
                socket->deleteLater();
            });
        }
    });
}

bool ScriptedSpeech::listen()
{
    const bool ok = m_server.listen(QHostAddress::LocalHost, m_port);
    m_port = m_server.serverPort();
    return ok;
}

void ScriptedSpeech::close()
{
    m_server.close();
    const auto sockets = m_server.findChildren<QTcpSocket*>();
    for (auto* socket : sockets)
        socket->abort();
}

QStringList ScriptedSpeech::sentences() const
{
    QStringList out;
    for (const auto& one : spoken)
        out << one["input"].toString();
    return out;
}

QString ScriptedSpeech::toldLanguage() const
{
    // A field of the form, up to the line that ends it
    const QByteArray form = recordings.isEmpty() ? QByteArray() : recordings.last();
    const auto name = form.indexOf("name=\"language\"");
    const auto begin = form.indexOf("\r\n\r\n", name);
    return name < 0 || begin < 0 ? QString() : QString::fromUtf8(form.mid(begin + 4, form.indexOf("\r\n", begin + 4) - begin - 4));
}

void ScriptedSpeech::read(QTcpSocket* socket)
{
    QByteArray& all = m_read[socket];
    all += socket->readAll();
    const auto head = all.indexOf("\r\n\r\n");
    if (head < 0)
        return;
    qsizetype length = 0;
    const auto lines = all.left(head).split('\n');
    for (const QByteArray& line : lines)
        if (line.toLower().startsWith("content-length:"))
            length = line.mid(15).trimmed().toLongLong();
    if (all.size() < head + 4 + length)
        return;
    const QByteArray body = all.mid(head + 4, length);
    const QString path = QString::fromLatin1(lines.first().split(' ').value(1));
    all.remove(0, head + 4 + length);
    answer(socket, path, body);
}

void ScriptedSpeech::answer(QTcpSocket* socket, const QString& path, const QByteArray& body)
{
    const bool hears = path == QLatin1String("/v1/audio/transcriptions");
    int status = 200;
    QByteArray type = "application/json";
    QByteArray content;
    if (hears) {
        recordings << body;
        QJsonObject said{{"text", text}};
        if (!language.isEmpty())
            said["language"] = language;
        content = QJsonDocument(said).toJson();
    } else if (path == QLatin1String("/v1/audio/speech")) {
        spoken << QJsonDocument::fromJson(body).object();
        content = toneWav(toneMs);
        type = "audio/wav";
    } else {
        status = 404;
    }
    if (refuse.contains(path)) {
        status = refuse[path];
        type = "application/json";
        content = R"({"detail": "No such voice."})";
    }
    const QByteArray all = "HTTP/1.1 " + QByteArray::number(status) + " Said\r\nContent-Type: " + type
        + "\r\nContent-Length: " + QByteArray::number(content.size()) + "\r\n\r\n" + content;
    if (hold.contains(path))
        m_held << Held{socket, all};
    else
        socket->write(all);
}

void ScriptedSpeech::release()
{
    hold.clear();
    const auto held = std::exchange(m_held, {});
    for (const Held& one : held)
        if (one.socket)
            one.socket->write(one.answer);
}

QByteArray toneWav(int ms)
{
    constexpr int rate = 16000;
    const int samples = rate * ms / 1000;
    QByteArray out;
    QDataStream stream(&out, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF", 4);
    stream << quint32(36 + samples * 2);
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2) << quint16(2)
           << quint16(16);
    stream.writeRawData("data", 4);
    stream << quint32(samples * 2);
    for (int i = 0; i < samples; ++i)
        stream << qint16(12000 * qSin(2 * M_PI * 440 * i / rate));
    return out;
}

QString settingsFile(const QTemporaryDir& dir, quint16 agent, quint16 speech, const QJsonObject& voices)
{
    const auto write = [&](const QString& name, const QByteArray& content) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size())
            qFatal("cannot write %s", qPrintable(file.fileName()));
        return file.fileName();
    };
    write("token", QByteArray(kToken) + "\n");
    return write("agent.json", QJsonDocument(QJsonObject{
        {"agent", QJsonObject{{"address", QStringLiteral("ws://127.0.0.1:%1/v1/agent").arg(agent)},
                              {"tokenFile", "token"}}},
        {"speech", QJsonObject{{"address", QStringLiteral("http://127.0.0.1:%1").arg(speech)},
                               {"voices", voices}}}}).toJson());
}
