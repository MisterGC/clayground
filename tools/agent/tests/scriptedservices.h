// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QWebSocketServer>
#include <memory>
#include <optional>

class QTcpSocket;
class QWebSocket;

// An agent's service that says what a test tells it to, over a real connection
// (docs/docs/manual/agent.md)
class ScriptedAgent : public QObject
{
    Q_OBJECT
public:
    explicit ScriptedAgent(QObject* parent = nullptr);
    // The connection before the server, which it uses
    ~ScriptedAgent() override { close(); }

    // On the port it had before, when it had one
    bool listen();
    void close();
    quint16 port() const { return m_port; }

    // All that came, in its order
    QList<QJsonObject> heard;
    QList<QJsonObject> heardOf(const QString& type) const;
    QByteArray authorization;
    int protocol = 1;
    // Left out of the first message when it is not said, as an older service does
    std::optional<bool> canSearchWeb;
    std::optional<bool> canTakePictures;
    std::optional<bool> hearsOutcomes;
    std::optional<bool> looksThingsUp;

    void send(const QJsonObject& message);
    // The usual beginning of an answer to the last question, and its end
    QString id() const { return heardOf("ask").isEmpty() ? QString() : heardOf("ask").last()["id"].toString(); }
    void state(const QString& state);
    // As `text` and as one finished sentence
    void sentence(const QString& text);
    // Asks the Dojo for something, for the last question unless `more` names another
    void request(const QString& name, const QString& what, const QJsonObject& more = {});
    // Null while there is none
    QJsonObject replyTo(const QString& name) const;
    // Says that a file was changed for the last question
    void changed(const QString& path);
    void end(const QString& result = QStringLiteral("answered"), const QString& message = {});

signals:
    void came();

private:
    std::unique_ptr<QWebSocketServer> m_server;
    QPointer<QWebSocket> m_client;
    quint16 m_port = 0;
};

// A speech service: understands what it was told to, and speaks a short tone
class ScriptedSpeech : public QObject
{
    Q_OBJECT
public:
    explicit ScriptedSpeech(QObject* parent = nullptr);
    ~ScriptedSpeech() override { close(); }

    bool listen();
    void close();
    quint16 port() const { return m_port; }

    // What the next recording says; "language" is left out when it is empty
    QString text = QStringLiteral("What is this?");
    QString language = QStringLiteral("en");
    // Instead of an answer, for one path
    QMap<QString, int> refuse;
    // Paths whose answers wait for release()
    QStringList hold;
    void release();
    // The length of a spoken sentence
    int toneMs = 60;

    // What came: the bodies of the recordings, and the sentences to speak
    QList<QByteArray> recordings;
    QList<QJsonObject> spoken;
    QStringList sentences() const;
    // The language the last recording was said to be in; empty when nothing was
    QString toldLanguage() const;

private:
    void read(QTcpSocket* socket);
    void answer(QTcpSocket* socket, const QString& path, const QByteArray& body);

    QTcpServer m_server;
    quint16 m_port = 0;
    QMap<QTcpSocket*, QByteArray> m_read;
    struct Held { QPointer<QTcpSocket> socket; QByteArray answer; };
    QList<Held> m_held;
};

// A WAV of 16 kHz and one channel with a tone in it
QByteArray toneWav(int ms);

// The file --agent names, for these two
QString settingsFile(const QTemporaryDir& dir, quint16 agent, quint16 speech,
                     const QJsonObject& voices = {{"de", "anna"}, {"en", "ben"}});
constexpr const char* kToken = "a-token-of-the-test";
