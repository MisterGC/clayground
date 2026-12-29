// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "speech_format.h"

#include <QtEndian>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <vector>

namespace clay::sound {

namespace {

std::vector<float> toMono(const QByteArray &samples, const QAudioFormat &format)
{
    const int channels = format.channelCount();
    const int step = format.bytesPerSample();
    const qsizetype frames = samples.size() / format.bytesPerFrame();
    std::vector<float> mono(static_cast<size_t>(frames));
    const char *at = samples.constData();
    for (float &out : mono) {
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c, at += step)
            sum += format.normalizedSampleValue(at);
        out = sum / static_cast<float>(channels);
    }
    return mono;
}

double decibel(double value)
{
    return value > 1e-5 ? 20.0 * std::log10(value) : -100.0;
}

} // namespace

QAudioFormat speechFormat()
{
    QAudioFormat format;
    format.setSampleRate(SPEECH_RATE);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    return format;
}

QByteArray toSpeech(const QByteArray &samples, const QAudioFormat &format)
{
    if (!format.isValid())
        return {};
    if (format == speechFormat())
        return samples.left(samples.size() & ~qsizetype(1));

    const std::vector<float> mono = toMono(samples, format);
    const double step = double(format.sampleRate()) / SPEECH_RATE;
    const auto count = static_cast<qsizetype>(std::floor(double(mono.size()) / step));
    QByteArray speech(count * 2, Qt::Uninitialized);
    auto *out = reinterpret_cast<qint16 *>(speech.data());

    // Going down, each sample is a weighted average over what lies around it,
    // a windowed sinc: what 16 kHz cannot hold would come back as other tones.
    // The weights come from a table, or a minute from a 48 kHz microphone
    // would hold up the app for seconds.
    const double cutoff = std::min(1.0, 1.0 / step) * 0.92;
    const double reach = 16.0 / cutoff;
    constexpr int TABLE = 8192;
    std::vector<double> table(TABLE + 2, 0.0);
    for (int i = 0; i <= TABLE; ++i) {
        const double x = reach * i / TABLE;
        const double angle = M_PI * x * cutoff;
        const double sinc = i == 0 ? 1.0 : std::sin(angle) / angle;
        table[size_t(i)] = sinc * (0.5 + 0.5 * std::cos(M_PI * i / TABLE));
    }
    const auto size = static_cast<qsizetype>(mono.size());
    for (qsizetype i = 0; i < count; ++i) {
        const double middle = double(i) * step;
        const auto first = std::max<qsizetype>(0, static_cast<qsizetype>(std::ceil(middle - reach)));
        const auto last = std::min(size - 1, static_cast<qsizetype>(std::floor(middle + reach)));
        double sum = 0.0, weights = 0.0;
        for (qsizetype k = first; k <= last; ++k) {
            const double at = std::abs(double(k) - middle) / reach * TABLE;
            const auto cell = static_cast<size_t>(at);
            const double weight = table[cell] + (table[cell + 1] - table[cell]) * (at - double(cell));
            sum += weight * mono[static_cast<size_t>(k)];
            weights += weight;
        }
        const double value = weights != 0.0 ? sum / weights : 0.0;
        out[i] = static_cast<qint16>(std::lround(std::clamp(value, -1.0, 1.0) * 32767.0));
    }
    return speech;
}

QByteArray speechWav(const QByteArray &speech)
{
    QByteArray wav;
    wav.reserve(44 + speech.size());
    auto number = [&wav](auto value) {
        value = qToLittleEndian(value);
        wav.append(reinterpret_cast<const char *>(&value), sizeof value);
    };
    wav.append("RIFF");
    number(quint32(36 + speech.size()));
    wav.append("WAVEfmt ");
    number(quint32(16));
    number(quint16(1));                     // PCM
    number(quint16(1));                     // one channel
    number(quint32(SPEECH_RATE));
    number(quint32(SPEECH_RATE * 2));
    number(quint16(2));
    number(quint16(16));
    wav.append("data");
    number(quint32(speech.size()));
    wav.append(speech);
    return wav;
}

Loudness loudnessOf(const QByteArray &speech)
{
    const auto *at = reinterpret_cast<const qint16 *>(speech.constData());
    const qsizetype count = speech.size() / 2;
    if (count == 0)
        return {};
    double sum = 0.0, peak = 0.0;
    for (qsizetype i = 0; i < count; ++i) {
        const double value = at[i] / 32768.0;
        sum += value * value;
        peak = std::max(peak, std::abs(value));
    }
    return { decibel(std::sqrt(sum / double(count))), decibel(peak) };
}

double peakOf(const QByteArray &samples, const QAudioFormat &format)
{
    if (!format.isValid())
        return 0.0;
    const int step = format.bytesPerSample();
    double peak = 0.0;
    for (qsizetype at = 0; at + step <= samples.size(); at += step)
        peak = std::max(peak, double(std::abs(format.normalizedSampleValue(samples.constData() + at))));
    return std::min(1.0, peak);
}

} // namespace clay::sound
