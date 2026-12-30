// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A sound that is heard from where a thing stands (#802): SoundPlace works out
// the side and the loudness from two places, and an SfxPlayer that is `placed`
// plays them. Measured on what the shared engine renders for either ear, with
// no output device. And a recipe can be written in the QML.

#include "audio_output.h"
#include "engine/engine.h"
#include "sfx_player.h"
#include "sound_place.h"

#include <QtTest/QtTest>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace clay::sound;

static constexpr int RATE = 44100;
static constexpr double PI = 3.14159265358979323846;

static Engine &engine() { return AudioOutput::instance().engine(); }

// What the two ears hear next, left and right in turn, in pulls as the sink's
static std::vector<float> listen(double seconds)
{
    std::vector<float> out(size_t(seconds * RATE) * 2);
    for (size_t at = 0; at < out.size() / 2; at += 882)
        engine().renderStereo(out.data() + 2 * at, int(std::min<size_t>(882, out.size() / 2 - at)));
    return out;
}

static double level(const std::vector<float> &stereo, int ear)
{
    double sum = 0;
    for (size_t i = size_t(ear); i < stereo.size(); i += 2)
        sum += double(stereo[i]) * stereo[i];
    return std::sqrt(sum / double(stereo.size() / 2));
}

static double both(const std::vector<float> &stereo) { return std::hypot(level(stereo, 0), level(stereo, 1)); }

static double dB(double a, double b) { return 20 * std::log10(a / b); }

// A thing in a scene and somebody with two ears, as an app writes it
static const char *SCENE = R"(
import QtQuick
import SoundPlaceTest
QtObject {
    id: scene
    property vector3d thing: Qt.vector3d(0, 0, 0)
    property vector3d eyes: Qt.vector3d(0, 0, 300)
    property quaternion looks: Qt.quaternion(1, 0, 0, 0)
    property real tone: 400
    property real lasts: 8000       // ms, more than a test listens
    property var layer: ({ source: "sine", freq: tone, length: lasts,
                           envelope: { attack: 100, release: 100 } })
    readonly property SoundPlace place: SoundPlace {
        position: scene.thing
        listenerPosition: scene.eyes
        listenerRotation: scene.looks
    }
    readonly property SfxPlayer player: SfxPlayer {
        placed: true
        loop: true
        pan: scene.place.pan
        volume: scene.place.loudness
        recipe: ({ layers: [scene.layer] })
    }
}
)";

class SoundPlaceTest : public QObject
{
    Q_OBJECT

private:
    QQmlEngine m_qml;
    std::unique_ptr<QObject> m_scene;

    std::unique_ptr<QObject> make(const QByteArray &qml)
    {
        QQmlComponent component(&m_qml);
        component.setData(qml, QUrl(QStringLiteral("qrc:/scene.qml")));
        std::unique_ptr<QObject> made(component.create());
        if (!made) qWarning().noquote() << component.errorString();
        return made;
    }
    SfxPlayer *player() const { return m_scene->property("player").value<SfxPlayer *>(); }
    void play()
    {
        QVERIFY2(player()->loaded(), qPrintable(player()->error()));
        QVERIFY(player()->play() >= 0);
        // Only what a test takes is rendered
        AudioOutput::instance().stop();
        listen(0.2);
    }

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void theSideIsThatOfTheThing();
    void nearIsLouderThanFar();
    void whoeverStandsInItHasItOnBothEars();

    void theEarOnThatSideHearsItLouderAndSooner_data();
    void theEarOnThatSideHearsItLouderAndSooner();
    void whoComesNearerHearsItLouder();
    void itFollowsAHeadThatTurnsWithoutAClick();
    void fromTheMiddleItIsTheSoundAsWithoutAPlace();
    void theFarEarHearsTheEndToo();
    void manyThingsSoundFromTheirPlaces();

    void aRecipeIsWrittenInTheScene();
    void aMistakeInItIsNamed();
    void whatIsNoObjectIsAMistake_data();
    void whatIsNoObjectIsAMistake();
    void aNewOneGoesOnWithTheLoop();
    void itSaysWhetherItPlays();
    void itIsSilentOnceItIsGone();
};

void SoundPlaceTest::initTestCase()
{
    AudioOutput::instance().setOpensDevices(false);
    // Not Clayground.Sound: Qt would take the built module, with an engine of its own
    qmlRegisterType<SfxPlayer>("SoundPlaceTest", 1, 0, "SfxPlayer");
    qmlRegisterType<SoundPlace>("SoundPlaceTest", 1, 0, "SoundPlace");
}

