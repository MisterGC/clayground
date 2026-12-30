// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What the two ears of somebody hear of a sound beside them (#763). Three
// things tell a side: the far ear hears it a moment later, weaker, and dull,
// as the head is in between. EarMixer hears a recorded voice this way, and
// Place whatever the engine plays (#802).

#pragma once

#include <algorithm>
#include <cmath>

namespace clay::sound {

// Between b and c on a curve through the four samples: on a straight line a
// sound would be dull, and the more so the more it is delayed.
inline float betweenSamples(float a, float b, float c, float d, float part)
{
    if (part == 0.0f)
        return b;
    return b + 0.5f * part * (c - a + part * (2.0f * a - 5.0f * b + 4.0f * c - d + part * (3.0f * (b - c) + d - a)));
}

class Ears
{
public:
    // How much later the far ear hears what is right beside the head
    static constexpr double FAR_SECONDS = 0.00065;

    explicit Ears(int rate)
        : follow_(float(1.0 - std::exp(-1.0 / (FOLLOW_SECONDS * rate))))
        , dull_(float(1.0 - std::exp(-2.0 * PI * FAR_HZ / rate)))
    {
    }

    // One sample for each ear. `pan` is -1 for the left side to 1 for the right
    // one, and `volume` 0 to 1; both are followed within some 20 ms, so nothing
    // clicks. `ago(seconds)` is the sound that long ago.
    template <typename Ago>
    void hear(const Ago &ago, float pan, float volume, float &left, float &right)
    {
        pan = std::clamp(pan, -1.0f, 1.0f);
        volume = std::clamp(volume, 0.0f, 1.0f);
        if (!begun_) {
            begun_ = true;
            pan_ = pan;
            volume_ = volume;
        }
        pan_ += (pan - pan_) * follow_;
        volume_ += (volume - volume_) * follow_;
        // How far each ear is on the side the sound is not on
        const float leftFar = std::max(0.0f, pan_), rightFar = std::max(0.0f, -pan_);
        const float l = ago(FAR_SECONDS * leftFar), r = ago(FAR_SECONDS * rightFar);
        left_ += (l - left_) * dull_;
        right_ += (r - right_) * dull_;
        left = heard(l, left_, leftFar) * volume_;
        right = heard(r, right_, rightFar) * volume_;
    }

    // What comes next is another sound: it begins at its place and does not
    // come over from where the last one was.
    void rest()
    {
        begun_ = false;
        left_ = right_ = 0.0f;
    }

private:
    static constexpr double PI = 3.14159265358979323846;
    static constexpr double FOLLOW_SECONDS = 0.02;
    // Behind the head, seen from the sound
    static constexpr float FAR_GAIN = 0.45f;
    static constexpr double FAR_HZ = 2500.0;

    static float heard(float bright, float dull, float away)
    {
        return (bright + (dull - bright) * away) * (1.0f + (FAR_GAIN - 1.0f) * away);
    }

    float follow_;
    float dull_;
    float pan_ = 0.0f;
    float volume_ = 0.0f;
    bool begun_ = false;
    float left_ = 0.0f;     // what the dull ear heard last
    float right_ = 0.0f;
};

} // namespace clay::sound
