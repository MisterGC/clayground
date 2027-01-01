// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentfigure.h"

#include <claythings.h>

#include <QDebug>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTimer>
#include <cmath>
#include <limits>

namespace {
// In parts of its height
constexpr float kMouth = 0.86f;
constexpr float kOverHead = 1.36f;      // clear of the sign over it
constexpr float kAround = 0.2f;         // from its middle to a little beside its shoulders
// As far as the text is read, some 6 m; a little more until it goes, so that it
// does not come and go for somebody who stands there
constexpr float kNear = 4.8f;
constexpr float kFar = 5.6f;
// As loud as it gets up to here, and never less than kFaintest: an answer that
// is not understood is none
constexpr float kLoud = 2.6f;
constexpr qreal kFaintest = 0.55;
// The host says a few times a second where it is, and every picture is to have
// it a little farther. In seconds behind.
constexpr float kBehind = 0.12f;
// To turn there, point and lower the arm, at the most
constexpr qint64 kShowsMs = 5000;
} // namespace

AgentFigure::AgentFigure(QObject* parent)
    : QObject(parent)
{
    connect(&m_voice, &AgentVoice::changed, this, &AgentFigure::changed);
}

AgentFigure::~AgentFigure()
{
    // Its engine may go right after this, and whoever listens is on the way out, too
    blockSignals(true);
    m_character.reset();
    m_gone.reset();
}

void AgentFigure::enterView(QQmlEngine* engine, QQuickItem* view)
{
    leaveScene();
    m_engine = engine;
    m_view = view;
    put();
}

void AgentFigure::enterStage(QQmlEngine* engine, QObject* stage)
{
    // A save exchanges what is on the stage, and it is no part of that
    if (m_stage && m_stage == stage)
        return;
    leaveScene();
    m_engine = engine;
    m_stage = stage;
    put();
}

void AgentFigure::leaveScene()
{
    drop();
    m_view = nullptr;
    m_stage = nullptr;
    m_look.reset();
    m_overHead.reset();
    placeWords();
    hearFrom();
}

void AgentFigure::put()
{
    const QVariant scene = m_view ? m_view->property("scene") : QVariant::fromValue<QObject*>(m_stage.data());
    if (m_character || !m_pose.shown || !m_engine || (!m_view && !m_stage) || !scene.value<QObject*>())
        return;
    QQmlComponent component(m_engine, QUrl(QStringLiteral("qrc:/claysession/AgentCharacter.qml")));
    m_character.reset(component.createWithInitialProperties({{"figure", QVariant::fromValue<QObject*>(this)}}));
    if (!m_character) {
        qWarning().noquote() << "agent: no character -" << component.errorString().trimmed();
        return;
    }
    QQmlEngine::setObjectOwnership(m_character.get(), QQmlEngine::CppOwnership);
    // Not through JS, as Session::standIn()
    m_character->setProperty("parent", scene);
    if (std::exchange(m_arrives, false))
        qInfo().noquote() << QStringLiteral("agent: the character stands at %1 %2 %3, %4 high")
                                 .arg(qRound(m_pose.at.x())).arg(qRound(m_pose.at.y())).arg(qRound(m_pose.at.z()))
                                 .arg(double(m_pose.size), 0, 'g', 3);
}

void AgentFigure::drop()
{
    if (!m_character)
        return;
    // Out of the scene now, which may be destroyed next. An empty value: Qt takes
    // no null QObject for a parent that is another class, and it would stay in.
    m_character->setProperty("parent", QVariant());
    m_gone = std::move(m_character);
    QTimer::singleShot(0, this, [this] { m_gone.reset(); });
}

