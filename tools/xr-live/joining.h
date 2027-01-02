// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <agentlistener.h>
#include <scenelanguage.h>
#include <session.h>

#include <QObject>
#include <QString>
#include <QTimer>

class LiveScene;
class QQmlEngine;

// Somebody in a headset joins the session of a dojo on the same Wi-Fi (#743),
// or over the internet with a code that says so (#796):
// what the app does when nobody started it over the cable. The stage's board
// asks for the code and whether the other one's program may run here; the
// scene is loaded and exchanged as one that comes over the cable.
//
// Until a code was entered nothing listens, searches or is announced.
class Joining : public QObject
{
    Q_OBJECT

public:
    // The engine is the one the stage was made in. The files are kept below
    // the folder, which is emptied first.
    Joining(QObject* stage, QQmlEngine* engine, LiveScene* scene, const QString& folder,
            QObject* parent = nullptr);
    ~Joining() override;

    GuestSession& guest() { return m_guest; }
    // The host's agent (#762): asked with a button of the stage in the headset
    // that the host has marked as theirs, and heard in every one
    AgentListener& agent() { return m_agent; }

private slots:
    void enter(const QString& code);
    void leave();
    void tell();
    void askHeld(bool held);
    void switchLanguage();

private:
    // The buttons that are for the agent, while there is one
    void listen();
    bool switchesLanguage() const;
    QObject* m_stage = nullptr;
    QQmlEngine* m_engine = nullptr;
    LiveScene* m_scene = nullptr;
    GuestSession m_guest;
    AgentListener m_agent;
    SceneLanguage m_language;
    QString m_shown;
    QTimer m_missingSaid;   // what did not come is read once and not for ever
    QString m_version;      // of the scene that is loaded, as the host calls it
};
