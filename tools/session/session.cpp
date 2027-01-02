// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "session.h"
#include "sessioncode.h"
#include "sessionnotefile.h"

#include <claysandboxname.h>
#include <claythings.h>

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJSValue>
#include <QJsonArray>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlListReference>
#include <QQuickItem>
#include <QRegularExpression>
#include <QThreadPool>
#include <QUrl>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace {
constexpr const char* kPortVar = "CLAY_SESSION_PORT";
constexpr int kMaxName = 40;
constexpr int kFindMs = 6000;
constexpr int kRetryMs = 3000;
constexpr int kMaxRetryMs = 30000;
// For somebody who looks on and waits
constexpr int kMaxWaitingRetryMs = 6000;
// For a meeting server and a way to see oneself from outside of one's own
// (#796); the tests have theirs on this computer
constexpr const char* kMeetingVar = "CLAY_SESSION_MEETING";
constexpr const char* kStunVar = "CLAY_SESSION_STUN";
// How many seconds somebody whose connection dropped keeps their place (#325).
// The host's counts.
constexpr const char* kHoldVar = "CLAY_SESSION_HOLD";
constexpr int kHoldSeconds = 30;
constexpr int kMostHoldSeconds = 3600;

const QString kTurnedAway = QStringLiteral("Somebody who does not prove the code was turned away.");
const QString kNoWay = QStringLiteral("no direct connection comes about: one of the two networks does not let it "
                                      "through. Another network can help, such as a phone's hotspot for one of you.");
// For the one who can do something about it
const QString kRelayHelps = QStringLiteral(" So can a relay server: start the Dojo with --relay, the manual says how.");
const QString kNoWayAtAll = QStringLiteral("no connection comes about, and none through the relay server either: their "
                                           "network may let nothing of this kind through. Another one can help, such "
                                           "as a phone's hotspot for them.");

// The seconds that are set; -1 for something that is none
int holdSeconds()
{
    if (qEnvironmentVariableIsEmpty(kHoldVar))
        return kHoldSeconds;
    bool ok = false;
    const int seconds = qEnvironmentVariable(kHoldVar).toInt(&ok);
    return ok && seconds >= 0 && seconds <= kMostHoldSeconds ? seconds : -1;
}

// What is wrong with the settings, or empty
QString settingsError(bool overInternet)
{
    if (holdSeconds() < 0)
        return QStringLiteral("%1 is no number of seconds from 0 to %2.").arg(QLatin1String(kHoldVar)).arg(kMostHoldSeconds);
    if (!overInternet)
        return {};
    const QUrl server(qEnvironmentVariable(kMeetingVar), QUrl::StrictMode);
    if (!qEnvironmentVariableIsEmpty(kMeetingVar)
        && (!server.isValid() || server.host().isEmpty()
            || (server.scheme() != QLatin1String("wss") && server.scheme() != QLatin1String("ws"))))
        return QStringLiteral("%1 is no address of a meeting server. It looks like wss://example.org/peerjs.")
            .arg(QLatin1String(kMeetingVar));
    static const QRegularExpression stun(
        QStringLiteral("^(none|stun:[^\\s,:]+(:\\d{1,5})?(,stun:[^\\s,:]+(:\\d{1,5})?)*)$"));
    if (!qEnvironmentVariableIsEmpty(kStunVar) && !stun.match(qEnvironmentVariable(kStunVar)).hasMatch())
        return QStringLiteral("%1 is no address of a STUN server. It looks like stun:example.org:3478, or is none.")
            .arg(QLatin1String(kStunVar));
    return {};
}

// "12 files, 0.3 MB"
QString amount(qsizetype files, qint64 bytes)
{
    const QString size = bytes < 100'000
        ? QStringLiteral("%1 kB").arg(qMax<qint64>(1, bytes / 1000))
        : QStringLiteral("%1 MB").arg(double(bytes) / 1e6, 0, 'f', 1);
    return files == 1 ? QStringLiteral("1 file, ") + size : QStringLiteral("%1 files, %2").arg(files).arg(size);
}
} // namespace

// ---------------------------------------------------------------------------
// Session
// ---------------------------------------------------------------------------

Session::Session(QObject* parent)
    : QObject(parent)
    , m_name(ownName())
    , m_port(qEnvironmentVariableIntValue(kPortVar))
{
}

Session::~Session() = default;

QString Session::plain(const QString& name)
{
    QString out;
    for (const QChar c : name) {
        // No line breaks, and nothing that turns the direction of the text
        if (c.isPrint() && c.category() != QChar::Other_Format)
            out += c;
    }
    return out.simplified().left(kMaxName);
}

