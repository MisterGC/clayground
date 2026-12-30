// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "ear_mixer.h"

#include <QtEndian>

#include <algorithm>
#include <cmath>

namespace clay::sound {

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
    , ears_(outputRate)
{
}

bool EarMixer::atEnd() const
{
    return at_ > double(voice_.samples.size()) + Ears::FAR_SECONDS * voice_.rate + 2.0;
}

float EarMixer::sampleAt(double at) const
{
    const double whole = std::floor(at);
    const auto middle = static_cast<std::ptrdiff_t>(whole);
    const auto value = [this](std::ptrdiff_t i) {
        return i < 0 || i >= std::ptrdiff_t(voice_.samples.size()) ? 0.0f : voice_.samples[size_t(i)];
    };
    return betweenSamples(value(middle - 1), value(middle), value(middle + 1), value(middle + 2), float(at - whole));
}

void EarMixer::render(float *stereo, int frames, float pan, float volume)
{
    for (int i = 0; i < frames; ++i, at_ += step_)
        ears_.hear([this](double seconds) { return sampleAt(at_ - seconds * voice_.rate); },
                   pan, volume, stereo[2 * i], stereo[2 * i + 1]);
}

} // namespace clay::sound
