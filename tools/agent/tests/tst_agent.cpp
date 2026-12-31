// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// A question that was recorded, and the answer sentence by sentence (#761),
// against services that follow a script on two real connections. No microphone,
// no sound, no model.

#include "agentmarks.h"
#include "agentreference.h"
#include "agentsettings.h"
#include "agenttalk.h"
#include "languagechoice.h"
#include "scriptedservices.h"

#include <QFile>
#include <QRegularExpression>
#include <QJsonArray>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <memory>

namespace {
const char* kHear = "/v1/audio/transcriptions";
const char* kSay = "/v1/audio/speech";

void write(const QString& path, const QByteArray& content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size())
        qFatal("cannot write %s", qPrintable(path));
}

// Looks for a service again at once
AgentSettings quick(const QString& file)
{
    QString error;
    auto settings = AgentSettings::read(file, &error);
    if (!settings.isValid())
        qFatal("%s", qPrintable(error));
    settings.againMs = 100;
    return settings;
}
} // namespace

class TestAgent : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void aQuestionAndItsAnswer();
    void theFirstSentenceComesBeforeTheRest();
    void theVoiceIsTheOneOfTheLanguage_data();
    void theVoiceIsTheOneOfTheLanguage();
    void languages_data();
    void languages();
    void aShortQuestionKeepsTheVoice();
    void aChosenLanguage_data();
    void aChosenLanguage();
    void theLanguageIsOneOfTheQuestion();
    void aChosenLanguageWithoutAVoice();
    void theVoicesAreReadAgain();
    void theChoiceIsKept();
    void theChoiceFollowsTheScene();
    void theHeadsetsSceneCountsMore();
    void stopEndsSoundAndText();
    void aNewQuestionStopsTheOldOne();
    void aNewQuestionWhileTheOldOneIsHeard();
    void anotherSandboxIsAnotherConversation();
    void theSwitchForFiles();
    void theSwitchForTheWeb();
    void aServiceThatCannotSearch_data();
    void aServiceThatCannotSearch();
    void anotherServiceThatCannotSearch();
    void aPicture();
    void withoutTheSwitchThereIsNoPicture();
    void whatADojoDoesNotHave();
    void everyRequestHasOneReply();
    void aServiceThatTakesNoPictures_data();
    void aServiceThatTakesNoPictures();
    void whatCameOfAChange();
    void aServiceThatHearsNoOutcomes_data();
    void aServiceThatHearsNoOutcomes();
    void whatClaygroundOffers();
    void aServiceThatLooksNothingUp_data();
    void aServiceThatLooksNothingUp();
    void anAgentThatCannotUseTheFolder();
    void aServiceThatIsNotThere();
    void theAgentGoesDuringAnAnswer();
    void afterAClosedConversationTheNextQuestionStartsOne();
    void theAgentFails();
    void theSpeechServiceRefuses_data();
    void theSpeechServiceRefuses();
    void aRefusedConnection_data();
    void aRefusedConnection();
    void anotherVersionOfTheMessages();
    void theSceneSaysSomethingItself();
    void whatIsSpoken_data();
    void whatIsSpoken();
    void marks_data();
    void marks();
    void theAgentPoints();
    void theNamesGoWithAQuestion();
    void settingsThatCannotBeUsed_data();
    void settingsThatCannotBeUsed();

private:
    void begin();
    void askAndWait(const QString& text = QStringLiteral("What is this?"));

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<ScriptedAgent> m_agent;
    std::unique_ptr<ScriptedSpeech> m_speech;
    std::unique_ptr<AgentTalk> m_talk;
    std::unique_ptr<QSignalSpy> m_sounds;
    std::unique_ptr<QSignalSpy> m_hushed;
};

void TestAgent::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    m_agent = std::make_unique<ScriptedAgent>();
    m_speech = std::make_unique<ScriptedSpeech>();
    QVERIFY(m_agent->listen());
    QVERIFY(m_speech->listen());
}

void TestAgent::cleanup()
{
    m_sounds.reset();
    m_hushed.reset();
    m_talk.reset();
    m_agent.reset();
    m_speech.reset();
}

void TestAgent::begin()
{
    const auto settings = quick(settingsFile(*m_dir, m_agent->port(), m_speech->port()));
    m_talk = std::make_unique<AgentTalk>(settings);
    m_sounds = std::make_unique<QSignalSpy>(m_talk.get(), &AgentTalk::sound);
    m_hushed = std::make_unique<QSignalSpy>(m_talk.get(), &AgentTalk::hushed);
    m_talk->open();
    m_talk->enter(m_dir->filePath("one/Sandbox.qml"));
    QTRY_VERIFY(m_talk->missing().isEmpty());
    QTRY_COMPARE(m_agent->heardOf("start").size(), 1);
}

void TestAgent::askAndWait(const QString& text)
{
    const auto before = m_agent->heardOf("ask").size();
    m_speech->text = text;
    m_talk->ask(toneWav(50), "Ada");
    QTRY_COMPARE(m_agent->heardOf("ask").size(), before + 1);
}

void TestAgent::aQuestionAndItsAnswer()
{
    begin();
    QCOMPARE(m_agent->authorization, QByteArray("Bearer ") + kToken);
    QCOMPARE(m_agent->heard.first()["folder"].toString(), m_dir->filePath("one"));
    QCOMPARE(m_agent->heard.first()["mayChangeFiles"], QJsonValue(false));
    QVERIFY(m_agent->heard.first()["instructions"].toString().contains("language of the question"));

    const QByteArray wav = toneWav(80);
    m_talk->ask(wav, "Ada");
    QCOMPARE(m_talk->phase(), AgentTalk::Hearing);
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    QVERIFY(m_speech->recordings.first().contains(wav));
    QVERIFY(m_speech->recordings.first().contains("verbose_json"));
    const auto ask = m_agent->heardOf("ask").first();
    QCOMPARE(ask["text"].toString(), "What is this?");
    QCOMPARE(ask["asker"].toString(), "Ada");
    QCOMPARE(m_talk->question(), "What is this?");

    m_agent->state("thinking");
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Thinking);
    m_agent->state("writing");
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Writing);
    m_agent->sentence("That is a pump.");
    m_agent->sentence("It is off.");
    m_agent->state("changing");
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Changing);
    m_agent->end();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    QTRY_COMPARE(m_sounds->size(), 2);
    QCOMPARE(m_sounds->first().first().toByteArray(), toneWav(m_speech->toneMs));
    QCOMPARE(m_speech->sentences(), QStringList({"That is a pump.", "It is off."}));
    QCOMPARE(m_talk->answer(), "That is a pump. It is off. ");
    QCOMPARE(m_talk->notice(), "");
    QVERIFY(!m_talk->makesSound());
}