QString Session::ownName()
{
#ifdef Q_OS_ANDROID
    const QString model = QJniObject::getStaticObjectField<jstring>("android/os/Build", "MODEL").toString();
    return plain(model.isEmpty() ? QStringLiteral("Headset") : model);
#else
    QString name = plain(qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME")));
    return name.isEmpty() ? QStringLiteral("Somebody") : name;
#endif
}

QString Session::version()
{
    return QStringLiteral(CLAY_SESSION_VERSION);
}

QString Session::misfit(const QString& whose, const QString& theirVersion, int theirProtocol)
{
    if (theirVersion != version())
        return QStringLiteral("%1 runs on Clayground %2, and this is Clayground %3. Both have to be the same "
                              "version.")
            .arg(whose, theirVersion.isEmpty() ? QStringLiteral("of another kind") : theirVersion, version());
    if (theirProtocol != kProtocol)
        return QStringLiteral("%1 is %2 than this one, though both are Clayground %3. Both have to be the same "
                              "version: build them from the same state, and install the headset's app again.")
            .arg(whose, theirProtocol < kProtocol ? QStringLiteral("older") : QStringLiteral("newer"), version());
    return {};
}

bool Session::open(QQmlEngine* engine)
{
    if (m_room)
        return true;
    if (const QString wrong = settingsError(overInternet()); !wrong.isEmpty()) {
        qWarning().noquote() << "Session:" << wrong;
        failed(QStringLiteral("settings"), wrong);
        return false;
    }
    static const int files = qmlRegisterType<SessionNoteFile>("Clayground.SessionParts", 1, 0, "Files");
    Q_UNUSED(files)
    QQmlComponent component(engine, QUrl(QStringLiteral("qrc:/claysession/SessionRoom.qml")));
    m_room.reset(component.createWithInitialProperties(
        {{"session", QVariant::fromValue<QObject*>(this)}}));
    if (!m_room) {
        const QString why = component.errorString().trimmed();
        qWarning().noquote() << "Session:" << why;
        failed(QStringLiteral("no-network"), why);
        return false;
    }
    QQmlEngine::setObjectOwnership(m_room.get(), QQmlEngine::CppOwnership);
    opened();
    return true;
}

int Session::holdMs()
{
    return qMax(0, holdSeconds()) * 1000;
}

QString Session::meetingServer() const
{
    return overInternet() ? qEnvironmentVariable(kMeetingVar) : QString();
}

QVariantList Session::iceServers() const
{
    const QString set = qEnvironmentVariable(kStunVar);
    // An empty list would be the default servers, and one without an address
    // is none: nobody outside the Wi-Fi is asked for the way
    if (!overInternet() || set == QLatin1String("none"))
        return {QVariantMap{{"urls", QString()}}};
    QVariantList servers;
    const auto addresses = set.split(u',', Qt::SkipEmptyParts);
    for (const QString& address : addresses)
        servers << QVariantMap{{"urls", address}};
    return servers;
}

void Session::measured(const QString& node, const QString& route, int ms) const
{
    const QString name = nameOf(node);
    qInfo().noquote() << "Session: the connection to" << (name.isEmpty() ? QStringLiteral("the other one") : name)
                      << (route == QLatin1String("relay")   ? "goes through a relay server,"
                          : route == QLatin1String("local") ? "is direct, in the same network,"
                                                            : "is direct, from one network to another,")
                      << ms << "ms there and back";
}

void Session::close(bool now)
{
    if (!m_room)
        return;
    // While its engine and its own notes are there, the stage gets those back
    m_room->setProperty("noteStage", QVariant::fromValue<QObject*>(nullptr));
    leaveScene();
    setPointing(false);
    setNoting(false);
    // Says goodbye and stops listening now. The object goes later: this may
    // be called from one of its own functions. Until then it says nothing of
    // the old connection, which would be taken for news of the next one.
    m_room->setProperty("closed", true);
    emit hangUp();
    disconnect(m_room.get(), nullptr, this, nullptr);
    if (now)
        m_room.reset();
    else
        m_room.release()->deleteLater();
}

void Session::setAgentWords(const AgentWords& words)
{
    if (m_agentWords == words)
        return;
    m_agentWords = words;
    emit agentWordsChanged();
}

void Session::setWordsAtFigure(bool at)
{
    if (m_wordsAtFigure == at)
        return;
    m_wordsAtFigure = at;
    emit wordsAtFigureChanged();
}

std::optional<AgentLook> Session::lookOf(const QString& node) const
{
    QVariant eyes, gaze;
    if (m_room) {
        QMetaObject::invokeMethod(m_room.get(), "eyesOf", Q_RETURN_ARG(QVariant, eyes), Q_ARG(QVariant, node));
        QMetaObject::invokeMethod(m_room.get(), "gazeOf", Q_RETURN_ARG(QVariant, gaze), Q_ARG(QVariant, node));
    }
    if (eyes.metaType() != QMetaType::fromType<QVector3D>() || gaze.metaType() != QMetaType::fromType<QQuaternion>())
        return std::nullopt;
    return AgentLook{eyes.value<QVector3D>(), gaze.value<QQuaternion>()};
}

void Session::enterView(QObject* view)
{
    leaveScene();
    m_view = view;
    if (!m_room || !view)
        return;
    m_room->setProperty("stage", QVariant::fromValue<QObject*>(nullptr));
    m_room->setProperty("noteStage", QVariant::fromValue<QObject*>(nullptr));
    standIn(view->property("scene"));
    // Made anew in each window: what is drawn of the notes has a mesh of its
    // own, and that stays behind in the one it was drawn in
    m_room->setProperty("inWindow", true);
}

// Not through JS: a value of the sandbox's engine in this one outlives the
// sandbox and brings the garbage collector down
void Session::standIn(const QVariant& scene)
{
    for (const char* name : {"people", "own"})
        if (auto* node = m_room->property(name).value<QObject*>())
            node->setProperty("parent", scene);
}

void Session::enterStage(QObject* stage)
{
    leaveScene();
    if (!m_room || !stage)
        return;
    m_room->setProperty("stage", QVariant::fromValue(stage));
    // Through every save, with the page that is open in it
    m_room->setProperty("noteStage", QVariant::fromValue(stage));
    standIn(QVariant::fromValue(stage));
    // At a window it is shown beside the scene
    if (auto* board = m_room->property("agentBoard").value<QObject*>())
        board->setProperty("parent", QVariant::fromValue(stage));
}

void Session::leaveScene()
{
    m_view = nullptr;
    m_looking = false;
    m_points = false;
    if (!m_room)
        return;
    m_room->setProperty("stage", QVariant::fromValue<QObject*>(nullptr));
    m_room->setProperty("inWindow", false);
    standIn(QVariant::fromValue<QObject*>(nullptr));
    if (auto* board = m_room->property("agentBoard").value<QObject*>())
        board->setProperty("parent", QVariant::fromValue<QObject*>(nullptr));
}

void Session::look()
{
    // Asked every time: a scene may look through another camera now
    auto* camera = m_view ? m_view->property("camera").value<QObject*>() : nullptr;
    m_looking = camera != nullptr;
    m_points = false;
    if (!camera)
        return;
    m_eyes = camera->property("scenePosition").value<QVector3D>();
    m_gaze = camera->property("sceneRotation").value<QQuaternion>();
    measure(*camera);
    if ((m_pointing || m_noting) && m_mouse)
        aim();
}

// A headset has some 25 pixels a degree, and what is drawn of a note is made
// for that. A window has fewer.
void Session::measure(const QObject& camera)
{
    const auto* view = qobject_cast<QQuickItem*>(m_view.data());
    const double angle = camera.property("fieldOfView").toDouble();
    if (!view || view->height() < 1 || angle < 1)
        return;
    // In steps, as every other size builds the marks anew
    const double size = qRound(qBound(1., 25 * angle / view->height(), 3.) * 5) / 5.;
    if (qFuzzyCompare(size, m_enlarge))
        return;
    m_enlarge = size;
    emit enlargeChanged();
}

void Session::setNoting(bool on)
{
    if (m_noting == on)
        return;
    m_noting = on;
    m_points = false;
    emit notingChanged();
}

QObject* Session::notes() const
{
    return m_room ? m_room->property("notes").value<QObject*>() : nullptr;
}

bool Session::noteAt(const QPointF& place)
{
    if (!m_room || !m_noting)
        return false;
    m_mouse = place;
    look();
    QVariant taken;
    QMetaObject::invokeMethod(m_room.get(), "noteClicked", Q_RETURN_ARG(QVariant, taken));
    return taken.toBool();
}

void Session::setPointing(bool on)
{
    if (m_pointing == on)
        return;
    m_pointing = on;
    m_points = false;
    emit pointingChanged();
}

// What is under the mouse, asked every picture: the scene moves, too. As with
// the pointer of a headset it goes through what is not pickable.
void Session::aim()
{
    auto* view = qobject_cast<QQuickItem*>(m_view.data());
    if (!view)
        return;
    const QPointF at = view->mapFromScene(*m_mouse);
    if (!view->contains(at))
        return;
    // The result's class is private to Qt, its properties are not
    const QMetaObject* meta = view->metaObject();
    const int index = meta->indexOfMethod("pick(float,float)");
    if (index < 0)
        return;
    const QMetaMethod pick = meta->method(index);
    QVariant found(pick.returnMetaType());
    const QMetaObject* gadget = pick.returnMetaType().metaObject();
    const float x = float(at.x()), y = float(at.y());
    if (!gadget || !pick.invoke(view, Qt::DirectConnection,
                                QGenericReturnArgument(pick.typeName(), found.data()),
                                QGenericArgument("float", &x), QGenericArgument("float", &y)))
        return;
    const auto read = [&](const char* name) {
        return gadget->property(gadget->indexOfProperty(name)).readOnGadget(found.constData());
    };
    const auto inScene = [&](qreal z) {
        QVector3D out;
        QMetaObject::invokeMethod(view, "mapTo3DScene", Q_RETURN_ARG(QVector3D, out),
                                  Q_ARG(QVector3D, QVector3D(at.x(), at.y(), z)));
        return out;
    };
    m_meets = read("hitType").toInt() != 0;
    if (m_meets)
        m_end = read("scenePosition").value<QVector3D>();
    else
        // As far as the beam of a headset that meets nothing
        m_end = inScene(1000);
    // Nothing was drawn yet, and nobody can say what is there
    m_points = m_meets || !m_end.isNull();
    // A part of a CAD file answers for itself (#856)
    const QVector3D eye = inScene(0);
    std::optional<ClayScene::MetPart> part;
    if (m_points)
        part = ClayScene::partAlong(view, eye, (m_end - eye).normalized(),
                                    m_meets ? (m_end - eye).length() : std::numeric_limits<float>::max());
    if (part) {
        m_meets = true;
        m_end = part->at;
    }
    if (!m_noting || !m_points)
        return;
    m_lineFrom = inScene(0);
    m_lineWay = (m_end - m_lineFrom).normalized();
    // As long as the model's scale makes it
    m_normal = part ? part->normal : m_meets ? read("sceneNormal").value<QVector3D>().normalized() : QVector3D();
    // What an app calls the thing, or the nearest one it is a part of. The room
    // gets the name and never the object, which is another engine's.
    m_thing = part ? part->name : QString();
    QObject* hit = part ? part->model : read("objectHit").value<QObject*>();
    if (!hit && !part)
        hit = read("itemHit").value<QObject*>();
    const QObject* scene = view->property("scene").value<QObject*>();
    for (int i = 0; hit && hit != scene && i < 100 && m_thing.isEmpty(); ++i) {
        m_thing = hit->objectName();
        hit = hit->property("parent").value<QObject*>();
    }
}

int Session::peopleShown() const
{
    auto* people = m_room ? m_room->property("people").value<QObject*>() : nullptr;
    if (!people || !people->property("parent").value<QObject*>())
        return 0;
    return int(QQmlListReference(people, "children").size());
}

// ---------------------------------------------------------------------------
// HostSession
// ---------------------------------------------------------------------------

HostSession::HostSession(const QString& code, const QString& secret, QObject* parent)
    : Session(parent)
    , m_code(code)
    , m_tag(SessionCode::makeTag())
    , m_secret(SessionCode::isTag(secret) ? secret : SessionCode::makeTag())
    , m_key(SessionCode::key(m_code, m_tag))
{
    m_share.setAboutFor([this](const QString& node, const QUrlQuery& query) { return aboutFor(node, query); });
    connect(&m_share, &SandboxShare::say, this, &Session::say);
    connect(&m_share, &SandboxShare::proven, this, &HostSession::introduce);
    connect(&m_agent, &AgentShare::say, this, &Session::say);
    connect(&m_share, &SandboxShare::wrongProof, this, [this](const QString& node) {
        qWarning().noquote() << "Session: a question from" << node << "that does not prove the code";
        m_news = kTurnedAway;
        emit changed();
    });
    m_again.setSingleShot(true);
    m_again.setInterval(kAgainMs);
    connect(&m_again, &QTimer::timeout, this, &Session::hostAgain);
}

QString HostSession::door() const
{
    // Over the internet nothing made from the code goes to somebody who has
    // proven nothing, and it is agreed upon after the door
    return overInternet() ? QString() : SessionCode::door(m_key);
}

bool HostSession::showsItself() const
{
    // The others are held back, and what is sent passes them by
    for (auto it = m_guests.cbegin(); it != m_guests.cend(); ++it)
        if (m_share.isProven(it.key()))
            return true;
    return false;
}

void HostSession::tellAbout(const QString& entry)
{
    const QFileInfo file(entry);
    m_share.setAbout({{"protocol", kProtocol}, {"clayground", version()}, {"host", name()},
                      {"sandbox", entry.isEmpty() ? QString() : QString(file.dir().dirName() + u'/' + file.fileName())}});
}

void HostSession::share(const QString& entry)
{
    tellAbout(entry);
    const bool first = m_entry != entry;
    m_entry = entry;
    m_whyNot.clear();
    const QStringList left = m_share.left();
    const bool shared = m_share.take(entry, &m_whyNot);
    setScene(ClayScene::sandboxName(entry), shared);
    if (!shared) {
        qWarning().noquote() << "Session: the sandbox is not shared:" << m_whyNot;
        emit changed();
        return;
    }
    if (first) {
        qInfo().noquote() << "Session: shares" << m_share.folder() + ","
                          << amount(m_share.paths().size(), m_share.bytes());
        for (const QString& what : m_share.outside())
            qWarning().noquote() << "Session:" << what + ", from outside the folder. That stays here,"
                                 << "so the scene is not complete for the others.";
    }
    for (const QString& path : m_share.added())
        qInfo().noquote() << "Session: new in the folder and shared:" << path;
    tellLeft(left);
    emit changed();
}

void HostSession::shareReady()
{
    if (m_share.folder().isEmpty())
        return;
    const QStringList before = m_share.left();
    m_share.takeReady();
    tellLeft(before);
    emit changed();
}

void HostSession::tellLeft(const QStringList& before) const
{
    for (const QString& left : m_share.left())
        if (!before.contains(left))
            qWarning().noquote() << "Session: not for the others:" << left;
}

void HostSession::shareNothing()
{
    m_entry.clear();
    m_whyNot.clear();
    m_share.clear();
    setScene({}, false);
    emit changed();
}

QString HostSession::codeLine() const
{
    if (overInternet()) {
        const QString line = QStringLiteral("Session over the internet, code %1")
                                 .arg(SessionCode::spoken(find() + m_code));
        if (m_reachable)
            return line;
        return line + u'\n' + (m_away.isEmpty() ? QStringLiteral("Asking the meeting server ...") : m_away);
    }
    QString code = QStringLiteral("Session on this Wi-Fi, code %1").arg(SessionCode::spoken(m_code));
    if (m_number > 0)
        code += QStringLiteral("  (not found? then %1 %2)").arg(SessionCode::spoken(m_code)).arg(m_number);
    return code;
}

QString HostSession::line() const
{
    QStringList lines{codeLine()};
    if (m_trouble == 1)
        lines << QStringLiteral("Nobody can find it: another program here has its port. End that one and "
                                "start again.");
    if (!m_whyNot.isEmpty())
        lines << QStringLiteral("Not shared: %1.").arg(m_whyNot);
    else if (m_share.folder().isEmpty())
        lines << QStringLiteral("Nothing is shared yet: the sandbox has not loaded.");
    else {
        QString what = QStringLiteral("Shares %1, %2").arg(m_share.folder(),
                                                         amount(m_share.paths().size(), m_share.bytes()));
        const QStringList added = m_share.added();
        if (!added.isEmpty())
            what += QStringLiteral(" - new: %1").arg(added.mid(0, 3).join(QStringLiteral(", ")))
                + (added.size() > 3 ? QStringLiteral(" and %1 more").arg(added.size() - 3) : QString());
        if (m_notes > 0)
            what += m_notes == 1 ? QStringLiteral(", and the note left in this scene")
                                 : QStringLiteral(", and the %1 notes left in this scene").arg(m_notes);
        if (m_share.readyCount() > 0)
            what += m_share.readyCount() == 1 ? QStringLiteral(", and a CAD file ready to draw, not the file itself")
                                              : QStringLiteral(", and %1 CAD files ready to draw, not the files themselves")
                                                    .arg(m_share.readyCount());
        lines << what;
        if (!m_share.left().isEmpty())
            lines << QStringLiteral("Not for the others: %1%2.").arg(m_share.left().first(),
                         m_share.left().size() > 1 ? QStringLiteral(", and %1 more").arg(m_share.left().size() - 1)
                                                   : QString());
        if (!m_share.outside().isEmpty())
            lines << QStringLiteral("Not complete for the others: %1, from outside the folder.")
                         .arg(m_share.outside().first());
    }
    if (m_relayAway)
        lines << QStringLiteral("The relay server %1 does not answer, or not to the login in %2. Whoever can be reached "
                                "directly still gets in.").arg(m_relay.address, QFileInfo(m_relay.file).fileName());
    QStringList here;
    for (const Guest& guest : m_guests)
        if (guest.in)
            here << guest.name + (guest.away                             ? QStringLiteral(" (away)")
                                  : guest.route.isEmpty()                ? QString()
                                  : guest.route == QLatin1String("relay") ? QStringLiteral(" (through the relay)")
                                                                          : QStringLiteral(" (direct)"));
    here.sort();
    if (!here.isEmpty())
        lines << QStringLiteral("Here: %1").arg(here.join(QStringLiteral(", ")));
    if (!m_news.isEmpty())
        lines << m_news;
    return lines.join(u'\n');
}

void HostSession::nodeCame(const QString& node, const QString& fingerprints)
{
    // What somebody had under this name before is not this one's
    if (m_guests.contains(node))
        nodeWent(node);
    Guest guest;
    guest.ends = fingerprints;
    // Over the internet there is no word before a key was agreed upon, and
    // without one nothing is answered
    if (!overInternet())
        guest.word = SessionCode::word(m_key, fingerprints);
    m_guests.insert(node, guest);
    m_share.admit(node, guest.word);
    QTimer::singleShot(kProveMs, this, [this, node] {
        if (!m_guests.contains(node) || m_share.isProven(node))
            return;
        qWarning().noquote() << "Session: put out" << node + ", which did not prove the code";
        m_news = kTurnedAway;
        emit putOut(node);
        emit changed();
    });
    emit changed();
}

void HostSession::agreeOnKey(const QString& node, Guest& guest, const QByteArray& theirs)
{
    if (guest.tried)
        return;
    guest.tried = true;
    if (!m_tries.take()) {
        qWarning().noquote() << "Session: too many tries of codes, put out" << node;
        emit putOut(node);
        return;
    }
    const SessionCode::Agreement own(SessionCode::Agreement::Host, m_code, guest.ends);
    guest.word = SessionCode::word(own.key(theirs), guest.ends);
    if (guest.word.isEmpty()) {
        emit putOut(node);
        return;
    }
    m_share.admit(node, guest.word);
    emit say(node, {{"key", QString::fromLatin1(own.own())},
                    {"proof", QString::fromLatin1(SessionCode::hostProof(guest.word))}});
}

void HostSession::nodeWent(const QString& node)
{
    // With another code they see that this host's is not theirs, and go
    if (overInternet() && m_guests.value(node).tried && !m_share.isProven(node)) {
        qWarning().noquote() << "Session:" << node << "had another code";
        m_news = kTurnedAway;
    }
    const Guest guest = m_guests.take(node);
    m_share.dismiss(node);
    m_agent.go(node);
    if (guest.in)
        m_news = QStringLiteral("%1 has left.").arg(guest.name);
    qInfo().noquote() << "Session:" << (guest.name.isEmpty() ? node : guest.name) << "has left";
    emit changed();
}

void HostSession::nodeAway(const QString& node)
{
    const auto guest = m_guests.find(node);
    if (guest == m_guests.end())
        return;
    guest->away = true;
    qInfo().noquote() << "Session: the connection to" << (guest->name.isEmpty() ? node : guest->name)
                      << "is gone, their place is held for" << holdMs() / 1000 << "s";
    m_agent.away(node);
    emit changed();
}

void HostSession::nodeBack(const QString& node)
{
    const auto guest = m_guests.find(node);
    if (guest == m_guests.end())
        return;
    guest->away = false;
    qInfo().noquote() << "Session:" << (guest->name.isEmpty() ? node : guest->name) << "is back";
    emit changed();
}

void HostSession::heard(const QString& node, const QVariantMap& message)
{
    if (message.contains("key")) {
        const auto guest = m_guests.find(node);
        if (overInternet() && guest != m_guests.end())
            agreeOnKey(node, *guest, message.value("key").toString().toLatin1());
        return;
    }
    if (message.contains("note")) {
        const auto guest = m_guests.find(node);
        // Without a word for anybody who has not proven the code, or has and is
        // not in the scene
        if (guest != m_guests.end() && guest->in && m_share.isProven(node))
            hearNote(node, *guest, message);
        return;
    }
    if (message.contains("agent")) {
        // It knows only those who are in
        m_agent.hear(node, message);
        return;
    }
    m_share.hear(node, message);
}

void HostSession::introduce(const QString& node, const QUrlQuery& query)
{
    const auto guest = m_guests.find(node);
    if (guest == m_guests.end())
        return;
    const bool in = query.queryItemValue("in") == QLatin1String("1");
    const bool isNew = guest->name.isEmpty();
    if (isNew)
        emit letIn(node);
    if (!isNew && in == guest->in)
        return;
    guest->name = plain(query.queryItemValue("as", QUrl::FullyDecoded));
    if (guest->name.isEmpty())
        guest->name = QStringLiteral("Somebody");
    guest->in = in;
    guest->reads = guest->reads && in;
    // The first version of a session's messages did not say which it is
    const QString why = misfit(QStringLiteral("%1's program").arg(guest->name),
                               plain(query.queryItemValue("v", QUrl::FullyDecoded)),
                               qMax(1, query.queryItemValue("p").toInt()));
    if (!why.isEmpty())
        m_news = QStringLiteral("%1 cannot join. ").arg(guest->name) + why;
    else if (in)
        m_news.clear();
    else
        m_news = QStringLiteral("%1 has the code and is asked whether to join.").arg(guest->name);
    qInfo().noquote() << "Session:" << (in ? guest->name + " is here" : m_news);
    if (!in || !why.isEmpty())
        m_agent.go(node);
    else
        // By what this host gave them, which nobody else knows
        m_agent.come(node, guest->name, query.queryItemValue("g"), query.queryItemValue("b") == QLatin1String("1"));
    emit changed();
}

QJsonObject HostSession::aboutFor(const QString& node, const QUrlQuery& query)
{
    const auto guest = m_guests.find(node);
    if (guest == m_guests.end())
        return {};
    const QString known = query.queryItemValue("g");
    if (SessionCode::isTag(known))
        return {{"again", SessionCode::tokenProof(SessionCode::token(m_secret, known), guest->word)}};
    if (guest->id.isEmpty())
        guest->id = SessionCode::makeTag();
    return {{"guest", guest->id}, {"token", SessionCode::token(m_secret, guest->id)}};
}

// ---------------------------------------------------------------- notes

void HostSession::opened()
{
    // Its sandbox has not loaded yet, or never does: whoever comes still hears
    // which version this is
    if (m_entry.isEmpty()) {
        tellAbout({});
        m_share.clear();
    }
    if (overInternet() && m_relay.isValid()) {
        // Nobody can be there yet. Kept by the network and by this object, and
        // where nothing in a scene comes to it.
        auto* net = room()->property("net").value<QObject*>();
        QVariant taken;
        if (!net || !QMetaObject::invokeMethod(net, "_relayThrough", Q_RETURN_ARG(QVariant, taken),
                                               Q_ARG(QVariant, m_relay.address), Q_ARG(QVariant, m_relay.username),
                                               Q_ARG(QVariant, m_relay.password))
            || !taken.toBool())
            relayAnswered(false);
    }
    if (!m_scene.isEmpty())
        emit sceneChanged();
}

void HostSession::setScene(const QString& scene, bool shared)
{
    if (m_scene == scene && m_sceneShared == shared)
        return;
    m_sceneShared = shared;
    if (m_scene != scene) {
        m_scene = scene;
        m_notes = 0;
        // The room opens the notes of that one, and shows them to this person
        emit sceneChanged();
    }
    if (!m_sceneShared)
        return;
    QStringList readers;
    for (auto it = m_guests.cbegin(); it != m_guests.cend(); ++it)
        if (it->reads)
            readers << it.key();
    sendNotes(readers);
}

QString HostSession::notesAway() const
{
    return QStringLiteral("There is no scene now.");
}

void HostSession::keepsNotes(int count, const QString& file)
{
    if (count > 0 && file != m_notesFile) {
        m_notesFile = file;
        // What is in them stays out of the log
        qInfo().noquote() << "Session: the notes of this scene are kept in" << file;
    }
    if (count == m_notes)
        return;
    m_notes = count;
    emit changed();
}

void HostSession::hearNote(const QString& node, Guest& guest, const QVariantMap& message)
{
    if (message.value("note").toString() == QLatin1String("all")) {
        // It costs more than one of the others
        if (!guest.notes.take(5))
            return;
        guest.reads = true;
        // Else they come once there is something to go with
        if (m_sceneShared)
            sendNotes({node});
        return;
    }
    const int ref = message.value("ref").toInt();
    const auto answer = [&](const QString& why) {
        emit say(node, {{"note", "done"}, {"ref", ref}, {"why", why}});
    };
    if (!guest.notes.take()) {
        answer(QStringLiteral("fast"));
        return;
    }
    if (!m_sceneShared || message.value("scene").toString() != m_scene) {
        answer(QStringLiteral("other"));
        return;
    }
    const auto request = NoteTalk::request(message);
    // A copy: what it brings about may change who is there
    const QString by = guest.name;
    answer(request ? doNote(*request, by) : QStringLiteral("bad"));
}

void HostSession::askNote(int ref, const QVariantMap& request)
{
    const auto clean = NoteTalk::request(request);
    emit noteAnswered(ref, m_scene.isEmpty() ? QStringLiteral("other")
                               : clean ? doNote(*clean, name()) : QStringLiteral("bad"));
}

QString HostSession::doNote(const QVariantMap& request, const QString& by)
{
    QVariant why = QStringLiteral("bad");
    if (room())
        QMetaObject::invokeMethod(room(), "doNote", Q_RETURN_ARG(QVariant, why),
                                  Q_ARG(QVariant, request), Q_ARG(QVariant, by));
    return why.toString();
}

void HostSession::tellNote(const QVariantMap& news)
{
    emit noteNews(news);
    if (!m_sceneShared)
        return;
    const auto guests = m_guests;
    for (auto it = guests.cbegin(); it != guests.cend(); ++it)
        if (it->reads && it->in)
            emit say(it.key(), news);
}

void HostSession::sendNotes(const QStringList& nodes)
{
    QVariant found;
    if (nodes.isEmpty() || !room()
        || !QMetaObject::invokeMethod(room(), "allNotes", Q_RETURN_ARG(QVariant, found)))
        return;
    if (found.metaType() == QMetaType::fromType<QJSValue>())
        found = found.value<QJSValue>().toVariant();
    const QVariantList all = found.toList();
    qsizetype from = 0;
    do {
        const QVariantMap piece{{"note", "all"}, {"scene", m_scene}, {"notes", all.mid(from, NoteTalk::kPiece)},
                                {"first", from == 0}, {"last", from + NoteTalk::kPiece >= all.size()}};
        for (const QString& node : nodes)
            emit say(node, piece);
        from += NoteTalk::kPiece;
    } while (from < all.size());
}

void HostSession::ownNumberIs(int number)
{
    m_number = number;
    emit changed();
}

void HostSession::troubled(int trouble)
{
    m_trouble = trouble;
    emit changed();
}

void HostSession::reachable(bool now)
{
    if (now) {
        m_away.clear();
        qInfo().noquote() << "Session: the meeting server knows it, whoever has the code can join";
    } else if (m_reachable) {
        m_away = QStringLiteral("The connection to the meeting server was lost, so nobody new can join until it is "
                                "back. Who is here stays.");
        qWarning().noquote() << "Session:" << m_away;
    }
    m_reachable = now;
    emit changed();
}

void HostSession::missed()
{
    m_news = QStringLiteral("Somebody has found the session, and ")
           + (!m_relay.isValid() ? kNoWay + kRelayHelps : m_relayAway ? kNoWay : kNoWayAtAll);
    qWarning().noquote() << "Session:" << m_news;
    emit changed();
}

void HostSession::relayAnswered(bool answers)
{
    if (answers)
        qInfo().noquote() << "Session: the relay server" << m_relay.address << "is there for whoever cannot be "
                             "reached directly";
    else
        qWarning().noquote() << "Session: the relay server" << m_relay.address << "gave no address: it does not "
                                "answer, or not to the login in" << m_relay.file;
    if (m_relayAway != !answers) {
        m_relayAway = !answers;
        emit changed();
    }
}

void HostSession::routed(const QString& node, const QString& route)
{
    const auto guest = m_guests.find(node);
    if (!overInternet() || guest == m_guests.end() || guest->route == route)
        return;
    guest->route = route;
    emit changed();
}

void HostSession::failed(const QString& reason, const QString& message)
{
    if (overInternet() && reason != QLatin1String("settings") && reason != QLatin1String("no-network")) {
        // Each comes with a reason and once more without
        if (reason.isEmpty())
            return;
        m_reachable = false;
        m_away = reason == QLatin1String("code-taken")
            ? QStringLiteral("Nobody can find it: another session has the same first six digits at the meeting "
                             "server. Trying again. If it stays so, start the Dojo again for another code.")
            : QStringLiteral("Nobody can find it: the meeting server does not answer. Is this computer on the "
                             "internet? Trying again.");
        qWarning().noquote() << "Session:" << m_away << "(" + message + ")";
        m_again.start();
        emit changed();
        return;
    }
    m_news = QStringLiteral("The session did not open: %1").arg(message);
    qWarning().noquote() << "Session:" << m_news;
    emit changed();
}

// ---------------------------------------------------------------------------
// GuestSession
// ---------------------------------------------------------------------------

GuestSession::GuestSession(const QString& folder, QObject* parent)
    : Session(parent)
    , m_source(&m_carrier, {}, folder)
{
    m_source.setAsksFirst(true);
    // The host's own rule for what goes, held up on this side as well
    m_source.setRefuses(&SandboxShare::staysHere);
    connect(&m_carrier, &SessionCarrier::say, this, [this](const QVariantMap& message) {
        if (!m_hostNode.isEmpty())
            emit say(m_hostNode, message);
    });
    connect(&m_source, &LiveSource::told, this, &GuestSession::onTold);
    connect(&m_source, &LiveSource::connectedChanged, this, [this] {
        if (m_source.connected())
            onConnected();
    });
    connect(&m_source, &LiveSource::unanswered, this, [this] {
        // Proven once it is only slow, and is asked again
        if (!m_known && !m_hostNode.isEmpty())
            giveUpRoom(QStringLiteral("Something here answered as this session and could not prove the "
                                      "code. Nothing was taken from it."));
    });
    connect(&m_source, &LiveSource::offered, this, [this] {
        const QJsonArray files = m_source.state().value("files").toArray();
        qint64 bytes = 0;
        for (const auto& file : files)
            bytes += qint64(file.toObject().value("size").toDouble());
        m_what = plain(m_source.state().value("session").toObject().value("sandbox").toString())
               + QStringLiteral(", ") + amount(files.size(), bytes);
        // That it had not loaded there yet is over
        if (!m_away)
            m_notice.clear();
        go(Asking);
    });
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &GuestSession::knockOutside);
    m_patience.setSingleShot(true);
    m_patience.setInterval(kFindMs);
    connect(&m_patience, &QTimer::timeout, this, [this] {
        if (overInternet()) {
            // It took the key and said nothing
            if (m_agreement)
                giveUpRoom(QStringLiteral("The session did not answer."), true);
            return;
        }
        if (m_phase == Searching && m_rooms.isEmpty())
            setNotice(QStringLiteral("No session found on this Wi-Fi yet. Both computers have to be in the "
                                     "same one. Some Wi-Fis hide devices from each other: then type the "
                                     "longer code, with the number at its end."));
    });
    m_limit.setSingleShot(true);
    m_limit.setTimerType(Qt::PreciseTimer);
    m_limit.setInterval(kTryMs);
    connect(&m_limit, &QTimer::timeout, this, &GuestSession::endTry);
    // Oftener than once a second, or one of them would be left out
    m_ticks.setInterval(200);
    connect(&m_ticks, &QTimer::timeout, this, [this] {
        if (std::exchange(m_ticked, seconds()) != seconds())
            emit waited();
    });
}