void SoundPlaceTest::init()
{
    m_scene = make(SCENE);
    QVERIFY(m_scene);
}

void SoundPlaceTest::cleanup()
{
    m_scene.reset();
    AudioOutput::instance().stop();
    listen(0.1);
    QCOMPARE(engine().activeVoices(), size_t(0));
}

void SoundPlaceTest::theSideIsThatOfTheThing()
{
    SoundPlace place;
    place.setListenerPosition({ 0, 165, 300 });
    place.setPosition({ 0, 165, 0 });
    QCOMPARE(place.pan(), 0.0);
    place.setPosition({ 300, 165, 300 });
    QVERIFY(qAbs(place.pan() - 1.0) < 1e-6);
    place.setPosition({ -300, 165, 0 });
    QVERIFY(qAbs(place.pan() + std::sqrt(0.5)) < 1e-6);
    // Turned to the left, what was there is ahead, and what was ahead is right
    place.setListenerRotation(QQuaternion::fromAxisAndAngle({ 0, 1, 0 }, 90));
    place.setPosition({ -300, 165, 300 });
    QVERIFY(qAbs(place.pan()) < 1e-6);
    place.setPosition({ 0, 165, 0 });
    QVERIFY(qAbs(place.pan() - 1.0) < 1e-6);
}

void SoundPlaceTest::nearIsLouderThanFar()
{
    SoundPlace place;
    place.setReach(1000);
    QCOMPARE(place.loudness(), 1.0);
    double before = 2;
    for (int away = 100; away <= 1000; away += 50) {
        place.setPosition({ 0, 0, float(-away) });
        QCOMPARE(place.distance(), double(away));
        QVERIFY2(place.loudness() < before, qPrintable(QString::number(away)));
        before = place.loudness();
    }
    QCOMPARE(place.loudness(), 0.0);
    place.setPosition({ 0, 0, -5000 });
    QCOMPARE(place.loudness(), 0.0);
    place.setReach(20000);
    QVERIFY(place.loudness() > 0.5);
    // A thing without a reach is not heard, and nothing is divided by it
    place.setReach(0);
    QCOMPARE(place.loudness(), 0.0);
    QVERIFY(std::isfinite(place.pan()));
}

void SoundPlaceTest::whoeverStandsInItHasItOnBothEars()
{
    SoundPlace place;
    place.setPosition({ 1, 0, 0 });
    QVERIFY(place.pan() > 0 && place.pan() < 0.05);
    QCOMPARE(place.loudness(), 1.0);
}

void SoundPlaceTest::theEarOnThatSideHearsItLouderAndSooner_data()
{
    QTest::addColumn<float>("x");
    QTest::addColumn<int>("closer");
    QTest::newRow("left") << -400.f << 0;
    QTest::newRow("right") << 400.f << 1;
}

void SoundPlaceTest::theEarOnThatSideHearsItLouderAndSooner()
{
    QFETCH(float, x);
    QFETCH(int, closer);
    m_scene->setProperty("thing", QVector3D(x, 0, 300));
    play();
    const auto heard = listen(0.5);
    const double weaker = dB(level(heard, 1 - closer), level(heard, closer));
    QVERIFY2(weaker < -6 && weaker > -9, qPrintable(QString::number(weaker)));
    // When the wave goes up through 0 in either ear, a period being 2.5 ms
    const auto rises = [&heard](int ear, size_t from) {
        for (size_t i = from + 1; i < heard.size() / 2; ++i)
            if (heard[2 * (i - 1) + size_t(ear)] < 0 && heard[2 * i + size_t(ear)] >= 0) return i;
        return size_t(0);
    };
    const size_t first = rises(closer, 100);
    const double late = double(rises(1 - closer, first) - first) / RATE;
    QVERIFY2(late > 0.0005 && late < 0.0009, qPrintable(QString::number(late)));
}

void SoundPlaceTest::whoComesNearerHearsItLouder()
{
    play();
    const auto from = [this](float away) {
        m_scene->setProperty("eyes", QVector3D(0, 0, away));
        listen(0.2);
        return both(listen(0.3));
    };
    const double close = from(100), off = from(400), away = from(800), gone = from(1100);
    // By what SoundPlace says
    const double expected = 20 * std::log10(0.5 * (1 - 1.0 / 9));
    QVERIFY2(qAbs(dB(off, close) - expected) < 0.2, qPrintable(QString::number(dB(off, close))));
    QVERIFY(away > 0 && away < off * 0.6);
    QVERIFY(gone < close * 1e-3);
}

