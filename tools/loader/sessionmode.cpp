// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "sessionmode.h"
#include "agentpresence.h"
#include "agentview.h"
#include "clayliveloader.h"
#include "hotreloadcontainer.h"
#include "notecard.h"
#include "sessionpage.h"
#include "talkkey.h"
#include "xrmode.h"

#include <agentlistener.h>
#include <clayscenequery.h>
#include <pushtotalk.h>
#include <session.h>
#include <sessioncode.h>

#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLayout>
#include <QLockFile>
#include <QMouseEvent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSaveFile>
#include <QTimer>

namespace {
// The dojo sets it for the loaders it starts, so that a loader started again,
// after a rebuild or a crash, goes on with the session it had
constexpr const char* kCodeVar = "CLAY_SESSION_CODE";
// What its guests know it again by
constexpr const char* kSecretVar = "CLAY_SESSION_SECRET";

const QString kFolder = QStringLiteral("clayground-session-");

// The folder of a guest that was killed, as the dojo does with its loader at
// its end, has nobody to delete it. The next guest does.
void removeLeftFolders()
{
    QDir temp(QDir::tempPath());
    const auto folders = temp.entryList({kFolder + u'*'}, QDir::Dirs | QDir::NoSymLinks);
    for (const QString& name : folders) {
        const QString lock = temp.filePath(name) + QStringLiteral("/.lock");
        // Only what was made here, and whose maker is gone
        if (!QFileInfo::exists(lock))
            continue;
        QLockFile held(lock);
        if (held.tryLock(0)) {
            held.unlock();
            QDir(temp.filePath(name)).removeRecursively();
        }
    }
}

QByteArray contentOf(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QStringList filesBelow(const QString& folder)
{
    QStringList out;
    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = QDir(folder).relativeFilePath(it.next());
        // The inspector keeps its own in a hidden folder there
        if (!SandboxShare::staysHere(path))
            out << path;
    }
    return out;
}
} // namespace

