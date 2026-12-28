// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "speech_recorder.h"

#include "speech_state.h"

#include <QDebug>
#include <QGuiApplication>

#include <algorithm>

using namespace clay::sound;

namespace {

QString seconds(qint64 ms)
{
    return QString::number(ms / 1000.0, 'f', 1) + QStringLiteral(" s");
}

} // namespace

SpeechRecorder::SpeechRecorder(QObject *parent)
    : QObject(parent)
    , microphone_(Microphone::make())
{
    limit_.setSingleShot(true);
    connect(&limit_, &QTimer::timeout, this, &SpeechRecorder::stop);
    if (microphone_) {
        connect(microphone_.get(), &Microphone::arrived, this, &SpeechRecorder::take);
        connect(microphone_.get(), &Microphone::lost, this, [this] {
            if (recording_) fail(microphone_->why());
        });
        connect(microphone_.get(), &Microphone::permissionAnswered, this, [this] {
            asking_ = false;
            qInfo().noquote() << "speech: microphone" << permission();
            if (permission() == QLatin1String("granted"))
                setError({});
            else
                setError(QStringLiteral("the microphone is not allowed; the system's settings change that"));
            emit permissionChanged();
        });
    }
    // Whoever goes to another window, or to the headset's menu, lets go of the
    // button there, and nobody here hears of it
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state != Qt::ApplicationActive && recording_) {
                qInfo() << "speech: the app is no longer in front";
                cancel();
            }
        });
}

SpeechRecorder::~SpeechRecorder()
{
    if (recording_)
        microphone_->close();
    SpeechHub::instance().endRecording(this);
}

QString SpeechRecorder::permission() const
{
    if (!microphone_)
        return QStringLiteral("denied");
    switch (microphone_->permission()) {
    case Microphone::Permission::Granted: return QStringLiteral("granted");
    case Microphone::Permission::Denied: return QStringLiteral("denied");
    case Microphone::Permission::Undecided: break;
    }
    return QStringLiteral("undecided");
}

void SpeechRecorder::setMaxDuration(int ms)
{
    ms = std::max(100, ms);
    if (ms == maxDuration_)
        return;
    maxDuration_ = ms;
    emit maxDurationChanged();
}

void SpeechRecorder::askPermission()
{
    if (!microphone_ || asking_ || permission() == QLatin1String("granted"))
        return;
    asking_ = true;
    microphone_->ask();
}

bool SpeechRecorder::start()
{
    if (recording_)
        return true;
    if (!microphone_) {
        fail(QStringLiteral("nothing records in a browser yet"));
        return false;
    }
    if (microphone_->permission() == Microphone::Permission::Denied) {
        fail(QStringLiteral("the microphone is not allowed; the system's settings change that"));
        return false;
    }
    if (microphone_->permission() == Microphone::Permission::Undecided) {
        askPermission();
        return false;
    }
    if (!SpeechHub::instance().beginRecording(this)) {
        fail(QStringLiteral("something else is recording"));
        return false;
    }
    if (!microphone_->open()) {
        SpeechHub::instance().endRecording(this);
        fail(microphone_->why());
        return false;
    }
    setError({});
    samples_.clear();
    setDuration(0);
    held_.start();
    limit_.start(maxDuration_);
    recording_ = true;
    emit recordingChanged();
    return true;
}

void SpeechRecorder::take()
{
    if (!recording_)
        return;
    const QByteArray bytes = microphone_->read();
    if (bytes.isEmpty())
        return;
    samples_ += bytes;
    setLevel(peakOf(bytes, microphone_->format()));
    setDuration(static_cast<int>(microphone_->format().durationForBytes(static_cast<qint32>(samples_.size())) / 1000));
}

void SpeechRecorder::end()
{
    limit_.stop();
    microphone_->close();
    recording_ = false;
    setLevel(0.0);
    SpeechHub::instance().endRecording(this);
}

void SpeechRecorder::stop()
{
    if (!recording_)
        return;
    take();
    const qint64 held = held_.elapsed();
    const QAudioFormat format = microphone_->format();
    end();
    const QByteArray speech = toSpeech(samples_, format);
    samples_.clear();
    if (speech.isEmpty()) {
        emit recordingChanged();
        fail(QStringLiteral("nothing came from the microphone"));
        return;
    }
    wav_ = speechWav(speech);
    loudness_ = loudnessOf(speech);
    SpeechHub::instance().readVolume();
    qInfo().noquote() << QStringLiteral("speech: recorded %1 in %2 from %3, loudness %4 dBFS, peak %5 dBFS, %6")
                             .arg(seconds(speech.size() / 2 * 1000 / SPEECH_RATE), seconds(held),
                                  microphone_->name())
                             .arg(loudness_.average, 0, 'f', 0)
                             .arg(loudness_.peak, 0, 'f', 0)
                             .arg(SpeechHub::instance().volumeText());
    // What macOS gives a program that may not listen
    if (loudness_.peak <= -100.0)
        qWarning() << "speech: the recording is silence and nothing else";
    emit recordingChanged();
    emit recorded(wav_);
}

void SpeechRecorder::cancel()
{
    if (!recording_)
        return;
    end();
    samples_.clear();
    qInfo().noquote() << "speech: recording dropped after" << seconds(held_.elapsed());
    emit recordingChanged();
}

void SpeechRecorder::fail(const QString &why)
{
    if (recording_) {
        end();
        samples_.clear();
        emit recordingChanged();
    }
    qWarning().noquote() << "speech: not recorded -" << why;
    setError(why);
    emit failed(why);
}

void SpeechRecorder::setError(const QString &why)
{
    if (error_ == why)
        return;
    error_ = why;
    emit errorChanged();
}

void SpeechRecorder::setLevel(qreal level)
{
    if (qFuzzyCompare(level_ + 1.0, level + 1.0))
        return;
    level_ = level;
    emit levelChanged();
}

void SpeechRecorder::setDuration(int ms)
{
    if (duration_ == ms)
        return;
    duration_ = ms;
    emit durationChanged();
}
