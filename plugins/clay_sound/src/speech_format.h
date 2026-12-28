// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// What SpeechRecorder does with the bytes a microphone hands over: one
// channel, 16-bit, 16 kHz, which is enough for speech and what a speech
// service wants. Plain functions, so a test needs no microphone.

#ifndef CLAY_SOUND_SPEECH_FORMAT_H
#define CLAY_SOUND_SPEECH_FORMAT_H

#include <QAudioFormat>
#include <QByteArray>

namespace clay::sound {

constexpr int SPEECH_RATE = 16000;

QAudioFormat speechFormat();

// Samples of any format as speechFormat(): the channels averaged and the
// rate changed. Empty for a format that is not valid.
QByteArray toSpeech(const QByteArray &samples, const QAudioFormat &format);

// A WAV file of samples in speechFormat().
QByteArray speechWav(const QByteArray &speech);

// How loud speechFormat() samples are, in dBFS: 0 is the loudest there can be.
// -100 stands for silence, and for no samples.
struct Loudness
{
    double average = -100.0;    // RMS over all of it
    double peak = -100.0;
};
Loudness loudnessOf(const QByteArray &speech);

// The loudest sample, 0 to 1.
double peakOf(const QByteArray &samples, const QAudioFormat &format);

} // namespace clay::sound

#endif // CLAY_SOUND_SPEECH_FORMAT_H
