// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentpresence.h"
#include "agentview.h"
#include "hotreloadcontainer.h"
#include "xrmode.h"

#include <agentfigure.h>
#include <clayscenequery.h>
#include <claythings.h>

#include <QColor>
#include <QCoreApplication>
#include <QJSValue>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace {
// A scene can be asked only once it was drawn. One that never is, for want of a
// GPU, gets the place that needs no question.
constexpr int kAgainMs = 100;
constexpr int kMostLooks = 10;
// A camera that never rests is not waited for longer
constexpr int kMostWaits = 30;
// While it goes somewhere, and while it looks whether it has to
constexpr int kStepMs = 40;
constexpr int kLookMs = 100;
// While somebody carries it: each look asks the scene many things, which takes no
// more than a part of the time in a large one either
constexpr int kLongestStepMs = 400;
constexpr int kPartOfTime = 4;
// In parts of its height: so far the camera of a window goes before it comes again
// from where somebody has put it (#810)
constexpr float kCameraStays = 2;
// Who has turned so far, in radians, looks at something else now
constexpr float kTurned = 0.7f;
// So often it goes once more for that. That it has an end is worth more than the
// best place.
constexpr int kMostAims = 1;

// What a ray meets in this window. The result's class is private to Qt, its
// properties are not, and nothing of the sandbox gets into another engine.
std::optional<QVector3D> rayInView(QObject* view, const QVector3D& from, const QVector3D& way, float length)
{
    const QMetaObject* meta = view->metaObject();
    const int index = meta->indexOfMethod("rayPick(QVector3D,QVector3D)");
    if (index < 0)
        return std::nullopt;
    const QMetaMethod pick = meta->method(index);
    QVariant found(pick.returnMetaType());
    const QMetaObject* gadget = pick.returnMetaType().metaObject();
    if (!gadget || !pick.invoke(view, Qt::DirectConnection, QGenericReturnArgument(pick.typeName(), found.data()),
                                QGenericArgument("QVector3D", &from), QGenericArgument("QVector3D", &way)))
        return std::nullopt;
    const auto read = [&](const char* name) {
        return gadget->property(gadget->indexOfProperty(name)).readOnGadget(found.constData());
    };
    // The parts of a CAD file answer for themselves (#856)
    const auto part = ClayScene::partAlong(view, from, way.normalized(), length);
    const auto place = read("scenePosition").value<QVector3D>();
    if (read("hitType").toInt() == 0 || (place - from).length() > length)
        return part ? std::optional(part->at) : std::nullopt;
    return part && part->distance < (place - from).length() ? part->at : place;
}

// Whether something of the sandbox's own window lies over its 3D view there. What
// covers all of it is a layer that is seen through.
bool isCovered(QQuickItem* item, const QQuickItem* root, const QQuickItem* view, const QPointF& at)
{
    if (item == view || !item->isVisible() || item->opacity() < 0.1)
        return false;
    if (item != root && item->contains(item->mapFromItem(root, at))
        && item->width() * item->height() < 0.6 * root->width() * root->height()) {
        const bool paints = item->inherits("QQuickText") || item->inherits("QQuickImage")
            || (item->inherits("QQuickRectangle") && item->property("color").value<QColor>().alphaF() > 0.1);
        if (paints)
            return true;
    }
    const auto children = item->childItems();
    return std::any_of(children.begin(), children.end(),
                       [&](QQuickItem* child) { return isCovered(child, root, view, at); });
}

