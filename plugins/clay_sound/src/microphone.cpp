// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "microphone.h"

#include "engine/pcm_buffer.h"
#include "speech_format.h"

#include <QAudioDevice>
#include <QAudioSource>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QIODevice>
#include <QMediaDevices>
#include <QTimer>

#if QT_CONFIG(permissions)
#include <QPermissions>
#endif

#include <algorithm>

namespace clay::sound {

namespace {

Microphone::Maker sMaker;

#ifndef Q_OS_WASM
class DeviceMicrophone : public Microphone
{
public:
    Permission permission() const override
    {
#if QT_CONFIG(permissions)
        switch (qApp->checkPermission(QMicrophonePermission{})) {
        case Qt::PermissionStatus::Granted: return Permission::Granted;
        case Qt::PermissionStatus::Denied: return Permission::Denied;
        case Qt::PermissionStatus::Undetermined: break;
        }
        return Permission::Undecided;
#else
        return Permission::Granted;
#endif
    }

    void ask() override
    {
#if QT_CONFIG(permissions)
        qApp->requestPermission(QMicrophonePermission{}, this,
                                [this](const QPermission &) { emit permissionAnswered(); });
#else
        emit permissionAnswered();
#endif
    }

    bool open() override
    {
        why_.clear();
        const QAudioDevice device = QMediaDevices::defaultAudioInput();
        if (device.isNull()) {
            why_ = QStringLiteral("there is no microphone");
            return false;
        }
        name_ = device.description();
        QAudioFormat format = speechFormat();
        if (!device.isFormatSupported(format))
            format = device.preferredFormat();
        source_ = std::make_unique<QAudioSource>(device, format);
        stream_ = source_->start();
        if (!stream_ || source_->state() == QAudio::StoppedState) {
            why_ = QStringLiteral("the microphone %1 did not open").arg(name_);
            close();
            return false;
        }
        connect(stream_, &QIODevice::readyRead, this, &Microphone::arrived);
        // Queued: whoever hears of it closes it. By then it may be another one.
        const QAudioSource *opened = source_.get();
        connect(opened, &QAudioSource::stateChanged, this, [this, opened](QAudio::State state) {
            if (source_.get() != opened || state != QAudio::StoppedState)
                return;
            why_ = QStringLiteral("the microphone %1 stopped").arg(name_);
            emit lost();
        }, Qt::QueuedConnection);
        return true;
    }

    QByteArray read() override { return stream_ ? stream_->readAll() : QByteArray(); }

    void close() override
    {
        stream_ = nullptr;
        if (!source_)
            return;
        source_->disconnect(this);
        source_->stop();
        // It may be the one calling
        source_.release()->deleteLater();
    }

    ~DeviceMicrophone() override
    {
        stream_ = nullptr;
        if (source_)
            source_->stop();
    }

    QAudioFormat format() const override { return source_ ? source_->format() : speechFormat(); }
    QString name() const override { return name_; }

private:
    std::unique_ptr<QAudioSource> source_;
    QIODevice *stream_ = nullptr;
    QString name_;
};
#endif

class FileMicrophone : public Microphone
{
public:
    explicit FileMicrophone(const QString &path) : path_(path)
    {
        timer_.setInterval(20);
        connect(&timer_, &QTimer::timeout, this, &Microphone::arrived);
    }

    Permission permission() const override { return Permission::Granted; }
    void ask() override { emit permissionAnswered(); }

    bool open() override
    {
        QFile file(path_);
        std::string error;
        std::optional<PcmBuffer> sound;
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = file.readAll();
            sound = PcmBuffer::loadWavFromBytes(reinterpret_cast<const std::uint8_t *>(bytes.constData()),
                                                static_cast<std::size_t>(bytes.size()), &error);
        }
        if (!sound || sound->sampleRate <= 0) {
            why_ = QStringLiteral("CLAY_MICROPHONE_FILE names no WAV file: %1").arg(path_);
            return false;
        }
        format_.setSampleRate(sound->sampleRate);
        format_.setChannelCount(1);
        format_.setSampleFormat(QAudioFormat::Float);
        samples_ = std::move(sound->samples);
        given_ = 0;
        clock_.start();
        timer_.start();
        return true;
    }

    QByteArray read() override
    {
        if (!clock_.isValid())
            return {};
        const qint64 due = clock_.elapsed() * format_.sampleRate() / 1000 - given_;
        if (due <= 0)
            return {};
        QByteArray bytes(due * qsizetype(sizeof(float)), '\0');
        const qint64 left = std::max<qint64>(0, qint64(samples_.size()) - given_);
        std::copy_n(samples_.cbegin() + (qint64(samples_.size()) - left), std::min(due, left),
                    reinterpret_cast<float *>(bytes.data()));
        given_ += due;
        return bytes;
    }

    void close() override
    {
        timer_.stop();
        clock_.invalidate();
    }

    QAudioFormat format() const override { return format_; }
    QString name() const override { return QStringLiteral("the file ") + path_; }

private:
    QString path_;
    QAudioFormat format_ = speechFormat();
    std::vector<float> samples_;
    qint64 given_ = 0;
    QElapsedTimer clock_;
    QTimer timer_;
};

} // namespace

std::unique_ptr<Microphone> Microphone::make()
{
    if (sMaker)
        return sMaker();
    const QString file = qEnvironmentVariable("CLAY_MICROPHONE_FILE");
    if (!file.isEmpty())
        return std::make_unique<FileMicrophone>(file);
#ifdef Q_OS_WASM
    // Never tried in a browser, whose devices are a matter of their own (#216)
    return nullptr;
#else
    return std::make_unique<DeviceMicrophone>();
#endif
}

void Microphone::setMaker(Maker maker)
{
    sMaker = std::move(maker);
}

} // namespace clay::sound
