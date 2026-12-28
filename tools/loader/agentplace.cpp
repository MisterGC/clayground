// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentplace.h"

#include <QList>
#include <QRectF>
#include <QVector2D>
#include <QtMath>
#include <climits>
#include <cmath>

namespace {
const QVector3D kUp(0, 1, 0);
constexpr float kFar = 1e5f;

float toward(const QVector3D& from, const QVector3D& to)
{
    return float(qRadiansToDegrees(std::atan2(to.x() - from.x(), to.z() - from.z())));
}
} // namespace

AgentPlace AgentPlace::besideTheStart(const Start& start, const Scene& scene, const Wishes& wishes)
{
    AgentPlace out;
    out.size = wishes.size > 0 ? float(wishes.size) : kPerson;
    const float yaw = qDegreesToRadians(start.yaw);
    const QVector3D ahead(-std::sin(yaw), 0, -std::cos(yaw)), right(std::cos(yaw), 0, -std::sin(yaw));
    const QVector3D eyes = start.ground + kUp * out.size * 0.9f;
    const auto spot = [&](double side, double far) { return start.ground + ahead * float(far) + right * float(side); };
    out.at = spot(wishes.side, wishes.ahead);

    // The other side, then nearer: a wall may be there, or a hole
    const double sides[][2] = {{1, 1}, {-1, 1}, {1, 0.7}, {-1, 0.7}, {0.8, 0.5}, {-0.8, 0.5}};
    for (const auto& [side, far] : sides) {
        const QVector3D at = spot(wishes.side * side, wishes.ahead * far);
        const QVector3D way = at + kUp * out.size * 0.5f - eyes;
        // As wide as it is, and not with its nose at the wall
        if (scene.meets && scene.meets(eyes, way.normalized(), way.length() + out.size * 0.25f))
            continue;
        const auto ground = scene.meets ? scene.meets(at + kUp * out.size * 0.5f, -kUp, out.size) : std::nullopt;
        if (!ground && scene.meets && scene.meets(eyes, -kUp, out.size * 1.5f))
            continue;
        out.at = ground.value_or(at);
        break;
    }
    out.yaw = toward(out.at, start.ground);
    return out;
}

bool AgentPlace::isSeen(const Scene& scene) const
{
    if (!scene.toPicture || scene.picture.isEmpty())
        return false;
    const QRectF all(QPointF(), scene.picture);
    const QVector3D feet = scene.toPicture(at), head = scene.toPicture(at + kUp * size);
    if (feet.z() <= 0 || head.z() <= 0 || !all.contains(feet.toPointF()) || !all.contains(head.toPointF()))
        return false;
    return (feet - head).toVector2D().length() > scene.picture.height() * 0.15;
}

std::optional<AgentPlace> AgentPlace::inThePicture(const QVector3D& eye, const Scene& scene)
{
    if (!scene.toPicture || !scene.fromPicture || scene.picture.isEmpty())
        return std::nullopt;
    const auto under = scene.meets ? scene.meets(eye, -kUp, kFar) : std::nullopt;
    const float ground = under ? under->y() : 0;
    // The best there is, by how much is in its way
    std::optional<AgentPlace> best;
    int least = INT_MAX;
    static constexpr double kPixels[][2] = {{0.82, 0.88}, {0.18, 0.88}, {0.82, 0.7}, {0.18, 0.7}, {0.68, 0.88},
                                            {0.32, 0.88}, {0.68, 0.7}, {0.32, 0.7}, {0.82, 0.55}, {0.68, 0.55}};
    for (const auto& [x, y] : kPixels) {
        const QPointF pixel(scene.picture.width() * x, scene.picture.height() * y);
        const QVector3D from = scene.fromPicture(pixel, 0), way = (scene.fromPicture(pixel, 1000) - from).normalized();
        if (way.isNull())
            return std::nullopt;
        // Where this pixel is on the ground. Looking along it, or up, it is
        // somewhere on the way to the middle of the scene.
        float far = way.y() < -0.02f && from.y() > ground ? (ground - from.y()) / way.y() : 0;
        if (far <= 0)
            far = qMax(1.f, eye.length());
        AgentPlace out;
        out.at = from + way * far;
        // A step up tells how large it may be, and then all of it is looked at:
        // from above its head is nearer than its feet, and leans out
        const float step = far * 0.01f;
        const QVector3D feet = scene.toPicture(out.at);
        const float each = (scene.toPicture(out.at + kUp * step) - feet).toVector2D().length() / step;
        const float most = float(scene.picture.height()) * 0.36f;
        out.size = each > 0 ? qMin(most / each, far * 0.8f) : far * 0.3f;
        const QVector3D across = QVector3D::crossProduct(way, kUp).normalized();
        const QRectF all = QRectF(QPointF(), scene.picture).adjusted(8, 8, -8, -8);
        QList<QPointF> outline;
        for (int smaller = 0; smaller < 20; ++smaller, out.size *= 0.85f) {
            outline.clear();
            bool inside = true;
            // To the sign over its head, and from hand to hand
            for (const float up : {0.f, 0.3f, 0.6f, 0.9f, 1.25f})
                for (const float side : {-0.2f, 0.f, 0.2f}) {
                    const QVector3D at = scene.toPicture(out.at + kUp * out.size * up + across * out.size * side);
                    inside = inside && at.z() > 0 && all.contains(at.toPointF());
                    outline << at.toPointF();
                }
            const auto tall = (scene.toPicture(out.at + kUp * out.size) - feet).toVector2D().length();
            if (inside && tall <= most)
                break;
        }
        out.yaw = toward(out.at, eye);
        int bad = 0;
        for (const QPointF& at : std::as_const(outline))
            bad += scene.covered && scene.covered(at);
        if (!out.isSeen(scene))
            bad += 8;
        if (bad >= least)
            continue;
        // Something stands in front of it, or where it would stand
        for (const float up : {0.f, 0.5f, 1.f}) {
            const QVector3D part = out.at + kUp * out.size * up;
            const auto seen = scene.seen ? scene.seen(scene.toPicture(part).toPointF()) : std::nullopt;
            if (seen && (*seen - eye).length() < (part - eye).length() - out.size * 0.2f)
                bad += 4;
        }
        if (bad >= least)
            continue;
        least = bad;
        best = out;
        if (!bad)
            break;
    }
    return best;
}
