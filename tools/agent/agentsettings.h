// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QMap>
#include <QString>
#include <QUrl>

// Where the services are that somebody talks to an agent through (#761), from
// the JSON file --agent names:
//
//   {
//     "agent":  { "address": "ws://127.0.0.1:8766/v1/agent",
//                 "tokenFile": "~/agent/token" },
//     "speech": { "address": "http://127.0.0.1:8765",
//                 "voices": { "de": "anna", "en": "ben" },
//                 "hearModel": "whisper-1", "sayModel": "tts-1" }
//   }
//
// "tokenFile" and the two models can be left out.
struct AgentSettings
{
    // Where they are from
    QString file;
    QUrl agent;
    // Read anew for every connection: the service may have made another one
    QString tokenFile;
    QUrl speech;
    // By the code of the language, "de"
    QMap<QString, QString> voices;
    QString hearModel = QStringLiteral("whisper-1");
    QString sayModel = QStringLiteral("tts-1");
    // How long until a service that is not there is looked for again. Not in the
    // file; another one for tests.
    int againMs = 3000;

    // Without the file, or with one that cannot be used, *error says why and
    // the result is not valid.
    static AgentSettings read(const QString& file, QString* error);
    // The voices as the file has them now (#768). When it cannot be used they
    // stay as they were, and this says why; empty when all is well.
    QString readVoicesAgain();
    bool isValid() const { return agent.isValid() && speech.isValid() && !voices.isEmpty(); }

    // Whether this build can talk to an agent at all
    static bool possible();
};
