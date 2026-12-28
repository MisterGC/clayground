// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// SpeechRecorder and SpeechPlayer (#760) without a microphone and without a
// sound: a made-up microphone, a WAV file spoken in its place, and playback at
// volume 0 (CLAY_SOUND_MUTE).

#include "ear_mixer.h"
#include "engine/pcm_buffer.h"
#include "microphone.h"
#include "placed_voice.h"
#include "speech_format.h"
#include "speech_player.h"
#include "speech_recorder.h"
#include "speech_state.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QGuiApplication>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QTemporaryDir>
#include <QtMath>
#include <QtTest/QtTest>

#include <cmath>
#include <utility>

using namespace clay::sound;

namespace {

QByteArray tone(double hz, double seconds, int rate, double loud = 0.5)
{
    QByteArray bytes(qsizetype(seconds * rate) * 2, '\0');
    auto *out = reinterpret_cast<qint16 *>(bytes.data());
    for (qsizetype i = 0; i < bytes.size() / 2; ++i)
        out[i] = qint16(std::lround(loud * 32767 * std::sin(2 * M_PI * hz * double(i) / rate)));
    return bytes;
}

// How much of a tone there is, as its amplitude, away from the ends
double amount(const QByteArray &speech, double hz)
{
    const auto *at = reinterpret_cast<const qint16 *>(speech.constData());
    const qsizetype first = 800, last = speech.size() / 2 - 800;
    double re = 0, im = 0;
    for (qsizetype i = first; i < last; ++i) {
        re += at[i] / 32767.0 * std::cos(2 * M_PI * hz * double(i) / SPEECH_RATE);
        im += at[i] / 32767.0 * std::sin(2 * M_PI * hz * double(i) / SPEECH_RATE);
    }
    return 2 * std::hypot(re, im) / double(last - first);
}

// Hands over what the test says, when it says so
class MadeUp : public Microphone
{
public:
    static inline MadeUp *last = nullptr;
    static inline Permission allowed = Permission::Granted;
    static inline Permission answer = Permission::Granted;
    static inline bool works = true;

    MadeUp() { last = this; }
    Permission permission() const override { return allowed; }
    void ask() override { ++asked; }
    void answerNow() { allowed = answer; emit permissionAnswered(); }
    bool open() override
    {
        why_ = QStringLiteral("made up not to open");
        isOpen = works;
        return works;
    }
    QByteArray read() override { return std::exchange(waiting, {}); }
    void close() override { isOpen = false; }
    QAudioFormat format() const override { return speechFormat(); }
    QString name() const override { return QStringLiteral("made up"); }
    void say(const QByteArray &bytes) { waiting += bytes; emit arrived(); }
    void breakDown() { why_ = QStringLiteral("unplugged"); emit lost(); }

    int asked = 0;
    bool isOpen = false;
    QByteArray waiting;
};

} // namespace

class SpeechTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void aToneStaysWhatItIs_data();
    void aToneStaysWhatItIs();
    void whatDoesNotFitIsNotHeardAsAnotherTone();
    void aWavIsReadBack();
    void loudnessIsMeasured();

    void recordsWhileItIsHeld();
    void cancelForgets();
    void asksOnceAndRecordsOnTheNextPress();
    void withoutThePermissionItSaysSo();
    void aMicrophoneThatFailsIsClosed();
    void oneRecorderAtATime();
    void endsByItselfAfterTheLongestTime();
    void leavingTheAppClosesIt();
    void aRecorderThatGoesClosesIt();
    void silenceIsLogged();
    void aFileSpeaksInstead();

    void playsToTheEnd();
    void whatWasStoppedDidNotEnd();
    void whatCannotBePlayedSaysWhy();
    void aNewSoundStopsTheOldOne();
    void aQueueAndANewSoundEndOnceEach();
    void stopFromPlayingChangedLeavesNothing();
    void stopWhileOneSoundReplacesAnother();
    void aHandlerThatAlwaysPlaysIsNotAskedForever();
    void aVolumeOfZeroIsTold();

    void aWavOfAnyServiceIsRead();
    void whatIsNoWavIsNotPlaced();
    void theFarEarHearsItLaterAndWeaker();
    void fromTheMiddleNothingIsChanged();
    void aHeadThatTurnsMakesNoClick();
    void aPlacedVoicePlaysToItsEnd();
    void aPlacedVoiceGivesTheDeviceBack();
};