int GuestSession::seconds() const
{
    return m_since.isValid() ? int(m_since.elapsed() / 1000) : 0;
}

QString GuestSession::doing() const
{
    if (m_phase == Arriving)
        return QStringLiteral("Fetching the scene");
    return m_known && !m_hostNode.isEmpty() ? QStringLiteral("Waiting for the scene")
                                            : QStringLiteral("Looking for the session");
}

QString GuestSession::progress() const
{
    // It has come, and notice() says that it did not load here
    if (m_phase == Inside || (m_phase == Arriving && !m_notice.isEmpty() && !m_limit.isActive()))
        return QStringLiteral("The next save over there is tried by itself.");
    QString what;
    if (m_away) {
        what = QStringLiteral("Connecting again.");
    } else if (m_phase == Arriving) {
        what = QStringLiteral("From %1: %2.").arg(m_host, m_what);
    } else if (!m_hostNode.isEmpty()) {
        what = m_known ? QStringLiteral("It comes by itself as soon as it has loaded there.")
                       : QStringLiteral("Connected, checking the code.");
    } else if (overInternet()) {
        what = m_knocking.isEmpty() ? QStringLiteral("Waiting a moment before the next try.")
             : m_found              ? QStringLiteral("Connecting to the other one's Dojo.")
                                    : QStringLiteral("Asking the meeting server for it.");
    } else {
        what = m_knocking.isEmpty() ? QStringLiteral("Looking on this Wi-Fi.")
                                    : QStringLiteral("Connecting to the other one's Dojo.");
    }
    const int now = seconds();
    return what + (m_limit.isActive() ? QStringLiteral("\n%1 of at most %2 seconds").arg(now).arg(m_limit.interval() / 1000)
                   : now == 1         ? QStringLiteral("\n1 second")
                                      : QStringLiteral("\n%1 seconds").arg(now));
}

