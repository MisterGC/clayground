// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "speech_state.h"

#include <QDebug>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniObject>
#endif

#include <algorithm>

namespace clay::sound {

namespace {

#ifdef Q_OS_ANDROID
// What a voice is played with, and what the headset's buttons change
constexpr jint STREAM_MUSIC = 3;

qreal readFromDevice()
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return -1.0;
    const QJniObject manager = context.callObjectMethod(
        "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
        QJniObject::fromString(QStringLiteral("audio")).object<jstring>());
    if (!manager.isValid())
        return -1.0;
    const jint most = manager.callMethod<jint>("getStreamMaxVolume", "(I)I", STREAM_MUSIC);
    const jint now = manager.callMethod<jint>("getStreamVolume", "(I)I", STREAM_MUSIC);
    return most > 0 ? std::clamp(qreal(now) / most, 0.0, 1.0) : -1.0;
}
#endif

} // namespace

SpeechHub &SpeechHub::instance()
{
    // Lives as long as the process, as AudioOutput does
    static SpeechHub *hub = new SpeechHub;
    return *hub;
}

SpeechHub::SpeechHub()
{
    // Android tells of a change only through a receiver written in Java
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, &SpeechHub::readVolume);
#ifdef Q_OS_ANDROID
    setVolumeReader(readFromDevice);
#endif
}

void SpeechHub::setVolumeReader(std::function<qreal()> reader)
{
    reader_ = std::move(reader);
    if (reader_) timer_.start();
    else timer_.stop();
    readVolume();
}

void SpeechHub::readVolume()
{
    const qreal now = reader_ ? reader_() : -1.0;
    if (now == volume_)
        return;
    volume_ = now;
    qInfo().noquote() << "speech:" << volumeText();
    emit deviceVolumeChanged();
}

QString SpeechHub::volumeText() const
{
    return volume_ < 0.0 ? QStringLiteral("device volume not known")
                         : QStringLiteral("device volume %1 %").arg(qRound(volume_ * 100.0));
}

bool SpeechHub::beginRecording(const QObject *who)
{
    if (recorder_)
        return recorder_ == who;
    recorder_ = who;
    emit recordingChanged();
    return true;
}

void SpeechHub::endRecording(const QObject *who)
{
    if (recorder_ != who)
        return;
    recorder_ = nullptr;
    emit recordingChanged();
}

void SpeechHub::beginPlaying()
{
    if (++players_ == 1)
        emit playingChanged();
}

void SpeechHub::endPlaying()
{
    if (--players_ == 0)
        emit playingChanged();
}

} // namespace clay::sound

SpeechState::SpeechState(QObject *parent) : QObject(parent)
{
    auto &hub = clay::sound::SpeechHub::instance();
    connect(&hub, &clay::sound::SpeechHub::recordingChanged, this, &SpeechState::recordingChanged);
    connect(&hub, &clay::sound::SpeechHub::playingChanged, this, &SpeechState::playingChanged);
    connect(&hub, &clay::sound::SpeechHub::deviceVolumeChanged, this, &SpeechState::deviceVolumeChanged);
}