void AgentFigure::show(const AgentPose& pose)
{
    if (m_pose == pose)
        return;
    const bool goes = m_pose.shown && !pose.shown;
    const bool elsewhere = m_pose.shown && pose.shown && m_pose.arrival != pose.arrival;
    const bool begins = pose.shown && (!m_pose.shown || elsewhere);
    m_pose = pose;
    if (elsewhere) {
        // Another scene, or somebody came with a headset. It does not go there.
        m_arrives = true;
        drop();
    }
    if (begins) {
        m_at = pose.at;
        m_size = pose.size;
        m_speed = {};
        m_glides = false;
        emit moved();
    }
    if (goes) {
        m_arrives = true;
        m_here.reset();
        drop();
        m_voice.hush();
        m_overHead.reset();
        placeWords();
        hearFrom();
    }
    put();
    emit changed();
}

void AgentFigure::foresee(std::optional<AgentPose::Doing> doing)
{
    if (m_here == doing)
        return;
    m_here = doing;
    emit changed();
}

int AgentFigure::doing() const
{
    if (m_here)
        return *m_here;
    // The voice here is a moment behind that of the host
    if (m_voice.speaks() && (m_pose.doing == AgentPose::Resting || m_pose.doing == AgentPose::Thinking))
        return AgentPose::Speaking;
    return m_pose.doing;
}

QVariant AgentFigure::sees() const
{
    return m_pose.sees ? QVariant::fromValue(*m_pose.sees) : QVariant::fromValue(nullptr);
}

QVariant AgentFigure::pointsTo() const
{
    const auto place = m_voice.pointsTo();
    return place ? QVariant::fromValue(*place) : QVariant::fromValue(nullptr);
}

bool AgentFigure::shows() const
{
    if (!m_voice.pointsTo())
        return false;
    const qint64 since = m_voice.pointsSinceMs();
    // Its next picture knows of it
    if (since < 200)
        return true;
    if (m_character && m_lastPicture.isValid() && m_lastPicture.elapsed() < 500)
        return m_character->property("shows").toBool();
    // In a window that is not drawn it does nothing, and in a headset it does
    return since < kShowsMs;
}

void AgentFigure::setMovable(bool movable)
{
    if (m_movable == movable)
        return;
    m_movable = movable;
    emit movableChanged();
}

void AgentFigure::setWords(const AgentWords& words)
{
    if (m_words == words)
        return;
    m_words = words;
    placeWords();
    emit changed();
}

void AgentFigure::say(const QByteArray& wav, const std::optional<QVector3D>& pointsTo)
{
    m_voice.say(wav, pointsTo);
}

void AgentFigure::hush()
{
    m_voice.hush();
}

void AgentFigure::look()
{
    m_look = lookNow();
    glide();
    m_mouth = m_voice.mouth();
    hearFrom();
    placeWords();
    emit pictured();
}

qreal AgentFigure::meets(const QVector3D& from, const QVector3D& way) const
{
    if (!m_character)
        return -1;
    // What of the way is between its feet and the top of its head, and then what of
    // that is in the round of it
    const QVector3D at = from - m_at;
    double in = 0, out = std::numeric_limits<double>::infinity();
    if (std::abs(way.y()) > 1e-6f) {
        const double feet = -at.y() / way.y(), head = (m_size - at.y()) / way.y();
        in = qMax(in, qMin(feet, head));
        out = qMin(out, qMax(feet, head));
    } else if (at.y() < 0 || at.y() > m_size) {
        return -1;
    }
    const double wide = m_size * kAround;
    const double a = way.x() * way.x() + way.z() * way.z(), b = at.x() * way.x() + at.z() * way.z(),
                 c = at.x() * at.x() + at.z() * at.z() - wide * wide;
    if (a > 1e-9) {
        const double root = b * b - a * c;
        if (root < 0)
            return -1;
        in = qMax(in, (-b - std::sqrt(root)) / a);
        out = qMin(out, (-b + std::sqrt(root)) / a);
    } else if (c > 0) {
        return -1;
    }
    return in <= out ? in : -1;
}