// Whether something shows between the view and whoever presses there (#810): what is
// drawn after it. Unlike above, however large it is, as a page over the whole window
// has the press. Only what often is a layer to be seen through, and does not say so,
// is one when it is that large: a shader's picture or a drawing. `root` is all of the
// window and not the sandbox's own item: popups, dialogs and the list of a ComboBox are
// beside that.
bool showsOver(const QQuickItem* item, const QQuickItem* root, const QQuickItem* view, const QPointF& at, bool& isAfterView)
{
    if (!item->isVisible() || item->opacity() < 0.1)
        return false;
    const bool isThere = item->contains(item->mapFromItem(root, at));
    // All of a popup is one, whatever it is made of, and a modal one has every press
    if (item->inherits("QQuickPopupItem") && (isThere || (item->parent() && item->parent()->property("modal").toBool())))
        return true;
    if (item->clip() && !isThere)
        return false;
    const auto paints = [&] {
        if (!isThere || !item->flags().testFlag(QQuickItem::ItemHasContents))
            return false;
        if (item->inherits("QQuickRectangle"))
            return item->property("color").value<QColor>().alphaF() > 0.1;
        return item->inherits("QQuickImageBase") || item->width() * item->height() < 0.6 * root->width() * root->height();
    };
    // As it is drawn: those with a z below 0, then the item itself, then the others
    auto children = item->childItems();
    std::stable_sort(children.begin(), children.end(), [](const QQuickItem* a, const QQuickItem* b) { return a->z() < b->z(); });
    const auto above = std::find_if(children.cbegin(), children.cend(), [](const QQuickItem* child) { return child->z() >= 0; });
    const auto over = [&](const QQuickItem* child) { return showsOver(child, root, view, at, isAfterView); };
    if (std::any_of(children.cbegin(), above, over))
        return true;
    if (item == view)
        isAfterView = true;
    else if (isAfterView && paints())
        return true;
    return std::any_of(above, children.cend(), over);
}

// Whether the view is what is seen there. One that is hidden is not.
bool isSeenAt(const QQuickItem* view, const QQuickItem* root, const QPointF& at)
{
    bool isAfterView = false;
    return !showsOver(root, root, view, at, isAfterView) && isAfterView;
}

// And in the headset: as the person's own feet and walls are found
std::optional<QVector3D> rayOnStage(QObject* stage, const QVector3D& from, const QVector3D& way, float length)
{
    auto* walk = stage->property("locomotion").value<QObject*>();
    QVariant found;
    if (!walk || !QMetaObject::invokeMethod(walk, "_cast", Q_RETURN_ARG(QVariant, found), Q_ARG(QVariant, from),
                                            Q_ARG(QVariant, way), Q_ARG(QVariant, length)))
        return std::nullopt;
    if (found.metaType() == QMetaType::fromType<QJSValue>())
        found = found.value<QJSValue>().toVariant();
    const QVariantMap hit = found.toMap();
    if (!hit.value("hit").toBool())
        return std::nullopt;
    return hit.value("position").value<QVector3D>();
}
} // namespace

AgentPresence::AgentPresence(AgentFigure& figure, HotReloadContainer* container, XrMode* xr, AgentCard* card,
                             QObject* parent)
    : QObject(parent)
    , m_figure(figure)
    , m_container(container)
    , m_xr(xr)
    , m_card(card)
{
    m_again.setSingleShot(true);
    m_again.setInterval(kAgainMs);
    connect(&m_again, &QTimer::timeout, this, &AgentPresence::look);
    m_follows.setInterval(kLookMs);
    connect(&m_follows, &QTimer::timeout, this, &AgentPresence::follow);
    // After XrMode, which was made before and says whether the scene that comes
    // up is in the headset
    connect(m_container, &HotReloadContainer::rootAboutToShow, this, &AgentPresence::enter);
    connect(m_container, &HotReloadContainer::engineAboutToBeDestroyed, this, &AgentPresence::leave);
    connect(m_container, &HotReloadContainer::sourceChanged, this, &AgentPresence::leave);
    if (m_xr)
        connect(m_xr, &XrMode::changed, this, [this] {
            if (!m_xr->inHeadset())
                m_figure.leaveScene();
        });
    if (m_card)
        connect(&m_figure, &AgentFigure::pictured, this, [this] { m_card->standOver(m_figure.overHead()); });
    if (m_container->rootObject())
        enter();
}