void TestAgent::theFirstSentenceComesBeforeTheRest()
{
    begin();
    askAndWait();
    m_agent->state("writing");
    m_agent->sentence("That is a pump.");
    QTRY_COMPARE(m_sounds->size(), 1);
    // Nothing has said that the answer is over
    QCOMPARE(m_talk->phase(), AgentTalk::Writing);
    m_agent->sentence("It is off.");
    QTRY_COMPARE(m_sounds->size(), 2);
    QCOMPARE(m_talk->phase(), AgentTalk::Writing);
}

void TestAgent::theVoiceIsTheOneOfTheLanguage_data()
{
    QTest::addColumn<QString>("language");
    QTest::addColumn<QString>("voice");
    QTest::newRow("German") << "de" << "anna";
    QTest::newRow("English") << "en" << "ben";
    QTest::newRow("in words") << "german" << "anna";
    QTest::newRow("not said") << "" << "ben";
    QTest::newRow("no voice for it") << "nl" << "ben";
}

void TestAgent::theVoiceIsTheOneOfTheLanguage()
{
    QFETCH(QString, language);
    QFETCH(QString, voice);
    begin();
    m_speech->language = language;
    askAndWait();
    m_agent->sentence("So.");
    QTRY_COMPARE(m_sounds->size(), 1);
    QCOMPARE(m_speech->spoken.first()["voice"].toString(), voice);
}

void TestAgent::languages_data()
{
    QTest::addColumn<QString>("said");
    QTest::addColumn<QString>("code");
    QTest::newRow("code") << "de" << "de";
    QTest::newRow("large") << "EN" << "en";
    QTest::newRow("with a country") << "en-US" << "en";
    QTest::newRow("word") << "english" << "en";
    QTest::newRow("empty") << "" << "";
    QTest::newRow("nonsense") << "???" << "";
}

void TestAgent::languages()
{
    QFETCH(QString, said);
    QTEST(SpeechService::languageCode(said), "code");
}

// "Ja, mach das" is easily taken for another language
void TestAgent::aShortQuestionKeepsTheVoice()
{
    begin();
    m_speech->language = "de";
    askAndWait("Was ist das?");
    m_agent->end();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    m_speech->language = "nl";
    askAndWait("Ja.");
    m_agent->sentence("Gut.");
    QTRY_COMPARE(m_sounds->size(), 1);
    QCOMPARE(m_speech->spoken.first()["voice"].toString(), "anna");
}

void TestAgent::aChosenLanguage_data()
{
    QTest::addColumn<QString>("chosen");
    QTest::addColumn<QString>("heard");
    QTest::addColumn<QString>("question");
    QTest::addColumn<QString>("told");
    QTest::addColumn<QString>("voice");
    // The service hears the other language in it, and it changes nothing
    QTest::newRow("German") << "de" << "en" << "Was macht der Impeller?"
                            << "They have chosen German." << "anna";
    QTest::newRow("English") << "en" << "de" << "What is a Kugelhahn?"
                             << "They have chosen English." << "ben";
    QTest::newRow("as spoken") << "" << "de" << "Was ist das?" << "" << "anna";
}

void TestAgent::aChosenLanguage()
{
    QFETCH(QString, chosen);
    QFETCH(QString, heard);
    QFETCH(QString, question);
    begin();
    m_talk->setLanguage(chosen);
    m_speech->language = heard;
    askAndWait(question);
    QCOMPARE(m_speech->toldLanguage(), chosen);
    // The agent knows it from the beginning, and the question is what was said
    QFETCH(QString, told);
    const QString instructions = m_agent->heardOf("start").last()["instructions"].toString();
    QVERIFY2(told.isEmpty() ? !instructions.contains("They have chosen") : instructions.contains(told), qPrintable(instructions));
    QCOMPARE(m_agent->heardOf("ask").first()["text"].toString(), question);
    // What they read is what they said
    QCOMPARE(m_talk->question(), question);
    m_agent->sentence("So.");
    QTRY_COMPARE(m_sounds->size(), 1);
    QTEST(m_speech->spoken.first()["voice"].toString(), "voice");
}

void TestAgent::theLanguageIsOneOfTheQuestion()
{
    begin();
    m_talk->setLanguage("de");
    askAndWait("Was ist das?");
    QCOMPARE(m_agent->heardOf("start").size(), 2);
    // Chosen while the answer comes: it goes on as it began
    m_talk->setLanguage("en");
    m_agent->sentence("Eine Pumpe.");
    QTRY_COMPARE(m_sounds->size(), 1);
    QCOMPARE(m_speech->spoken.last()["voice"].toString(), "anna");
    askAndWait("And that?");
    m_agent->sentence("A valve.");
    QTRY_COMPARE(m_sounds->size(), 2);
    QCOMPARE(m_speech->toldLanguage(), "en");
    QCOMPARE(m_speech->spoken.last()["voice"].toString(), "ben");
    // And the conversation is the same, so the agent hears of it with the question
    QCOMPARE(m_agent->heardOf("start").size(), 2);
    const auto asked = [&] { return m_agent->heardOf("ask").last()["text"].toString(); };
    QCOMPARE(asked(), "And that?\n\n(From now on answer in English.)");
    QCOMPARE(m_talk->question(), "And that?");
    // Once
    askAndWait("And this?");
    QCOMPARE(asked(), "And this?");
    m_talk->setLanguage("");
    askAndWait("Und das?");
    QCOMPARE(asked(), "Und das?\n\n(From now on answer in the language of the question.)");
}

void TestAgent::aChosenLanguageWithoutAVoice()
{
    begin();
    m_talk->setLanguage("fr");
    askAndWait("Bonjour");
    QCOMPARE(m_speech->toldLanguage(), "fr");
    QVERIFY(m_agent->heardOf("start").last()["instructions"].toString().contains("Answer in French"));
    m_agent->sentence("Bonjour.");
    QTRY_COMPARE(m_sounds->size(), 1);
    QCOMPARE(m_speech->spoken.first()["voice"].toString(), "ben");
}

void TestAgent::theVoicesAreReadAgain()
{
    begin();
    QCOMPARE(m_talk->languages(), QStringList({"de", "en"}));
    const auto voiceOf = [&](const QString& language) {
        m_speech->language = language;
        const auto before = m_sounds->size();
        askAndWait();
        m_agent->sentence("So.");
        [&] { QTRY_COMPARE(m_sounds->size(), before + 1); }();
        return m_speech->spoken.last()["voice"].toString();
    };
    QCOMPARE(voiceOf("en"), "ben");
    const QString file = settingsFile(*m_dir, m_agent->port(), m_speech->port(),
                                      {{"de", "anna"}, {"en", "cleo"}, {"nl", "dirk"}});
    QCOMPARE(voiceOf("en"), "cleo");
    QCOMPARE(voiceOf("nl"), "dirk");
    QCOMPARE(m_talk->languages(), QStringList({"de", "en", "nl"}));
    QCOMPARE(m_agent->heardOf("start").size(), 1);

    // Half written: it is said, and the question is answered all the same
    write(file, "{ \"speech\": ");
    QCOMPARE(voiceOf("en"), "cleo");
    QVERIFY2(m_talk->settingsNotice().startsWith("The voices stay as they were. ")
                 && m_talk->settingsNotice().contains("agent.json"), qPrintable(m_talk->settingsNotice()));
    QCOMPARE(m_talk->notice(), "");
    settingsFile(*m_dir, m_agent->port(), m_speech->port());
    m_talk->readVoices();
    QCOMPARE(m_talk->settingsNotice(), "");
    QCOMPARE(voiceOf("en"), "ben");
}

