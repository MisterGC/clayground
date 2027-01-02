// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentpicture.h"
#include "hotreloadcontainer.h"
#include "xrmode.h"

#include <agentlink.h>
#include <agentmarks.h>
#include <clayscenecapture.h>
#include <clayscenequery.h>
#include <claythings.h>

#include <QBuffer>
#include <QCoreApplication>
#include <QDebug>
#include <QJsonArray>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>

namespace {
// A save is seen by the loader and loaded within this, or it was of a file that
// nobody loads
constexpr int kReloadMs = 1500;
// What a scene makes after it was loaded, parts it loads itself for instance
constexpr int kSettleMs = 300;
// As much as somebody in a headset has before them, from top to bottom
constexpr float kHeadsetAngle = 75;
// Clear of the shape that the others see in their place
constexpr float kHeadsetNear = 10;
// What the rest of the message needs
constexpr qsizetype kRest = 4096;

QJsonObject refused(const char* failed, const QString& why)
{
    return {{"what", "picture"}, {"failed", QLatin1String(failed)}, {"message", why}};
}

QJsonArray list(const QVector3D& place)
{
    return QJsonArray::fromVariantList(AgentPoses::list(place));
}
} // namespace

AgentPictures::AgentPictures(HotReloadContainer* container, XrMode* xr, AgentPresence* presence, QObject* parent)
    : QObject(parent)
    , m_container(container)
    , m_xr(xr)
    , m_presence(presence)
{
    m_soon.setSingleShot(true);
    connect(&m_soon, &QTimer::timeout, this, &AgentPictures::next);
    m_reload.setSingleShot(true);
    m_reload.setInterval(kReloadMs);
    connect(&m_reload, &QTimer::timeout, this, &AgentPictures::next);
    m_patience.setSingleShot(true);
    m_patience.setInterval(kPatienceMs);
    connect(&m_patience, &QTimer::timeout, this, [this] {
        finish(refused("notDrawn", QStringLiteral("The scene was not drawn in time. The Dojo's window may be minimised.")));
    });
    connect(m_container, &HotReloadContainer::engineAboutToBeDestroyed, this, &AgentPictures::breakOff);
    connect(m_container, &HotReloadContainer::sourceChanged, this, [this] {
        m_old = false;
        breakOff();
    });
    connect(m_container, &HotReloadContainer::loadSucceeded, this, [this] { m_old = false; });
    connect(m_container, &HotReloadContainer::loadFailed, this, [this] { m_old = true; });
    connect(m_container, &HotReloadContainer::loadingFinished, this, [this] {
        m_reload.stop();
        if (!m_jobs.isEmpty() && !isTaking())
            m_soon.start(kSettleMs);
    });
    if (m_xr)
        connect(m_xr, &XrMode::changed, this, &AgentPictures::breakOff);
}

AgentPictures::~AgentPictures()
{
    m_second.reset();
}

void AgentPictures::take(const QJsonObject& wish, const std::optional<QVector3D>& pointed, const Done& done)
{
    m_jobs.enqueue({wish, pointed, done});
    if (m_jobs.size() == 1)
        next();
}

void AgentPictures::drop()
{
    m_jobs.clear();
    m_patience.stop();
    m_soon.stop();
    m_grab.reset();
    m_second.reset();
}

void AgentPictures::expectReload()
{
    m_reload.start();
}

QQuickItem* AgentPictures::view() const
{
    auto* root = m_container->rootObject();
    return root ? ClayScene::findView3D(root) : nullptr;
}

bool AgentPictures::inHeadset() const
{
    return m_xr && m_xr->inHeadset();
}

void AgentPictures::next()
{
    if (m_jobs.isEmpty() || isTaking())
        return;
    if (!m_patience.isActive())
        m_patience.start();
    // Each of them calls again
    if (m_reload.isActive() || m_container->isReloading() || m_soon.isActive())
        return;
    begin();
}

void AgentPictures::begin()
{
    auto* root = m_container->rootObject();
    if (!root) {
        finish(refused("noScene", QStringLiteral("No scene is shown.")));
        return;
    }
    const Job& job = m_jobs.head();
    const auto asker = m_asker ? m_asker() : AgentPresence::Asker();
    m_eye.reset();
    if (!job.wish.contains("from") && !job.wish.contains("at") && !asker.inHeadset) {
        // All that is in their window, also what lies over a 3D scene and where
        // there is none
        if (asker.look)
            m_eye = Eye{asker.look->eyes, asker.look->gaze * QVector3D(0, 0, -1), {}};
        grab(root, root->size().toSize());
        return;
    }
    QJsonObject refusal;
    const auto eye = eyeFor(job, asker, refusal);
    if (!eye) {
        finish(refusal);
        return;
    }
    auto* second = secondView(*eye);
    if (!second) {
        finish(refused("noScene", QStringLiteral("The scene cannot be drawn from there now.")));
        return;
    }
    m_eye = eye;
    if (!inHeadset()) {
        grab(second, second->size().toSize());
        return;
    }
    // Qt grabs nothing there. Drawn beside what a VR view's window has, which
    // nobody sees anyway.
    second->setX(-second->width() - 16);
    second->setVisible(true);
    ClayScene::readTexture(second, [this](const QImage& picture) { took(picture); });
}