void SpeechTest::initTestCase()
{
    qputenv("CLAY_SOUND_MUTE", "1");
}

void SpeechTest::init()
{
    MadeUp::allowed = MadeUp::answer = Microphone::Permission::Granted;
    MadeUp::works = true;
    Microphone::setMaker([] { return std::make_unique<MadeUp>(); });
    SpeechHub::instance().setVolumeReader({});
    QVERIFY(!SpeechHub::instance().recording());
    QVERIFY(!SpeechHub::instance().playing());
}

void SpeechTest::aToneStaysWhatItIs_data()
{
    QTest::addColumn<int>("rate");
    QTest::addColumn<int>("channels");
    QTest::newRow("as it is") << 16000 << 1;
    QTest::newRow("48 kHz, two channels") << 48000 << 2;
    QTest::newRow("44.1 kHz") << 44100 << 1;
    QTest::newRow("8 kHz") << 8000 << 1;
}

void SpeechTest::aToneStaysWhatItIs()
{
    QFETCH(int, rate);
    QFETCH(int, channels);
    QAudioFormat format = speechFormat();
    format.setSampleRate(rate);
    format.setChannelCount(channels);
    const QByteArray one = tone(1000, 1.0, rate);
    QByteArray all;
    for (qsizetype i = 0; i < one.size(); i += 2)
        for (int c = 0; c < channels; ++c)
            all += one.mid(i, 2);
    const QByteArray speech = toSpeech(all, format);
    QVERIFY2(qAbs(speech.size() / 2 - SPEECH_RATE) <= 1, qPrintable(QString::number(speech.size() / 2)));
    const double heard = amount(speech, 1000);
    QVERIFY2(qAbs(heard - 0.5) < 0.01, qPrintable(QString::number(heard)));
}

void SpeechTest::whatDoesNotFitIsNotHeardAsAnotherTone()
{
    // 11 kHz would come back as 5 kHz
    QAudioFormat format = speechFormat();
    format.setSampleRate(48000);
    const QByteArray speech = toSpeech(tone(11000, 1.0, 48000), format);
    const double heard = amount(speech, 5000);
    QVERIFY2(heard < 0.005, qPrintable(QString::number(heard)));
}

void SpeechTest::aWavIsReadBack()
{
    const QByteArray wav = speechWav(tone(500, 0.25, SPEECH_RATE));
    const auto read = PcmBuffer::loadWavFromBytes(reinterpret_cast<const std::uint8_t *>(wav.constData()),
                                                  size_t(wav.size()));
    QVERIFY(read);
    QCOMPARE(read->sampleRate, SPEECH_RATE);
    QCOMPARE(read->samples.size(), size_t(4000));
}

void SpeechTest::loudnessIsMeasured()
{
    const Loudness half = loudnessOf(tone(1000, 1.0, SPEECH_RATE, 0.5));
    QVERIFY(qAbs(half.peak + 6.0) < 0.1);
    QVERIFY(qAbs(half.average + 9.0) < 0.1);
    QCOMPARE(loudnessOf(QByteArray(3200, '\0')).peak, -100.0);
    QCOMPARE(loudnessOf({}).average, -100.0);
}

void SpeechTest::recordsWhileItIsHeld()
{
    SpeechRecorder recorder;
    QSignalSpy recorded(&recorder, &SpeechRecorder::recorded);
    MadeUp *mic = MadeUp::last;
    QVERIFY2(!mic->isOpen, "nothing listens before start()");
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression(
        "^speech: recorded 1\\.0 s in \\d+\\.\\d s from made up, loudness -9 dBFS, peak -6 dBFS, "
        "device volume not known$"));
    QVERIFY(recorder.start());
    QVERIFY(recorder.recording() && mic->isOpen && SpeechHub::instance().recording());
    mic->say(tone(1000, 0.75, SPEECH_RATE));
    QVERIFY(qAbs(recorder.level() - 0.5) < 0.01);
    QCOMPARE(recorder.duration(), 750);
    mic->waiting = tone(1000, 0.25, SPEECH_RATE);     // not told of yet
    recorder.stop();
    QVERIFY(!recorder.recording() && !mic->isOpen && !SpeechHub::instance().recording());
    QCOMPARE(recorded.count(), 1);
    QCOMPARE(recorded.at(0).at(0).toByteArray().size(), 44 + 32000);
    QCOMPARE(recorder.wav().size(), 44 + 32000);
    QCOMPARE(recorder.level(), 0.0);
    recorder.stop();
    QCOMPARE(recorded.count(), 1);
}

