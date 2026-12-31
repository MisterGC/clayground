// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agenttalk.h"
#include "agentmarks.h"
#include "agentreference.h"
#include "languagechoice.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

namespace {
const char* const kInstructions = R"(You talk with somebody who is looking at a running scene made with Clayground, a toolkit for Qt and QML. The scene is a QML program, and its files are in the folder of this conversation. When one of them is saved, the scene is loaded again and shows the change.

They speak to you, and your answer is read aloud to them, sentence by sentence, while you write it. So:

- Answer in the language of the question. A line in round brackets below a question is from the program and not from them: do as it says from then on, and never speak of it.
- Begin with a short sentence of about ten words that already answers. It is spoken once it is finished, and until then they hear nothing.
- Answer in one to three short sentences. Say more only when you are asked for it.
- Write what can be spoken: whole sentences in plain words. No Markdown, no lists, no code, no file names or line numbers unless they are asked for.
- What they said was turned into text by a machine. When a word makes no sense, think of one that sounds like it.
- With a question comes what they point at, when there is something. Then "this" and "that" mean it. When they say "this" and point at nothing, ask what they mean.
- In a 3D scene the exact place they point at can come with it, in the coordinates of the whole scene, and the way the surface faces there, as a direction of length 1. Then "there" and "here" mean this place, and what they want put there goes onto that surface: it stands on a floor or a slope and hangs on a wall. Where their own eyes are can come as well.
- Talk about what they see, not about how it is programmed, unless they ask for that.

About the figure that stands in the scene for you:

- People see it think, speak and work, and your voice comes from it. It is no part of the program, so do not look for it in the files.
- It can point at something. Write the name of the thing in double brackets at the beginning of the sentence that is about it: [[north door]] That door is locked. Nobody sees or hears the brackets.
- A question comes with the names there are, the first time and whenever they change. Write a name exactly as it stands there. [[this]] is what they point at themselves.
- Point when you talk about something that stands there, once for each thing, and not when it has no name.

About changes to the scene:

- Change something only when they ask for it. Say in one short sentence what you are going to do, then do it, then say that it is done.
- Make the smallest change that does it, and leave everything else as it is.
- When you may not change files, say that the switch "May change files" under the scene allows it. When something is outside the folder, say that you cannot change it.
)";

const char* const kAboutTheWeb = R"(
About searching the web:

- You may search only while the switch "May search the web" under the scene is on. When a question needs it and you may not, say that this switch allows it.
- Never put names, places, numbers or other text from the files of the scene into a search, unless they said it in the question.
)";

const char* const kAboutPictures = R"(
About pictures of the scene:

- You can ask for a picture of the scene: of what they see at this moment, or from a place you choose. You may do so only while the switch "May take pictures" under the scene is on. When you need one and may not, say that this switch allows it.
- When you have changed how something looks, look at it before you say that it is done, from a place where the change shows. When something is wrong, repair it.
- When you want to see a thing whole, go far enough away and look at it by its name.
- A figure in the picture that stands there and does nothing else is you. Others in it are people who look at the scene.
- Do not describe a picture unless they ask what is in it.
)";

const char* const kAboutOutcomes = R"(
About what comes of your changes:

- After a change you are told by the program whether the scene was loaded, what went wrong in it, with the file and the line, and how many pictures a second it is drawn with. Wait for that before you say that it is done.
- Repair what is new by yourself, and then say that it is done. What is marked as old was there before your change: leave it, unless it is what you were to repair.
- When the scene did not load they still see the one before.
- Fewer than 30 pictures a second at the window are too few. In a headset it should be 72, and below 65 it stutters. When your change did that, make it simpler: fewer models, fewer lights.
- Some mistakes show only later, when somebody uses the thing. You are told of those as well.
- Do not speak of any of this unless you cannot repair it or they ask.
)";

const char* const kAboutTheReference = R"(
About what Clayground offers:

- Clayground has parts of its own for a scene. There is a page about each kind, with an example that works, and you can look a page up by its name.
- Look the page up before you use something of Clayground that the files of the scene do not show already, and write it as the example does. A name you only guess is a mistake.
- When something you want has a page, take it instead of making it yourself.
- What the makers of the scene say about it comes before the pages.
- An example whose root is a Node goes into a 3D scene. Any other is a whole scene, or goes into the window beside what is there.