void SoundPlaceTest::itFollowsAHeadThatTurnsWithoutAClick()
{
    play();
    std::vector<float> all;
    for (int i = 0; i < 30; ++i) {
        m_scene->setProperty("looks", QVariant::fromValue(QQuaternion::fromAxisAndAngle({ 0, 1, 0 }, i % 2 ? 90 : -90)));
        m_scene->setProperty("eyes", QVector3D(0, 0, i % 4 < 2 ? 300 : 100));
        const auto part = listen(0.02);
        all.insert(all.end(), part.begin(), part.end());
    }
    const float steepest = float(2 * PI * 400 / RATE);
    for (size_t i = 2; i < all.size(); ++i)
        QVERIFY2(std::abs(all[i] - all[i - 2]) < steepest * 2, qPrintable(QString::number(i)));
}

void SoundPlaceTest::fromTheMiddleItIsTheSoundAsWithoutAPlace()
{
    m_scene->setProperty("eyes", QVector3D(0, 0, 50));
    SfxPlayer *p = player();
    const auto once = [p] {
        p->playSeed(5);
        AudioOutput::instance().stop();
        const auto heard = listen(0.8);
        p->stop();
        listen(0.3);
        return heard;
    };
    const auto placed = once();
    p->setPlaced(false);
    QCOMPARE(once(), placed);
    QVERIFY(both(placed) > 0.5);
}

void SoundPlaceTest::theFarEarHearsTheEndToo()
{
    // A level that ends at once: the far ear is 28 frames behind
    Engine own(RATE);
    const int id = own.addPlace();
    Place *place = own.place(id);
    QVERIFY(place);
    place->setPan(1);
    std::vector<float> ones(441, 1.0f), out(2000, 0.0f);
    place->process(ones.data(), out.data(), 441, RATE);
    QVERIFY(place->ringing());
    std::fill(out.begin(), out.end(), 0.0f);
    place->process(nullptr, out.data(), 1000, RATE);
    QCOMPARE(out[1], 0.0f);
    QVERIFY(out[0] > 0.3f);
    QVERIFY(std::abs(out[2 * 219]) < 1e-3f);
    QCOMPARE(out[2 * 230], 0.0f);
    QVERIFY(!place->ringing());
    own.removePlace(id);
    QVERIFY(!own.place(id));
    QVERIFY(!own.place(-1));
}

void SoundPlaceTest::manyThingsSoundFromTheirPlaces()
{
    const auto other = make(SCENE);
    QVERIFY(other);
    m_scene->setProperty("thing", QVector3D(-100, 0, 300));
    m_scene->setProperty("tone", 300);
    other->setProperty("thing", QVector3D(100, 0, 300));
    other->setProperty("tone", 1100);
    play();
    other->property("player").value<SfxPlayer *>()->play();
    AudioOutput::instance().stop();
    listen(0.15);
    const auto heard = listen(0.5);
    // How much of a tone an ear hears
    const auto tone = [&heard](double hz, int ear) {
        double re = 0, im = 0;
        for (size_t i = 0; i < heard.size() / 2; ++i) {
            re += heard[2 * i + size_t(ear)] * std::cos(2 * PI * hz * double(i) / RATE);
            im += heard[2 * i + size_t(ear)] * std::sin(2 * PI * hz * double(i) / RATE);
        }
        return std::hypot(re, im);
    };
    QVERIFY(dB(tone(300, 0), tone(300, 1)) > 6);
    QVERIFY(dB(tone(1100, 1), tone(1100, 0)) > 6);
}

void SoundPlaceTest::aRecipeIsWrittenInTheScene()
{
    QCOMPARE(player()->error(), QString());
    QVERIFY(player()->loaded());
    QCOMPARE(player()->layers(), 1);
    // All that a file can have, arrays within arrays too
    const auto made = make(R"(
        import SoundPlaceTest
        SfxPlayer { recipe: ({ name: "frog", variation: { seed: 3, pool: 2 }, layers: [
            { source: "noise", length: 80, filter: { type: "lowpass", cutoff: 900 },
              burst: { count: 6, duration: 300, jitter: { time: 0.5 } }, vary: { gain: [-3, 0] } },
            { source: "sine", freq: 220, length: 90 } ] }) })");
    QVERIFY(made);
    auto *frog = qobject_cast<SfxPlayer *>(made.get());
    QCOMPARE(frog->error(), QString());
    QCOMPARE(frog->name(), QStringLiteral("frog"));
    QCOMPARE(frog->layers(), 2);
    QCOMPARE(frog->pool(), 2);
    QVERIFY(!frog->renderOffline(1).isEmpty());
    // Taken away, there is nothing to play
    frog->setRecipe({});
    QVERIFY(!frog->loaded());
    QCOMPARE(frog->play(), -1);
}

