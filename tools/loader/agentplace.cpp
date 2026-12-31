// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentplace.h"

#include <QList>
#include <QRectF>
#include <QVector2D>
#include <QtMath>
#include <climits>
#include <cmath>
#include <initializer_list>

namespace {
const QVector3D kUp(0, 1, 0);
constexpr float kFar = 1e5f;

float toward(const QVector3D& from, const QVector3D& to)
{
    return float(qRadiansToDegrees(std::atan2(to.x() - from.x(), to.z() - from.z())));
}

// Where this place is in the picture; nothing outside of it and behind the camera
std::optional<QPointF> pixelOf(const AgentPlace::Scene& scene, const QVector3D& place)
{
    if (!scene.toPicture)
        return std::nullopt;
    const QVector3D at = scene.toPicture(place);
    if (at.z() <= 0 || !QRectF(QPointF(), scene.picture).contains(at.toPointF()))
        return std::nullopt;
    return at.toPointF();
}

// What is seen in this pixel, when it is something to stand on: its neighbours
// are at the same height
std::optional<QVector3D> floorAt(const AgentPlace::Scene& scene, const QPointF& pixel)
{
    const auto here = scene.seen ? scene.seen(pixel) : std::nullopt;
    if (!here)
        return std::nullopt;
    const auto beside = scene.seen(pixel + QPointF(6, 0)), above = scene.seen(pixel - QPointF(0, 6));
    if (!beside || !above)
        return std::nullopt;
    const QVector3D up = QVector3D::crossProduct(*beside - *here, *above - *here).normalized();
    return std::abs(up.y()) > 0.95f ? here : std::nullopt;
}

// In parts of its height: as much as a step or a ramp makes, and a table is higher
constexpr float kStep = 0.25f;
// And as far as it reaches to each side
constexpr float kWide = 0.18f;
// How high the eyes of somebody are who stands. One who sits, kneels or bends over
// something is on the ground that fits this best.
constexpr float kEyes = 160;

// How high everything is that is met on the way down, the highest first
QList<float> surfaces(const AgentPlace::Scene& scene, QVector3D from, float down)
{
    QList<float> out;
    const float end = from.y() - down;
    for (int i = 0; i < 12 && from.y() > end; ++i) {
        const auto met = scene.meets(from, -kUp, from.y() - end);
        if (!met || met->y() > from.y())
            break;
        out << met->y();
        from.setY(met->y() - down * 1e-3f);
    }
    return out;
}

// What there is to stand on at this place, for people who stand at `ground`
struct Footing
{
    enum Is { Nothing, Taken, Free } is = Nothing;
    float y = 0;
};
Footing footing(const AgentPlace::Scene& scene, const QVector3D& place, float ground, float size, float eyes)
{
    const float step = size * kStep, top = qMax(eyes, ground + size), side = size * kWide;
    Footing out;
    for (const QVector3D& off : {QVector3D(), QVector3D(side, 0, 0), QVector3D(-side, 0, 0), QVector3D(0, 0, side), QVector3D(0, 0, -side)}) {
        const auto all = surfaces(scene, QVector3D(place.x(), top, place.z()) + off, top - ground + step);
        for (const float y : all) {
            // Over its head is a lamp, and lower than that something stands there
            if (y > ground + step && y < ground + size)
                return {Footing::Taken, y};
            if (off.isNull() && std::abs(y - ground) <= step && out.is == Footing::Nothing)
                out = {Footing::Free, y};
        }
        if (out.is == Footing::Nothing)
            return out;
    }
    return out;
}

// The floor under this place, however high it is. It is looked for along the line
// from the camera: what is seen there tells a height, and the place at that height
// is another pixel, until both are one.
std::optional<float> floorUnder(const AgentPlace::Scene& scene, QVector3D place, float size)
{
    for (int i = 0; i < 6; ++i) {
        const auto pixel = pixelOf(scene, place);
        const auto floor = pixel ? floorAt(scene, *pixel) : std::nullopt;
        if (!floor)
            return std::nullopt;
        if ((*floor - place).length() < size * 0.03f)
            return floor->y();
        place.setY(floor->y());
    }
    return std::nullopt;
}

// Whether this floor goes on around it. A table is one as well, for the camera, and
// beside it there is something farther down.
bool goesOn(const AgentPlace::Scene& scene, const QVector3D& place, float size)
{
    int seen = 0;
    for (const QVector3D& off : {QVector3D(1, 0, 0), QVector3D(-1, 0, 0), QVector3D(0, 0, 1), QVector3D(0, 0, -1)}) {
        const QVector3D beside = place + off * size * 0.7f;
        const auto pixel = pixelOf(scene, beside);
        const auto there = pixel ? scene.seen(*pixel) : std::nullopt;
        if (!there)
            continue;
        const float behind = scene.toPicture(*there).z() - scene.toPicture(beside).z();
        if (behind > size * 0.1f)
            return false;
        // Something before it tells nothing
        seen += behind > -size * 0.1f;
    }
    return seen > 0;
}

// How many of these parts of it, from 0 at its feet to 1, have something in front
int hiddenParts(const AgentPlace::Scene& scene, const AgentPlace& place, std::initializer_list<float> parts)
{
    int hidden = 0;
    for (const float up : parts) {
        const QVector3D part = place.at + kUp * place.size * up;
        const auto pixel = scene.seen ? pixelOf(scene, part) : std::nullopt;
        const auto seen = pixel ? scene.seen(*pixel) : std::nullopt;
        hidden += seen && scene.toPicture(*seen).z() < scene.toPicture(part).z() - place.size * 0.03f;
    }
    return hidden;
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

    // The other side, then nearer: a wall may be there, or a hole. At a window it
    // is looked for as well, since not every wall says that it is one; of places
    // that all have something in front, the one with the least.
    int least = INT_MAX;
    const double sides[][2] = {{1, 1}, {-1, 1}, {1, 0.7}, {-1, 0.7}, {0.8, 0.5}, {-0.8, 0.5}};
    for (const auto& [side, far] : sides) {
        const QVector3D at = spot(wishes.side * side, wishes.ahead * far);
        const QVector3D way = at + kUp * out.size * 0.5f - eyes;
        // As wide as it is, and not with its nose at the wall
        if (scene.meets && scene.meets(eyes, way.normalized(), way.length() + out.size * 0.25f))
            continue;
        const Footing ground = scene.meets ? footing(scene, at, start.ground.y(), out.size, eyes.y()) : Footing();
        if (ground.is == Footing::Taken
            || (ground.is == Footing::Nothing && scene.meets && scene.meets(eyes, -kUp, out.size * 1.5f)))
            continue;
        AgentPlace here = out;
        here.at = at;
        if (ground.is == Footing::Free)
            here.at.setY(ground.y);
        // Also over what is marked: a carpet can lie on the floor, and a whole floor.
        // A table is no floor.
        if (const auto floor = floorUnder(scene, here.at, out.size)) {
            const QVector3D over(here.at.x(), *floor, here.at.z());
            if (std::abs(*floor - here.at.y()) > out.size * kStep && !goesOn(scene, over, out.size))
                continue;
            here.at = over;
        }
        const int hidden = hiddenParts(scene, here, {0.1f, 0.5f, 0.95f});
        if (hidden >= least)
            continue;
        least = hidden;
        out.at = here.at;
        if (!hidden)
            break;
    }
    out.yaw = toward(out.at, start.ground);
    return out;
}

namespace {
// In parts of how far it stands from them
constexpr float kLeft = 1.7f;
// 2.5 m with what is usual
constexpr float kElsewhere = 1.07f;
// Beside the way they look, in degrees: at the edge of what is seen in a headset
constexpr float kBeside = 48;

float distance(const AgentPlace::Wishes& wishes) { return float(std::hypot(wishes.ahead, wishes.side)); }

// How far it is beside the way they look, right is positive
float beside(const AgentLook& who, const QVector3D& at)
{
    const float yaw = who.yaw();
    const QVector3D way = at - who.eyes;
    return std::atan2(way.x() * std::cos(yaw) - way.z() * std::sin(yaw), -way.x() * std::sin(yaw) - way.z() * std::cos(yaw));
}

float across(const AgentLook& who, const QVector3D& at)
{
    return float(std::hypot(at.x() - who.eyes.x(), at.z() - who.eyes.z()));
}
} // namespace

float AgentPlace::anotherPlace(const Wishes& wishes)
{
    return distance(wishes) * kElsewhere;
}

bool AgentPlace::isLeftBy(const AgentLook& who, const Wishes& wishes) const
{
    return across(who, at) > distance(wishes) * kLeft;
}

bool AgentPlace::isBefore(const AgentLook& who, const Scene& scene, const Wishes& wishes) const
{
    const QVector3D way = at + kUp * size * 0.85f - who.eyes;
    return !isLeftBy(who, wishes) && std::abs(qRadiansToDegrees(beside(who, at))) < kBeside
        && !(scene.meets && scene.meets(who.eyes, way.normalized(), way.length() - size * 0.2f));
}

std::optional<AgentPlace> AgentPlace::besideThem(const AgentLook& who, const Scene& scene, const Wishes& wishes,
                                                 bool inHeadset) const
{
    const float yaw = who.yaw(), now = beside(who, at);
    // Straight ahead or behind it is on no side, and on the one of the start then
    const bool straight = std::abs(std::sin(now)) < 0.05f;
    const double side = std::abs(wishes.side) * ((straight ? wishes.side : now) < 0 ? -1 : 1);
    const QVector3D ahead(-std::sin(yaw), 0, -std::cos(yaw)), right(std::cos(yaw), 0, -std::sin(yaw));
    // The ground they stand on, under whatever they bend over
    const auto under = scene.meets ? surfaces(scene, who.eyes, size * 4) : QList<float>();
    float ground = at.y(), least = INFINITY;
    bool known = false;
    for (const float y : under) {
        const float off = inHeadset ? std::abs(who.eyes.y() - y - kEyes) : std::abs(y - at.y());
        // A table alone, over a floor that is not marked, is none
        if (off >= least || (inHeadset && who.eyes.y() - y < kEyes * 0.55f && std::abs(y - at.y()) > size * kStep))
            continue;
        least = off;
        ground = y;
        known = true;
    }
    const double places[][2] = {{1, 1}, {1, 0.7}, {-1, 1}, {-1, 0.7}, {1.8, 1}, {-1.8, 1}, {1.8, 0.6}, {-1.8, 0.6}, {0.8, 0.5}, {-0.8, 0.5}};
    for (const auto& [aside, far] : places) {
        const QVector3D over = who.eyes + ahead * float(wishes.ahead * far) + right * float(side * aside);
        const QVector3D way = over - kUp * size * 0.3f - who.eyes;
        if (scene.meets && scene.meets(who.eyes, way.normalized(), way.length() + size * 0.25f))
            continue;
        const Footing here = scene.meets ? footing(scene, over, ground, size, who.eyes.y()) : Footing();
        // Something stands there; or it is a hole, or the edge of what there is to
        // stand on
        if (here.is == Footing::Taken || (known && here.is == Footing::Nothing))
            continue;
        AgentPlace out = *this;
        out.at = QVector3D(over.x(), here.is == Footing::Free ? here.y : ground, over.z());
        out.yaw = toward(out.at, who.eyes);
        // Not every wall says that it is one, and at a window that can be seen
        if (!inHeadset && hiddenParts(scene, out, {0.1f, 0.5f, 0.95f}))
            continue;
        return out;
    }
    return std::nullopt;
}

bool AgentPlace::isSeen(const Scene& scene) const
{
    if (!scene.toPicture || scene.picture.isEmpty())
        return false;
    const QRectF all(QPointF(), scene.picture);
    const QVector3D feet = scene.toPicture(at), head = scene.toPicture(at + kUp * size);
    if (feet.z() <= 0 || head.z() <= 0 || !all.contains(feet.toPointF()) || !all.contains(head.toPointF()))
        return false;
    return (feet - head).toVector2D().length() > scene.picture.height() * 0.15
        && !hiddenParts(scene, *this, {0.5f, 0.95f});
}

bool AgentPlace::isInView(const Scene& scene) const
{
    return pixelOf(scene, at + kUp * size * 0.95f) && !hiddenParts(scene, *this, {0.5f, 0.95f});
}

bool AgentPlace::hasRoom(const Scene& scene) const
{
    if (!scene.meets)
        return true;
    // Each ray begins where the ones before it found nothing: from within a thing
    // nothing is met
    const float wide = size * kWide, low = size * 0.1f, high = size * 0.98f;
    if (scene.meets(at + kUp * size * 0.02f, kUp, high))
        return false;
    // Outwards and from there to the next one, or a corner would be in between; and
    // down, as a board is between those heights
    constexpr int kSides = 6;
    const auto side = [&](float i) {
        const float angle = i * float(2 * M_PI / kSides);
        return QVector3D(std::cos(angle), 0, std::sin(angle)) * wide;
    };
    const auto isUnder = [&](const QVector3D& out) { return scene.meets(at + out + kUp * high, -kUp, high - low).has_value(); };
    for (int i = 0; i < kSides; ++i) {
        const QVector3D out = side(i), on = side(i + 1) - out;
        for (const float up : {low, size * 0.4f, size * 0.7f, high})
            if (scene.meets(at + kUp * up, out.normalized(), wide) || scene.meets(at + kUp * up + out, on.normalized(), on.length()))
                return false;
        // So close together that no corner gets far in between two of them
        for (const float part : {0.f, 0.25f, 0.5f, 0.75f})
            if (isUnder(side(i + part)))
                return false;
        if (isUnder(out / 2))
            return false;
    }
    return true;
}

namespace {
// Whether something that is seen, marked or not, touches it. What hides it is in
// front of it and need not.
bool touchesWhatIsSeen(const AgentPlace::Scene& scene, const AgentPlace& place, const QVector3D& way)
{
    QVector3D across = QVector3D::crossProduct(way, kUp).normalized();
    if (across.isNull())
        across = {1, 0, 0};
    for (const float up : {0.15f, 0.5f, 0.9f})
        for (const float side : {0.f, -1.f, 1.f}) {
            const QVector3D part = place.at + kUp * place.size * up + across * side * place.size * kWide;
            const auto pixel = pixelOf(scene, part);
            const auto seen = pixel ? scene.seen(*pixel) : std::nullopt;
            if (seen && (*seen - part).length() < place.size * kWide && std::abs(seen->y() - place.at.y()) > place.size * 0.08f)
                return true;
        }
    return false;
}
} // namespace

std::optional<AgentPlace> AgentPlace::pointedAt(const AgentRay& ray, float far, const Scene& scene, bool drawn) const
{
    const QVector3D way = ray.way.normalized();
    if (way.isNull())
        return std::nullopt;
    const bool looks = drawn && scene.seen && scene.toPicture;
    const auto farOff = [&](const QVector3D& place) { return (place - ray.from).length(); };
    auto met = scene.meets ? scene.meets(ray.from, way, far) : std::nullopt;
    if (looks) {
        const auto pixel = pixelOf(scene, ray.from + way * size);
        const auto seen = pixel ? scene.seen(*pixel) : std::nullopt;
        if (seen && farOff(*seen) <= far && (!met || farOff(*seen) < farOff(*met)))
            met = seen;
    }
    // Where it stands on something, nothing is a hole and no ground that is not marked
    const auto isOnGround = [&] {
        return (scene.meets && scene.meets(at + kUp * size * kStep, -kUp, size * kStep * 2))
            || (looks && floorUnder(scene, at, size));
    };
    AgentPlace out = *this;
    const auto fits = [&] {
        out.yaw = toward(out.at, ray.from);
        return out.hasRoom(scene) && !(looks && touchesWhatIsSeen(scene, out, way));
    };
    if (!met) {
        const float along = way.y() < -0.02f ? (at.y() - ray.from.y()) / way.y() : 0;
        if (along <= 0 || along > far || isOnGround())
            return std::nullopt;
        out.at = ray.from + way * along;
        return fits() ? std::optional(out) : std::nullopt;
    }

    // What is under this place, which is in the open
    const auto land = [&](const QVector3D& over) {
        const auto under = scene.meets ? scene.meets(over, -kUp, kFar) : std::nullopt;
        out.at = QVector3D(over.x(), under ? under->y() : at.y(), over.z());
        if (looks) {
            auto floor = floorUnder(scene, out.at, size);
            // Before a wall the picture shows that at first, and the floor farther down
            for (const float down : {0.f, 0.5f, 1.f, 2.f, 4.f})
                if (!floor && !under)
                    floor = floorUnder(scene, over - kUp * size * down, size);
            if (floor && *floor < over.y() + size * 0.05f) {
                out.at.setY(*floor);
                return true;
            }
            // Something that is no floor is there
            const auto pixel = pixelOf(scene, out.at);
            const auto seen = pixel ? scene.seen(*pixel) : std::nullopt;
            if (seen && scene.toPicture(*seen).z() < scene.toPicture(out.at).z() + size * 0.1f)
                return false;
        }
        return under || (over.y() > at.y() - size * 0.05f && !isOnGround());
    };
    // Right there, and nearer, as before a wall: farther when that is seen from the side
    const float level = float(std::hypot(way.x(), way.z())), wide = level > 0.1f ? size * kWide / level : 0;
    for (const float back : {size * 0.02f, wide * 1.25f, wide * 2.5f}) {
        if (back <= 0 || back >= farOff(*met))
            break;
        if (land(*met - way * back) && fits())
            return out;
    }
    return std::nullopt;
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
        // Better what is seen there, which need not be at that height
        if (const auto floor = floorAt(scene, pixel)) {
            out.at = *floor;
            far = (out.at - from).length();
        }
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
        bad += 4 * hiddenParts(scene, out, {0.f, 0.5f, 1.f});
        if (bad >= least)
            continue;
        least = bad;
        best = out;
        if (!bad)
            break;
    }
    return best;
}
