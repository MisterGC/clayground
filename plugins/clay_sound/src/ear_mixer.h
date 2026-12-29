// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What the two ears of somebody hear of a voice beside them (#763). Three
// things tell a side: the far ear hears it a moment later, weaker, and dull,
// as the head is in between. Plain arithmetic, so a test needs no device.

#ifndef CLAY_SOUND_EAR_MIXER_H
#define CLAY_SOUND_EAR_MIXER_H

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
    // How much later the far ear hears what is right beside the head
    static constexpr double FAR_SECONDS = 0.00065;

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
    float follow_;
    float dull_;
    float pan_ = 0.0f;
    float volume_ = 0.0f;
    bool begun_ = false;
    float left_ = 0.0f;     // what the dull ear heard last
    float right_ = 0.0f;
};

} // namespace clay::sound

#endif // CLAY_SOUND_EAR_MIXER_H