std::optional<AgentPictures::Eye> AgentPictures::eyeFor(const Job& job, const AgentPresence::Asker& asker,
                                                          QJsonObject& refusal) const
{
    const auto refuse = [&](const char* failed, const QString& why) {
        refusal = refused(failed, why);
        return std::nullopt;
    };
    auto* shown = view();
    if (!shown)
        return refuse("noScene", QStringLiteral("This scene is not in 3D, so there is only the picture that they see."));

    Eye eye;
    const QObject* camera = inHeadset() ? m_xr->stage()->property("head").value<QObject*>() : ClayScene::cameraOf(shown);
    if (camera && camera->property("clipFar").toFloat() > 0) {
        eye.nearest = camera->property("clipNear").toFloat();
        eye.farthest = camera->property("clipFar").toFloat();
    }
    const auto& look = asker.look;
    const bool chosen = job.wish.contains("from");
    if (chosen) {
        const auto from = AgentPoses::place(job.wish["from"].toVariant());
        if (!from || !job.wish.contains("at"))
            return refuse("notUnderstood", QStringLiteral("\"from\" is a place, [x, y, z], and goes with \"at\"."));
        eye.at = *from;
    } else if (look) {
        eye.at = look->eyes;
    } else {
        return refuse("notThere", QStringLiteral("Whoever asked is not in the scene now. Choose a place yourself."));
    }
    eye.up = chosen ? QVector3D(0, 1, 0) : look->gaze * QVector3D(0, 1, 0);

    if (!job.wish.contains("at")) {
        eye.way = look->gaze * QVector3D(0, 0, -1);
        eye.angle = kHeadsetAngle;
        eye.nearest = kHeadsetNear;
        return eye;
    }
    std::optional<QVector3D> at;
    if (const QString name = job.wish["at"].toString(); !name.isEmpty()) {
        at = name == QLatin1String(AgentMarks::kThis) ? job.pointed : m_presence->middleOf(name, eye.at);
        if (!at)
            return refuse("notFound", QStringLiteral("Nothing in the scene is called \"%1\".").arg(name));
    } else {
        at = AgentPoses::place(job.wish["at"].toVariant());
        if (!at)
            return refuse("notUnderstood", QStringLiteral("\"at\" is a place, [x, y, z], or the name of a thing."));
    }
    eye.way = *at - eye.at;
    const float length = eye.way.length();
    if (length < 1e-3f)
        return refuse("notUnderstood", QStringLiteral("\"from\" and \"at\" are the same place."));
    eye.way /= length;
    eye.up = QVector3D(0, 1, 0);
    // Also of something tiny, or in a scene as large as a town
    eye.nearest = qMin(eye.nearest, length / 50);
    eye.farthest = qMax(eye.farthest, length * 4);
    return eye;
}

