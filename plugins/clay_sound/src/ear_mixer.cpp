// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "ear_mixer.h"

#include <QtEndian>

#include <algorithm>
#include <cmath>

namespace clay::sound {

namespace {
constexpr double PI = 3.14159265358979323846;
constexpr double FOLLOW_SECONDS = 0.02;
// Behind the head, seen from the voice
constexpr float FAR_GAIN = 0.45f;
constexpr double FAR_HZ = 2500.0;
} // namespace

std::optional<Mono> readWav(const QByteArray &wav)
{
    if (wav.size() < 12 || !wav.startsWith("RIFF") || wav.mid(8, 4) != "WAVE")
        return std::nullopt;
    int channels = 0;
    Mono out;
    for (qsizetype at = 12; at + 8 <= wav.size();) {
        const QByteArray name = wav.mid(at, 4);
        const qsizetype size = qFromLittleEndian<quint32>(wav.constData() + at + 4);
        at += 8;
        if (name == "fmt ") {
            if (size < 16 || at + 16 > wav.size())
                return std::nullopt;
            const char *from = wav.constData() + at;
            const auto kind = qFromLittleEndian<quint16>(from);
            channels = qFromLittleEndian<quint16>(from + 2);
            out.rate = int(qFromLittleEndian<quint32>(from + 4));
            const auto bits = qFromLittleEndian<quint16>(from + 14);
            // PCM, by its own name or by that of the longer header
            if ((kind != 1 && kind != 0xfffe) || bits != 16 || channels < 1 || channels > 8
                || out.rate < 4000 || out.rate > 192000)
                return std::nullopt;
        } else if (name == "data") {
            if (!channels)
                return std::nullopt;
            const qsizetype frames = std::min(size, wav.size() - at) / (2 * channels);
            out.samples.resize(size_t(frames));
            const char *from = wav.constData() + at;
            for (float &sample : out.samples) {
                float sum = 0.0f;
                for (int c = 0; c < channels; ++c, from += 2)
                    sum += float(qFromLittleEndian<qint16>(from)) / 32768.0f;
                sample = sum / float(channels);
            }
            if (out.samples.empty())
                return std::nullopt;
            return out;
        }
        at += size + (size & 1);
    }
    return std::nullopt;
}

EarMixer::EarMixer(Mono voice, int outputRate)
    : voice_(std::move(voice))
    , step_(double(voice_.rate) / outputRate)
    , follow_(float(1.0 - std::exp(-1.0 / (FOLLOW_SECONDS * outputRate))))
    , dull_(float(1.0 - std::exp(-2.0 * PI * FAR_HZ / outputRate)))
{
}

bool EarMixer::atEnd() const
{
    return at_ > double(voice_.samples.size()) + FAR_SECONDS * voice_.rate + 2.0;
}

// Between the samples on a curve through the four around it: on a straight line
// a voice of 16 kHz would sound dull, and the more so the more it is delayed
float EarMixer::sampleAt(double at) const
{
    const double whole = std::floor(at);
    const auto part = float(at - whole);
    const auto middle = static_cast<std::ptrdiff_t>(whole);
    const auto value = [this](std::ptrdiff_t i) {
        return i < 0 || i >= std::ptrdiff_t(voice_.samples.size()) ? 0.0f : voice_.samples[size_t(i)];
    };
    const float a = value(middle - 1), b = value(middle), c = value(middle + 1), d = value(middle + 2);
    if (part == 0.0f)
        return b;
    return b + 0.5f * part * (c - a + part * (2.0f * a - 5.0f * b + 4.0f * c - d + part * (3.0f * (b - c) + d - a)));
}

void EarMixer::render(float *stereo, int frames, float pan, float volume)
{
    pan = std::clamp(pan, -1.0f, 1.0f);
    volume = std::clamp(volume, 0.0f, 1.0f);
    if (!begun_) {
        begun_ = true;
        pan_ = pan;
        volume_ = volume;
    }
    const double late = FAR_SECONDS * voice_.rate;
    for (int i = 0; i < frames; ++i, at_ += step_) {
        pan_ += (pan - pan_) * follow_;
        volume_ += (volume - volume_) * follow_;
        // How far each ear is on the side the voice is not on
        const float leftFar = std::max(0.0f, pan_), rightFar = std::max(0.0f, -pan_);
        const float left = sampleAt(at_ - late * leftFar), right = sampleAt(at_ - late * rightFar);
        left_ += (left - left_) * dull_;
        right_ += (right - right_) * dull_;
        const auto heard = [](float bright, float dull, float far) {
            return (bright + (dull - bright) * far) * (1.0f + (FAR_GAIN - 1.0f) * far);
        };
        stereo[2 * i] = heard(left, left_, leftFar) * volume_;
        stereo[2 * i + 1] = heard(right, right_, rightFar) * volume_;
    }
}

} // namespace clay::sound
