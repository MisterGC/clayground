// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentmode.h"
#include "agentview.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"
#include "xrmode.h"

#include <agentlistener.h>
#include <agentmarks.h>
#include <clayanchor.h>
#include <claystorage.h>
#include <session.h>

#include <QApplication>
#include <QCursor>
#include <QLayout>
#include <QQuickItem>
#include <QQuickWidget>
#include <QtMath>
#include <cmath>

AgentMode::AgentMode(const AgentSettings& settings, ClayLiveLoader* loader, HotReloadContainer* container,
                     XrMode* xr, HostSession* host, QWidget* window, QObject* parent)
    : QObject(parent)
    , m_loader(loader)
    , m_container(container)
    , m_xr(xr)
    , m_host(host)
    , m_talk(settings)
    , m_language(qEnvironmentVariable(ClayScene::StorageDirEnvVar))
    , m_button(&m_sound)
    , m_bar(new AgentBar(window))
    , m_card(new AgentCard(container))
{
    window->layout()->addWidget(m_bar);
    m_presence = new AgentPresence(m_figure, container, xr, m_card, this);
    connect(m_presence, &AgentPresence::placed, this, &AgentMode::tell);
    connect(m_presence, &AgentPresence::moved, this, &AgentMode::tellFigure);
    m_presence->setAsker([this] { return asker(); });
    m_mouse = new AgentMouse(m_presence, container, this);
    if (m_host) {
        // A click is for a note while some are taken, and others see where it points
        m_mouse->setBusy([this] { return m_host->noting(); });
        connect(m_mouse, &AgentMouse::at, m_host, &Session::mouseAt);
    }
    // In the headset of --xr
    m_figure.setMovable(true);
    connect(&m_figure, &AgentFigure::carried, this, [this](const QVector3D& from, const QVector3D& way) {
        if (m_figure.pose().shown)
            m_presence->carry(AgentPresence::Stage, {from, way});
    });
    connect(&m_figure, &AgentFigure::letGo, this, [this] { m_presence->putDown(AgentPresence::Stage); });
    connect(&m_figure, &AgentFigure::heardFrom, &m_sound, &AgentSound::setPlace);
    connect(&m_figure, &AgentFigure::showsWordsChanged, this, [this] {
        if (m_host)
            m_host->setWordsAtFigure(m_figure.showsWords());
    });
    m_pictures = new AgentPictures(container, xr, m_presence, this);
    m_pictures->setAsker([this] { return asker(); });
    connect(&m_talk, &AgentTalk::fileChanged, m_pictures, &AgentPictures::expectReload);
    connect(&m_talk, &AgentTalk::pictureWanted, this, [this](const QString& request, const QJsonObject& wish) {
        m_pictures->take(wish, m_asked, [this, request](const QJsonObject& reply) { m_talk.givePicture(request, reply); });
    });
    m_outcomes = new AgentOutcomes(container, xr, host, this);
    connect(&m_talk, &AgentTalk::fileChanged, this, [this](const QString& id, const QString& path) {
        // Else the window would be drawn for nobody
        if (m_talk.hearsOutcomes())
            m_outcomes->changed(id, path);
    });
    connect(m_outcomes, &AgentOutcomes::told, &m_talk, &AgentTalk::tellOutcome);
    m_taken.setSingleShot(true);
    m_taken.setInterval(3000);
    connect(&m_taken, &QTimer::timeout, this, &AgentMode::tell);
    m_watches.setInterval(250);
    connect(&m_watches, &QTimer::timeout, this, &AgentMode::tellFigure);

    // Without a service the line says which one, and nobody would hear it
    connect(&m_key, &TalkKey::pressed, this, [this] {
        m_pointedAt = pointsAt();
        m_fromHeadset = false;
        m_presence->beSeen();
        m_button.hold(m_talk.missing().isEmpty());
    });
    connect(&m_key, &TalkKey::released, &m_button, &PushToTalk::letGo);
    connect(&m_key, &TalkKey::broken, &m_button, &PushToTalk::breakOff);
    connect(&m_button, &PushToTalk::spoken, this, [this](const QByteArray& wav) {
        // What it is on at the end of the question, else at its beginning
        const QJsonValue now = pointsAt();
        ask(wav, now.isNull() ? m_pointedAt : now);
    });
    connect(&m_button, &PushToTalk::silent, this, [this] {
        m_talk.stop();
        m_talk.forget();
        m_talk.tell(QStringLiteral("The microphone heard nothing. The system's settings say whether this program may use it"));
    });
    // Also when nothing was recorded, for want of a service or a microphone.
    // But why there is none has to stay, to be read.
    connect(&m_button, &PushToTalk::tapped, this, [this](bool failed) {
        if (!failed || answers())
            end();
    });

    connect(&m_sound, &AgentSound::changed, this, &AgentMode::tell);
    connect(&m_sound, &AgentSound::failed, this, [this](const QString& why) {
        complain(why.left(1).toUpper() + why.mid(1));
    });
    m_stays.setSingleShot(true);
    m_stays.setInterval(AgentListener::kStaysMs);
    connect(&m_stays, &QTimer::timeout, this, [this] { showWords({}); });
    connect(m_card, &AgentCard::closed, this, &AgentMode::closeWords);
    connect(&m_figure, &AgentFigure::wordsClosed, this, &AgentMode::closeWords, Qt::QueuedConnection);
    if (m_host)
        connect(m_host, &Session::wordsClosed, this, &AgentMode::closeWords, Qt::QueuedConnection);
    m_elsewhere.setSingleShot(true);
    connect(&m_elsewhere, &QTimer::timeout, this, &AgentMode::tell);
    connect(&m_talk, &AgentTalk::sound, this, &AgentMode::hear);
    connect(&m_talk, &AgentTalk::hushed, this, [this] {
        m_pictures->drop();
        m_elsewhere.stop();
        m_figure.hush();
        m_sound.hush();
        if (m_host)
            m_host->agent().hush();
    });
    connect(&m_talk, &AgentTalk::changed, this, &AgentMode::tell);

    connect(m_bar, &AgentBar::mayChangeAsked, &m_talk, &AgentTalk::setMayChangeFiles);
    connect(m_bar, &AgentBar::maySearchAsked, &m_talk, &AgentTalk::setMaySearchWeb);
    connect(m_bar, &AgentBar::mayPictureAsked, &m_talk, &AgentTalk::setMayTakePictures);
    connect(m_bar, &AgentBar::pressed, this, &AgentMode::end);

    connect(m_bar, &AgentBar::languagesOpened, &m_talk, &AgentTalk::readVoices);
    connect(m_bar, &AgentBar::languagePicked, &m_language, &LanguageChoice::choose);
    connect(&m_language, &LanguageChoice::changed, this, [this] { m_talk.setLanguage(m_language.language()); });
    connect(&m_scene, &SceneLanguage::said, this, [this](const QString& language, bool switched) {
        m_language.sceneSays(LanguageChoice::Window, language, switched);
    });
    // Before the other one is loaded, which says its own while that goes on
    connect(container, &HotReloadContainer::sourceChanged, &m_language, &LanguageChoice::leftScene);
    // By then the state it carries over a save is back
    connect(container, &HotReloadContainer::loadSucceeded, this, [this] { m_scene.of(m_container->rootObject()); });
    m_talk.setLanguage(m_language.language());

    const auto enter = [this] { m_talk.enter(m_loader->sandboxUrl().toLocalFile()); };
    connect(m_loader, &ClayLiveLoader::sandboxUrlChanged, this, enter);
    // The scene that a save puts there is over the text
    connect(container, &HotReloadContainer::loadingFinished, m_card, &QWidget::raise);
    enter();
    if (m_host)
        share();
    m_presence->findPlaces({settings.characterSize, settings.characterAhead, settings.characterSide});
    m_talk.open();
    tell();
}