void TestAgent::theChoiceIsKept()
{
    const QString folder = m_dir->path();
    {
        LanguageChoice choice(folder);
        QCOMPARE(choice.language(), "");
        QSignalSpy changed(&choice, &LanguageChoice::changed);
        choice.choose("de");
        QCOMPARE(choice.language(), "de");
        QCOMPARE(changed.size(), 1);
    }
    {
        LanguageChoice choice(folder);
        QCOMPARE(choice.language(), "de");
        choice.choose({});
    }
    // As spoken is a choice as well: the scene's language does not replace it
    LanguageChoice choice(folder);
    choice.sceneSays(LanguageChoice::Window, "de", false);
    QCOMPARE(choice.language(), "");
}

void TestAgent::theChoiceFollowsTheScene()
{
    const QString folder = m_dir->path();
    LanguageChoice choice(folder);
    const auto loaded = [&](const char* language) { choice.sceneSays(LanguageChoice::Window, language, false); };
    const auto switched = [&](const char* language) { choice.sceneSays(LanguageChoice::Window, language, true); };
    // Nobody chose, so it is the scene's
    loaded("de-DE");
    QCOMPARE(choice.language(), "de");
    switched("en");
    QCOMPARE(choice.language(), "en");
    // A save, after which it begins in its first language again
    loaded("de");
    QCOMPARE(choice.language(), "de");
    // The same with a choice: that one stays, until the scene is switched
    switched("en");
    choice.choose("en");
    loaded("de");
    QCOMPARE(choice.language(), "en");
    switched("en");
    switched("de");
    QCOMPARE(choice.language(), "de");
    // That is not kept: the next start is the scene's again
    QCOMPARE(LanguageChoice(folder).language(), "");
    choice.leftScene();
    QCOMPARE(choice.language(), "");

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("the scene's language \\?\\?\\? is none"));
    choice.choose("en");
    switched("???");
    QCOMPARE(choice.language(), "en");
}

void TestAgent::theHeadsetsSceneCountsMore()
{
    LanguageChoice choice(m_dir->path());
    choice.sceneSays(LanguageChoice::Window, "de", false);
    choice.sceneSays(LanguageChoice::Headset, "en", false);
    QCOMPARE(choice.language(), "en");
    // A save, which both load
    choice.sceneSays(LanguageChoice::Window, "de", false);
    QCOMPARE(choice.language(), "en");
    choice.sceneSays(LanguageChoice::Headset, "en", false);
    QCOMPARE(choice.language(), "en");
    // Switched at the window, and in the headset
    choice.sceneSays(LanguageChoice::Window, "nl", true);
    QCOMPARE(choice.language(), "nl");
    choice.choose("en");
    choice.sceneSays(LanguageChoice::Headset, "de", true);
    QCOMPARE(choice.language(), "de");
    // It is taken off, and comes back
    choice.left(LanguageChoice::Headset);
    QCOMPARE(choice.language(), "nl");
    choice.choose("de");
    choice.sceneSays(LanguageChoice::Headset, "en", false);
    QCOMPARE(choice.language(), "de");
}

void TestAgent::stopEndsSoundAndText()
{
    begin();
    askAndWait();
    const QString id = m_agent->id();
    m_agent->sentence("One.");
    QTRY_COMPARE(m_sounds->size(), 1);
    m_speech->hold << kSay;
    m_agent->sentence("Two.");
    m_agent->sentence("Three.");
    QTRY_COMPARE(m_speech->spoken.size(), 2);
    QTRY_COMPARE(m_talk->answer(), "One. Two. Three. ");
    m_hushed->clear();
    m_talk->stop();
    QCOMPARE(m_hushed->size(), 1);
    QCOMPARE(m_talk->phase(), AgentTalk::Resting);
    QVERIFY(!m_talk->makesSound());
    QTRY_COMPARE(m_agent->heardOf("stop").size(), 1);
    QCOMPARE(m_agent->heardOf("stop").first()["id"].toString(), id);
    // What was on its way is not taken any more
    m_speech->release();
    m_agent->sentence("Four.");
    m_agent->end("stopped");
    QTest::qWait(150);
    QCOMPARE(m_sounds->size(), 1);
    QCOMPARE(m_talk->answer(), "One. Two. Three. ");
    QCOMPARE(m_talk->notice(), "");
    // And the conversation is the same
    askAndWait("And now?");
    QCOMPARE(m_agent->heardOf("start").size(), 1);
}

void TestAgent::aNewQuestionStopsTheOldOne()
{
    begin();
    askAndWait();
    const QString old = m_agent->id();
    m_agent->sentence("One.");
    QTRY_COMPARE(m_sounds->size(), 1);
    m_hushed->clear();
    m_speech->text = "And that?";
    m_talk->ask(toneWav(50), "Ada");
    QCOMPARE(m_hushed->size(), 1);
    QCOMPARE(m_talk->answer(), "");
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 2);
    QCOMPARE(m_agent->heardOf("stop").first()["id"].toString(), old);
    QVERIFY(m_agent->id() != old);
    // The end of the old one is not taken for that of the new one
    m_agent->send({{"type", "text"}, {"id", old}, {"text", "late"}});
    m_agent->send({{"type", "end"}, {"id", old}, {"result", "stopped"}});
    m_agent->state("writing");
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Writing);
    QCOMPARE(m_talk->answer(), "");
    QCOMPARE(m_talk->question(), "And that?");
}

void TestAgent::aNewQuestionWhileTheOldOneIsHeard()
{
    begin();
    m_speech->hold << kHear;
    m_speech->text = "The old one";
    m_talk->ask(toneWav(50), "Ada");
    QTRY_COMPARE(m_speech->recordings.size(), 1);
    m_speech->text = "The new one";
    m_talk->ask(toneWav(50), "Ada");
    QTRY_COMPARE(m_speech->recordings.size(), 2);
    m_speech->release();
    QTRY_COMPARE(m_agent->heardOf("ask").size(), 1);
    QTest::qWait(50);
    QCOMPARE(m_agent->heardOf("ask").size(), 1);
    QCOMPARE(m_talk->question(), "The new one");
}