void SpeechTest::cancelForgets()
{
    SpeechRecorder recorder;
    QSignalSpy recorded(&recorder, &SpeechRecorder::recorded);
    QVERIFY(recorder.start());
    MadeUp::last->say(tone(1000, 0.5, SPEECH_RATE));
    recorder.cancel();
    QVERIFY(!recorder.recording() && !MadeUp::last->isOpen);
    QCOMPARE(recorded.count(), 0);
    QVERIFY(recorder.wav().isEmpty());
}

void SpeechTest::asksOnceAndRecordsOnTheNextPress()
{
    MadeUp::allowed = Microphone::Permission::Undecided;
    SpeechRecorder recorder;
    QSignalSpy told(&recorder, &SpeechRecorder::permissionChanged);
    QCOMPARE(recorder.permission(), "undecided");
    QCOMPARE(MadeUp::last->asked, 0);
    QVERIFY(!recorder.start());
    QVERIFY(!recorder.start());
    QCOMPARE(MadeUp::last->asked, 1);
    MadeUp::last->answerNow();
    QCOMPARE(told.count(), 1);
    QCOMPARE(recorder.permission(), "granted");
    QVERIFY2(!recorder.recording() && !MadeUp::last->isOpen, "the answer alone records nothing");
    QVERIFY(recorder.start());
    recorder.cancel();
}

void SpeechTest::withoutThePermissionItSaysSo()
{
    MadeUp::allowed = Microphone::Permission::Undecided;
    MadeUp::answer = Microphone::Permission::Denied;
    SpeechRecorder recorder;
    QSignalSpy failed(&recorder, &SpeechRecorder::failed);
    QVERIFY(!recorder.start());
    MadeUp::last->answerNow();
    QCOMPARE(recorder.permission(), "denied");
    QVERIFY(recorder.error().contains("not allowed"));
    QVERIFY(!recorder.start());
    QCOMPARE(failed.count(), 1);
    QVERIFY(!MadeUp::last->isOpen);
}

void SpeechTest::aMicrophoneThatFailsIsClosed()
{
    SpeechRecorder recorder;
    QSignalSpy failed(&recorder, &SpeechRecorder::failed);
    MadeUp::works = false;
    QVERIFY(!recorder.start());
    QCOMPARE(recorder.error(), "made up not to open");
    QVERIFY(!SpeechHub::instance().recording());
    MadeUp::works = true;
    QVERIFY(recorder.start());
    QCOMPARE(recorder.error(), "");
    MadeUp::last->breakDown();
    QVERIFY(!recorder.recording() && !MadeUp::last->isOpen && !SpeechHub::instance().recording());
    QCOMPARE(failed.count(), 2);
    QCOMPARE(recorder.error(), "unplugged");
    // Nothing arrived at all
    QVERIFY(recorder.start());
    recorder.stop();
    QCOMPARE(failed.count(), 3);
}

void SpeechTest::oneRecorderAtATime()
{
    SpeechRecorder one, two;
    QVERIFY(one.start());
    QVERIFY(!two.start());
    QVERIFY(two.error().contains("something else"));
    two.stop();
    QVERIFY2(SpeechHub::instance().recording(), "the other one goes on");
    one.cancel();
    QVERIFY(two.start());
    two.cancel();
}

void SpeechTest::endsByItselfAfterTheLongestTime()
{
    SpeechRecorder recorder;
    recorder.setMaxDuration(100);
    QSignalSpy recorded(&recorder, &SpeechRecorder::recorded);
    QVERIFY(recorder.start());
    MadeUp::last->say(tone(1000, 0.1, SPEECH_RATE));
    QTRY_COMPARE(recorded.count(), 1);
    QVERIFY(!MadeUp::last->isOpen);
}

void SpeechTest::leavingTheAppClosesIt()
{
    SpeechRecorder recorder;
    QSignalSpy recorded(&recorder, &SpeechRecorder::recorded);
    QVERIFY(recorder.start());
    MadeUp::last->say(tone(1000, 0.1, SPEECH_RATE));
    emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);
    QVERIFY(!recorder.recording() && !MadeUp::last->isOpen);
    QCOMPARE(recorded.count(), 0);
}

