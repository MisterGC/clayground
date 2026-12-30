// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentpresence.h"

#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QQueue>
#include <QSharedPointer>
#include <QTimer>
#include <functional>
#include <memory>
#include <optional>

class HotReloadContainer;
class QQmlEngine;
class QQuickItem;
class QQuickItemGrabResult;
class XrMode;

// Pictures of the scene for the agent (#798), one after the other.
//
// What somebody at the window sees is their window once more. From anywhere else
// a second view draws the scene, which is never shown: their own camera is not
// touched and their picture stays as it is.
class AgentPictures : public QObject
{
    Q_OBJECT

public:
    // On the longer side. As much as a model looks at, and little enough for a
    // message.
    static constexpr int kSide = 1024;
    // For one, with the wait for a scene that is loaded again
    static constexpr int kPatienceMs = 8000;

    // What a reply to the service has in it, as the manual has it
    using Done = std::function<void(const QJsonObject& reply)>;

    // `xr` is null without --xr
    AgentPictures(HotReloadContainer* container, XrMode* xr, AgentPresence* presence, QObject* parent = nullptr);
    ~AgentPictures() override;

    // Who asks, when the picture is taken
    void setAsker(const std::function<AgentPresence::Asker()>& asker) { m_asker = asker; }
    // `wish` is the service's message; without a place in it the picture is what
    // they see who ask. `pointed` is the place "this" is about.
    void take(const QJsonObject& wish, const std::optional<QVector3D>& pointed, const Done& done);
    // Whoever wanted them has gone
    void drop();
    // A file was changed, so the scene is another one in a moment, and that is the
    // one to look at
    void expectReload();

    // `mime` and `data`, in base64, no longer than `most` letters; empty when it
    // cannot be written
    static QJsonObject written(const QImage& picture, qsizetype most);

private:
    struct Job
    {
        QJsonObject wish;
        std::optional<QVector3D> pointed;
        Done done;
    };
    // From where a second view looks
    struct Eye
    {
        QVector3D at;
        QVector3D way;
        QVector3D up;
        float angle = 60;           // from top to bottom, in degrees
        // Not near and far, which Windows has as macros
        float nearest = 10;
        float farthest = 10000;
    };
    void next();
    void begin();
    std::optional<Eye> eyeFor(const Job& job, const AgentPresence::Asker& asker, QJsonObject& refusal) const;
    // Null when the scene cannot be drawn a second time now
    QQuickItem* secondView(const Eye& eye);
    void grab(QQuickItem* item, const QSize& size);
    void took(QImage picture);
    // One is being drawn
    bool isTaking() const { return m_grab || m_second; }
    void finish(const QJsonObject& reply);
    // The scene goes, or is another one: what was begun is begun anew
    void breakOff();
    QQuickItem* view() const;
    bool inHeadset() const;

    HotReloadContainer* m_container;
    XrMode* m_xr;
    AgentPresence* m_presence;
    std::function<AgentPresence::Asker()> m_asker;
    QQueue<Job> m_jobs;             // the first one is on its way
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QQuickItem> m_second;
    QSharedPointer<QQuickItemGrabResult> m_grab;
    int m_which = 0;                // the picture that is being drawn
    std::optional<Eye> m_eye;       // of the picture that is taken
    QTimer m_soon;
    QTimer m_patience;
    QTimer m_reload;                // until the scene is loaded again, or is not
    bool m_old = false;             // the last save did not load
};