void TestAgent::anotherSandboxIsAnotherConversation()
{
    begin();
    askAndWait();
    m_agent->sentence("One.");
    QTRY_COMPARE(m_sounds->size(), 1);
    // A save: the same file again
    m_hushed->clear();
    m_talk->enter(m_dir->filePath("one/Sandbox.qml"));
    QCOMPARE(m_hushed->size(), 0);
    m_talk->setMayChangeFiles(true);

    m_talk->enter(m_dir->filePath("two/Sandbox.qml"));
    QCOMPARE(m_hushed->size(), 1);
    QCOMPARE(m_talk->question(), "");
    QTRY_COMPARE(m_agent->heardOf("start").size(), 2);
    QCOMPARE(m_agent->heardOf("start").last()["folder"].toString(), m_dir->filePath("two"));
    QCOMPARE(m_agent->heardOf("start").last()["mayChangeFiles"], QJsonValue(true));
}

void TestAgent::theSwitchForFiles()
{
    begin();
    QVERIFY(!m_talk->mayChangeFiles());
    askAndWait();
    m_agent->end();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    m_talk->setMayChangeFiles(true);
    askAndWait("Paint it red");
    // Before the question, and in the same conversation
    QStringList order;
    for (const auto& message : m_agent->heard)
        order << message["type"].toString();
    QCOMPARE(order, QStringList({"start", "ask", "permit", "ask"}));
    QCOMPARE(m_agent->heardOf("permit").first()["mayChangeFiles"], QJsonValue(true));
    m_talk->setMayChangeFiles(false);
    QTRY_COMPARE(m_agent->heardOf("permit").size(), 2);
    QCOMPARE(m_agent->heardOf("permit").last()["mayChangeFiles"], QJsonValue(false));
}

void TestAgent::theSwitchForTheWeb()
{
    m_agent->canSearchWeb = true;
    begin();
    QVERIFY(m_talk->canSearchWeb());
    QVERIFY(!m_talk->maySearchWeb());
    const auto start = m_agent->heardOf("start").first();
    QCOMPARE(start["maySearchWeb"], QJsonValue(false));
    QVERIFY(start["instructions"].toString().contains("May search the web"));
    m_talk->setMaySearchWeb(true);
    askAndWait("How does it work?");
    QCOMPARE(m_agent->heardOf("permit").size(), 1);
    // Nothing is said about the files
    QCOMPARE(m_agent->heardOf("permit").first(), QJsonObject({{"type", "permit"}, {"maySearchWeb", true}}));
    QVERIFY(!m_talk->mayChangeFiles());
    m_agent->state("searching");
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Searching);
    m_agent->state("thinking");
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Thinking);
    m_agent->end();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    // It holds for another sandbox, and until it is switched off
    m_talk->enter(m_dir->filePath("two/Sandbox.qml"));
    QTRY_COMPARE(m_agent->heardOf("start").size(), 2);
    QCOMPARE(m_agent->heardOf("start").last()["maySearchWeb"], QJsonValue(true));
    m_talk->setMaySearchWeb(false);
    QTRY_COMPARE(m_agent->heardOf("permit").size(), 2);
    QCOMPARE(m_agent->heardOf("permit").last()["maySearchWeb"], QJsonValue(false));
}

void TestAgent::aServiceThatCannotSearch_data()
{
    QTest::addColumn<bool>("said");
    QTest::newRow("says so") << true;
    QTest::newRow("says nothing") << false;
}

void TestAgent::aServiceThatCannotSearch()
{
    QFETCH(bool, said);
    if (said)
        m_agent->canSearchWeb = false;
    begin();
    QVERIFY(!m_talk->canSearchWeb());
    m_talk->setMaySearchWeb(true);
    QVERIFY(!m_talk->maySearchWeb());
    askAndWait();
    QCOMPARE(m_agent->heardOf("permit").size(), 0);
    const auto start = m_agent->heardOf("start").first();
    QVERIFY(!start.contains("maySearchWeb"));
    QVERIFY(!start["instructions"].toString().contains("web"));
}

void TestAgent::anotherServiceThatCannotSearch()
{
    m_agent->canSearchWeb = true;
    begin();
    m_talk->setMaySearchWeb(true);
    QTRY_COMPARE(m_agent->heardOf("permit").size(), 1);
    // The same one again: the switch is as it was
    m_agent->close();
    QTRY_VERIFY(!m_talk->missing().isEmpty());
    QVERIFY(m_talk->maySearchWeb());
    QVERIFY(m_agent->listen());
    QTRY_COMPARE_WITH_TIMEOUT(m_agent->heardOf("start").size(), 2, 5000);
    QCOMPARE(m_agent->heardOf("start").last()["maySearchWeb"], QJsonValue(true));
    // And one that cannot: nothing is on that nobody sees
    m_agent->close();
    m_agent->canSearchWeb = false;
    QTRY_VERIFY(!m_talk->missing().isEmpty());
    QVERIFY(m_agent->listen());
    QTRY_COMPARE_WITH_TIMEOUT(m_agent->heardOf("start").size(), 3, 5000);
    QVERIFY(!m_agent->heardOf("start").last().contains("maySearchWeb"));
    QVERIFY(!m_talk->maySearchWeb());
}

void TestAgent::aPicture()
{
    m_agent->canTakePictures = true;
    begin();
    QSignalSpy wanted(m_talk.get(), &AgentTalk::pictureWanted);
    QVERIFY(m_talk->canTakePictures());
    QVERIFY(!m_talk->mayTakePictures());
    const auto start = m_agent->heardOf("start").first();
    QCOMPARE(start["mayTakePictures"], QJsonValue(false));
    QVERIFY(start["instructions"].toString().contains("May take pictures"));
    m_talk->setMayTakePictures(true);
    askAndWait();
    QCOMPARE(m_agent->heardOf("permit").size(), 1);
    QCOMPARE(m_agent->heardOf("permit").first(), QJsonObject({{"type", "permit"}, {"mayTakePictures", true}}));
    QVERIFY(!m_talk->mayChangeFiles());

    m_agent->request("r1", "picture", {{"at", "pump_2"}});
    QTRY_COMPARE(wanted.size(), 1);
    QCOMPARE(wanted[0][0].toString(), "r1");
    QCOMPARE(wanted[0][1].toJsonObject()["at"], QJsonValue("pump_2"));
    QCOMPARE(m_talk->pictures(), 0);
    m_talk->givePicture("r1", {{"mime", "image/jpeg"}, {"data", "abc"}});
    QCOMPARE(m_talk->pictures(), 1);
    QTRY_COMPARE(m_agent->replyTo("r1"),
                 QJsonObject({{"type", "reply"}, {"request", "r1"}, {"mime", "image/jpeg"}, {"data", "abc"}}));
    // None is none
    m_agent->request("r2", "picture");
    QTRY_COMPARE(wanted.size(), 2);
    m_talk->givePicture("r2", {{"failed", "notFound"}});
    QCOMPARE(m_talk->pictures(), 1);
    QTRY_COMPARE(m_agent->replyTo("r2")["failed"], QJsonValue("notFound"));
    m_agent->sentence("That is a pump.");
    m_agent->end();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    // They are of this question
    QCOMPARE(m_talk->pictures(), 1);
    askAndWait();
    QCOMPARE(m_talk->pictures(), 0);
}

