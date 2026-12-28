// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentpose.h"

#include <cmath>

namespace {
// Farther than any scene, and far from where a float loses a whole unit
constexpr double kFarthest = 1e7;
constexpr double kSmallest = 1e-3;
constexpr double kLargest = 1e5;

std::optional<double> number(const QVariant& from, double most)
{
    bool ok = false;
    const double value = from.toDouble(&ok);
    if (!ok || !std::isfinite(value) || std::abs(value) > most)
        return std::nullopt;
    return value;
}
} // namespace

QVariantList AgentPoses::list(const QVector3D& place)
{
    return {double(place.x()), double(place.y()), double(place.z())};
}

std::optional<QVector3D> AgentPoses::place(const QVariant& from)
{
    const QVariantList all = from.toList();
    if (all.size() != 3)
        return std::nullopt;
    QVector3D out;
    for (int i = 0; i < 3; ++i) {
        const auto value = number(all[i], kFarthest);
        if (!value)
            return std::nullopt;
        out[i] = float(*value);
    }
    return out;
}

float AgentLook::yaw() const
{
    QVector3D ahead = gaze * QVector3D(0, 0, -1);
    if (std::hypot(ahead.x(), ahead.z()) < 0.1f)
        ahead = gaze * QVector3D(0, ahead.y() < 0 ? 1 : -1, 0);
    return std::atan2(-ahead.x(), -ahead.z());
}

bool AgentPose::operator==(const AgentPose& other) const
{
    return shown == other.shown && arrival == other.arrival && at == other.at && yaw == other.yaw && size == other.size
        && doing == other.doing && sees == other.sees;
}

QVariantMap AgentPose::toMap() const
{
    if (!shown)
        return {{"shown", false}};
    QVariantMap out{{"shown", true}, {"n", arrival}, {"at", AgentPoses::list(at)}, {"yaw", double(yaw)}, {"size", double(size)},
                    {"doing", int(doing)}};
    if (sees)
        out.insert("sees", AgentPoses::list(*sees));
    return out;
}

AgentPose AgentPose::fromMap(const QVariantMap& map)
{
    AgentPose out;
    const auto at = AgentPoses::place(map.value("at"));
    const auto yaw = number(map.value("yaw"), 1e4);
    const auto size = number(map.value("size"), kLargest);
    if (!map.value("shown").toBool() || !at || !yaw || !size || *size < kSmallest)
        return out;
    out.shown = true;
    out.arrival = map.value("n").toInt();
    out.at = *at;
    out.yaw = float(*yaw);
    out.size = float(*size);
    const int doing = map.value("doing").toInt();
    if (doing >= Resting && doing <= Searching)
        out.doing = Doing(doing);
    out.sees = AgentPoses::place(map.value("sees"));
    return out;
}
