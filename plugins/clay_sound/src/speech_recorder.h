// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// SpeechRecorder — records what somebody says while a button is held, from
// the device's own microphone, as a WAV of 16 kHz and one channel. The
// recording stays in memory; nothing writes it to a file.
//
// The microphone is open from start() to stop() or cancel() and at no other
// time, and one recorder in the process has it at a time. SpeechState says so
// to whoever shows it. Asking for the permission is one step and recording
// another: the question of the system takes the person's hand off the button.

#ifndef CLAY_SOUND_SPEECH_RECORDER_H
#define CLAY_SOUND_SPEECH_RECORDER_H

#include "microphone.h"
#include "speech_format.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QTimer>

#include <memory>

class SpeechRecorder : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    // "undecided", "granted" or "denied"
    Q_PROPERTY(QString permission READ permission NOTIFY permissionChanged)
    Q_PROPERTY(qreal level READ level NOTIFY levelChanged)
    Q_PROPERTY(int duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(int maxDuration READ maxDuration WRITE setMaxDuration NOTIFY maxDurationChanged)
    Q_PROPERTY(QByteArray wav READ wav NOTIFY recorded)
    Q_PROPERTY(qreal loudness READ loudness NOTIFY recorded)
    Q_PROPERTY(qreal peak READ peak NOTIFY recorded)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit SpeechRecorder(QObject *parent = nullptr);
    ~SpeechRecorder() override;

    bool recording() const { return recording_; }
    QString permission() const;
    qreal level() const { return level_; }
    int duration() const { return duration_; }
    int maxDuration() const { return maxDuration_; }
    void setMaxDuration(int ms);
    QByteArray wav() const { return wav_; }
    qreal loudness() const { return loudness_.average; }
    qreal peak() const { return loudness_.peak; }
    QString error() const { return error_; }

    // Opens the microphone. False when it does not record now: it asks for the
    // permission first, or `error` says what is wrong.
    Q_INVOKABLE bool start();
    // Closes it and hands over what was said.
    Q_INVOKABLE void stop();
    // Closes it and forgets what was said.
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void askPermission();

signals:
    void recordingChanged();
    void permissionChanged();
    void levelChanged();
    void durationChanged();
    void maxDurationChanged();
    void errorChanged();
    void recorded(const QByteArray &wav);
    void failed(const QString &why);

private:
    void take();
    void end();
    void fail(const QString &why);
    void setError(const QString &why);
    void setLevel(qreal level);
    void setDuration(int ms);

    std::unique_ptr<clay::sound::Microphone> microphone_;
    bool recording_ = false;
    bool asking_ = false;
    qreal level_ = 0.0;
    int duration_ = 0;
    int maxDuration_ = 60000;
    QByteArray samples_;
    QByteArray wav_;
    clay::sound::Loudness loudness_;
    QString error_;
    QElapsedTimer held_;
    QTimer limit_;
};

#endif // CLAY_SOUND_SPEECH_RECORDER_H
