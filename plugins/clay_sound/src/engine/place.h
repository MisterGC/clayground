// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// Place — where in the room a set of notes is heard from (#802): whatever
// plays them, they sound as one thing that stands to a side of the listener
// and somewhere near or far. Where that is can change while they ring.
//
// It hears as the voice of a SpeechPlayer that is `placed` does, see ears.h,
// but plays inside the engine: any number of things sound through the one
// output, of which a system gives an app only so many.

#pragma once

#include "ears.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace clay::sound {

class Place
{
public:
    // -1 left .. +1 right, and 0 .. 1. Safe to set while the audio thread
    // renders; the notes follow within some 20 ms, so nothing clicks.
    void setPan(float pan) { pan_.store(std::clamp(pan, -1.0f, 1.0f), std::memory_order_relaxed); }
    void setVolume(float v) { volume_.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); }
    float pan() const { return pan_.load(std::memory_order_relaxed); }
    float volume() const { return volume_.load(std::memory_order_relaxed); }

    // The engine's: adds `frames` stereo frames of what is heard of `mono` to
    // `out`. nullptr is a pass in which no note rang.
    void process(const float *mono, float *out, int frames, int sampleRate);
    // The far ear has not heard the end yet
    bool ringing() const { return left_ > 0; }

private:
    float at(int64_t frame) const { return line_[size_t(frame) & (line_.size() - 1)]; }

    std::atomic<float> pan_{ 0.0f };
    std::atomic<float> volume_{ 1.0f };
    std::unique_ptr<Ears> ears_;
    int rate_ = 0;
    std::vector<float> line_;   // the last samples, a power of two of them
    int64_t now_ = 0;
    int left_ = 0;              // frames until it is quiet after the last note
};

} // namespace clay::sound
