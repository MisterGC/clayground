// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "sound_place.h"

#include <algorithm>
#include <cmath>

namespace {
// Of the reach: as loud as it gets up to here
constexpr double FULL = 0.1;
// Of the reach: nearer than this the side means less and less. Whoever stands
// in a sound has it on both ears, and a small step does not throw it across.
constexpr double AROUND = 0.03;
} // namespace

void SoundPlace::setPosition(const QVector3D &position)
{
    if (position_ == position) return;
    position_ = position;
    emit positionChanged();
    work();
}

void SoundPlace::setListenerPosition(const QVector3D &position)
{
    if (listenerPosition_ == position) return;
    listenerPosition_ = position;
    emit listenerPositionChanged();
    work();
}

void SoundPlace::setListenerRotation(const QQuaternion &rotation)
{
    if (listenerRotation_ == rotation) return;
    listenerRotation_ = rotation;
    emit listenerRotationChanged();
    work();
}

void SoundPlace::setReach(qreal reach)
{
    reach = std::max(0.0, reach);
    if (reach_ == reach) return;
    reach_ = reach;
    emit reachChanged();
    work();
}

void SoundPlace::work()
{
    const QVector3D way = listenerRotation_.normalized().conjugated().rotatedVector(position_ - listenerPosition_);
    const double distance = way.length(), full = reach_ * FULL;
    const double pan = distance > 0.0 ? std::clamp(way.x() / std::max(distance, reach_ * AROUND), -1.0, 1.0) : 0.0;
    double loudness = 1.0;
    if (distance >= reach_) {
        loudness = distance > 0.0 ? 0.0 : 1.0;
    } else if (distance > full) {
        const double gone = (distance - full) / (reach_ - full);
        loudness = std::sqrt(full / distance) * (1.0 - gone * gone);
    }
    if (distance_ == distance && pan_ == pan && loudness_ == loudness) return;
    distance_ = distance;
    pan_ = pan;
    loudness_ = loudness;
    emit heardChanged();
}
