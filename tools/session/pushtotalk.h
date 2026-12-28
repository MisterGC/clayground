// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>

class AgentSound;

// What holding a key or a button means in a talk with the agent (#761, #762):
// held it records, let go it is a question, and a short tap is something else.
// The microphone is open only while it is held.
class PushToTalk : public QObject
{
    Q_OBJECT

public:
    // Let go sooner, it was no question
    static constexpr int kShortestMs = 300;
    // Of the loudest moment, in dBFS: below it nobody spoke
    static constexpr qreal kSilence = -60;

    explicit PushToTalk(AgentSound* sound, QObject* parent = nullptr);

    // Without `records` nobody would hear it, and the microphone stays closed
    void hold(bool records);
    void letGo();
    // It was not for the agent, or nobody will say when it is let go
    void breakOff();

signals:
    // `failed`: the microphone was to open for it and did not
    void tapped(bool failed);
    void spoken(const QByteArray& wav);
    // Something was recorded, and nobody is heard in it
    void silent();

private:
    void onRecorded(const QByteArray& wav, qreal peak);

    AgentSound* m_sound;
    QElapsedTimer m_held;
    bool m_failed = false;
};
