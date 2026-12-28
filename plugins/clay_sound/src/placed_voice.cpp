// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "placed_voice.h"

#include "audio_devices.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QCoreApplication>
#include <QIODevice>
#include <QMediaDevices>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace clay::sound {

namespace {

constexpr int BUFFER_MS = 100;
// A device that takes nothing would leave whoever waits for the end waiting
constexpr int PATIENCE_MS = 3000;

std::atomic<int> streams{ 0 };

// One for all voices, as a voice is a sentence and they come one after the other
QThread *voiceThread()
{
    static QThread *thread = nullptr;
    if (!thread) {
        thread = new QThread;
        thread->setObjectName(QStringLiteral("speech"));
        thread->start(QThread::HighPriority);
        QObject::connect(QCoreApplication::instance(), &QObject::destroyed, thread, [] {
            thread->quit();
            thread->wait();
            delete thread;
            thread = nullptr;
        }, Qt::DirectConnection);
    }
    return thread;
}

} // namespace

class PlacedVoice::Worker : public QIODevice
{
    Q_OBJECT

public:
    Worker(Mono voice, std::shared_ptr<Shared> shared)
        : voice_(std::move(voice))
        , shared_(std::move(shared))
    {
    }
    // First the device, which may be reading at this moment
    ~Worker() override { close(); }

    void begin(const QAudioDevice &device)
    {
        QAudioFormat format;
        format.setSampleRate(voice_.rate);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Int16);
        if (!device.isFormatSupported(format))
            format.setSampleRate(device.preferredFormat().sampleRate());
        if (device.isNull() || !device.isFormatSupported(format)) {
            end(false, false, QStringLiteral("no output device plays two channels"));
            return;
        }
        const double seconds = voice_.seconds();
        mixer_ = std::make_unique<EarMixer>(std::move(voice_), format.sampleRate());
        open(QIODevice::ReadOnly);
        sink_ = new QAudioSink(device, format);
        ++streams;
        sink_->setBufferSize(format.bytesForDuration(BUFFER_MS * 1000));
        connect(sink_, &QAudioSink::stateChanged, this, [this](QAudio::State state) {
            if (state == QAudio::StoppedState)
                end(false, heard_, QStringLiteral("the output device stopped"));
        }, Qt::QueuedConnection);
        sink_->start(this);
        if (sink_->state() == QAudio::StoppedState) {
            end(false, false, QStringLiteral("the output device did not open"));
            return;
        }
        QTimer::singleShot(int(seconds * 1000) + PATIENCE_MS, this, [this] {
            end(false, heard_, QStringLiteral("the output device plays nothing"));
        });
    }

signals:
    void ended(bool toTheEnd, bool opened, const QString &why);

protected:
    // From whichever thread the platform asks in
    qint64 readData(char *data, qint64 most) override
    {
        const int frames = int(std::min<qint64>(most / 4, 8192));
        if (frames <= 0)
            return 0;
        mixed_.resize(size_t(frames) * 2);
        mixer_->render(mixed_.data(), frames, shared_->pan, shared_->volume);
        auto *out = reinterpret_cast<qint16 *>(data);
        for (size_t i = 0; i < mixed_.size(); ++i)
            out[i] = qint16(std::lround(std::clamp(mixed_[i], -1.0f, 1.0f) * 32767.0f));
        heard_ = true;
        shared_->positionMs = qint64(mixer_->seconds() * 1000);
        if (mixer_->atEnd() && !last_.exchange(true))
            // What is in the device's buffer is still to be heard
            QMetaObject::invokeMethod(this, [this] {
                QTimer::singleShot(BUFFER_MS, this, [this] { end(true, true, {}); });
            }, Qt::QueuedConnection);
        return qint64(frames) * 4;
    }
    qint64 writeData(const char *, qint64) override { return -1; }
    qint64 bytesAvailable() const override { return 65536 + QIODevice::bytesAvailable(); }
    bool isSequential() const override { return true; }

private:
    // Not stop(), which is also what the destructor of a running one does: with
    // Qt 6.11.3 on Android the stream then waits to have played its buffer, keeps
    // itself until it hears of that and never does. 40 sentences later the system
    // gave the app no more (#771). What there was to hear has been heard by now.
    void close()
    {
        if (!sink_)
            return;
        sink_->disconnect(this);
        sink_->reset();
        // It may be the one calling
        std::exchange(sink_, nullptr)->deleteLater();
        --streams;
    }

    void end(bool toTheEnd, bool opened, const QString &why)
    {
        if (std::exchange(done_, true))
            return;
        close();
        emit ended(toTheEnd, opened, why);
    }

    Mono voice_;
    std::shared_ptr<Shared> shared_;
    std::unique_ptr<EarMixer> mixer_;
    QAudioSink *sink_ = nullptr;
    std::vector<float> mixed_;
    std::atomic<bool> heard_{ false };
    std::atomic<bool> last_{ false };
    bool done_ = false;
};

PlacedVoice::PlacedVoice(Mono voice, QObject *parent)
    : QObject(parent)
    , lengthMs_(qint64(voice.seconds() * 1000))
{
    worker_ = new Worker(std::move(voice), shared_);
    worker_->moveToThread(voiceThread());
    connect(worker_, &Worker::ended, this, &PlacedVoice::ended, Qt::QueuedConnection);
}

PlacedVoice::~PlacedVoice()
{
    // Silent from now on, whenever the thread gets to it
    shared_->volume = 0.0f;
    worker_->disconnect(this);
    worker_->deleteLater();
}

void PlacedVoice::play()
{
    // Asked here: the list of devices is the app's
    primeAudioDevices();
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    QMetaObject::invokeMethod(worker_, [worker = worker_, device] { worker->begin(device); }, Qt::QueuedConnection);
}

int PlacedVoice::openStreams()
{
    return streams;
}

qint64 PlacedVoice::positionMs() const
{
    return std::min(lengthMs_, shared_->positionMs.load());
}

} // namespace clay::sound

#include "placed_voice.moc"
