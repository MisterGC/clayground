// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// One voice that is heard from a side (#763). Qt's media player reads seconds
// ahead, so a head that turns would hear it a sentence later; this one plays the
// samples itself and follows within some 100 ms. It does so in a thread of its
// own, for an app that is busy for a moment, loading a scene for instance, must
// not cut the voice.

#ifndef CLAY_SOUND_PLACED_VOICE_H
#define CLAY_SOUND_PLACED_VOICE_H

#include "ear_mixer.h"

#include <QObject>

#include <atomic>
#include <memory>

namespace clay::sound {

class PlacedVoice : public QObject
{
    Q_OBJECT

public:
    explicit PlacedVoice(Mono voice, QObject *parent = nullptr);
    ~PlacedVoice() override;

    void play();
    void setPan(float pan) { shared_->pan = pan; }
    void setVolume(float volume) { shared_->volume = volume; }

    qint64 lengthMs() const { return lengthMs_; }
    qint64 positionMs() const;

    // How many voices have the output device at this moment. A system gives an app
    // only so many streams, Android 40, and after that it is silent.
    static int openStreams();

signals:
    // Once. `opened` is false when no device took it and nothing was heard.
    void ended(bool toTheEnd, bool opened, const QString &why);

private:
    struct Shared
    {
        std::atomic<float> pan{ 0.0f };
        std::atomic<float> volume{ 1.0f };
        std::atomic<qint64> positionMs{ 0 };
    };
    class Worker;

    std::shared_ptr<Shared> shared_ = std::make_shared<Shared>();
    Worker *worker_;
    qint64 lengthMs_;
};

} // namespace clay::sound

#endif // CLAY_SOUND_PLACED_VOICE_H