void TestAgent::withoutTheSwitchThereIsNoPicture()
{
    m_agent->canTakePictures = true;
    begin();
    QSignalSpy wanted(m_talk.get(), &AgentTalk::pictureWanted);
    askAndWait();
    m_agent->request("r1", "picture");
    QTRY_COMPARE(m_agent->replyTo("r1")["failed"], QJsonValue("notAllowed"));
    QVERIFY(m_agent->replyTo("r1")["message"].toString().contains("May take pictures"));
    QCOMPARE(wanted.size(), 0);
    // On while it writes, and off while one is taken: that one does not go
    m_talk->setMayTakePictures(true);
    m_agent->request("r2", "picture");
    QTRY_COMPARE(wanted.size(), 1);
    m_talk->setMayTakePictures(false);
    m_talk->givePicture("r2", {{"data", "secret"}});
    QTRY_COMPARE(m_agent->replyTo("r2")["failed"], QJsonValue("notAllowed"));
    QVERIFY(!m_agent->replyTo("r2").contains("data"));
    QCOMPARE(m_talk->pictures(), 0);
}

void TestAgent::whatADojoDoesNotHave()
{
    m_agent->canTakePictures = true;
    begin();
    m_talk->setMayTakePictures(true);
    QSignalSpy wanted(m_talk.get(), &AgentTalk::pictureWanted);
    askAndWait();
    m_agent->request("r1", "a cup of tea");
    QTRY_COMPARE(m_agent->replyTo("r1")["failed"], QJsonValue("unknown"));
    QCOMPARE(wanted.size(), 0);
}

void TestAgent::everyRequestHasOneReply()
{
    m_agent->canTakePictures = true;
    begin();
    m_talk->setMayTakePictures(true);
    QSignalSpy wanted(m_talk.get(), &AgentTalk::pictureWanted);
    askAndWait();
    const QString old = m_agent->id();
    // The same one twice
    m_agent->request("r1", "picture");
    m_agent->request("r1", "picture");
    m_agent->request("r2", "picture");
    QTRY_COMPARE(wanted.size(), 2);
    // Stopped while they are taken, and what comes of them is not sent
    m_talk->stop();
    QTRY_COMPARE(m_agent->heardOf("reply").size(), 2);
    QCOMPARE(m_agent->replyTo("r1")["failed"], QJsonValue("over"));
    QCOMPARE(m_agent->replyTo("r2")["failed"], QJsonValue("over"));
    m_talk->givePicture("r1", {{"data", "late"}});
    // For a question that is stopped, and one nobody asked
    m_agent->request("r3", "picture");
    m_agent->request("r4", "picture", {{"id", "q99"}});
    QTRY_COMPARE(m_agent->heardOf("reply").size(), 4);
    QCOMPARE(m_agent->replyTo("r3")["failed"], QJsonValue("over"));
    QCOMPARE(m_agent->replyTo("r4")["failed"], QJsonValue("over"));
    // Nothing about a question comes after its end
    askAndWait();
    m_agent->request("r5", "picture");
    QTRY_COMPARE(wanted.size(), 3);
    m_agent->end();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    m_talk->givePicture("r5", {{"data", "late"}});
    askAndWait();
    QCOMPARE(m_agent->heardOf("reply").size(), 4);
    QCOMPARE(m_talk->pictures(), 0);
    // Without a name there is nothing to answer
    m_agent->request("", "picture");
    m_agent->sentence("Yes.");
    QTRY_COMPARE(m_talk->answer(), "Yes. ");
    QCOMPARE(wanted.size(), 3);
}

void TestAgent::aServiceThatTakesNoPictures_data()
{
    QTest::addColumn<bool>("said");
    QTest::newRow("says so") << true;
    QTest::newRow("says nothing") << false;
}

void TestAgent::aServiceThatTakesNoPictures()
{
    QFETCH(bool, said);
    if (said)
        m_agent->canTakePictures = false;
    begin();
    m_talk->setMayTakePictures(true);
    QVERIFY(!m_talk->mayTakePictures());
    askAndWait();
    QCOMPARE(m_agent->heardOf("permit").size(), 0);
    const auto start = m_agent->heardOf("start").first();
    QVERIFY(!start.contains("mayTakePictures"));
    // To the letter what it was told before there were pictures
    QCOMPARE(start["instructions"].toString(), AgentTalk::instructionsFor(m_dir->filePath("one/Sandbox.qml")));
    QVERIFY(!start["instructions"].toString().contains("picture"));
}

void TestAgent::whatCameOfAChange()
{
    m_agent->hearsOutcomes = true;
    begin();
    QVERIFY(m_talk->hearsOutcomes());
    QVERIFY(m_agent->heardOf("start").first()["instructions"].toString().contains("what comes of your changes"));
    QSignalSpy changed(m_talk.get(), &AgentTalk::fileChanged);
    askAndWait();
    m_agent->changed("parts/Ball.qml");
    QTRY_COMPARE(changed.size(), 1);
    QCOMPARE(changed[0], QVariantList({m_agent->id(), "parts/Ball.qml"}));
    m_talk->tellOutcome(m_agent->id(), {{"result", "loaded"}, {"mistakes", QJsonArray()}});
    QTRY_COMPARE(m_agent->heardOf("outcome"),
                 QList<QJsonObject>({{{"type", "outcome"}, {"id", m_agent->id()}, {"result", "loaded"}, {"mistakes", QJsonArray()}}}));
    // Also when the question is over: some of it shows later
    const QString id = m_agent->id();
    m_agent->end();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    m_talk->tellOutcome(id, {{"later", true}});
    QTRY_COMPARE(m_agent->heardOf("outcome").size(), 2);
    // And to nobody when the conversation it was about is over
    m_agent->send({{"type", "closed"}});
    QTest::qWait(100);
    m_talk->tellOutcome(id, {{"later", true}});
    QTest::qWait(100);
    QCOMPARE(m_agent->heardOf("outcome").size(), 2);
}

void TestAgent::aServiceThatHearsNoOutcomes_data()
{
    QTest::addColumn<bool>("said");
    QTest::newRow("says so") << true;
    QTest::newRow("says nothing") << false;
}

