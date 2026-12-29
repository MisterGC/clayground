// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QByteArray>
#include <QObject>
#include <QQueue>
#include <QString>
#include <memory>

class QQmlEngine;

// The microphone and the loudspeaker of this device for a talk with the agent
// (#761): SpeechRecorder and SpeechPlayer of Clayground.Sound, in an engine
// that no reload replaces. The Dojo has one, and Clayground Live in a session
// (#762).
class AgentSound : public QObject
{
    Q_OBJECT

public:
    explicit AgentSound(QObject* parent = nullptr);
    ~AgentSound() override;

    // Opens the microphone. False when it does not, and failed() has said why.
    bool record();
    // Closes it; recorded() follows, or failed()
    void finish();
    // Closes it and forgets what was said
    void cancel();
    bool recording() const;

    // After all that waits
    void play(const QByteArray& wav);
    void hush();
    bool playing() const;
    // Not heard while somebody speaks; it goes on meanwhile
    void setQuiet(bool quiet);
    // From which side it comes, -1 left to 1 right, and how loud, 0 to 1 (#763)
    void setPlace(qreal pan, qreal volume);

signals:
    void changed();
    // How loud the loudest moment was, in dBFS
    void recorded(const QByteArray& wav, qreal peak);
    void failed(const QString& why);

private slots:
    void onRecorded(const QByteArray& wav);
    void onFinished(bool toTheEnd);

private:
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QObject> m_root;
    QObject* m_recorder = nullptr;
    QObject* m_player = nullptr;
    QQueue<QByteArray> m_waiting;
    qreal m_volume = 1;
    bool m_quiet = false;
};