void AgentMode::share()
{
    AgentShare& agent = m_host->agent();
    connect(m_bar, &AgentBar::headsetPicked, &agent, &AgentShare::setMine);
    connect(&agent, &AgentShare::sceneSaid, this, [this](const QString& language, bool switched) {
        m_language.sceneSays(LanguageChoice::Headset, language, switched);
    });
    connect(m_bar, &AgentBar::soundHereAsked, this, [this] {
        if (!soundHere())
            m_sound.hush();
    });
    connect(&agent, &AgentShare::headsetsChanged, this, [this] {
        m_bar->offerSoundHere(m_host->agent().hasMine());
        if (!soundHere())
            m_sound.hush();
        if (!m_host->agent().headsets().isEmpty())
            m_presence->beAPerson();
        const bool own = m_host->agent().hasMine();
        if (!own)
            m_language.left(LanguageChoice::Headset);
        // Theirs from the moment it is marked, before they have asked anything
        if (own != std::exchange(m_hasMine, own))
            m_fromHeadset = own;
        tell();
    });
    connect(&agent, &AgentShare::asksChanged, this, [this] {
        m_fromHeadset = m_fromHeadset || m_host->agent().asks() != AgentShare::Nothing;
        tellFigure();
    });
    connect(&agent, &AgentShare::asked, this, [this](const QByteArray& wav, const QJsonValue& pointsAt) {
        const QString missing = m_talk.missing();
        if (missing.isEmpty())
            ask(wav, pointsAt);
        else
            complain(missing);
    });
    connect(&agent, &AgentShare::tapped, this, &AgentMode::end);
    connect(&agent, &AgentShare::carried, this, [this](const QVector3D& from, const QVector3D& way) {
        if (m_figure.pose().shown)
            m_presence->carry(AgentPresence::Headset, {from, way});
    });
    connect(&agent, &AgentShare::putDown, this, [this] { m_presence->putDown(AgentPresence::Headset); });
}