SessionMode::SessionMode(Side side, ClayLiveLoader* loader, HotReloadContainer* container, XrMode* xr,
                         QWidget* window, QObject* parent)
    : QObject(parent)
    , m_loader(loader)
    , m_container(container)
    , m_xr(xr)
{
    if (side == Host) {
        const auto given = SessionCode::read(qEnvironmentVariable(kCodeVar));
        m_host = std::make_unique<HostSession>(given.code.isEmpty() ? SessionCode::make() : given.code,
                                               qEnvironmentVariable(kSecretVar));
        // By the switch and never by the code
        if (m_loader->sharesOverInternet())
            m_host->shareOverInternet(given.find.isEmpty() ? SessionCode::makeFind() : given.find);
        m_host->goThrough(m_loader->relay());
        m_bar = new SessionBar(QStringLiteral("End session"), window);
        connect(m_bar, &SessionBar::left, this, [this] {
            m_host->close();
            m_host->agent().close();
            m_bar->say(QStringLiteral("The session has ended. Start the Dojo again for another one."));
            m_bar->end();
            disconnect(m_host.get(), nullptr, this, nullptr);
            qInfo() << "Session: ended";
        });
        connect(m_host.get(), &Session::changed, this, &SessionMode::tell);
    } else {
        removeLeftFolders();
        m_dir = std::make_unique<QTemporaryDir>(QDir::temp().filePath(kFolder + QStringLiteral("XXXXXX")));
        m_lock = std::make_unique<QLockFile>(m_dir->filePath(".lock"));
        // For as long as this runs, not only for the usual half a minute
        m_lock->setStaleLockTime(0);
        m_lock->lock();
        m_guest = std::make_unique<GuestSession>(m_dir->filePath("came"));
        m_page = new SessionPage(container);
        m_bar = new SessionBar(QStringLiteral("Leave"), window);
        connect(m_guest.get(), &Session::changed, this, &SessionMode::tell);
        connect(m_guest.get(), &GuestSession::waited, this, &SessionMode::tell);
        connect(&m_guest->source(), &LiveSource::ready, this, &SessionMode::takeVersion);
        connect(m_page, &SessionPage::entered, this, [this](const QString& code) {
            m_guest->enter(engine(), code);
        });
        connect(m_page, &SessionPage::agreed, m_guest.get(), &GuestSession::agree);
        const auto leave = [this] {
            m_guest->leave();
            unload();
        };
        connect(m_page, &SessionPage::left, this, leave);
        connect(m_bar, &SessionBar::left, this, leave);
        listenToAgent();
    }
    if (!m_loader->sessionName().isEmpty())
        session()->setName(m_loader->sessionName());
    window->layout()->addWidget(m_bar);
    connect(m_bar, &SessionBar::pointerAsked, session(), &Session::setPointing);
    connect(session(), &Session::pointingChanged, m_bar, [this] { m_bar->showPointer(session()->pointing()); });

    connect(m_bar, &SessionBar::notesAsked, session(), &Session::setNoting);
    connect(session(), &Session::notingChanged, m_bar, [this] { m_bar->showNotes(session()->noting()); });
    m_card = new NoteCard(session(), container);

    // After XrMode, which was made before: it says whether the scene that
    // comes up is in the headset
    connect(m_container, &HotReloadContainer::rootAboutToShow, this, &SessionMode::enterScene);
    connect(m_container, &HotReloadContainer::engineAboutToBeDestroyed, this, &SessionMode::leaveScene);
    connect(m_container, &HotReloadContainer::sourceChanged, this, [this] {
        leaveScene();
        m_place.forget();
        if (m_host)
            m_host->shareNothing();
    });
    // After the inspector, which puts back the state a sandbox declares
    connect(m_container, &HotReloadContainer::loadSucceeded, this, &SessionMode::onLoaded);
    connect(m_container, &HotReloadContainer::loadFailed, this, &SessionMode::onLoadFailed);
    if (m_xr)
        connect(m_xr, &XrMode::changed, this, [this] {
            // The headset is gone, and with it the stage the others stood on
            if (!m_xr->inHeadset())
                session()->leaveScene();
            tell();
        });

    if (m_host) {
        auto* store = &m_loader->cadStore();
        m_host->setReady([store](const QStringList& also) { return store->kept(also); });
        // While a scene is being read anew they are still those of the last one,
        // and what has loaded is shared with them anyway
        connect(store, &CadStore::changed, this, [this] {
            if (!m_container->isReloading())
                m_host->shareReady();
        });
        m_host->open(engine());
        qInfo().noquote() << (m_host->overInternet() ? "Session: open over the internet, code"
                                                     : "Session: open on this Wi-Fi, code")
                          << SessionCode::spoken(m_host->find() + m_host->code());
    }
    tell();
}

SessionMode::~SessionMode()
{
    // Its text is no more shown
    m_key.reset();
    m_agent.reset();
    // The network says goodbye while its engine is still there
    session()->close(true);
}

Session* SessionMode::session() const
{
    if (m_host)
        return m_host.get();
    return m_guest.get();
}

// The answer of the host's agent, in text and sound. Until there is an agent
// nothing of it is here to be seen, and no key is looked at.
void SessionMode::listenToAgent()
{
    m_agent = std::make_unique<AgentListener>(m_guest.get());
    m_words = new AgentCard(m_container);
    connect(m_words, &AgentCard::closed, m_agent.get(), &AgentListener::closeWords);
    m_presence = new AgentPresence(m_agent->figure(), m_container, m_xr, m_words, this);
    connect(m_guest.get(), &Session::agentWordsChanged, this, [this] {
        const auto words = AgentWords::fromMap(m_guest->agentWords());
        m_words->show(words.question, words.answer, words.notice.isEmpty() ? words.doing : words.notice);
    });
    connect(m_container, &HotReloadContainer::loadingFinished, m_words, &QWidget::raise);
    connect(m_agent.get(), &AgentListener::changed, this, [this] {
        if (!m_agent->isThere()) {
            m_key.reset();
            return;
        }
        if (m_key)
            return;
        // The host's window asks with it, so somebody will try it here
        m_key = std::make_unique<TalkKey>(nullptr, TalkKey::LooksOn);
        connect(m_key.get(), &TalkKey::pressed, this, [this] { m_keyHeld.start(); });
        connect(m_key.get(), &TalkKey::released, this, [this] {
            if (m_keyHeld.elapsed() >= PushToTalk::kShortestMs)
                m_agent->refuse();
        });
    });
}