void SpeechTest::aRecorderThatGoesClosesIt()
{
    auto recorder = std::make_unique<SpeechRecorder>();
    QVERIFY(recorder->start());
    recorder.reset();
    QVERIFY(!SpeechHub::instance().recording());
}

void SpeechTest::silenceIsLogged()
{
    SpeechRecorder recorder;
    QVERIFY(recorder.start());
    MadeUp::last->say(QByteArray(3200, '\0'));
    QTest::ignoreMessage(QtWarningMsg, "speech: the recording is silence and nothing else");
    recorder.stop();
    QCOMPARE(recorder.peak(), -100.0);
}

void SpeechTest::aFileSpeaksInstead()
{
    QTemporaryDir folder;
    QFile file(folder.filePath("question.wav"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(speechWav(tone(700, 0.2, SPEECH_RATE)));
    file.close();
    Microphone::setMaker({});
    qputenv("CLAY_MICROPHONE_FILE", file.fileName().toUtf8());
    SpeechRecorder recorder;
    QCOMPARE(recorder.permission(), "granted");
    QVERIFY(recorder.start());
    QTRY_VERIFY(recorder.duration() > 300);
    recorder.stop();
    QVERIFY(qAbs(recorder.peak() + 6.0) < 0.2);
    QVERIFY(amount(recorder.wav().mid(44, 6400), 700) > 0.45);

    qputenv("CLAY_MICROPHONE_FILE", "/nowhere.wav");
    SpeechRecorder without;
    QVERIFY(!without.start());
    QVERIFY(without.error().contains("/nowhere.wav"));
    qunsetenv("CLAY_MICROPHONE_FILE");
}

void SpeechTest::playsToTheEnd()
{
    SpeechPlayer player;
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    QTest::ignoreMessage(QtInfoMsg, "speech: played 0.3 s to its end, device volume not known");
    player.play(speechWav(tone(440, 0.3, SPEECH_RATE)));
    QVERIFY(player.playing() && SpeechHub::instance().playing());
    QCOMPARE(player.findChild<QAudioOutput *>()->volume(), 0.0f);
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(finished.at(0).at(0).toBool(), true);
    QVERIFY(!player.playing() && !SpeechHub::instance().playing());
    QCOMPARE(player.error(), "");

    // A file, and the same player once more
    player.setSource(QUrl::fromLocalFile(CLAY_SOUND_DEMO_WAV));
    player.play();
    QTRY_COMPARE(finished.count(), 2);
    QCOMPARE(finished.at(1).at(0).toBool(), true);
}

void SpeechTest::whatWasStoppedDidNotEnd()
{
    SpeechPlayer player;
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    player.play(speechWav(tone(440, 2.0, SPEECH_RATE)));
    QTest::qWait(100);
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("^speech: playback stopped after "));
    player.stop();
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.at(0).at(0).toBool(), false);
    player.stop();
    QTest::qWait(50);
    QCOMPARE(finished.count(), 1);
}

void SpeechTest::whatCannotBePlayedSaysWhy()
{
    SpeechPlayer player;
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    player.play();
    QCOMPARE(finished.count(), 0);
    QTRY_COMPARE(finished.count(), 1);
    QVERIFY(player.error().contains("nothing to play"));
    player.setSource(QUrl::fromLocalFile("/nowhere.wav"));
    player.play();
    QTRY_COMPARE(finished.count(), 2);
    QVERIFY(!player.error().isEmpty());
    player.play(QByteArray("this is no sound"));
    QTRY_COMPARE(finished.count(), 3);
    QVERIFY(!player.error().isEmpty());
    for (const auto &end : finished)
        QCOMPARE(end.at(0).toBool(), false);
    player.play(speechWav(tone(440, 0.1, SPEECH_RATE)));
    QCOMPARE(player.error(), "");
    QTRY_COMPARE(finished.count(), 4);
    QVERIFY(!SpeechHub::instance().playing());
}

