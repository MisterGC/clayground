// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// SpeechState — QML singleton: whether anything in this process records or
// plays speech, and how loud the device is set. The state is the process's,
// not a QML engine's, so whoever shows that the microphone is open shows it
// for every recorder there is.

#ifndef CLAY_SOUND_SPEECH_STATE_H
#define CLAY_SOUND_SPEECH_STATE_H

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QTimer>

#include <functional>

namespace clay::sound {

// What SpeechState shows. One in a process.
class SpeechHub : public QObject
{
    Q_OBJECT
public:
    static SpeechHub &instance();

    // One recorder at a time: false while another one has the microphone.
    bool beginRecording(const QObject *who);
    void endRecording(const QObject *who);
    bool recording() const { return recorder_ != nullptr; }

    void beginPlaying();
    void endPlaying();
    bool playing() const { return players_ > 0; }

    // 0 to 1, or -1 where it is not known: only Android says it.
    qreal deviceVolume() const { return volume_; }
    // The same in words, for the log
    QString volumeText() const;
    // Reads it now rather than within the next second.
    void readVolume();
    // For tests: reads it from there instead.
    void setVolumeReader(std::function<qreal()> reader);

signals:
    void recordingChanged();
    void playingChanged();
    void deviceVolumeChanged();

private:
    SpeechHub();

    const QObject *recorder_ = nullptr;
    int players_ = 0;
    qreal volume_ = -1.0;
    std::function<qreal()> reader_;
    QTimer timer_;
};

} // namespace clay::sound

class SpeechState : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(qreal deviceVolume READ deviceVolume NOTIFY deviceVolumeChanged)
    Q_PROPERTY(bool silenced READ silenced NOTIFY deviceVolumeChanged)

public:
    explicit SpeechState(QObject *parent = nullptr);

    bool recording() const { return clay::sound::SpeechHub::instance().recording(); }
    bool playing() const { return clay::sound::SpeechHub::instance().playing(); }
    qreal deviceVolume() const { return clay::sound::SpeechHub::instance().deviceVolume(); }
    bool silenced() const { return deviceVolume() == 0.0; }

signals:
    void recordingChanged();
    void playingChanged();
    void deviceVolumeChanged();
};

#endif // CLAY_SOUND_SPEECH_STATE_H
