// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// SpeechPlayer — plays a voice, one at a time, and says whether it came to its
// end: a recording or a sound that arrived over the network as bytes, or a
// file. Plays on Qt's media player, as Music does, and follows
// SoundMixer.voiceVolume.
//
// "To its end" is what the player reports. With the device's volume at 0 it
// reports the same, so the log says how loud the device was, too.

#ifndef CLAY_SOUND_SPEECH_PLAYER_H
#define CLAY_SOUND_SPEECH_PLAYER_H

#include <QByteArray>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QUrl>

QT_BEGIN_NAMESPACE
class QAudioOutput;
class QBuffer;
class QMediaPlayer;
QT_END_NAMESPACE

class SpeechPlayer : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit SpeechPlayer(QObject *parent = nullptr);
    ~SpeechPlayer() override;

    QUrl source() const { return source_; }
    void setSource(const QUrl &url);
    qreal volume() const { return volume_; }
    void setVolume(qreal volume);
    bool playing() const { return playing_; }
    QString error() const { return error_; }

    // Plays `source`, or a sound held in memory. What played before is stopped.
    Q_INVOKABLE void play();
    Q_INVOKABLE void play(const QByteArray &sound);
    Q_INVOKABLE void stop();

signals:
    void sourceChanged();
    void volumeChanged();
    void playingChanged();
    void errorChanged();
    // Once for every play(); false when it was stopped or could not be played
    void finished(bool toTheEnd);

private:
    void begin(const QUrl &url, const QByteArray &sound);
    void end(bool toTheEnd, const QString &why);
    void drop();
    void applyVolume();
    void setError(const QString &why);

    QUrl source_;
    qreal volume_ = 1.0;
    bool playing_ = false;
    QString error_;
    QAudioOutput *output_ = nullptr;
    // Made anew for every sound: a player still on its way out of one takes the
    // next one's state for its own
    QMediaPlayer *player_ = nullptr;
};

#endif // CLAY_SOUND_SPEECH_PLAYER_H