QQmlEngine* SessionMode::engine()
{
    // The others are children of the stage in a headset, and read it
    if (m_xr && m_xr->engine())
        return m_xr->engine();
    if (!m_engine) {
        m_engine = std::make_unique<QQmlEngine>();
        m_engine->addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    }
    return m_engine.get();
}

void SessionMode::enterScene()
{
    if (m_xr && m_xr->inHeadset()) {
        session()->enterStage(m_xr->stage());
        return;
    }
    auto* root = m_container->rootObject();
    m_place.begin(root);
    session()->enterView(root ? ClayScene::findView3D(root) : nullptr);
    watchMouse(true);
    // Over the widget of the new scene, too
    m_card->raise();
}

void SessionMode::leaveScene()
{
    if (!m_xr || !m_xr->inHeadset())
        m_place.end(m_container->rootObject());
    // Before the widget goes, which says at its end that the mouse has left it
    watchMouse(false);
    session()->leaveScene();
}

void SessionMode::watchMouse(bool on)
{
    if (m_watched)
        m_watched->removeEventFilter(this);
    m_watched = nullptr;
    m_press.reset();
    m_doubleClick = Nothing;
    if (!on)
        return;
    const auto widgets = m_container->findChildren<QQuickWidget*>();
    for (auto* widget : widgets) {
        if (!widget->rootObject() || widget->rootObject() != m_container->rootObject())
            continue;
        m_watched = widget;
        // Also while no button is held
        widget->setMouseTracking(true);
        widget->installEventFilter(this);
    }
}

bool SessionMode::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_watched && !m_givesBack) {
        switch (event->type()) {
        case QEvent::Enter:
            session()->mouseAt(static_cast<QEnterEvent*>(event)->position());
            break;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            session()->mouseAt(static_cast<QMouseEvent*>(event)->position());
            if (takeForNote(static_cast<QMouseEvent*>(event)))
                return true;
            break;
        case QEvent::Leave:
            session()->mouseGone();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

// A press is held back while notes are taken: let go at the same place it is a
// click, and one on a note or on something to leave one on is not for the
// sandbox. Anything else is, with the press before it.
bool SessionMode::takeForNote(QMouseEvent* event)
{
    // The page is open by the second press of a double click, which was for the
    // note as the first one
    const auto type = event->type();
    if (type == QEvent::MouseButtonPress)
        m_doubleClick = Nothing;
    else if (type == QEvent::MouseButtonDblClick && m_doubleClick == Opened)
        m_doubleClick = SecondPress;
    if (m_doubleClick == SecondPress) {
        if (type == QEvent::MouseButtonRelease)
            m_doubleClick = Nothing;
        return true;
    }
    const auto* notes = session()->notes();
    if (!session()->noting() || !notes || notes->property("writing").toBool()) {
        giveBack();
        return false;
    }
    switch (type) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
        giveBack();
        if (event->button() != Qt::LeftButton || event->buttons() != Qt::LeftButton)
            return false;
        m_press.reset(event->clone());
        return true;
    case QEvent::MouseMove:
        if (!m_press)
            return false;
        if ((event->position() - m_press->position()).manhattanLength() < QApplication::startDragDistance())
            return true;
        giveBack();
        return false;
    case QEvent::MouseButtonRelease:
        if (!m_press)
            return false;
        m_card->keepClearOf(event->position().toPoint());
        if (event->button() == Qt::LeftButton && session()->noteAt(event->position())) {
            m_press.reset();
            m_doubleClick = Opened;
            return true;
        }
        giveBack();
        return false;
    default:
        return false;
    }
}

void SessionMode::giveBack()
{
    const auto press = std::move(m_press);
    if (!press || !m_watched)
        return;
    m_givesBack = true;
    QCoreApplication::sendEvent(m_watched, press.get());
    m_givesBack = false;
}

// Also after a lost connection, to read them and to end what was begun
bool SessionMode::canNote() const
{
    if (m_xr && m_xr->inHeadset())
        return false;
    if (m_guest ? m_guest->phase() == GuestSession::Entering || m_guest->phase() == GuestSession::Asking
                : !m_host->isOpen())
        return false;
    auto* root = m_container->rootObject();
    return root && ClayScene::findView3D(root);
}

// In a headset the grip is the switch
bool SessionMode::canPoint() const
{
    if (m_xr && m_xr->inHeadset())
        return false;
    if (m_guest ? m_guest->phase() != GuestSession::Inside : !m_host->isOpen())
        return false;
    auto* root = m_container->rootObject();
    return root && ClayScene::findView3D(root);
}

void SessionMode::onLoaded()
{
    if (!m_xr || !m_xr->inHeadset())
        m_place.restore(m_container->rootObject());
    if (m_host) {
        // What has loaded here is what the others get
        m_host->share(m_container->source().toLocalFile());
        return;
    }
    m_guest->shown(m_version);
    tell();
    if (std::exchange(m_waits, false))
        showVersion();
}

void SessionMode::onLoadFailed(const QStringList& errors)
{
    if (!m_guest || !m_dir)
        return;
    const QString folder = QUrl::fromLocalFile(m_dir->filePath("scene")).toString();
    QString why = errors.value(0);
    why.remove(folder + u'/');
    m_guest->setNotice((m_container->rootObject()
                            ? QStringLiteral("The last change did not load here, this is the scene before it: ")
                            : QStringLiteral("The scene did not load here: ")) + why.left(300));
    if (std::exchange(m_waits, false))
        showVersion();
}

// ---------------------------------------------------------------------------
// The guest's folder
// ---------------------------------------------------------------------------

void SessionMode::takeVersion(const QString& folder, const QString& entry)
{
    m_version = folder;
    m_entry = QDir(folder).relativeFilePath(entry);
    if (m_container->isReloading()) {
        // Its files must not change while it reads them
        m_waits = true;
        return;
    }
    showVersion();
}

void SessionMode::showVersion()
{
    const QString scene = m_dir->filePath("scene");
    const QStringList now = filesBelow(m_version);
    const QStringList before = filesBelow(scene);
    for (const QString& path : before)
        if (!now.contains(path))
            QFile::remove(scene + u'/' + path);
    for (const QString& path : now) {
        // Only what is another one: Qt goes by the time of a file, and this
        // one has the time it was written here
        const QByteArray content = contentOf(m_version + u'/' + path);
        const QString target = scene + u'/' + path;
        if (QFileInfo::exists(target) && contentOf(target) == content)
            continue;
        QDir().mkpath(QFileInfo(target).absolutePath());
        QSaveFile file(target);
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit()) {
            m_guest->setNotice(QStringLiteral("The scene could not be stored here: %1").arg(file.errorString()));
            return;
        }
    }
    const QString entry = scene + u'/' + m_entry;
    if (m_container->source() == QUrl::fromLocalFile(entry))
        emit reloadNeeded();
    else
        m_loader->showOnly(entry);
}