void GuestSession::beginTry()
{
    if (m_wasInside || m_limit.isActive())
        return;
    m_why.clear();
    m_since.start();
    m_limit.start();
}

void GuestSession::endTry()
{
    QString why = m_why;
    if (why.isEmpty())
        why = !overInternet() && m_rooms.isEmpty()
            ? QStringLiteral("No session was found on this Wi-Fi. Both computers have to be in the same one. Some "
                             "Wi-Fis hide devices from each other: then type the longer code, with the number at "
                             "its end.")
            : QStringLiteral("The session did not answer.");
    const int tried = m_limit.interval() / 1000;
    leave();
    setNotice(why + QStringLiteral(" Tried for %1 seconds.").arg(tried));
}

void GuestSession::triedInVain(const QString& why, bool again)
{
    m_why = why;
    setNotice(again ? why + QStringLiteral(" Trying again.") : why);
}

void GuestSession::reaching(const QString& phase)
{
    const bool found = !phase.isEmpty() && phase != QLatin1String("signaling");
    if (std::exchange(m_found, found) != found)
        emit changed();
}

bool GuestSession::enter(QQmlEngine* engine, const QString& typed)
{
    const auto read = SessionCode::read(typed);
    if (read.code.isEmpty()) {
        setNotice(QStringLiteral("The code has twelve digits, or eighteen for a session over the internet."));
        return false;
    }
    if (m_phase != Entering)
        leave();
    setFind(read.find);
    m_code = read.code;
    m_number = read.number;
    m_notice.clear();
    beginTry();
    go(Searching);
    if (!open(engine)) {
        go(Entering);
        return false;
    }
    if (overInternet()) {
        knockOutside();
        return true;
    }
    if (m_number > 0)
        emit askNumber(m_number);
    m_patience.start();
    return true;
}