AgentPresence::~AgentPresence() = default;

QQuickItem* AgentPresence::view() const
{
    auto* root = m_container->rootObject();
    return root ? ClayScene::findView3D(root) : nullptr;
}

QObject* AgentPresence::scene() const
{
    if (m_xr && m_xr->inHeadset())
        return m_xr->stage()->property("content").value<QObject*>();
    auto* shown = view();
    return shown ? shown->property("scene").value<QObject*>() : nullptr;
}

QQmlEngine* AgentPresence::engine()
{
    if (!m_engine) {
        m_engine = std::make_unique<QQmlEngine>();
        m_engine->addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    }
    return m_engine.get();
}

void AgentPresence::enter()
{
    if (m_of != m_container->source()) {
        m_of = m_container->source();
        m_place.reset();
        m_put.reset();
        m_glide.stop();
        m_start.reset();
    }
    if (m_xr && m_xr->inHeadset()) {
        m_figure.enterStage(m_xr->engine(), m_xr->stage());
        beAPerson();
    } else if (auto* shown = view()) {
        m_figure.enterView(engine(), shown);
        auto* camera = ClayScene::cameraOf(shown);
        if (camera && !m_start) {
            // As XrStage starts a person
            QVector3D ahead = camera->property("forward").value<QVector3D>();
            if (std::hypot(ahead.x(), ahead.z()) < 0.1f)
                ahead = camera->property("up").value<QVector3D>();
            m_start = Camera{camera->property("scenePosition").value<QVector3D>(),
                             float(qRadiansToDegrees(std::atan2(-ahead.x(), -ahead.z())))};
        }
    } else {
        m_figure.leaveScene();
        m_place.reset();
        m_glide.stop();
        m_start.reset();
    }
    // It was not to be seen for a while, and where it was put it stays
    if (m_put && !m_place)
        take(m_put->place);
    if (m_finds && !m_place)
        begin();
    // Also that there is none any more
    emit placed();
}

void AgentPresence::leave()
{
    // What it would stand on is about to go. Who holds on takes it again.
    m_ray.reset();
    putDown();
    // The stage stays, and the character on it
    if (!m_xr || !m_xr->inHeadset())
        m_figure.leaveScene();
    if (m_card)
        m_card->standOver({});
}

void AgentPresence::findPlaces(const AgentPlace::Wishes& wishes)
{
    m_finds = true;
    m_wishes = wishes;
    m_person = m_person || wishes.size > 0;
    begin();
}

void AgentPresence::begin()
{
    putDown();
    m_looks = 0;
    m_lastEye.reset();
    m_again.start();
}

void AgentPresence::beSeen()
{
    auto* shown = view();
    const auto who = m_figure.lookNow();
    if ((m_xr && m_xr->inHeadset()) || !m_place || m_again.isActive() || !shown || !who || m_holder != Nobody)
        return;
    if (m_put) {
        // It was put there from a headset
        if (!m_put->eye)
            m_put->eye = who->eyes;
        if ((who->eyes - *m_put->eye).length() <= m_place->size * kCameraStays)
            return;
    }
    const auto scene = askable(shown);
    // Not drawn, there is nothing to go by
    if (!scene.toPicture || m_place->isInView(scene))
        return;
    // A person goes and stands beside them, as beside anybody else. Who looks on
    // from high above has it below, where it is.
    const auto place = !m_person ? AgentPlace::inThePicture(who->eyes, scene)
        : who->eyes.y() - m_place->at.y() < m_place->size * 3 ? m_place->besideThem(*who, scene, m_wishes, false)
                                                                 : std::nullopt;
    if (place)
        go(*place, *who);
}

void AgentPresence::beAPerson()
{
    if (m_person)
        return;
    m_person = true;
    if (m_finds)
        begin();
}

