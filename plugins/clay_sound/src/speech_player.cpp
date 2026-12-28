// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "speech_player.h"

#include "audio_devices.h"
#include "audio_output.h"
#include "source_url.h"
#include "speech_state.h"

#include <QAudioOutput>
#include <QBuffer>
#include <QDebug>
#include <QMediaPlayer>

#include <algorithm>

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
    if (!output_)
        return;
    const float bus = AudioOutput::instance().engine().busGain(Bus::Voice);
    output_->setVolume(outputMuted() ? 0.0f : static_cast<float>(volume_) * bus);
}

void SpeechPlayer::play()
{
    begin(source_, {});
}

void SpeechPlayer::play(const QByteArray &sound)
{
    begin({}, sound);
}

void SpeechPlayer::begin(const QUrl &url, const QByteArray &sound)
{
    stop();
    setError({});
    playing_ = true;
    SpeechHub::instance().beginPlaying();
    emit playingChanged();

    // Whatever is wrong is told later, as the end of a sound is: the caller is
    // not done with play() yet
    auto refuse = [this](const QString &why) {
        QMetaObject::invokeMethod(this, [this, why] {
            if (playing_ && !player_) end(false, why);
        }, Qt::QueuedConnection);
    };
#ifdef Q_OS_WASM
    // Qt's player for browsers plays no bytes, and other sources end the page (#261)
    Q_UNUSED(url) Q_UNUSED(sound)
    refuse(QStringLiteral("no speech is played in a browser yet"));
#else
    if (url.isEmpty() && sound.isEmpty()) {
        refuse(QStringLiteral("there is nothing to play"));
        return;
    }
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
    if (sound.isEmpty()) {
        player->setSource(url);
    } else {
        auto *buffer = new QBuffer(player);
        buffer->setData(sound);
        buffer->open(QIODevice::ReadOnly);
        // The name tells what the bytes are when they do not themselves
        player->setSourceDevice(buffer, QUrl(QStringLiteral("speech.wav")));
    }
    player->play();
#endif
}

void SpeechPlayer::stop()
{
    if (playing_)
        end(false, {});
}

void SpeechPlayer::end(bool toTheEnd, const QString &why)
{
    const qint64 length = player_ ? player_->duration() : 0;
    const qint64 at = player_ ? player_->position() : 0;
    drop();
    playing_ = false;
    SpeechHub &hub = SpeechHub::instance();
    hub.readVolume();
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
    setError(why);
    hub.endPlaying();
    emit playingChanged();
    emit finished(toTheEnd);
}

void SpeechPlayer::drop()
{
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