void GuestSession::knockOutside()
{
    if (!overInternet() || m_phase != Searching || !m_knocking.isEmpty() || !m_hostNode.isEmpty())
        return;
    m_knocking = meetingName();
    m_found = false;
    emit changed();
    emit knock(m_knocking, {});
}

void GuestSession::knockAgain(int ms)
{
    if (overInternet())
        m_again.start(ms);
}

void GuestSession::go(Phase phase)
{
    const bool comes = phase == Inside && m_phase != Inside;
    m_phase = phase;
    if (phase == Entering)
        m_limit.stop();
    if ((phase == Searching || phase == Arriving) && !m_wasInside)
        m_ticks.start();
    else
        m_ticks.stop();
    // Not in the session yet, or not any more
    if (phase != Inside)
        setPointing(false);
    if (phase != Inside)
        m_notesReady = false;
    emit changed();
    // In the scene they belong to. By then the host has heard that this person
    // agreed, and has proven the code.
    if (comes) {
        emit say(m_hostNode, {{"note", "all"}});
        sayAgent({{"agent", "who"}});
    }
}

void GuestSession::sayAgent(const QVariantMap& message)
{
    if (m_phase == Inside)
        emit say(m_hostNode, message);
}

QString GuestSession::notesAway() const
{
    return m_phase == Inside ? QStringLiteral("The notes are still on their way.")
                             : QStringLiteral("The connection is lost. This can be done when it is back.");
}

