// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A voice as the two ears of somebody hear it who has it beside them (#763),
// see engine/ears.h. Plain arithmetic, so a test needs no device.

#ifndef CLAY_SOUND_EAR_MIXER_H
#define CLAY_SOUND_EAR_MIXER_H

#include "engine/ears.h"

#include <QByteArray>

#include <optional>
#include <vector>

namespace clay::sound {

struct Mono
{
    int rate = 0;
    std::vector<float> samples;
    double seconds() const { return rate ? double(samples.size()) / rate : 0.0; }
};

// The samples of a WAV of 16 bit, its channels averaged. Nothing for any other
// file. The lengths in it are not trusted: a service that writes while it
// speaks does not know them yet.
std::optional<Mono> readWav(const QByteArray &wav);

class EarMixer
{
public:
    EarMixer(Mono voice, int outputRate);

    // Fills left and right in turn. `pan` is -1 for the left side to 1 for the
    // right one, and `volume` 0 to 1; both are followed within some 20 ms, so
    // nothing clicks. After the voice's end it fills in silence.
    void render(float *stereo, int frames, float pan, float volume);
    bool atEnd() const;
    double seconds() const { return at_ / voice_.rate; }

private:
    float sampleAt(double at) const;

    Mono voice_;
    double step_;           // of the voice's samples for each one that goes out
    double at_ = 0.0;
    Ears ears_;
};

} // namespace clay::sound

#endif // CLAY_SOUND_EAR_MIXER_H