// Whoever shares the scene, wherever they asked
void AgentMode::ask(const QByteArray& wav, const QJsonValue& pointsAt)
{
    const QString name = m_loader->sessionName();
    m_heard = false;
    m_asked = ClayScene::placeOf(pointsAt);
    m_askedName = pointsAt["name"].toString();
    m_talk.setThings(m_presence->things());
    const auto look = asker().look;
    m_talk.ask(wav, name.isEmpty() ? Session::ownName() : name, pointsAt,
               look ? ClayScene::placeList(look->eyes) : QJsonValue());
}

void AgentMode::hear(const QByteArray& wav, const QString& pointsTo)
{
    m_heard = true;
    // What they pointed at themselves is shown where they did, whichever way the
    // agent calls it: others can have the same name, and it can be long (#771)
    std::optional<QVector3D> place;
    if (pointsTo == QLatin1String(AgentMarks::kThis) || (!pointsTo.isEmpty() && pointsTo == m_askedName))
        place = m_asked;
    // Else where it is now: a save or the scene itself may have moved it
    if (!place && !pointsTo.isEmpty())
        place = m_presence->find(pointsTo, m_asked);
    m_figure.say(wav, place);
    if (soundHere())
        m_sound.play(wav);
    if (m_host) {
        m_host->agent().play(wav, place);
        m_elsewhere.start(qMax(0, m_elsewhere.remainingTime()) + AgentVoice::lengthMs(wav));
    }
    tellFigure();
}

AgentPose::Doing AgentMode::doing() const
{
    const auto asks = m_host ? m_host->agent().asks() : AgentShare::Nothing;
    if (m_sound.recording() || asks == AgentShare::Speaks)
        return AgentPose::Listening;
    if (asks == AgentShare::Sent)
        return AgentPose::Thinking;
    if (m_talk.phase() == AgentTalk::Changing)
        return AgentPose::Changing;
    if (m_talk.phase() == AgentTalk::Searching)
        return AgentPose::Searching;
    // Until something is heard it thinks, also while it writes already
    const bool heard = m_heard || !m_talk.notice().isEmpty();
    if (answers() && heard && m_talk.phase() != AgentTalk::Hearing)
        return AgentPose::Speaking;
    return answers() ? AgentPose::Thinking : AgentPose::Resting;
}

AgentPresence::Asker AgentMode::asker() const
{
    AgentPresence::Asker out;
    // A new question ends that
    out.shows = doing() != AgentPose::Listening && m_figure.shows();
    if (m_fromHeadset && m_host) {
        out.who = m_host->agent().mine();
        out.look = m_host->lookOf(out.who);
        out.inHeadset = true;
    } else {
        out.look = m_figure.lookNow();
        out.inHeadset = m_figure.inHeadset();
    }
    return out;
}

void AgentMode::tellFigure()
{
    const auto place = m_presence->place();
    AgentPose pose;
    pose.shown = m_talk.agentIsThere() && place;
    if (pose.shown) {
        pose.arrival = m_presence->arrival();
        pose.at = place->at;
        pose.yaw = place->yaw;
        pose.size = place->size;
        pose.doing = doing();
        const bool stands = pose.doing == AgentPose::Resting && !m_presence->glides();
        if (const auto who = stands ? std::nullopt : asker().look) {
            if (pose.doing != AgentPose::Resting)
                pose.sees = who->eyes;
            const QVector3D way = who->eyes - pose.at;
            if (std::hypot(way.x(), way.z()) > pose.size * 0.05f)
                m_facing = Facing{pose.arrival, float(qRadiansToDegrees(std::atan2(way.x(), way.z())))};
        }
        if (m_facing && m_facing->arrival == pose.arrival)
            pose.yaw = m_facing->yaw;
    }
    if (pose.doing == AgentPose::Resting)
        m_watches.stop();
    else if (!m_watches.isActive())
        m_watches.start();
    m_figure.show(pose);
    if (m_host)
        m_host->agent().showFigure(pose);
    if (!pose.shown)
        m_presence->putDown();
}

// They hear it where they are: in their headset once one is marked
bool AgentMode::soundHere() const
{
    return !m_host || !m_host->agent().hasMine() || m_bar->soundHere();
}

// What the mouse is on. Not when something else is over the scene there.
QJsonValue AgentMode::pointsAt() const
{
    if (m_xr && m_xr->inHeadset())
        return pointedByLaser(m_xr->stage());
    const QPoint place = QCursor::pos();
    auto* scene = qobject_cast<QQuickWidget*>(QApplication::widgetAt(place));
    if (!scene || !scene->rootObject() || scene->rootObject() != m_container->rootObject())
        return {};
    return ClayScene::pointedAt(scene->rootObject(), scene->mapFromGlobal(QPointF(place)),
                                [scene] { scene->grabFramebuffer(); });
}