void GuestSession::askNote(int ref, const QVariantMap& request)
{
    QVariantMap message = request;
    message.insert("ref", ref);
    emit say(m_hostNode, message);
}

void GuestSession::hearNote(const QVariantMap& message)
{
    const QString what = message.value("note").toString();
    if (what == QLatin1String("done")) {
        emit noteAnswered(message.value("ref").toInt(), plain(message.value("why").toString()));
        return;
    }
    if (what == QLatin1String("all")) {
        if (message.value("first").toBool())
            m_coming.clear();
        const QVariantList piece = message.value("notes").toList().mid(0, NoteTalk::kPiece);
        for (const QVariant& one : piece)
            if (const auto note = NoteTalk::note(one); note && m_coming.size() < NoteTalk::kMostNotes)
                m_coming << *note;
        if (!message.value("last").toBool())
            return;
        emit notesTaken(message.value("scene").toString().left(300), std::exchange(m_coming, {}));
        m_notesReady = true;
        emit changed();
        return;
    }
    // News are about a list that is there
    if (!m_notesReady)
        return;
    if (what == QLatin1String("set")) {
        if (const auto note = NoteTalk::note(message.value("one")))
            emit noteNews({{"note", what}, {"one", *note}});
    } else if (what == QLatin1String("gone") || what == QLatin1String("none")) {
        emit noteNews({{"note", what}, {"id", message.value("id").toInt()},
                       {"by", plain(message.value("by").toString())}});
    }
}