void SpeechTest::aNewSoundStopsTheOldOne()
{
    SpeechPlayer player;
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    player.play(speechWav(tone(440, 3.0, SPEECH_RATE)));
    player.play(speechWav(tone(440, 0.2, SPEECH_RATE)));
    QCOMPARE(finished.count(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 2, 2500);
    QCOMPARE(finished.at(0).at(0).toBool(), false);
    QCOMPARE(finished.at(1).at(0).toBool(), true);
}

void SpeechTest::aQueueAndANewSoundEndOnceEach()
{
    SpeechPlayer player;
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    bool queued = true;
    connect(&player, &SpeechPlayer::finished, this, [&] {
        if (std::exchange(queued, false))
            player.play(speechWav(tone(440, 3.0, SPEECH_RATE)));
    });
    player.play(speechWav(tone(440, 3.0, SPEECH_RATE)));
    QTest::qWait(50);
    // The one asked for last is the one that plays: 0.2 s, not 3
    player.play(speechWav(tone(440, 0.2, SPEECH_RATE)));
    QVERIFY(player.playing());
    QCOMPARE(player.findChildren<QMediaPlayer *>(Qt::FindDirectChildrenOnly).size(), 2);    // the old one is on its way out
    QTRY_VERIFY_WITH_TIMEOUT(!player.playing(), 2000);
    QCOMPARE(finished.count(), 3);
    QCOMPARE(finished.at(0).at(0).toBool(), false);
    QCOMPARE(finished.at(1).at(0).toBool(), false);
    QCOMPARE(finished.at(2).at(0).toBool(), true);
    QVERIFY(!SpeechHub::instance().playing());
    QTest::qWait(50);
    QCOMPARE(finished.count(), 3);
    QVERIFY(player.findChildren<QMediaPlayer *>(Qt::FindDirectChildrenOnly).isEmpty());
}

void SpeechTest::stopFromPlayingChangedLeavesNothing()
{
    SpeechPlayer player;
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    connect(&player, &SpeechPlayer::playingChanged, this, [&] {
        if (player.playing()) player.stop();
    });
    player.play(speechWav(tone(440, 0.2, SPEECH_RATE)));
    QVERIFY(!player.playing() && !SpeechHub::instance().playing());
    QTest::qWait(400);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.at(0).at(0).toBool(), false);
    QVERIFY(!player.playing() && !SpeechHub::instance().playing());
    QVERIFY(player.findChildren<QMediaPlayer *>(Qt::FindDirectChildrenOnly).isEmpty());
}

void SpeechTest::stopWhileOneSoundReplacesAnother()
{
    SpeechPlayer player;
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    bool first = true;
    connect(&player, &SpeechPlayer::finished, this, [&] {
        if (std::exchange(first, false)) player.stop();
    });
    player.play(speechWav(tone(440, 2.0, SPEECH_RATE)));
    player.play(speechWav(tone(440, 2.0, SPEECH_RATE)));
    QCOMPARE(finished.count(), 2);
    QVERIFY(!player.playing() && !SpeechHub::instance().playing());
}

void SpeechTest::aHandlerThatAlwaysPlaysIsNotAskedForever()
{
    SpeechPlayer player;
    bool on = true;
    connect(&player, &SpeechPlayer::finished, this, [&] {
        if (on) player.play(speechWav(tone(440, 2.0, SPEECH_RATE)));
    });
    player.play(speechWav(tone(440, 2.0, SPEECH_RATE)));
    QTest::ignoreMessage(QtWarningMsg, "speech: a handler of finished plays a sound each time one was "
                                       "replaced; it should do so only when toTheEnd is true");
    player.play(speechWav(tone(440, 2.0, SPEECH_RATE)));
    QVERIFY(player.playing());
    on = false;
    player.stop();
    QVERIFY(!player.playing() && !SpeechHub::instance().playing());
}

void SpeechTest::aVolumeOfZeroIsTold()
{
    qreal loud = 0.4;
    auto &hub = SpeechHub::instance();
    hub.setVolumeReader([&loud] { return loud; });
    SpeechState state;
    QCOMPARE(state.deviceVolume(), 0.4);
    QVERIFY(!state.silenced());
    QSignalSpy changed(&state, &SpeechState::deviceVolumeChanged);
    loud = 0.0;
    QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 3000);
    QVERIFY(state.silenced());

    SpeechPlayer player;
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    QTest::ignoreMessage(QtInfoMsg, "speech: played 0.2 s to its end, device volume 0 %");
    QTest::ignoreMessage(QtWarningMsg, "speech: the volume of the device is at 0, so nobody heard it");
    player.play(speechWav(tone(440, 0.2, SPEECH_RATE)));
    QTRY_COMPARE(finished.count(), 1);
    hub.setVolumeReader({});
    QCOMPARE(state.deviceVolume(), -1.0);
}