void SoundPlaceTest::aMistakeInItIsNamed()
{
    const auto made = make(R"(
        import SoundPlaceTest
        SfxPlayer { recipe: ({ layers: [ { source: "sine", lenght: 80 } ] }) })");
    QVERIFY(made);
    auto *player = qobject_cast<SfxPlayer *>(made.get());
    QVERIFY(!player->loaded());
    QVERIFY2(player->error().contains("lenght"), qPrintable(player->error()));
    // Put right, it can be played by whoever waits for that
    connect(player, &SfxPlayer::loadedChanged, player, [player] { player->play(); });
    player->setRecipe(QVariantMap{ { "layers", QVariantList{ QVariantMap{ { "source", "sine" }, { "length", 80 } } } } });
    QVERIFY(player->loaded());
    QVERIFY(player->playing());
}

void SoundPlaceTest::whatIsNoObjectIsAMistake_data()
{
    QTest::addColumn<QByteArray>("written");
    QTest::addColumn<bool>("mistake");
    QTest::newRow("without round brackets") << QByteArray("{ layers: [{ source: 'sine', length: 80 }] }") << true;
    QTest::newRow("a list") << QByteArray("[{ source: 'sine', length: 80 }]") << true;
    QTest::newRow("an empty list") << QByteArray("[]") << true;
    QTest::newRow("a text") << QByteArray("'roar'") << true;
    QTest::newRow("a number") << QByteArray("440") << true;
    QTest::newRow("nothing in it") << QByteArray("({})") << false;
    QTest::newRow("nothing") << QByteArray("undefined") << false;
    QTest::newRow("null") << QByteArray("null") << false;
}

void SoundPlaceTest::whatIsNoObjectIsAMistake()
{
    QFETCH(QByteArray, written);
    QFETCH(bool, mistake);
    const auto made = make("import SoundPlaceTest\nSfxPlayer { recipe: " + written + " }");
    QVERIFY(made);
    auto *player = qobject_cast<SfxPlayer *>(made.get());
    QVERIFY(!player->loaded());
    QCOMPARE(player->error().contains("round brackets"), mistake);
    QCOMPARE(player->error().isEmpty(), !mistake);
}

void SoundPlaceTest::aNewOneGoesOnWithTheLoop()
{
    play();
    QSignalSpy again(player(), &SfxPlayer::hotReloaded);
    m_scene->setProperty("tone", 800);
    QCOMPARE(again.count(), 1);
    QVERIFY(player()->playing());
    AudioOutput::instance().stop();
    listen(0.2);
    QVERIFY(both(listen(0.3)) > 0.05);
    // With a mistake the last good one goes on
    m_scene->setProperty("tone", -1);
    QVERIFY(player()->error().contains("freq"));
    QVERIFY(player()->playing());
    QVERIFY(both(listen(0.3)) > 0.05);
}

void SoundPlaceTest::itSaysWhetherItPlays()
{
    m_scene->setProperty("lasts", 1000);
    SfxPlayer *p = player();
    QSignalSpy told(p, &SfxPlayer::playingChanged);
    QVERIFY(!p->playing());
    p->setLoop(false);
    p->play();
    QVERIFY(p->playing());
    // The engine runs on its own clock here, for the second that this lasts
    QTRY_VERIFY_WITH_TIMEOUT(!p->playing(), 5000);
    QCOMPARE(told.count(), 2);
    p->setLoop(true);
    p->play();
    QTest::qWait(1300);
    QVERIFY(p->playing());
    p->stop();
    QVERIFY(!p->playing());
    QCOMPARE(told.count(), 4);
}

void SoundPlaceTest::itIsSilentOnceItIsGone()
{
    play();
    QVERIFY(both(listen(0.1)) > 0.05);
    m_scene.reset();
    QCOMPARE(engine().activeVoices(), size_t(0));
    QCOMPARE(engine().pendingEvents(), size_t(0));
    // But for the 5 ms in which the far ear hears the end
    listen(0.01);
    QCOMPARE(both(listen(1)), 0.0);
}

QTEST_MAIN(SoundPlaceTest)
#include "tst_sound_place.moc"