void TestAgent::aServiceThatHearsNoOutcomes()
{
    QFETCH(bool, said);
    if (said)
        m_agent->hearsOutcomes = false;
    begin();
    QVERIFY(!m_talk->hearsOutcomes());
    QCOMPARE(m_agent->heardOf("start").first()["instructions"].toString(),
             AgentTalk::instructionsFor(m_dir->filePath("one/Sandbox.qml")));
    askAndWait();
    const auto heard = m_agent->heard.size();
    m_talk->tellOutcome(m_agent->id(), {{"result", "loaded"}});
    QTest::qWait(100);
    QCOMPARE(m_agent->heard.size(), heard);
}

void TestAgent::whatClaygroundOffers()
{
    const auto names = AgentReference::names();
    for (const char* name : {"shapes", "lines", "labels", "voxels", "physics", "characters", "sounds", "lab"})
        QVERIFY2(names.contains(QLatin1String(name)), name);
    for (const QString& name : names) {
        const QString page = AgentReference::page(name);
        QVERIFY2(page.startsWith("# " + name + "\n\n") && page.contains("```qml\n"), qPrintable(name));
        // Short, as it goes into the conversation
        QVERIFY2(page.toUtf8().size() < 6000, qPrintable(name));
    }
    QCOMPARE(AgentReference::overview().count(u'\n'), names.size());
    QVERIFY(AgentReference::overview().size() < 4000);

    m_agent->looksThingsUp = true;
    begin();
    // The overview from the beginning, and none of the examples
    const QString told = m_agent->heardOf("start").first()["instructions"].toString();
    QVERIFY(told.contains(AgentReference::overview()));
    QVERIFY(told.contains("\n- voxels: Things and landscapes built of small cubes"));
    QVERIFY(!told.contains("StaticVoxelMap"));
    // What the scene says about itself comes last
    QVERIFY(told.indexOf(AgentReference::overview()) < told.indexOf("The scene that is shown"));

    askAndWait();
    m_agent->request("r1", "reference", {{"about", "voxels"}});
    QTRY_COMPARE(m_agent->replyTo("r1"),
                 QJsonObject({{"type", "reply"}, {"request", "r1"}, {"what", "reference"}, {"about", "voxels"},
                              {"text", AgentReference::page("voxels")}}));
    QVERIFY(m_agent->replyTo("r1")["text"].toString().contains("StaticVoxelMap {"));
    m_agent->request("r2", "reference", {{"about", " Voxels.md"}});
    QTRY_COMPARE(m_agent->replyTo("r2")["text"].toString(), AgentReference::page("voxels"));
    m_agent->request("r3", "reference");
    QTRY_COMPARE(m_agent->replyTo("r3")["text"].toString(), AgentReference::overview());
    // By the name of a type, which has no page of its own
    m_agent->request("r4", "reference", {{"about", "StaticVoxelMap"}});
    QTRY_COMPARE(m_agent->replyTo("r4")["failed"], QJsonValue("notFound"));
    QCOMPARE(m_agent->replyTo("r4")["message"].toString(), "There is no page \"StaticVoxelMap\". It is on: voxels.");
    m_agent->request("r5", "reference", {{"about", "../agent"}});
    QTRY_COMPARE(m_agent->replyTo("r5")["failed"], QJsonValue("notFound"));
    QVERIFY(m_agent->replyTo("r5")["message"].toString().endsWith("There are: " + names.join(", ") + "."));
    m_agent->request("r6", "reference", {{"about", 7}});
    QTRY_COMPARE(m_agent->replyTo("r6")["failed"], QJsonValue("notUnderstood"));
    // No question has to be open, and it changes nothing about one
    QCOMPARE(m_talk->phase(), AgentTalk::Thinking);
    m_agent->end();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    m_agent->send({{"type", "request"}, {"request", "r7"}, {"what", "reference"}, {"about", "lab"}});
    QTRY_COMPARE(m_agent->replyTo("r7")["text"].toString(), AgentReference::page("lab"));
    QCOMPARE(m_agent->heardOf("reply").size(), 7);
}

void TestAgent::aServiceThatLooksNothingUp_data()
{
    QTest::addColumn<bool>("said");
    QTest::newRow("says so") << true;
    QTest::newRow("says nothing") << false;
}

void TestAgent::aServiceThatLooksNothingUp()
{
    QFETCH(bool, said);
    if (said)
        m_agent->looksThingsUp = false;
    begin();
    // To the letter what it was told before there was something to look up
    QCOMPARE(m_agent->heardOf("start").first(),
             QJsonObject({{"type", "start"}, {"folder", m_dir->filePath("one")}, {"mayChangeFiles", false},
                          {"instructions", AgentTalk::instructionsFor(m_dir->filePath("one/Sandbox.qml"))}}));
    QVERIFY(!m_agent->heardOf("start").first()["instructions"].toString().contains("About what Clayground offers"));
}

void TestAgent::anAgentThatCannotUseTheFolder()
{
    begin();
    const auto started = [&](const char* type, bool may) {
        m_agent->send({{"type", type}, {"mayChangeFiles", may}, {"filesUsable", false}, {"message", "Not yet."}});
    };
    started("started", false);
    askAndWait();
    // Only somebody who switched it on has to know
    QCOMPARE(m_talk->notice(), "");
    m_talk->setMayChangeFiles(true);
    started("permitted", true);
    QTRY_COMPARE(m_talk->notice(), "The agent cannot change files: Not yet.");
}

void TestAgent::aServiceThatIsNotThere()
{
    m_agent->close();
    const quint16 speech = m_speech->port();
    m_speech->close();
    const auto settings = quick(settingsFile(*m_dir, m_agent->port(), speech));
    m_talk = std::make_unique<AgentTalk>(settings);
    m_talk->open();
    m_talk->enter(m_dir->filePath("one/Sandbox.qml"));
    QTRY_VERIFY(m_talk->missing().contains("refused"));
    QVERIFY(m_talk->missing().contains("agent's service is not there (127.0.0.1:"));
    QVERIFY(m_talk->missing().contains("speech service is not there (127.0.0.1:"));
    // It starts later: nobody has to do anything
    QVERIFY(m_speech->listen());
    QTRY_VERIFY(!m_talk->missing().contains("speech"));
    QVERIFY(m_agent->listen());
    QTRY_COMPARE(m_talk->missing(), "");
    QTRY_COMPARE(m_agent->heardOf("start").size(), 1);
}

