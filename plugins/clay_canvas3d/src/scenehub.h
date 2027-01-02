// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuick3DObject>
#include <QVariantMap>
#include <QVector3D>

// Where a scene's large things and whoever asks about them meet (#856).
//
// Qt's rays know models. A thing that draws thousands of parts with a few meshes
// answers for itself instead: it joins with SceneHub.add(), and the laser
// pointer, the notes, the mouse of a session and the agent ask the hub beside
// Qt. The hub also says through which headset the scene is looked at, so that
// such a thing can leave out what nobody sees: Qt leaves out nothing there.
//
// The models such a thing draws with are below a node that has a property
// drawnByHub, true. Whoever goes through a scene for what is there passes by them.
//
// One for the whole program and not one for each engine: in a session, and in a
// headset the Dojo draws in, scene and pointer live in two of them. What goes
// through it is plain data. A program that links nothing of this plugin finds
// it as the property "claySceneHub" of the application object.
class SceneHubCore : public QObject
{
    Q_OBJECT

public:
    static SceneHubCore *instance();

    void add(QQuick3DObject *thing);
    void remove(QObject *thing);

    // What the nearest of them answers that are in `scene`: below this node, and
    // visible. {} for nothing. `direction` has length 1.
    Q_INVOKABLE QVariantMap castRay(QObject *scene, const QVector3D &from,
                                    const QVector3D &direction, double length) const;
    Q_INVOKABLE QVariantMap findNamed(QObject *scene, const QString &name,
                                      const QVector3D &to) const;
    // Whether the headset alone draws the scene this thing is in
    bool seenByHeadsetAlone(const QQuick3DObject *thing) const;

    QQuick3DObject *headset() const { return headset_; }
    void setHeadset(QQuick3DObject *headset);
    // Whoever draws the scene from somewhere else as well, for instance to take a
    // picture, wants all of it meanwhile. Ends when `who` is gone.
    Q_INVOKABLE void showAll(QObject *who);

signals:
    void headsetChanged();

private:
    explicit SceneHubCore(QObject *parent);
    bool isIn(const QQuick3DObject *thing, const QObject *scene) const;
    template<typename Ask>
    QVariantMap nearest(QObject *scene, const Ask &ask) const;

    QList<QPointer<QQuick3DObject>> things_;
    QPointer<QQuick3DObject> headset_;
    QList<QPointer<QObject>> others_;
};

class SceneHub : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QQuick3DObject *headset READ headset WRITE setHeadset NOTIFY headsetChanged)

public:
    explicit SceneHub(QObject *parent = nullptr);

    Q_INVOKABLE void add(QQuick3DObject *thing);
    Q_INVOKABLE void remove(QQuick3DObject *thing);
    Q_INVOKABLE QVariantMap castRay(QQuick3DObject *scene, const QVector3D &from,
                                    const QVector3D &direction, double length) const;
    Q_INVOKABLE QVariantMap findNamed(QQuick3DObject *scene, const QString &name,
                                      const QVector3D &to) const;
    Q_INVOKABLE bool seenByHeadsetAlone(QQuick3DObject *thing) const;

    QQuick3DObject *headset() const;
    void setHeadset(QQuick3DObject *headset);

signals:
    void headsetChanged();
};