bool AgentMode::answers() const
{
    return m_talk.phase() != AgentTalk::Resting || m_talk.makesSound() || m_sound.playing()
        || (m_host && m_elsewhere.isActive());
}

void AgentMode::end()
{
    if (answers())
        m_talk.stop();
    else
        m_talk.forget();
}

void AgentMode::showWords(const AgentWords& words)
{
    m_figure.setWords(words);
    if (m_host)
        m_host->setAgentWords(words);
}

void AgentMode::closeWords()
{
    m_closed.close();
    tell();
}

void AgentMode::complain(const QString& notice)
{
    m_closed.open();
    m_talk.tell(notice);
    tell();
}

void AgentMode::tell()
{
    const QString missing = m_talk.missing();
    const int pictures = m_talk.pictures();
    if (pictures > m_pictureCount)
        m_taken.start();
    else if (!pictures)
        m_taken.stop();
    m_pictureCount = pictures;
    // Of the last question, for whoever looked away when it was taken
    const QString taken = pictures == 0 ? QString()
        : pictures == 1 ? QStringLiteral(". It took a picture of the scene")
                        : QStringLiteral(". It took %1 pictures of the scene").arg(pictures);
    // For everybody, wherever they read it
    QString doing;
    if (m_taken.isActive() && m_talk.phase() != AgentTalk::Resting)
        doing = QStringLiteral("The agent took a picture of the scene ...");
    else if (m_talk.phase() == AgentTalk::Hearing)
        doing = QStringLiteral("Turning what was said into text ...");
    else if (m_talk.phase() == AgentTalk::Thinking)
        doing = QStringLiteral("The agent thinks ...");
    else if (m_talk.phase() == AgentTalk::Changing)
        doing = QStringLiteral("The agent changes the scene ...");
    else if (m_talk.phase() == AgentTalk::Searching)
        doing = QStringLiteral("The agent searches the web ...");
    const bool own = m_host && m_host->agent().hasMine();
    if (m_sound.recording())
        m_bar->say(QStringLiteral("\u25CF Recording. Let go to ask"), AgentBar::Recording);
    else if (!missing.isEmpty())
        m_bar->say(missing, AgentBar::Trouble);
    else if (!doing.isEmpty())
        m_bar->say(doing, AgentBar::Plain);
    else if (answers())
        m_bar->say(QStringLiteral("The agent answers. Tap %1 to stop it").arg(TalkKey::name()) + taken, AgentBar::Plain);
    else if (own)
        m_bar->say(QStringLiteral("Ask the agent from your headset, or hold %1 here").arg(TalkKey::name()) + taken, AgentBar::Plain);
    else
        m_bar->say(QStringLiteral("Hold %1 and ask the agent something").arg(TalkKey::name()) + taken, AgentBar::Plain);
    m_bar->showMayChange(m_talk.mayChangeFiles());
    m_bar->showMaySearch(m_talk.canSearchWeb(), m_talk.maySearchWeb());
    m_bar->showMayPicture(m_talk.canTakePictures(), m_talk.mayTakePictures());
    m_bar->offerLanguages(m_talk.languages(), m_talk.language());

    // What concerns the settings is for whoever sits here
    QStringList notices{m_talk.notice(), m_talk.settingsNotice()};
    notices.removeAll({});
    const AgentWords words{doing, m_talk.question(), m_talk.answer().trimmed(), m_talk.notice(), !answers()};
    AgentWords here = words;
    here.notice = notices.join(u'\n');
    m_closed.hear(here);
    const bool closed = m_closed.isClosed();
    const bool text = !closed && (!here.question.isEmpty() || !here.notice.isEmpty());
    m_bar->offer(answers() ? QStringLiteral("Stop") : text ? QStringLiteral("Hide text") : QString());
    if (closed)
        m_card->show({}, {}, {});
    else
        m_card->show(here.question, here.answer, here.notice);
    tellFigure();
    const bool news = !(words == m_words);
    m_words = words;
    const bool turned = closed != std::exchange(m_wasClosed, closed);
    if (news || turned) {
        showWords(closed ? AgentWords() : words);
        if (words.over)
            m_stays.start();
        else
            m_stays.stop();
    }
    if (!m_host)
        return;
    AgentShare& agent = m_host->agent();
    // Nobody marks one for an agent that is not there
    m_bar->offerHeadsets(missing.isEmpty() || own ? agent.headsets() : QList<AgentShare::Headset>());
    agent.show(words);
    agent.setAgent(missing.isEmpty(), missing);
}