// What each ear hears of a voice, 16 kHz in and `rate` out
static std::vector<float> heard(const QByteArray &speech, float pan, int rate = 48000)
{
    EarMixer mixer(*readWav(speechWav(speech)), rate);
    std::vector<float> out;
    while (!mixer.atEnd()) {
        out.resize(out.size() + 960);
        mixer.render(out.data() + out.size() - 960, 480, pan, 1.0f);
    }
    return out;
}

static double power(const std::vector<float> &stereo, int ear)
{
    double sum = 0;
    for (size_t i = size_t(ear); i < stereo.size(); i += 2)
        sum += double(stereo[i]) * stereo[i];
    return sum;
}

void SpeechTest::aWavOfAnyServiceIsRead()
{
    const QByteArray speech = tone(300, 0.5, SPEECH_RATE);
    const auto plain = readWav(speechWav(speech));
    QVERIFY(plain);
    QCOMPARE(plain->rate, SPEECH_RATE);
    QCOMPARE(plain->samples.size(), size_t(speech.size() / 2));
    // Another part first, and a length that was not known when it was written
    QByteArray wav = speechWav(speech);
    wav.insert(36, QByteArray("LIST\x03\0\0\0abc\0", 12));
    wav.replace(48 + 4, 4, QByteArray("\xff\xff\xff\xff", 4));
    const auto odd = readWav(wav);
    QVERIFY(odd);
    QCOMPARE(odd->samples, plain->samples);
}

void SpeechTest::whatIsNoWavIsNotPlaced()
{
    const QByteArray wav = speechWav(tone(300, 0.1, SPEECH_RATE));
    QVERIFY(!readWav({}));
    QVERIFY(!readWav("this is no sound at all"));
    for (int size = 0; size <= 44; ++size)
        QVERIFY(!readWav(wav.left(size)));
    QByteArray eight = wav;
    eight[34] = 8;
    QVERIFY(!readWav(eight));
    QByteArray never = wav;
    never.replace(24, 4, QByteArray(4, '\0'));
    QVERIFY(!readWav(never));
}

void SpeechTest::theFarEarHearsItLaterAndWeaker()
{
    // A click, to see when it arrives
    QByteArray click(SPEECH_RATE / 5 * 2, '\0');
    reinterpret_cast<qint16 *>(click.data())[800] = 20000;
    const auto loudest = [](const std::vector<float> &stereo, int ear) {
        size_t at = size_t(ear);
        for (size_t i = size_t(ear); i < stereo.size(); i += 2)
            if (std::abs(stereo[i]) > std::abs(stereo[at])) at = i;
        return int(at / 2);
    };
    for (const float pan : { -1.0f, 1.0f }) {
        const int near = pan > 0 ? 1 : 0;
        const auto ears = heard(click, pan);
        const double late = (loudest(ears, 1 - near) - loudest(ears, near)) / 48000.0;
        QVERIFY2(late > 0.0005 && late < 0.0009, qPrintable(QString::number(late)));
        const auto speech = heard(tone(400, 0.5, SPEECH_RATE), pan);
        const double weaker = 10 * std::log10(power(speech, 1 - near) / power(speech, near));
        QVERIFY2(weaker < -6 && weaker > -9, qPrintable(QString::number(weaker)));
        // The head is in the way of high tones above all
        const auto hiss = heard(tone(5000, 0.5, SPEECH_RATE), pan);
        QVERIFY(10 * std::log10(power(hiss, 1 - near) / power(hiss, near)) < weaker - 5);
    }
    // Halfway to the side is in between
    const auto half = heard(tone(400, 0.5, SPEECH_RATE), 0.5f);
    const double weaker = 10 * std::log10(power(half, 0) / power(half, 1));
    QVERIFY(weaker < -2 && weaker > -5);
}

void SpeechTest::fromTheMiddleNothingIsChanged()
{
    const QByteArray speech = tone(700, 0.3, SPEECH_RATE);
    const auto *at = reinterpret_cast<const qint16 *>(speech.constData());
    const auto ears = heard(speech, 0.0f, SPEECH_RATE);
    for (qsizetype i = 0; i < speech.size() / 2; ++i) {
        QCOMPARE(ears[size_t(2 * i)], at[i] / 32768.0f);
        QCOMPARE(ears[size_t(2 * i + 1)], at[i] / 32768.0f);
    }
}