// Towards where the host has it, without a jerk
void AgentFigure::glide()
{
    const float seconds = m_lastPicture.isValid() ? qMin(0.1f, float(m_lastPicture.nsecsElapsed()) / 1e9f) : 0;
    m_lastPicture.start();
    const QVector3D off = m_at - m_pose.at;
    if (off.isNull() && m_size == m_pose.size && !m_glides)
        return;
    const float w = 2 / kBehind, x = w * seconds, fade = 1 / (1 + x + 0.48f * x * x + 0.235f * x * x * x);
    const QVector3D push = (m_speed + w * off) * seconds;
    m_speed = (m_speed - w * push) * fade;
    m_at = m_pose.at + (off + push) * fade;
    m_size += (m_pose.size - m_size) * (1 - fade);
    m_glides = (m_at - m_pose.at).length() > m_pose.size * 0.002f || m_speed.length() > m_pose.size * 0.02f
        || std::abs(m_size - m_pose.size) > m_pose.size * 0.002f;
    if (!m_glides) {
        m_at = m_pose.at;
        m_size = m_pose.size;
        m_speed = {};
    }
    emit moved();
}

std::optional<AgentLook> AgentFigure::lookNow() const
{
    if (m_stage) {
        // By the room the movement moves, as the others see this person
        auto* head = m_stage->property("head").value<QObject*>();
        auto* walk = m_stage->property("locomotion").value<QObject*>();
        auto* room = walk ? walk->property("origin").value<QObject*>() : nullptr;
        if (!head || !room || !m_stage->property("tracking").toBool())
            return std::nullopt;
        QVariant eyes;
        QMetaObject::invokeMethod(walk, "headScenePosition", Q_RETURN_ARG(QVariant, eyes));
        return AgentLook{eyes.value<QVector3D>(), room->property("sceneRotation").value<QQuaternion>()
                                                      * head->property("rotation").value<QQuaternion>()};
    }
    // Asked every time: a scene may look through another camera now
    auto* camera = m_view ? ClayScene::cameraOf(m_view) : nullptr;
    if (!camera)
        return std::nullopt;
    return AgentLook{camera->property("scenePosition").value<QVector3D>(),
                     camera->property("sceneRotation").value<QQuaternion>()};
}

void AgentFigure::hearFrom()
{
    qreal pan = 0, volume = 1;
    if (m_look && m_pose.shown) {
        const QVector3D way = m_look->gaze.conjugated() * (m_at + QVector3D(0, m_size * kMouth, 0) - m_look->eyes);
        const float far = way.length();
        if (far > m_size * 0.01f)
            pan = qBound(-1.f, way.x() / far, 1.f);
        if (far > m_size * kLoud)
            volume = qMax(kFaintest, std::sqrt(double(m_size) * kLoud / far));
    }
    // Finer than anybody hears it
    if (std::abs(pan - m_pan) < 0.01 && std::abs(volume - m_volume) < 0.01)
        return;
    m_pan = pan;
    m_volume = volume;
    emit heardFrom(pan, volume);
}

void AgentFigure::placeWords()
{
    const QVector3D head = m_at + QVector3D(0, m_size, 0);
    const bool here = m_stage && m_character && m_look && !m_words.isEmpty() && m_words.notice.isEmpty()
        && (m_look->eyes - head).length() < m_size * (m_showsWords ? kFar : kNear);
    m_overHead.reset();
    if (m_view && m_character && m_look) {
        QVector3D over;
        const auto on = [&](const QVector3D& place) {
            QMetaObject::invokeMethod(m_view, "mapFrom3DScene", Q_RETURN_ARG(QVector3D, over),
                                      Q_ARG(QVector3D, place));
            return over.z() > 0 && m_view->contains(over.toPointF());
        };
        // Its head has to be seen, and the text may be higher than the picture
        if (on(head) && (on(m_at + QVector3D(0, m_size * kOverHead, 0)) || over.z() > 0))
            m_overHead = m_view->mapToScene(over.toPointF());
    }
    if (here == m_showsWords)
        return;
    m_showsWords = here;
    emit showsWordsChanged();
    emit changed();
}
