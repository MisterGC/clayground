// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "speech_player.h"

#include "audio_devices.h"
#include "audio_output.h"
#include "placed_voice.h"
#include "source_url.h"
#include "speech_state.h"

#include <QAudioOutput>
#include <QBuffer>
#include <QDebug>
#include <QMediaPlayer>

#include <algorithm>
#include <utility>

using namespace clay::sound;

namespace {

QString seconds(qint64 ms)
{
    return QString::number(ms / 1000.0, 'f', 1) + QStringLiteral(" s");
}

} // namespace

SpeechPlayer::SpeechPlayer(QObject *parent) : QObject(parent)
{
    connect(&AudioOutput::instance(), &AudioOutput::busGainChanged, this, [this](Bus bus) {
        if (bus == Bus::Voice) applyVolume();
    });
}

SpeechPlayer::~SpeechPlayer()
{
    if (playing_)
        SpeechHub::instance().endPlaying();
}

void SpeechPlayer::setSource(const QUrl &url)
{
    const QUrl resolved = resolveSourceUrl(this, url);
    if (source_ == resolved)
        return;
    source_ = resolved;
    emit sourceChanged();
}

void SpeechPlayer::setVolume(qreal volume)
{
    volume = std::clamp(volume, 0.0, 1.0);
    if (volume_ == volume)
        return;
    volume_ = volume;
    applyVolume();
    emit volumeChanged();
}

void SpeechPlayer::applyVolume()
{
    const float bus = AudioOutput::instance().engine().busGain(Bus::Voice);
    const float volume = outputMuted() ? 0.0f : static_cast<float>(volume_) * bus;
    if (output_)
        output_->setVolume(volume);
    if (voice_)
        voice_->setVolume(volume);
}

void SpeechPlayer::setPlaced(bool placed)
{
    if (placed_ == placed)
        return;
    placed_ = placed;
    emit placedChanged();
}

void SpeechPlayer::setPan(qreal pan)
{
    pan = std::clamp(pan, -1.0, 1.0);
    if (pan_ == pan)
        return;
    pan_ = pan;
    if (voice_)
        voice_->setPan(static_cast<float>(pan_));
    emit panChanged();
}

void SpeechPlayer::play()
{
    begin({ source_, {} });
}

void SpeechPlayer::play(const QByteArray &sound)
{
    begin({ {}, sound });
}

void SpeechPlayer::begin(const Sound &sound)
{
    if (switching_) {
        // From a handler of finished(), called by the play() that replaces a
        // sound. That one's sound is newer than the one that ended, so it stays
        // unless a stop() took it back.
        if (next_) ++skipped_;
        else next_ = sound;
        return;
    }
    if (!playing_) {
        open(sound);
        SpeechHub::instance().beginPlaying();
        setError({});
        // Last: a handler may stop it, or play another one
        emit playingChanged();
        return;
    }

    switching_ = true;
    next_ = sound;
    log(false, {});
    drop();
    emit finished(false);
    constexpr int MOST = 100;
    for (int told = 0; skipped_ > 0; ++told) {
        if (told == MOST) {
            qWarning().noquote() << "speech: a handler of finished plays a sound each time one was "
                                    "replaced; it should do so only when toTheEnd is true";
            skipped_ = 0;
            break;
        }
        --skipped_;
        emit finished(false);
    }
    switching_ = false;
    if (const auto next = std::exchange(next_, std::nullopt)) {
        open(*next);
        return;
    }
    playing_ = false;
    SpeechHub::instance().endPlaying();
    emit playingChanged();
}

// Whatever is wrong is told later, as the end of a sound is: the caller is not
// done with play() yet
void SpeechPlayer::refuse(const QString &why)
{
    QMetaObject::invokeMethod(this, [this, why, sound = sound_] {
        if (playing_ && !switching_ && sound == sound_) end(false, why);
    }, Qt::QueuedConnection);
}

// Tells nobody of anything: no handler runs before the sound is set up
void SpeechPlayer::open(const Sound &sound)
{
    playing_ = true;
    ++sound_;
#ifdef Q_OS_WASM
    // Qt's player for browsers plays no bytes, and other sources end the page (#261)
    Q_UNUSED(sound)
    refuse(QStringLiteral("no speech is played in a browser yet"));
#else
    if (sound.url.isEmpty() && sound.bytes.isEmpty()) {
        refuse(QStringLiteral("there is nothing to play"));
        return;
    }
    if (!placed_ || !openPlaced(sound))
        openMedia(sound);
#endif
}

