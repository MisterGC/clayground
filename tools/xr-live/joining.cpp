// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "joining.h"
#include "livescene.h"

#include <clayscenequery.h>

#include <QCoreApplication>
#include <QQuickItem>
#include <QVariant>

Joining::Joining(QObject* stage, QQmlEngine* engine, LiveScene* scene, const QString& folder, QObject* parent)
    : QObject(parent)
    , m_stage(stage)
    , m_engine(engine)
    , m_scene(scene)
    , m_guest(folder)
    , m_agent(&m_guest)
{
    // As in a Dojo that joins: CadWriter of Clayground.Cad3d asks for this
    QCoreApplication::instance()->setProperty("clayCadWriteRefused", QStringLiteral(
        "this scene is somebody else's: who shares it can save it as a CAD file"));
    m_missingSaid.setSingleShot(true);
    m_missingSaid.setInterval(15000);
    connect(&m_missingSaid, &QTimer::timeout, this, &Joining::tell);
    m_guest.setCanAsk(true);
    m_stage->setProperty("build", QStringLiteral("Clayground %1").arg(Session::build()));
    m_agent.setButton(m_stage->property("askButton").toString());
    m_agent.setEngine(m_engine);
    m_agent.setPointsAt([this] { return pointedByLaser(m_stage); });
    connect(&m_agent, &AgentListener::changed, this, &Joining::listen);
    connect(&m_language, &SceneLanguage::said, &m_agent, &AgentListener::sceneSays);
    if (m_stage->metaObject()->indexOfSignal("askTurned(bool)") >= 0)
        connect(m_stage, SIGNAL(askTurned(bool)), this, SLOT(askHeld(bool)));

    if (m_stage->metaObject()->indexOfSignal("languageAsked()") >= 0)
        connect(m_stage, SIGNAL(languageAsked()), this, SLOT(switchLanguage()));

    connect(m_stage, SIGNAL(codeEntered(QString)), this, SLOT(enter(QString)));
    connect(m_stage, SIGNAL(agreed()), &m_guest, SLOT(agree()));
    connect(m_stage, SIGNAL(leaveAsked()), this, SLOT(leave()));
    connect(&m_guest, &Session::changed, this, &Joining::tell);
    connect(&m_guest, &GuestSession::waited, this, &Joining::tell);

    connect(&m_guest.source(), &LiveSource::ready, this, [this](const QString& folder, const QString& entry) {
        m_scene->setName(m_guest.source().scene());
        m_version = m_guest.source().state().value("version").toString();
        m_scene->load(folder, entry);
    });
    connect(m_scene, &LiveScene::shown, this, [this](const QString& folder) {
        m_shown = folder;
        // The scene that has just gone may have taken the button with it
        listen();
        m_language.of(m_scene->root());
        m_missingSaid.start();
        m_guest.shown(folder);
        m_agent.sceneCame(m_version);
    });
    connect(m_scene, &LiveScene::failed, this, [this](const QString& why) {
        m_guest.source().keepOnly(m_shown);
        m_guest.setNotice(why + (m_scene->root() ? QStringLiteral("\n\nThis is the last scene that worked.")
                                                 : QString()));
        m_agent.sceneCame(m_version, why);
    });
    tell();
}

Joining::~Joining()
{
    QCoreApplication::instance()->setProperty("clayCadWriteRefused", QVariant());
    disconnect(&m_guest, nullptr, this, nullptr);
    m_guest.leave();
}

void Joining::listen()
{
    // Not before: in a session without an agent the buttons are the scene's
    if (!m_agent.isThere() && !m_agent.isMine())
        return;
    QMetaObject::invokeMethod(m_stage, "listenForAsk");
    if (switchesLanguage())
        QMetaObject::invokeMethod(m_stage, "listenForLanguage");
}

bool Joining::switchesLanguage() const
{
    return m_scene->root() && ClayScene::hasFunction(m_scene->root(), QStringLiteral("switchAgentLanguage"));
}

// What it says then is heard by m_language, and by the host from their headset
void Joining::switchLanguage()
{
    if ((m_agent.isThere() || m_agent.isMine()) && switchesLanguage())
        QMetaObject::invokeMethod(m_scene->root(), "switchAgentLanguage");
}

void Joining::askHeld(bool held)
{
    if (held)
        m_agent.hold();
    else
        m_agent.letGo();
}

void Joining::enter(const QString& code)
{
    // The others stand on the stage, which stays through every save
    if (!m_guest.enter(m_engine, code))
        return;
    m_guest.enterStage(m_stage);
    // Nothing of it is made before the host says that there is one (#763)
    m_agent.figure().enterStage(m_engine, m_stage);
}

void Joining::leave()
{
    // The try has ended just before the button was hit: why is still to be read
    if (m_guest.phase() == GuestSession::Entering && !m_scene->root())
        return;
    m_guest.leave();
    m_shown.clear();
    m_scene->clear();
    if (auto* notes = m_stage->property("notes").value<QObject*>())
        notes->setProperty("scene", QString());
    tell();
}

void Joining::tell()
{
    const auto phase = m_guest.phase();
    const bool scene = m_scene->root() != nullptr;
    QString page = QStringLiteral("busy"), title, text;
    switch (phase) {
    case GuestSession::Entering:
        page = QStringLiteral("code");
        title = QStringLiteral("Join a session");
        // Why it did not work takes the place of it
        if (m_guest.notice().isEmpty())
            text = QStringLiteral("Type the code that the other one's Dojo shows: twelve digits on the same Wi-Fi, "
                                  "eighteen over the internet.");
        break;
    case GuestSession::Asking:
        page = QStringLiteral("ask");
        title = QStringLiteral("Join %1?").arg(m_guest.hostName());
        text = m_guest.question();
        break;
    default:
        title = m_guest.doing();
        text = m_guest.progress();
    }
    // A lost connection leaves the person in the scene
    if (scene && page == QLatin1String("busy")) {
        page = QStringLiteral("inside");
        title = QStringLiteral("%1's session").arg(m_guest.hostName());
        text = m_guest.what() + QStringLiteral("\n\nA on the right controller brings this board back.");
        for (const QString& missing : m_scene->missing().mid(0, 2))
            text += u'\n' + missing + u'.';
    }
    m_stage->setProperty("pageTitle", title);
    m_stage->setProperty("pageText", text);
    m_stage->setProperty("pageNotice", m_guest.notice());
    m_stage->setProperty("page", page);
    // In the scene the board is away, so what there is to say has its own
    QString message = page == QLatin1String("inside") ? m_guest.notice() : QString();
    // Nothing in the scene says why a model is not there
    if (const QStringList missing = m_scene->missing(); message.isEmpty() && m_missingSaid.isActive()
        && page == QLatin1String("inside") && !missing.isEmpty())
        message = missing.mid(0, 3).join(QStringLiteral(".\n")) + u'.';
    m_stage->setProperty("message", message);
}