void AgentPresence::take(const AgentPlace& place)
{
    m_glide.stop();
    m_stay.forget();
    m_aims = 0;
    m_follows.start(kLookMs);
    if (m_place == place)
        return;
    m_place = place;
    ++m_arrival;
    emit placed();
}

// Whoever asks may have gone to another place (#771). Not while it shows something:
// its arm would point past that.
void AgentPresence::follow()
{
    if (!m_place) {
        m_follows.stop();
        return;
    }
    if (m_holder != Nobody) {
        goAlong();
        return;
    }
    const Asker asker = m_asker ? m_asker() : Asker();
    if (!asker.look)
        return;
    if (m_glide.isOn()) {
        // They go on: then it belongs somewhere else, or they would walk up to where
        // it is going. Not when they turn: near a wall there can be one place on the
        // left and one on the right, and it would run to and fro for as long as they
        // move their head.
        if (asker.inHeadset && (m_glide.who().eyes - asker.look->eyes).length() > m_place->size * 0.8f)
            if (const auto place = placeBeside(*asker.look))
                m_glide.go(*place, *asker.look);
        const AgentLook was = m_glide.who();
        m_place = m_glide.step(*m_place, asker.look->eyes, qMin(0.2f, float(m_lastStep.restart()) / 1000));
        if (!m_glide.isOn()) {
            // Who looks around where they arrive may have it behind them now. Then it
            // goes once more. After that it stands, whatever they do before they go to
            // another place.
            const float turned = std::abs(std::remainder(was.yaw() - asker.look->yaw(), float(2 * M_PI)));
            const auto place = asker.inHeadset && m_aims < kMostAims && turned > kTurned
                    && !m_place->isBefore(*asker.look, {}, m_wishes) ? placeBeside(*asker.look) : std::nullopt;
            if (place) {
                ++m_aims;
                go(*place, *asker.look);
            } else {
                m_aims = 0;
                m_stay.settle(asker.look->eyes);
                m_follows.setInterval(kLookMs);
            }
        }
        emit moved();
        return;
    }
    if (!asker.inHeadset || m_again.isActive())
        return;
    if (std::exchange(m_who, asker.who) != asker.who)
        m_stay.forget();
    if (!m_since.isValid())
        m_since.start();
    const QVector3D eyes = asker.look->eyes;
    // Whoever it is now, they have found it there
    if (m_put && !m_stay.isSettled())
        m_stay.settle(eyes);
    if (!m_stay.comes(eyes, m_since.elapsed(), AgentPlace::anotherPlace(m_wishes), m_place->isLeftBy(*asker.look, m_wishes),
                      [&] { return m_place->isBefore(*asker.look, here(), m_wishes); })
        || asker.shows)
        return;
    if (const auto place = placeBeside(*asker.look))
        go(*place, *asker.look);
}

std::optional<AgentPlace> AgentPresence::placeBeside(const AgentLook& who)
{
    // Not again and again for the same answer. Who looks at a wall and turns round
    // has a room before them.
    if (m_noPlace && (m_noPlace->eyes - who.eyes).length() < m_place->size * 0.4f
        && std::abs(std::remainder(m_noPlace->yaw() - who.yaw(), float(2 * M_PI))) < 0.3f)
        return std::nullopt;
    const auto place = m_place->besideThem(who, here(), m_wishes);
    m_noPlace = place ? std::nullopt : std::optional(who);
    return place;
}

void AgentPresence::go(const AgentPlace& place, const AgentLook& who)
{
    m_put.reset();
    m_glide.go(place, who);
    m_lastStep.start();
    m_follows.start(kStepMs);
}

void AgentPresence::carry(Holder holder, const AgentRay& ray)
{
    // Not while it is looked for anew, and not in a scene that was not drawn yet
    if (holder == Nobody || !m_place || m_again.isActive() || (m_holder != Nobody && m_holder != holder)
        || !here().meets)
        return;
    if (m_holder == Nobody) {
        m_holder = holder;
        m_glide.stop();
        m_aims = 0;
        m_carry.begin(*m_place, ray);
        m_follows.start(kStepMs);
    }
    m_ray = ray;
}

