// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QJsonValue>
#include <QList>
#include <QQuaternion>
#include <QVector3D>

class QObject;
class QQuickItem;

// Keeps somebody at a window where they are while the sandbox is loaded again
// (#743), as the headset's stage does for whoever wears one. In a session a
// save comes at any moment, from somebody else.
//
// Kept is what was moved since the sandbox came up: its View3D's camera and
// the nodes that carry it. A save that puts the camera somewhere else is the
// newer word and wins, and so does a sandbox that declares its camera's state.
class ViewPlace
{
public:
    // The scene as it came up, before anybody moved in it
    void begin(QQuickItem* root);
    // The scene is about to go
    void end(QQuickItem* root);
    // The scene that came up with the last begin() is ready
    void restore(QQuickItem* root);
    void forget();

private:
    struct Link
    {
        QVector3D position;
        QQuaternion rotation;
        QJsonValue state;       // of a camera rig that knows its own
        bool operator==(const Link& other) const;
    };
    static QList<QObject*> chain(QQuickItem* root);
    static QList<Link> read(QQuickItem* root);

    QList<Link> m_start;
    QList<Link> m_startBefore;
    QList<Link> m_last;
};