The pages:

)";

double seconds(const QElapsedTimer& since)
{
    return since.elapsed() / 1000.0;
}
} // namespace

AgentTalk::AgentTalk(const AgentSettings& settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_link(settings)
    , m_speech(settings)
{
    connect(&m_link, &AgentLink::changed, this, &AgentTalk::changed);
    connect(&m_speech, &SpeechService::changed, this, &AgentTalk::changed);
    connect(&m_link, &AgentLink::cannotChangeFiles, this, [this](const QString& why) {
        tell(QStringLiteral("The agent cannot change files: %1").arg(why));
    });
    connect(&m_link, &AgentLink::stateCame, this, [this](const QString& id, const QString& state) {
        if (id != m_id)
            return;
        static const QHash<QString, Phase> phases{{"writing", Writing}, {"changing", Changing}, {"searching", Searching}};
        go(phases.value(state, Thinking));
    });
    connect(&m_link, &AgentLink::textCame, this, [this](const QString& id, const QString& text) {
        if (id != m_id)
            return;
        m_written += text;
        m_answer = AgentMarks::without(m_written);
        emit changed();
    });
    connect(&m_link, &AgentLink::sentenceCame, this, [this](const QString& id, const QString& sentence) {
        if (id != m_id || m_silent)
            return;
        if (const QString marked = AgentMarks::first(sentence); !marked.isEmpty())
            m_pointsTo = marked;
        const auto pieces = spoken(AgentMarks::without(sentence));
        for (const QString& piece : pieces)
            m_toSay << Piece{piece, std::exchange(m_pointsTo, {})};
        sayNext();
    });
    connect(&m_link, &AgentLink::fileChanged, this, [this](const QString& id, const QString& path) {
        qInfo().noquote() << "agent: changed" << path;
        emit fileChanged(id, path);
    });
    connect(&m_link, &AgentLink::requested, this, [this](const QString& id, const QString& request, const QString& what,
                                                         const QJsonObject& wish) {
        if (id != m_id)
            m_link.refuse(request, QStringLiteral("over"), QStringLiteral("The question was stopped."));
        else if (what != QLatin1String("picture"))
            m_link.refuse(request, QStringLiteral("unknown"), QStringLiteral("This Dojo cannot give that."));
        else if (!mayTakePictures())
            refusePicture(request);
        else
            emit pictureWanted(request, wish);
    });
    connect(&m_link, &AgentLink::ended, this, [this](const QString& id, const QString& result, const QString& why) {
        if (id != m_id)
            return;
        m_id.clear();
        qInfo().noquote() << QStringLiteral("agent: %1 after %2 s").arg(result).arg(seconds(m_since), 0, 'f', 1);
        if (result == QLatin1String("failed"))
            m_notice = QStringLiteral("The agent did not answer: %1").arg(why);
        go(Resting);
    });
}

void AgentTalk::open()
{
    m_link.open();
    m_speech.open();
}

void AgentTalk::enter(const QString& sandbox)
{
    if (sandbox == m_sandbox || sandbox.isEmpty())
        return;
    if (!m_sandbox.isEmpty()) {
        stop();
        forget();
    }
    m_sandbox = sandbox;
    m_link.begin(instructions(sandbox), QFileInfo(sandbox).absolutePath());
}

QString AgentTalk::instructionsFor(const QString& sandbox)
{
    const auto all = instructions(sandbox);
    return all.general + all.scene;
}

AgentLink::Instructions AgentTalk::instructions(const QString& sandbox)
{
    QString scene = QStringLiteral("\nThe scene that is shown is the file %1.\n").arg(QFileInfo(sandbox).fileName());
    if (const QString own = ownInstructions(sandbox); !own.isEmpty())
        scene += QStringLiteral("\nWhoever made the scene says about it:\n\n") + own;
    return {QString::fromUtf8(kInstructions), QString::fromUtf8(kAboutTheWeb), QString::fromUtf8(kAboutPictures),
            QString::fromUtf8(kAboutOutcomes), QString::fromUtf8(kAboutTheReference) + AgentReference::overview(), scene};
}

QString AgentTalk::ownInstructions(const QString& sandbox)
{
    QFile own(QFileInfo(sandbox).absoluteDir().filePath(QLatin1String(kOwnInstructions)));
    if (!own.open(QIODevice::ReadOnly))
        return {};
    if (own.size() > kMostInstructions) {
        qWarning().noquote() << "agent:" << own.fileName() << "is longer than"
                             << kMostInstructions / 1024 << "KB and is not sent";
        return {};
    }
    qInfo().noquote() << "agent: instructions of the scene from" << own.fileName();
    return QString::fromUtf8(own.readAll());
}

void AgentTalk::setLanguage(const QString& language)
{
    if (m_chosen == language)
        return;
    m_chosen = language;
    m_link.setLanguage(language.isEmpty() ? QString() : LanguageChoice::nameOf(language));
    qInfo().noquote() << "agent: the language is" << (language.isEmpty() ? QStringLiteral("as spoken") : LanguageChoice::nameOf(language));
    emit changed();
}

void AgentTalk::readVoices()
{
    const auto before = m_settings.voices;
    const QString error = m_settings.readVoicesAgain();
    const QString said = std::exchange(m_settingsNotice, error.isEmpty()
        ? QString() : QStringLiteral("The voices stay as they were. %1").arg(error));
    if (m_settings.voices != before || m_settingsNotice != said)
        emit changed();
}

void AgentTalk::setMayChangeFiles(bool may)
{
    if (m_link.mayChangeFiles() == may)
        return;
    m_link.setMayChangeFiles(may);
    qInfo().noquote() << "agent:" << (may ? "may change files from the next question on" : "may not change files");
    emit changed();
}

void AgentTalk::setMaySearchWeb(bool may)
{
    if (m_link.maySearchWeb() == may)
        return;
    m_link.setMaySearchWeb(may);
    qInfo().noquote() << "agent:" << (maySearchWeb() ? "may search the web from the next question on" : "may not search the web");
    emit changed();
}

void AgentTalk::setMayTakePictures(bool may)
{
    if (m_link.mayTakePictures() == may)
        return;
    m_link.setMayTakePictures(may);
    qInfo().noquote() << "agent:" << (mayTakePictures() ? "may take pictures of the scene" : "may not take pictures of the scene");
    emit changed();
}

void AgentTalk::givePicture(const QString& request, const QJsonObject& picture)
{
    if (!mayTakePictures()) {
        refusePicture(request);
        return;
    }
    if (m_link.reply(request, picture) && picture.contains("data")) {
        ++m_pictures;
        emit changed();
    }
}

void AgentTalk::refusePicture(const QString& request)
{
    m_link.refuse(request, QStringLiteral("notAllowed"),
                  QStringLiteral("You may not take pictures: the switch \"May take pictures\" under the scene is off."));
}

QString AgentTalk::missing() const
{
    QStringList out;
    if (!m_link.isThere())
        out << QStringLiteral("The agent's service is not there (%1%2)")
                   .arg(m_settings.agent.authority(), m_link.why().isEmpty() ? QString() : ": " + m_link.why());
    if (!m_speech.isThere())
        out << QStringLiteral("The speech service is not there (%1)").arg(m_settings.speech.authority());
    return out.join(QStringLiteral(". "));
}

void AgentTalk::go(Phase phase)
{
    m_phase = phase;
    emit changed();
}

void AgentTalk::tell(const QString& notice)
{
    if (m_notice == notice)
        return;
    m_notice = notice;
    emit changed();
}

void AgentTalk::stop()
{
    // First, so that nothing that comes meanwhile is taken for it
    const QString id = std::exchange(m_id, {});
    m_toSay.clear();
    m_pointsTo.clear();
    m_saying = false;
    m_speech.drop();
    if (!id.isEmpty())
        m_link.stop(id);
    emit hushed();
    go(Resting);
}

void AgentTalk::forget()
{
    m_question.clear();
    m_answer.clear();
    m_written.clear();
    m_notice.clear();
    m_settingsNotice.clear();
    m_pictures = 0;
    emit changed();
}

void AgentTalk::ask(const QByteArray& wav, const QString& asker, const QJsonValue& pointsAt, const QJsonValue& from)
{
    stop();
    forget();
    readVoices();
    m_silent = false;
    m_first = true;
    m_since.start();
    go(Hearing);
    m_speech.hear(wav, m_chosen, [this, language = m_chosen, asker, pointsAt, from](const SpeechService::Heard& heard) {
        understood(heard, language, asker, pointsAt, from);
    });
}

void AgentTalk::understood(const SpeechService::Heard& heard, const QString& language, const QString& asker,
                           const QJsonValue& pointsAt, const QJsonValue& from)
{
    if (!heard.error.isEmpty()) {
        m_notice = QStringLiteral("The speech service did not understand the question: %1").arg(heard.error);
        go(Resting);
        return;
    }
    if (heard.text.isEmpty()) {
        m_notice = QStringLiteral("Nothing was understood. Hold the key while you speak");
        go(Resting);
        return;
    }
    // A short question is sometimes taken for one in a language nobody here
    // speaks. Then the one before says more.
    if (!language.isEmpty())
        m_language = language;
    else if (m_settings.voices.contains(heard.language))
        m_language = heard.language;
    m_question = heard.text;
    qInfo().noquote() << QStringLiteral("agent: understood after %1 s, language %2")
                             .arg(seconds(m_since), 0, 'f', 1)
                             .arg(!language.isEmpty()           ? language + QStringLiteral(" as chosen")
                                  : heard.language.isEmpty() ? QStringLiteral("not known")
                                                             : heard.language);
    if (!m_link.isThere()) {
        m_notice = QStringLiteral("The agent's service is not there, so nobody was asked");
        go(Resting);
        return;
    }
    m_id = m_link.ask(m_question, asker, pointsAt, m_things,
                      language.isEmpty() ? QString() : LanguageChoice::nameOf(language), from);
    go(Thinking);
}

QString AgentTalk::voice() const
{
    const auto& voices = m_settings.voices;
    return voices.value(m_language, voices.value(QStringLiteral("en"), voices.first()));
}

QStringList AgentTalk::spoken(const QString& sentence)
{
    static const QRegularExpression link(QStringLiteral("\\[([^\\]]*)\\]\\([^)]*\\)"));
    static const QRegularExpression head(QStringLiteral("^\\s*(#+|[-*+])\\s+"));
    static const QRegularExpression marks(QStringLiteral("[*`]"));
    QString rest = QString(sentence).replace(link, QStringLiteral("\\1")).remove(head).remove(marks).simplified();
    QStringList out;
    while (rest.size() > kMostSpoken) {
        // After a comma, else between two words
        qsizetype end = rest.lastIndexOf(QStringLiteral(", "), kMostSpoken - 2) + 1;
        if (end < kMostSpoken / 4)
            end = rest.lastIndexOf(u' ', kMostSpoken - 1);
        if (end < kMostSpoken / 4)
            end = kMostSpoken;
        out << rest.left(end).trimmed();
        rest = rest.mid(end).trimmed();
    }
    if (!rest.isEmpty())
        out << rest;
    return out;
}

// One at a time: so they come in their order, and the service is not asked for
// ten sentences of an answer that is stopped after the first
void AgentTalk::sayNext()
{
    if (m_saying || m_toSay.isEmpty())
        return;
    m_saying = true;
    const Piece piece = m_toSay.dequeue();
    m_speech.say(piece.text, voice(), [this, pointsTo = piece.pointsTo](const QByteArray& wav, const QString& error) {
        m_saying = false;
        if (!error.isEmpty()) {
            m_silent = true;
            m_toSay.clear();
            tell(QStringLiteral("The speech service did not speak the answer: %1").arg(error));
            emit changed();
            return;
        }
        if (std::exchange(m_first, false))
            qInfo().noquote() << QStringLiteral("agent: the first sentence is there after %1 s")
                                     .arg(seconds(m_since), 0, 'f', 1);
        emit sound(wav, pointsTo);
        sayNext();
        emit changed();
    });
}