void TestAgent::theAgentGoesDuringAnAnswer()
{
    begin();
    askAndWait();
    m_agent->sentence("One.");
    QTRY_COMPARE(m_sounds->size(), 1);
    m_agent->close();
    QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
    QVERIFY2(m_talk->notice().contains("connection"), qPrintable(m_talk->notice()));
    QVERIFY(m_talk->missing().contains("agent"));
    QCOMPARE(m_talk->answer(), "One. ");
    m_agent->heard.clear();
    QVERIFY(m_agent->listen());
    QTRY_COMPARE_WITH_TIMEOUT(m_agent->heardOf("start").size(), 1, 5000);
    // Nobody asks it again by himself
    QTest::qWait(100);
    QCOMPARE(m_agent->heardOf("ask").size(), 0);
}

void TestAgent::afterAClosedConversationTheNextQuestionStartsOne()
{
    begin();
    m_agent->send({{"type", "closed"}, {"reason", "not-logged-in"}, {"message", "Log in."}});
    // It has read that by the time it hears this
    m_agent->send({{"type", "error"}, {"message", "read"}});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("a message was refused - read"));
    QTest::qWait(100);
    askAndWait();
    QCOMPARE(m_agent->heardOf("start").size(), 2);
    QCOMPARE(m_agent->heard.last()["type"].toString(), "ask");
}

void TestAgent::theAgentFails()
{
    begin();
    askAndWait();
    m_agent->end("failed", "The usage limit is reached.");
    QTRY_COMPARE(m_talk->notice(), "The agent did not answer: The usage limit is reached.");
    QCOMPARE(m_talk->phase(), AgentTalk::Resting);
}

void TestAgent::theSpeechServiceRefuses_data()
{
    QTest::addColumn<QString>("path");
    QTest::addColumn<QString>("notice");
    QTest::newRow("to hear") << kHear << "The speech service did not understand the question: status 500, No such voice.";
    QTest::newRow("to speak") << kSay << "The speech service did not speak the answer: status 500, No such voice.";
}

void TestAgent::theSpeechServiceRefuses()
{
    QFETCH(QString, path);
    begin();
    m_speech->refuse[path] = 500;
    if (path == QLatin1String(kHear)) {
        m_talk->ask(toneWav(50), "Ada");
        QTRY_COMPARE(m_talk->phase(), AgentTalk::Resting);
        QCOMPARE(m_agent->heardOf("ask").size(), 0);
    } else {
        askAndWait();
        m_agent->sentence("One.");
        m_agent->sentence("Two.");
        // The text goes on
        QTRY_COMPARE(m_talk->answer(), "One. Two. ");
        QTRY_VERIFY(!m_talk->notice().isEmpty());
        QCOMPARE(m_sounds->size(), 0);
        QTest::qWait(50);
        QCOMPARE(m_speech->spoken.size(), 1);
    }
    QTEST(m_talk->notice(), "notice");
}

void TestAgent::aRefusedConnection_data()
{
    QTest::addColumn<QByteArray>("status");
    QTest::addColumn<QString>("why");
    QTest::newRow("token") << QByteArray("401 Unauthorized") << "refused the token";
    QTest::newRow("taken") << QByteArray("409 Conflict") << "another program";
}

void TestAgent::aRefusedConnection()
{
    QFETCH(QByteArray, status);
    QFETCH(QString, why);
    QTcpServer door;
    QVERIFY(door.listen(QHostAddress::LocalHost));
    connect(&door, &QTcpServer::newConnection, this, [&] {
        auto* socket = door.nextPendingConnection();
        connect(socket, &QTcpSocket::readyRead, socket, [socket, status] {
            socket->write("HTTP/1.1 " + status + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            socket->disconnectFromHost();
        });
    });
    const auto settings = quick(settingsFile(*m_dir, door.serverPort(), m_speech->port()));
    AgentTalk talk(settings);
    talk.open();
    QTRY_VERIFY2(talk.missing().contains(why), qPrintable(talk.missing()));
}

void TestAgent::anotherVersionOfTheMessages()
{
    m_agent->protocol = 2;
    const auto settings = quick(settingsFile(*m_dir, m_agent->port(), m_speech->port()));
    AgentTalk talk(settings);
    talk.enter(m_dir->filePath("one/Sandbox.qml"));
    talk.open();
    QTRY_VERIFY2(talk.missing().contains("version 2"), qPrintable(talk.missing()));
    QCOMPARE(m_agent->heard.size(), 0);
}

void TestAgent::theSceneSaysSomethingItself()
{
    const QString sandbox = m_dir->filePath("Hall.qml");
    QVERIFY(AgentTalk::instructionsFor(sandbox).contains("Hall.qml"));
    const auto plain = AgentTalk::instructionsFor(sandbox);
    write(m_dir->filePath("agent.md"), "The bird is called Zoë.\n");
    const auto own = AgentTalk::instructionsFor(sandbox);
    QVERIFY(own.startsWith(plain));
    QVERIFY(own.endsWith(QString::fromUtf8("The bird is called Zoë.\n")));
    write(m_dir->filePath("agent.md"), QByteArray(AgentTalk::kMostInstructions + 1, 'x'));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("is not sent"));
    QCOMPARE(AgentTalk::instructionsFor(sandbox), plain);
}

void TestAgent::whatIsSpoken_data()
{
    QTest::addColumn<QString>("sentence");
    QTest::addColumn<QStringList>("said");
    QTest::newRow("plain") << "It is 5 * 3 cm - quite small." << QStringList("It is 5 3 cm - quite small.");
    QTest::newRow("marks") << "# The **red** `pump`" << QStringList("The red pump");
    QTest::newRow("list") << "- a pump" << QStringList("a pump");
    QTest::newRow("minus") << "-5 degrees" << QStringList("-5 degrees");
    QTest::newRow("link") << "See [the page](http://x.y)." << QStringList("See the page.");
    QTest::newRow("nothing") << "**" << QStringList();
    const QString half = QString(300, 'a');
    QTest::newRow("comma") << half + ", " + half << QStringList({half + ",", half});
    QTest::newRow("space") << half + " " + half << QStringList({half, half});
    QTest::newRow("one word") << QString(401, 'a') << QStringList({QString(400, 'a'), "a"});
}

void TestAgent::whatIsSpoken()
{
    QFETCH(QString, sentence);
    QTEST(AgentTalk::spoken(sentence), "said");
}