void GuestSession::setNotice(const QString& notice)
{
    if (m_notice == notice)
        return;
    m_notice = notice;
    if (!notice.isEmpty())
        qInfo().noquote() << "Session:" << notice;
    emit changed();
}

void GuestSession::roomsFound(const QVariantList& rooms)
{
    m_rooms = rooms;
    tryNext();
}

void GuestSession::tryNext()
{
    if (m_phase != Searching || !m_knocking.isEmpty() || !m_hostNode.isEmpty())
        return;
    for (const QVariant& found : std::as_const(m_rooms)) {
        const QString code = found.toMap().value("code").toString();
        const QString tag = found.toMap().value("name").toString();
        if (m_tried.contains(code) || !SessionCode::isTag(tag))
            continue;
        m_knocking = code;
        // Slow on purpose, and somebody in a headset must not wait for it
        const int which = ++m_try;
        QPointer<GuestSession> self(this);
        QThreadPool::globalInstance()->start([self, which, code, tag, digits = m_code] {
            const QByteArray key = SessionCode::key(digits, tag);
            QMetaObject::invokeMethod(qApp, [self, which, code, key] {
                if (!self || self->m_try != which || self->m_phase != Searching)
                    return;
                self->m_key = key;
                self->m_door = SessionCode::door(key);
                emit self->changed();
                emit self->knock(code, self->m_door);
            }, Qt::QueuedConnection);
        });
        return;
    }
}

void GuestSession::nodeCame(const QString& node, const QString& fingerprints)
{
    m_hostNode = node;
    m_known = false;
    if (overInternet()) {
        if (fingerprints.isEmpty()) {
            backWith(QStringLiteral("The connection cannot be checked, so nothing was taken from it."));
            return;
        }
        // Nothing else is said, not even a name, before the other one has
        // shown that it knows the code
        m_ends = fingerprints;
        m_agreement.emplace(SessionCode::Agreement::Guest, m_code, m_ends);
        m_patience.start();
        emit say(node, {{"key", QString::fromLatin1(m_agreement->own())}});
        return;
    }
    const QByteArray word = SessionCode::word(m_key, fingerprints);
    if (word.isEmpty()) {
        giveUpRoom(QStringLiteral("The connection cannot be checked, so nothing was taken from it."));
        return;
    }
    begin(word);
}

void GuestSession::begin(const QByteArray& word)
{
    m_word = word;
    m_source.setWord(word);
    introduce();
    m_source.start();
}

void GuestSession::takeKey(const QVariantMap& message)
{
    m_patience.stop();
    const QByteArray key = m_agreement->key(message.value("key").toString().toLatin1());
    m_agreement.reset();
    const QByteArray word = SessionCode::word(key, m_ends);
    if (!word.isEmpty() && message.value("proof").toString().toLatin1() == SessionCode::hostProof(word)) {
        begin(word);
        return;
    }
    // Which of the two it is nobody can tell. Each more try would be one more
    // for somebody in between, so it is this person who begins it.
    const QString why = QStringLiteral("The session has another code: check the last twelve digits. If they are "
                                       "right, something answered in its place. Nothing was taken from it.");
    if (m_agreed && m_wasInside) {
        giveUpRoom(why);
        knockAgain(kMaxRetryMs);
    } else {
        backWith(why);
    }
}

void GuestSession::backWith(const QString& notice)
{
    // Later: this may be called from one of the room's own functions
    QTimer::singleShot(0, this, [this, notice, entry = m_entry] {
        // Somebody was faster, and may have begun another try
        if (entry != m_entry)
            return;
        leave();
        setNotice(notice);
    });
}

void GuestSession::introduce()
{
    // Percent-encoded: a "+" or "&" in a name stays one
    const auto encoded = [](const QString& text) {
        return QString::fromLatin1(QUrl::toPercentEncoding(text));
    };
    m_source.setIntroduction(QStringLiteral("&as=%1&v=%2&p=%3&in=%4")
                                 .arg(encoded(name()), encoded(version()), QString::number(kProtocol),
                                      m_agreed ? "1" : "0")
                             + (m_canAsk ? QStringLiteral("&b=1") : QString())
                             + (m_id.isEmpty() ? QString() : QStringLiteral("&g=") + m_id));
}

// Every answer comes by here first, before anything it names is fetched
void GuestSession::onTold()
{
    const QJsonObject about = m_source.state().value("session").toObject();
    const bool same = !m_token.isEmpty()
        && about.value("again").toString() == SessionCode::tokenProof(m_token, m_word);
    if (!m_known && !same && (m_agreed || !m_token.isEmpty())) {
        // Not the host this guest was with: what was agreed to there says
        // nothing about this one
        m_other = m_agreed;
        m_agreed = false;
        m_id.clear();
        m_token.clear();
        m_source.askAgain();
        introduce();
    }
    const QString id = about.value("guest").toString();
    if (m_token.isEmpty() && SessionCode::isTag(id)) {
        m_id = id;
        m_token = about.value("token").toString();
    }
}

void GuestSession::onConnected()
{
    // The first answer that proves the code: only now is anything of it told
    m_known = true;
    m_wait = 0;
    m_patience.stop();
    if (m_limit.isActive()) {
        m_limit.stop();
        m_since.start();
    }
    const QJsonObject about = m_source.state().value("session").toObject();
    m_host = plain(about.value("host").toString());
    if (m_host.isEmpty())
        m_host = QStringLiteral("Somebody");
    const QString why = misfit(QStringLiteral("%1's session").arg(m_host),
                               plain(about.value("clayground").toString()), about.value("protocol").toInt());
    if (!why.isEmpty()) {
        // The host gets to read the question this is the answer to
        backWith(why);
        return;
    }
    m_notice.clear();
    if (m_agreed)
        go(m_source.hasVersion() ? Inside : Arriving);
    else if (m_source.state().value("version").toString().isEmpty())
        setNotice(QStringLiteral("Found %1's session. Its scene has not loaded there yet.").arg(m_host));
}