QQuickItem* AgentPictures::secondView(const Eye& eye)
{
    // In the window that draws the scene already: a scene is drawn in one alone
    QQuickItem* canvas = nullptr;
    QVariant scene, sky;
    if (inHeadset()) {
        const auto* still = m_xr->stage()->property("_still").value<QObject*>();
        canvas = still ? still->property("canvas").value<QQuickItem*>() : nullptr;
        scene = QVariant::fromValue<QObject*>(m_xr->stage());
        sky = m_xr->stage()->property("_sky");
    } else if (auto* shown = view(); shown && shown->window()) {
        canvas = shown->window()->contentItem();
        scene = shown->property("importScene");
        if (!scene.value<QObject*>())
            scene = shown->property("scene");
        sky = shown->property("environment");
    }
    if (!canvas)
        return nullptr;
    if (!m_engine) {
        m_engine = std::make_unique<QQmlEngine>();
        m_engine->addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    }
    QQmlComponent component(m_engine.get(), QUrl(QStringLiteral("qrc:/clayground/AgentEye.qml")));
    m_second.reset(qobject_cast<QQuickItem*>(component.create()));
    if (!m_second) {
        qWarning().noquote() << "agent: no picture -" << component.errorString().trimmed();
        return nullptr;
    }
    QQmlEngine::setObjectOwnership(m_second.get(), QQmlEngine::CppOwnership);
    // What is behind whoever wears the headset may be left out there (#856), and
    // this picture can be taken from anywhere
    if (auto* hub = QCoreApplication::instance()->property("claySceneHub").value<QObject*>())
        QMetaObject::invokeMethod(hub, "showAll", Q_ARG(QObject*, m_second.get()));
    m_second->setSize(QSizeF(kSide, kSide * 3 / 4));
    // Into the window first: a scene that is given to a view outside of one is
    // taken for that of another window
    m_second->setParentItem(canvas);
    // Not through JS, as Session::standIn()
    m_second->setProperty("environment", sky);
    m_second->setProperty("importScene", scene);
    auto* camera = m_second->property("eye").value<QObject*>();
    camera->setProperty("position", eye.at);
    camera->setProperty("rotation", QQuaternion::fromDirection(-eye.way, eye.up));
    camera->setProperty("fieldOfView", eye.angle);
    camera->setProperty("clipNear", eye.nearest);
    camera->setProperty("clipFar", eye.farthest);
    // It may go without a word, with the window it is in
    connect(m_container->rootObject(), &QObject::destroyed, m_second.get(), [this] { breakOff(); });
    return m_second.get();
}

void AgentPictures::grab(QQuickItem* item, const QSize& size)
{
    m_grab = size.isEmpty() ? nullptr : item->grabToImage(size);
    if (!m_grab) {
        finish(refused("notDrawn", QStringLiteral("The scene is not drawn now. The Dojo's window may be minimised.")));
        return;
    }
    // Later: it may be one of its own functions that calls
    connect(m_grab.get(), &QQuickItemGrabResult::ready, this, [this, which = ++m_which] {
        if (m_grab && which == m_which)
            took(m_grab->image());
    }, Qt::QueuedConnection);
}

void AgentPictures::took(QImage picture)
{
    if (picture.isNull()) {
        finish(refused("notDrawn", QStringLiteral("The scene could not be drawn.")));
        return;
    }
    picture.setDevicePixelRatio(1);
    if (qMax(picture.width(), picture.height()) > kSide)
        picture = picture.scaled(kSide, kSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QJsonObject reply = written(picture, AgentLink::kMostMessage - kRest);
    if (reply.isEmpty()) {
        finish(refused("notDrawn", QStringLiteral("The picture could not be written.")));
        return;
    }
    reply["what"] = "picture";
    if (m_eye) {
        reply["from"] = list(m_eye->at);
        reply["way"] = list(m_eye->way);
    }
    if (m_old)
        reply["old"] = true;
    qInfo().noquote() << QStringLiteral("agent: took a picture, %1 x %2, %3 KB").arg(reply["width"].toInt())
                             .arg(reply["height"].toInt()).arg(reply["data"].toString().size() * 3 / 4 / 1024);
    finish(reply);
}

QJsonObject AgentPictures::written(const QImage& picture, qsizetype most)
{
    // JPEG first, which is the smaller one. A Qt without it has PNG.
    const QImage flat = picture.convertToFormat(QImage::Format_RGB32);
    for (int part = 1; part <= 4; part *= 2) {
        const QImage smaller = part == 1 ? flat
            : flat.scaled(qMax(1, flat.width() / part), qMax(1, flat.height() / part), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        for (const auto& [format, quality] : {std::pair("jpg", 85), std::pair("jpg", 60), std::pair("png", -1)}) {
            QBuffer file;
            file.open(QIODevice::WriteOnly);
            if (!smaller.save(&file, format, quality))
                continue;
            const QByteArray data = file.data().toBase64();
            if (data.size() <= most)
                return {{"mime", qstrcmp(format, "jpg") ? "image/png" : "image/jpeg"}, {"data", QString::fromLatin1(data)},
                        {"width", smaller.width()}, {"height", smaller.height()}};
        }
    }
    return {};
}

void AgentPictures::finish(const QJsonObject& reply)
{
    m_patience.stop();
    m_grab.reset();
    m_second.reset();
    if (m_jobs.isEmpty())
        return;
    const Job job = m_jobs.dequeue();
    job.done(reply);
    // It may have asked for the next one, or have dropped them
    if (!m_jobs.isEmpty() && !isTaking())
        m_soon.start(0);
}

void AgentPictures::breakOff()
{
    const bool taking = isTaking();
    m_grab.reset();
    m_second.reset();
    if (taking)
        m_soon.start(kSettleMs);
}