// False for what only the media player reads
bool SpeechPlayer::openPlaced(const Sound &sound)
{
    auto wav = readWav(sound.bytes);
    if (!wav)
        return false;
    auto *voice = new PlacedVoice(std::move(*wav), this);
    voice_ = voice;
    voice->setPan(static_cast<float>(pan_));
    applyVolume();
    connect(voice, &PlacedVoice::ended, this, [this, voice, sound](bool toTheEnd, bool opened, const QString &why) {
        if (voice_ != voice || !playing_) return;
        if (opened) {
            end(toTheEnd, why);
            return;
        }
        // Better heard from the middle than not at all
        qInfo().noquote() << "speech: not placed," << why;
        drop();
        openMedia(sound);
    });
    voice->play();
    return true;
}

void SpeechPlayer::openMedia(const Sound &sound)
{
#ifdef Q_OS_WASM
    Q_UNUSED(sound)
#else
    if (!output_)
        output_ = new QAudioOutput(this);
    applyVolume();
    auto *player = new QMediaPlayer(this);
    if (!player->isAvailable()) {
        delete player;
        refuse(QStringLiteral("this app has no plugin of Qt Multimedia that plays"));
        return;
    }
    player_ = player;
    player->setAudioOutput(output_);
    // Queued: what follows may delete the player that is calling
    connect(player, &QMediaPlayer::mediaStatusChanged, this, [this, player](QMediaPlayer::MediaStatus status) {
        if (player_ != player || !playing_) return;
        if (status == QMediaPlayer::EndOfMedia) end(true, {});
        else if (status == QMediaPlayer::InvalidMedia) end(false, player->errorString());
    }, Qt::QueuedConnection);
    connect(player, &QMediaPlayer::errorOccurred, this, [this, player](QMediaPlayer::Error, const QString &why) {
        if (player_ == player && playing_) end(false, why);
    }, Qt::QueuedConnection);
    if (sound.bytes.isEmpty()) {
        player->setSource(sound.url);
    } else {
        auto *buffer = new QBuffer(player);
        buffer->setData(sound.bytes);
        buffer->open(QIODevice::ReadOnly);
        // The name tells what the bytes are when they do not themselves
        player->setSourceDevice(buffer, QUrl(QStringLiteral("speech.wav")));
    }
    player->play();
#endif
}

void SpeechPlayer::stop()
{
    if (switching_) {
        if (next_) ++skipped_;
        next_.reset();
    } else if (playing_) {
        end(false, {});
    }
}

void SpeechPlayer::log(bool toTheEnd, const QString &why) const
{
    const qint64 length = player_ ? player_->duration() : voice_ ? voice_->lengthMs() : 0;
    const qint64 at = player_ ? player_->position() : voice_ ? voice_->positionMs() : 0;
    SpeechHub &hub = SpeechHub::instance();
    const QString loud = hub.volumeText();
    if (toTheEnd)
        qInfo().noquote() << "speech: played" << seconds(length) << "to its end," << loud;
    else if (why.isEmpty())
        qInfo().noquote() << "speech: playback stopped after" << seconds(at) << "of" << seconds(length) + ","
                          << loud;
    else
        qWarning().noquote() << "speech: not played -" << why;
    if (hub.deviceVolume() == 0.0)
        qWarning() << "speech: the volume of the device is at 0, so nobody heard it";
}

void SpeechPlayer::end(bool toTheEnd, const QString &why)
{
    // Whoever hears of a new volume may stop this sound or play another one
    const int sound = sound_;
    SpeechHub::instance().readVolume();
    if (!playing_ || sound != sound_)
        return;
    log(toTheEnd, why);
    drop();
    playing_ = false;
    setError(why);
    SpeechHub::instance().endPlaying();
    emit playingChanged();
    emit finished(toTheEnd);
}

void SpeechPlayer::drop()
{
    if (voice_) {
        // It may be the one calling
        voice_->disconnect(this);
        std::exchange(voice_, nullptr)->deleteLater();
    }
    if (!player_)
        return;
    QMediaPlayer *old = player_;
    player_ = nullptr;
    old->disconnect(this);
    old->stop();
    old->deleteLater();
}

void SpeechPlayer::setError(const QString &why)
{
    if (error_ == why)
        return;
    error_ = why;
    emit errorChanged();
}