void AgentPresence::goAlong()
{
    const auto ray = std::exchange(m_ray, std::nullopt);
    if (!ray)
        return;
    QElapsedTimer took;
    took.start();
    // Where there is no room it stays at the last place that had some
    const auto place = m_place->pointedAt(m_carry.aim(*ray), m_carry.reach(), here(), m_holder == Mouse);
    m_follows.setInterval(qBound(kStepMs, int(took.elapsed()) * kPartOfTime, kLongestStepMs));
    if (!place)
        return;
    m_place = place;
    emit moved();
}

void AgentPresence::putDown(Holder holder)
{
    if (holder == Nobody || m_holder != holder)
        return;
    goAlong();
    m_holder = Nobody;
    m_follows.start(kLookMs);
    const auto look = m_figure.lookNow();
    m_put = Put{*m_place, look && !m_figure.inHeadset() ? std::optional(look->eyes) : std::nullopt};
    // They are at home here now, however far it is from them
    m_stay.forget();
    emit moved();
}

std::optional<AgentRay> AgentPresence::rayAt(const QPointF& at) const
{
    auto* shown = m_xr && m_xr->inHeadset() ? nullptr : view();
    if (!shown)
        return std::nullopt;
    const QPointF pixel = shown->mapFromScene(at);
    const auto scene = askable(shown);
    if (!scene.fromPicture || !shown->contains(pixel))
        return std::nullopt;
    const QVector3D from = scene.fromPicture(pixel, 0);
    return AgentRay{from, (scene.fromPicture(pixel, 1000) - from).normalized()};
}

bool AgentPresence::isUnder(const QPointF& at) const
{
    const auto ray = rayAt(at);
    const qreal far = ray ? m_figure.meets(ray->from, ray->way) : -1;
    // Not for a camera that is in it, whose every click would be on it
    if (far <= 0)
        return false;
    const auto scene = here();
    if (scene.meets && scene.meets(ray->from, ray->way, float(far)))
        return false;
    const auto* window = view()->window();
    if (!window || !isSeenAt(view(), window->contentItem(), at))
        return false;
    const QPointF pixel = view()->mapFromScene(at);
    const auto seen = scene.seen ? scene.seen(pixel) : std::nullopt;
    return !seen || (*seen - ray->from).length() > far;
}

void AgentPresence::look()
{
    // Somebody came with a headset, and it is a person now. Where it was put it
    // stays, when that has room for one (#810).
    const auto stays = [this](const AgentPlace::Scene& scene) {
        if (!m_put || !m_person)
            return false;
        AgentPlace grown = m_put->place;
        grown.size = m_wishes.size > 0 ? float(m_wishes.size) : AgentPlace::kPerson;
        if (!grown.hasRoom(scene))
            return false;
        m_put->place = grown;
        take(grown);
        return true;
    };
    if (m_xr && m_xr->inHeadset()) {
        AgentPlace::Scene scene;
        auto* stage = m_xr->stage();
        // Until the person is put at the start, once the headset is found
        if (stage->property("arriving").toBool()) {
            m_again.start();
            return;
        }
        scene = onStage();
        if (stays(scene))
            return;
        m_put.reset();
        take(AgentPlace::besideTheStart({stage->property("startPosition").value<QVector3D>(),
                                         stage->property("startYaw").toFloat()}, scene, m_wishes));
        return;
    }
    auto* shown = view();
    if (!shown || !m_start)
        return;
    const auto scene = askable(shown);
    const auto* camera = ClayScene::cameraOf(shown);
    const auto eye = camera ? camera->property("scenePosition").value<QVector3D>() : m_start->eye;
    const bool drawn = bool(scene.meets), rests = m_lastEye == eye;
    m_lastEye = eye;
    if (++m_looks < (drawn ? kMostWaits : kMostLooks) && !(drawn && rests)) {
        m_again.start();
        return;
    }
    if (stays(scene))
        return;
    m_put.reset();
    // Under the camera, on the ground there or at 0, as in a headset
    const auto under = scene.meets ? scene.meets(m_start->eye, {0, -1, 0}, 1e5f) : std::nullopt;
    const AgentPlace::Start start{under.value_or(QVector3D(m_start->eye.x(), 0, m_start->eye.z())), m_start->yaw};
    const auto person = AgentPlace::besideTheStart(start, scene, m_wishes);
    if (!m_person && !person.isSeen(scene))
        if (const auto fitting = AgentPlace::inThePicture(eye, scene)) {
            take(*fitting);
            return;
        }
    take(person);
}

