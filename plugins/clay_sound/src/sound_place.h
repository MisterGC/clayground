// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// SoundPlace — what somebody hears of a sound by where it is and where they
// are (#802): from which side it comes, `pan`, and how loud, `loudness`. It
// takes plain places and plays nothing itself, so it serves every player and
// every kind of scene, and a test needs neither.
//
// Typical QML usage:
//   SoundPlace {
//       id: place
//       position: volcano.scenePosition
//       listenerPosition: camera.scenePosition
//       listenerRotation: camera.sceneRotation
//       reach: 3000
//   }
//   SfxPlayer { placed: true; pan: place.pan; volume: place.loudness }
//
// The side is that of the agent's voice in the Dojo, and so is the loudness
// nearby, which falls with the square root of the distance. Other than a voice
// that has to be understood, a sound ends at its reach.

#ifndef CLAY_SOUND_SOUND_PLACE_H
#define CLAY_SOUND_SOUND_PLACE_H

#include <QObject>
#include <QQmlEngine>
#include <QQuaternion>
#include <QVector3D>

class SoundPlace : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVector3D position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(QVector3D listenerPosition READ listenerPosition WRITE setListenerPosition NOTIFY listenerPositionChanged)
    Q_PROPERTY(QQuaternion listenerRotation READ listenerRotation WRITE setListenerRotation NOTIFY listenerRotationChanged)
    Q_PROPERTY(qreal reach READ reach WRITE setReach NOTIFY reachChanged)
    Q_PROPERTY(qreal distance READ distance NOTIFY heardChanged)
    Q_PROPERTY(qreal pan READ pan NOTIFY heardChanged)
    Q_PROPERTY(qreal loudness READ loudness NOTIFY heardChanged)

public:
    using QObject::QObject;

    // All three in the same space, a scene's usually. Without a turn the
    // listener looks along -z and has +y up, as a camera does.
    QVector3D position() const { return position_; }
    void setPosition(const QVector3D &position);
    QVector3D listenerPosition() const { return listenerPosition_; }
    void setListenerPosition(const QVector3D &position);
    QQuaternion listenerRotation() const { return listenerRotation_; }
    void setListenerRotation(const QQuaternion &rotation);
    // How far off it is heard, in the units of the places. Up to a tenth of
    // that it is as loud as it gets.
    qreal reach() const { return reach_; }
    void setReach(qreal reach);

    qreal distance() const { return distance_; }
    // -1 left .. +1 right, and 0 at the reach .. 1 nearby
    qreal pan() const { return pan_; }
    qreal loudness() const { return loudness_; }

signals:
    void positionChanged();
    void listenerPositionChanged();
    void listenerRotationChanged();
    void reachChanged();
    void heardChanged();

private:
    void work();

    QVector3D position_;
    QVector3D listenerPosition_;
    QQuaternion listenerRotation_;
    qreal reach_ = 1000.0;
    qreal distance_ = 0.0;
    qreal pan_ = 0.0;
    qreal loudness_ = 1.0;
};

#endif // CLAY_SOUND_SOUND_PLACE_H