void SessionMode::unload()
{
    m_waits = false;
    m_version.clear();
    leaveScene();
    m_place.forget();
    m_container->unload();
    m_loader->showOnly({});
    QDir(m_dir->filePath("scene")).removeRecursively();
    tell();
}

void SessionMode::tell()
{
    m_bar->offerPointer(canPoint());
    m_bar->offerNotes(canNote());
    if (m_host) {
        m_bar->say(m_host->line());
        return;
    }
    const auto phase = m_guest->phase();
    const bool scene = m_container->rootObject() != nullptr;
    // A lost connection leaves the scene where it is
    if (scene && phase != GuestSession::Entering && phase != GuestSession::Asking)
        m_page->hide();
    else
        m_page->show(*m_guest);
    const QString route = m_guest->route();
    QString line = QStringLiteral("%1's session%2: %3")
                       .arg(m_guest->hostName(),
                            route.isEmpty()                  ? QString()
                            : route == QLatin1String("relay") ? QStringLiteral(", through a relay")
                                                              : QStringLiteral(", direct"),
                            m_guest->what());
    if (!m_guest->notice().isEmpty())
        line += u'\n' + m_guest->notice();
    if (const QStringList missing = m_loader->cadStore().missing(); scene && !missing.isEmpty())
        line += u'\n' + missing.first()
              + (missing.size() > 1 ? QStringLiteral(", and %1 more").arg(missing.size() - 1) : QString());
    m_bar->say(line);
    m_bar->setVisible(scene && phase != GuestSession::Entering);
}