QString GuestSession::question() const
{
    return (m_other ? QStringLiteral("This is another session than before, %1's: %2.\n\n")
                    : QStringLiteral("This is %1's session: %2.\n\n")).arg(m_host, m_what)
        + QStringLiteral(
        "The scene is a program and runs with your rights. It could read your files, and use the microphone "
        "without asking again if this app was ever allowed to. So could every later change, also an agent's. "
        "Join only somebody you trust.");
}

void GuestSession::agree()
{
    if (m_phase != Asking)
        return;
    m_agreed = true;
    m_other = false;
    introduce();
    if (!m_limit.isActive())
        m_since.start();
    go(Arriving);
    m_source.accept();
}

void GuestSession::shown(const QString& versionFolder)
{
    m_source.keepOnly(versionFolder);
    m_wasInside = true;
    m_limit.stop();
    m_ticks.stop();
    if (!m_away)
        m_notice.clear();
    if (m_source.connected())
        go(Inside);
}

void GuestSession::leave()
{
    ++m_try;
    ++m_entry;
    m_patience.stop();
    m_again.stop();
    m_limit.stop();
    m_wait = 0;
    m_agreement.reset();
    m_source.forget();
    close();
    m_why.clear();
    m_found = false;
    m_wasInside = false;
    setFind({});
    m_code.clear();
    m_door.clear();
    m_key.clear();
    m_knocking.clear();
    m_away = false;
    m_hostNode.clear();
    m_route.clear();
    m_host.clear();
    m_what.clear();
    m_notice.clear();
    m_rooms.clear();
    m_tried.clear();
    m_word.clear();
    m_id.clear();
    m_token.clear();
    m_other = false;
    m_agreed = false;
    m_known = false;
    go(Entering);
}

void GuestSession::giveUpRoom(const QString& notice, bool again)
{
    m_source.stop();
    m_agreement.reset();
    m_tried.insert(m_knocking);
    m_away = false;
    m_knocking.clear();
    m_hostNode.clear();
    m_route.clear();
    emit hangUp();
    beginTry();
    go(Searching);
    triedInVain(notice, again);
    QTimer::singleShot(0, this, &GuestSession::tryNext);
    knockAgain(kRetryMs);
}

void GuestSession::routed(const QString& node, const QString& route)
{
    if (!overInternet() || node != m_hostNode || m_route == route)
        return;
    m_route = route;
    emit changed();
}

void GuestSession::nodeWent(const QString&)
{
    // A guest hears of its host by failed()
}

// Nothing ends by it: what is said meanwhile arrives when the connection is back
void GuestSession::nodeAway(const QString& node)
{
    if (node != m_hostNode)
        return;
    m_away = true;
    beginTry();
    m_why = QStringLiteral("The connection to %1 was lost.").arg(m_host.isEmpty() ? QStringLiteral("the host") : m_host);
    setNotice(QStringLiteral("The connection to %1 was lost. Trying to get it back.")
                  .arg(m_host.isEmpty() ? QStringLiteral("the host") : m_host));
    emit changed();
}

void GuestSession::nodeBack(const QString& node)
{
    if (node != m_hostNode)
        return;
    m_away = false;
    // Before the code is proven it is still being tried
    if (m_known && m_limit.isActive()) {
        m_limit.stop();
        m_since.start();
    }
    qInfo().noquote() << "Session: the connection to" << (m_host.isEmpty() ? QStringLiteral("the host") : m_host)
                      << "is back";
    m_notice.clear();
    emit changed();
}

void GuestSession::heard(const QString& node, const QVariantMap& message)
{
    if (node != m_hostNode)
        return;
    if (m_agreement) {
        if (message.contains("key"))
            takeKey(message);
        return;
    }
    // Notes and the agent only from a host that has proven the code, to
    // somebody who has agreed
    const bool inside = m_known && m_phase == Inside;
    if (message.contains("note")) {
        if (inside)
            hearNote(message);
    } else if (message.contains("agent")) {
        if (inside)
            emit agentSaid(message);
    } else {
        m_carrier.hear(message);
    }
}

void GuestSession::failed(const QString& reason, const QString& message)
{
    if (reason == QLatin1String("no-network")) {
        setNotice(QStringLiteral("This build has no Clayground.Network: %1").arg(message));
        return;
    }
    if (reason == QLatin1String("settings")) {
        setNotice(message);
        return;
    }
    // Each failure comes with a reason and once more without; the second has
    // nothing left to end
    if (m_knocking.isEmpty())
        return;
    const QString room = std::exchange(m_knocking, {});
    const bool was = !m_hostNode.isEmpty();
    m_away = false;
    m_hostNode.clear();
    m_route.clear();
    m_source.stop();
    m_agreement.reset();
    if (overInternet() && !(was && m_known)) {
        failedOutside(reason, message);
        return;
    }
    if (was) {
        const QString host = m_host.isEmpty() ? QStringLiteral("The host") : m_host;
        const bool left = reason == QLatin1String("host-left");
        beginTry();
        go(Searching);
        triedInVain((left ? QStringLiteral("%1 has ended the session.") : QStringLiteral("The connection to %1 was lost."))
                        .arg(host)
                    + (m_wasInside ? QStringLiteral(" This is the last scene. It goes on when the session is back.")
                                   : QString()),
                    !m_wasInside);
        knockAgain(kRetryMs);
        return;
    }
    if (reason == QLatin1String("wrong-password")) {
        m_tried.insert(room);
        triedInVain(QStringLiteral("The session found here has another code. Check the digits."), false);
    } else if (reason == QLatin1String("incompatible-version")) {
        m_tried.insert(room);
        triedInVain(QStringLiteral("The session found here runs on another version of Clayground than %1. "
                                   "Both have to be the same.").arg(version()), false);
    } else {
        // Full, or somebody went at the wrong moment: tried again
        m_tried.insert(room);
        QTimer::singleShot(kRetryMs, this, [this, room, entry = m_entry] {
            if (entry != m_entry)
                return;
            m_tried.remove(room);
            tryNext();
        });
        triedInVain(message == QLatin1String("Network full") ? QStringLiteral("The session is full.")
                                                             : QStringLiteral("The session did not answer."));
    }
    QTimer::singleShot(0, this, &GuestSession::tryNext);
}

void GuestSession::failedOutside(const QString& reason, const QString& message)
{
    if (reason == QLatin1String("incompatible-version")) {
        backWith(QStringLiteral("The session found there runs on another version of Clayground than %1. "
                                "Both have to be the same.").arg(version()));
        return;
    }
    const QString why = reason == QLatin1String("no-server")
            ? QStringLiteral("The meeting server does not answer, so the session cannot be found. Is this device on "
                             "the internet?")
        : reason == QLatin1String("nobody-there")
            ? QStringLiteral("There is no session with these first six digits now. Check them, and whether the "
                             "other one's Dojo still runs.")
        : reason == QLatin1String("no-connection") ? QStringLiteral("The session is there, and ") + kNoWay
        : message == QLatin1String("Network full") ? QStringLiteral("The session is full.")
                                                   : QStringLiteral("The session did not answer.");
    // A person who was in it reads that it goes on when the session is back
    beginTry();
    if (!m_wasInside)
        triedInVain(why);
    else
        qInfo().noquote() << "Session:" << why;
    go(Searching);
    m_wait = qBound(kRetryMs, m_wait * 2, m_wasInside ? kMaxRetryMs : kMaxWaitingRetryMs);
    knockAgain(m_wait);
}