void SpeechTest::aHeadThatTurnsMakesNoClick()
{
    EarMixer mixer(*readWav(speechWav(tone(200, 1.0, SPEECH_RATE))), 48000);
    std::vector<float> all;
    for (int i = 0; i < 40; ++i) {
        all.resize(all.size() + 960);
        mixer.render(all.data() + all.size() - 960, 480, i % 8 < 4 ? -1.0f : 1.0f, i % 6 < 3 ? 1.0f : 0.5f);
    }
    // The steepest there is in this tone, and a little for what moves
    const float steepest = float(2 * M_PI * 200 / 48000) * 0.5f;
    for (size_t i = 2; i < all.size(); ++i)
        QVERIFY2(std::abs(all[i] - all[i - 2]) < steepest * 2, qPrintable(QString::number(i)));
}

// Without a device, as on a runner of CI, the media player takes it
void SpeechTest::aPlacedVoicePlaysToItsEnd()
{
    SpeechPlayer player;
    player.setPlaced(true);
    player.setPan(3);
    QCOMPARE(player.pan(), 1.0);
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    const QByteArray wav = speechWav(tone(440, 0.4, SPEECH_RATE));
    player.play(wav);
    QVERIFY(player.playing());
    player.setPan(-0.5);
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(finished.at(0).at(0).toBool(), true);
    QCOMPARE(player.error(), "");
    // Stopped, and replaced by the next one
    player.play(wav);
    player.stop();
    QCOMPARE(finished.count(), 2);
    QCOMPARE(finished.at(1).at(0).toBool(), false);
    player.play(wav);
    player.play(wav);
    QCOMPARE(finished.count(), 3);
    QTRY_COMPARE(finished.count(), 4);
    QCOMPARE(finished.at(3).at(0).toBool(), true);
    // One that cannot be placed is played all the same
    player.setSource(QUrl::fromLocalFile(CLAY_SOUND_DEMO_WAV));
    player.play();
    QTRY_COMPARE(finished.count(), 5);
    QCOMPARE(finished.at(4).at(0).toBool(), true);
}

// However it ends. A phone or a headset gives an app 40 streams and no more.
void SpeechTest::aPlacedVoiceGivesTheDeviceBack()
{
    SpeechPlayer player;
    player.setPlaced(true);
    QSignalSpy finished(&player, &SpeechPlayer::finished);
    int most = 0;
    QTimer often;
    connect(&often, &QTimer::timeout, this, [&most] { most = std::max(most, PlacedVoice::openStreams()); });
    often.start(1);

    const QByteArray brief = speechWav(tone(440, 0.03, SPEECH_RATE)), lengthy = speechWav(tone(440, 5, SPEECH_RATE));
    for (int i = 1; i <= 15; ++i) {
        player.play(brief);
        QTRY_COMPARE(finished.count(), i);
        QVERIFY(finished.last().at(0).toBool());
    }
    QTRY_COMPARE(PlacedVoice::openStreams(), 0);

    finished.clear();
    for (int i = 1; i <= 15; ++i) {
        player.play(lengthy);
        QTest::qWait(i % 3 * 40);
        player.stop();
        QCOMPARE(finished.count(), i);
    }
    QTRY_COMPARE(PlacedVoice::openStreams(), 0);

    for (int i = 1; i <= 15; ++i) {
        player.play(lengthy);
        QTest::qWait(i % 3 * 40);
    }
    // The last one is still there, where there is a device at all
    QTRY_VERIFY(PlacedVoice::openStreams() <= 1);
    player.stop();
    QTRY_COMPARE(PlacedVoice::openStreams(), 0);

    // And one that goes with its player
    {
        SpeechPlayer other;
        other.setPlaced(true);
        other.play(lengthy);
        QTest::qWait(100);
    }
    QTRY_COMPARE(PlacedVoice::openStreams(), 0);
    if (!QMediaDevices::defaultAudioOutput().isNull())
        QVERIFY2(most >= 1 && most <= 3, qPrintable(QString::number(most)));
}

QTEST_MAIN(SpeechTest)
#include "tst_speech.moc"
