// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// SpeechPlayer — plays a voice, one at a time, and says whether it came to its
// end: a recording or a sound that arrived over the network as bytes, or a
// file. Plays on Qt's media player, as Music does, and follows
// SoundMixer.voiceVolume.
//
// A voice that is `placed` is heard from a side, `pan`, that can move while it
// plays (#763). For that it is a WAV held in memory; anything else plays from
// the middle.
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

#include <optional>

QT_BEGIN_NAMESPACE
class QAudioOutput;
class QBuffer;
class QMediaPlayer;
QT_END_NAMESPACE

namespace clay::sound {
class PlacedVoice;
}

class SpeechPlayer : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool placed READ placed WRITE setPlaced NOTIFY placedChanged)
    Q_PROPERTY(qreal pan READ pan WRITE setPan NOTIFY panChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit SpeechPlayer(QObject *parent = nullptr);
    ~SpeechPlayer() override;

    QUrl source() const { return source_; }
    void setSource(const QUrl &url);
    qreal volume() const { return volume_; }
    void setVolume(qreal volume);
    // From the next play() on
    bool placed() const { return placed_; }
    void setPlaced(bool placed);
    qreal pan() const { return pan_; }
    void setPan(qreal pan);
    bool playing() const { return playing_; }
    QString error() const { return error_; }

    // Plays `source`, or a sound held in memory. What played before is stopped.
    Q_INVOKABLE void play();
    Q_INVOKABLE void play(const QByteArray &sound);
    Q_INVOKABLE void stop();

signals:
    void sourceChanged();
    void volumeChanged();
    void placedChanged();
    void panChanged();
    void playingChanged();
    void errorChanged();
    // Once for every play(); false when it was stopped or could not be played.
    // A handler may call play() and stop().
    void finished(bool toTheEnd);

private:
    struct Sound { QUrl url; QByteArray bytes; };
    void begin(const Sound &sound);
    void open(const Sound &sound);
    bool openPlaced(const Sound &sound);
    void openMedia(const Sound &sound);
    void refuse(const QString &why);
    void log(bool toTheEnd, const QString &why) const;
    void end(bool toTheEnd, const QString &why);
    void drop();
    void applyVolume();
    void setError(const QString &why);

    QUrl source_;
    qreal volume_ = 1.0;
    bool placed_ = false;
    qreal pan_ = 0.0;
    bool playing_ = false;
    QString error_;
    QAudioOutput *output_ = nullptr;
    // Made anew for every sound: a player still on its way out of one takes the
    // next one's state for its own
    QMediaPlayer *player_ = nullptr;
    // In its place while a placed one plays
    clay::sound::PlacedVoice *voice_ = nullptr;

    // While one sound takes the place of another and finished() is told about
    // the old one: the one to come, and how many a handler asked for meanwhile
    // that will not be played
    bool switching_ = false;
    std::optional<Sound> next_;
    int skipped_ = 0;
    // Counts the sounds, so that what was refused does not end a later one
    int sound_ = 0;
};

#endif // CLAY_SOUND_SPEECH_PLAYER_H