AgentPlace::Scene AgentPresence::onStage() const
{
    AgentPlace::Scene scene;
    scene.meets = [stage = m_xr->stage()](const QVector3D& from, const QVector3D& way, float length) {
        return rayOnStage(stage, from, way, length);
    };
    return scene;
}

AgentPlace::Scene AgentPresence::here() const
{
    if (m_meets) {
        AgentPlace::Scene scene;
        scene.meets = m_meets;
        return scene;
    }
    if (m_xr && m_xr->inHeadset())
        return onStage();
    auto* shown = view();
    return shown ? askable(shown) : AgentPlace::Scene();
}

// Without anything to ask while it was not drawn
AgentPlace::Scene AgentPresence::askable(QQuickItem* shown) const
{
    AgentPlace::Scene scene;
    const auto fromPicture = [shown](const QPointF& pixel, float distance) {
        QVector3D out;
        QMetaObject::invokeMethod(shown, "mapTo3DScene", Q_RETURN_ARG(QVector3D, out),
                                  Q_ARG(QVector3D, QVector3D(float(pixel.x()), float(pixel.y()), distance)));
        return out;
    };
    const QSizeF size(shown->width(), shown->height());
    if (!fromPicture({size.width() / 2, size.height() / 2}, 1000).isNull()) {
        scene.meets = [shown](const QVector3D& from, const QVector3D& way, float length) {
            return rayInView(shown, from, way, length);
        };
        scene.fromPicture = fromPicture;
        scene.toPicture = [shown](const QVector3D& place) {
            QVector3D out;
            QMetaObject::invokeMethod(shown, "mapFrom3DScene", Q_RETURN_ARG(QVector3D, out), Q_ARG(QVector3D, place));
            return out;
        };
        // Neither the character itself nor somebody of a session, who walks on
        scene.seen = ClayScene::seenIn(shown, m_container->engine());
        scene.covered = [shown, root = m_container->rootObject()](const QPointF& pixel) {
            return isCovered(root, root, shown, root->mapFromItem(shown, pixel));
        };
        scene.picture = size;
    }
    return scene;
}

QStringList AgentPresence::things() const
{
    return ClayScene::thingNames(scene(), m_container->engine());
}

std::optional<QVector3D> AgentPresence::find(const QString& name, const std::optional<QVector3D>& asked) const
{
    const auto nearest = [&](const QVector3D& to) { return ClayScene::nearestOn(scene(), m_container->engine(), name, to); };
    const Asker asker = m_asker ? m_asker() : Asker();
    const QVector3D from = asker.look ? asker.look->eyes : m_place ? m_place->at + QVector3D(0, m_place->size, 0) : QVector3D();
    // They may have pointed at a part of it. Not to the hair: what the beam meets
    // can be a little apart from what is drawn.
    if (asked)
        if (const auto there = nearest(*asked); there && (*there - *asked).length() < (*asked - from).length() * 0.02f)
            return asked;
    return nearest(from);
}

std::optional<QVector3D> AgentPresence::middleOf(const QString& name, const QVector3D& from) const
{
    return ClayScene::middleOf(scene(), m_container->engine(), name, from);
}
