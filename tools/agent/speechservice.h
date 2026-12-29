// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentsettings.h"

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <functional>

class QNetworkReply;

// The service that turns speech into text and text into speech (#761), through
// the two calls many such programs have: /v1/audio/transcriptions and
// /v1/audio/speech.
class SpeechService : public QObject
{
    Q_OBJECT

public:
    explicit SpeechService(const AgentSettings& settings, QObject* parent = nullptr);

    // Looks whether it is there, and again every few seconds while it is not
    void open();
    bool isThere() const { return m_there; }

    struct Heard
    {
        QString text;
        QString language;   // its code, "de"; empty when the service did not say
        QString error;      // why there is neither
    };
    // `language` is the code of the one it is in, or empty: then the service finds out
    void hear(const QByteArray& wav, const QString& language, std::function<void(const Heard&)> then);
    // The sound of this text, or why there is none
    void say(const QString& text, const QString& voice,
             std::function<void(const QByteArray& sound, const QString& error)> then);
    // Nobody waits for the answers any more
    void drop();

    // "de" for "de", "DE", "de-DE" and "german"; empty for what is none
    static QString languageCode(const QString& name);

    // The first request may have to load a model
    static constexpr int kPatienceMs = 60000;

signals:
    void changed();

private:
    void look();
    void setThere(bool there);
    QNetworkRequest request(const QString& call) const;
    void await(QNetworkReply* reply, std::function<void(const QByteArray&, const QString&)> then);

    AgentSettings m_settings;
    QNetworkAccessManager m_network;
    QTcpSocket m_look;
    QTimer m_again;
    bool m_there = false;
    int m_turn = 0;         // what was asked before the last drop() is of another
};