void TestAgent::marks_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("shown");
    QTest::addColumn<QString>("first");
    QTest::newRow("none") << "A pump [1] stands there." << "A pump [1] stands there." << "";
    QTest::newRow("before") << "[[pump_2]] That is a pump." << "That is a pump." << "pump_2";
    QTest::newRow("between") << "That is [[pump 2]] the pump." << "That is the pump." << "pump 2";
    QTest::newRow("at the end") << "That is the pump [[pump_2]]." << "That is the pump." << "pump_2";
    QTest::newRow("last") << "That is the pump. [[pump_2]]" << "That is the pump." << "pump_2";
    QTest::newRow("two") << "[[a]] [[b]] Two of them. [[c]] And a third." << "Two of them. And a third." << "a";
    QTest::newRow("in a word") << "pump[[a]]s" << "pumps" << "a";
    QTest::newRow("a line") << "One.\n[[b]] Two." << "One.\nTwo." << "b";
    QTest::newRow("a letter of its own") << QString::fromUtf8("[[Kühler]] Das ist er.") << "Das ist er." << QString::fromUtf8("Kühler");
    // While it is written nobody sees the beginning of one
    QTest::newRow("begun") << "Look: [" << "Look:" << "";
    QTest::newRow("begun twice") << "Look: [[pum" << "Look:" << "";
    QTest::newRow("nearly there") << "Look: [[pump]" << "Look:" << "";
    QTest::newRow("never one") << "A list [[1, 2], [3, 4]] of numbers." << "A list [[1, 2], [3, 4]] of numbers." << "";
}

void TestAgent::marks()
{
    QFETCH(QString, text);
    QTEST(AgentMarks::without(text), "shown");
    QTEST(AgentMarks::first(text), "first");
    // However it comes, no bracket of a mark is ever shown
    if (!AgentMarks::first(text).isEmpty())
        for (qsizetype i = 0; i <= text.size(); ++i)
            QVERIFY2(!AgentMarks::without(text.left(i)).contains(u'['), qPrintable(text.left(i)));
}

void TestAgent::theAgentPoints()
{
    begin();
    QVERIFY(m_agent->heard.first()["instructions"].toString().contains("[[this]]"));
    askAndWait();
    QStringList seen;
    connect(m_talk.get(), &AgentTalk::changed, this, [&] { seen << m_talk->answer(); });
    // In pieces, as it is written
    for (const QString& piece : {"[", "[pump", "_2]", "] That is a pump. ", "It is off. [[door]]"})
        m_agent->send({{"type", "text"}, {"id", m_agent->id()}, {"text", piece}});
    m_agent->send({{"type", "sentence"}, {"id", m_agent->id()}, {"text", "[[pump_2]] That is a pump."}});
    m_agent->send({{"type", "sentence"}, {"id", m_agent->id()}, {"text", "It is off."}});
    // Alone it belongs to what comes next
    m_agent->send({{"type", "sentence"}, {"id", m_agent->id()}, {"text", "[[door]]"}});
    m_agent->sentence("Leave by that one.");
    m_agent->end();
    QTRY_COMPARE(m_sounds->size(), 3);
    QCOMPARE(m_speech->sentences(), QStringList({"That is a pump.", "It is off.", "Leave by that one."}));
    QCOMPARE(m_sounds->at(0).at(1).toString(), "pump_2");
    QCOMPARE(m_sounds->at(1).at(1).toString(), "");
    QCOMPARE(m_sounds->at(2).at(1).toString(), "door");
    QVERIFY(m_talk->answer().startsWith("That is a pump. It is off."));
    for (const QString& text : std::as_const(seen))
        QVERIFY2(!text.contains(u'['), qPrintable(text));
}

void TestAgent::theNamesGoWithAQuestion()
{
    begin();
    const auto text = [&] { return m_agent->heardOf("ask").last()["text"].toString(); };
    askAndWait();
    QCOMPARE(text(), "What is this?");
    m_talk->setThings({"hall", "pump_2"});
    askAndWait();
    QCOMPARE(text(), "What is this?\n\n[What has a name in the scene: hall, pump_2]");
    // Only what was understood is shown
    QCOMPARE(m_talk->question(), "What is this?");
    // The agent remembers them
    askAndWait();
    QCOMPARE(text(), "What is this?");
    m_talk->setThings({"hall"});
    askAndWait();
    QVERIFY(text().endsWith("in the scene: hall]"));
    m_talk->setThings({});
    askAndWait();
    QVERIFY(text().contains("any more"));
    // A new conversation knows nothing of them
    m_talk->setThings({"hall"});
    askAndWait();
    m_talk->enter(m_dir->filePath("two/Sandbox.qml"));
    askAndWait();
    QVERIFY(text().endsWith("in the scene: hall]"));
}

void TestAgent::settingsThatCannotBeUsed_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QString>("why");
    const QByteArray agent = R"("agent": {"address": "ws://127.0.0.1:1/x"})";
    const QByteArray speech = R"("speech": {"address": "http://localhost:2", "voices": {"de": "anna"}})";
    QTest::newRow("fine") << "{" + agent + "," + speech + "}" << "";
    QTest::newRow("no JSON") << QByteArray("{") << "no JSON object";
    QTest::newRow("no agent") << "{" + speech + "}" << "\"address\" in \"agent\"";
    QTest::newRow("no speech") << "{" + agent + "}" << "\"address\" in \"speech\"";
    QTest::newRow("no voice") << "{" + agent + R"(,"speech": {"address": "http://localhost:2"}})" << "\"voices\"";
    QTest::newRow("another word") << "{" + agent + "," + speech + R"(,"speach": {}})" << "does not know \"speach\"";
    QTest::newRow("another computer") << "{" + speech + R"(,"agent": {"address": "ws://192.168.1.2:1/x"}})"
                                      << "only a service on this computer";
    QTest::newRow("a character") << "{" + agent + "," + speech + R"(,"character": {"size": 180, "side": -90}})" << "";
    QTest::newRow("a character of letters") << "{" + agent + "," + speech + R"(,"character": {"size": "tall"}})"
                                            << "a number for \"size\"";
    QTest::newRow("a character of nothing") << "{" + agent + "," + speech + R"(,"character": {"size": 0}})"
                                            << "a number for \"size\"";
    QTest::newRow("a character with a name") << "{" + agent + "," + speech + R"(,"character": {"name": "Bo"}})"
                                             << "does not know \"name\" in \"character\"";
    QTest::newRow("another scheme") << "{" + speech + R"(,"agent": {"address": "http://127.0.0.1:1/x"}})" << "ws://";
}

void TestAgent::settingsThatCannotBeUsed()
{
    QFETCH(QByteArray, json);
    QFETCH(QString, why);
    const QString file = m_dir->filePath("agent.json");
    write(file, json);
    QString error;
    const auto settings = AgentSettings::read(file, &error);
    QCOMPARE(settings.isValid(), why.isEmpty());
    QVERIFY2(error.contains(why), qPrintable(error));
    if (json.contains("180")) {
        QCOMPARE(settings.characterSize, 180.);
        QCOMPARE(settings.characterSide, -90.);
        QCOMPARE(settings.characterAhead, 220.);
    }
    if (!why.isEmpty())
        QVERIFY(error.startsWith("--agent: " + file));
    QVERIFY(!AgentSettings::read(m_dir->filePath("nowhere.json"), &error).isValid());
    QVERIFY(error.contains("cannot be read"));
}

QTEST_GUILESS_MAIN(TestAgent)
#include "tst_agent.moc"
