// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentplace.h"

#include <QJsonValue>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <memory>
#include <optional>

class AgentCard;
class AgentFigure;
class HotReloadContainer;
class QQmlEngine;
class QQuickItem;
class XrMode;

// Puts the character of the agent into whatever scene the loader shows (#763),
// and its text over its head. For whoever has the agent it also says where the
// character stands and what there is in the scene.
class AgentPresence : public QObject
{
    Q_OBJECT

public:
    // `xr` is null without --xr. The figure goes before this.
    AgentPresence(AgentFigure& figure, HotReloadContainer* container, XrMode* xr, AgentCard* card,
                  QObject* parent = nullptr);
    ~AgentPresence() override;

    // From now on a place is looked for in every sandbox
    void findPlaces(const AgentPlace::Wishes& wishes);
    // Somebody is there with a headset, so it is a person from now on
    void beAPerson();
    // Somebody at this window begins to ask: when it is not in the picture, or
    // behind something, it comes to where it is seen. Not while it is a person, who stays where the others see it.
    void beSeen();
    // In the sandbox that is shown; nothing while it is looked for, and in one
    // without a 3D view
    std::optional<AgentPlace> place() const { return m_place; }

    // What has a name in the scene, and where one of them is
    QStringList things() const;
    std::optional<QVector3D> find(const QString& name) const;

signals:
    void placed();

private:
    void enter();
    void leave();
    void begin();
    void look();
    AgentPlace::Scene askable(QQuickItem* shown) const;
    void take(const AgentPlace& place);
    QObject* scene() const;
    QQuickItem* view() const;
    QQmlEngine* engine();

    AgentFigure& m_figure;
    HotReloadContainer* m_container;
    XrMode* m_xr;
    AgentCard* m_card;
    std::unique_ptr<QQmlEngine> m_engine;
    bool m_finds = false;
    bool m_person = false;
    AgentPlace::Wishes m_wishes;
    QUrl m_of;                  // the sandbox the place is in
    std::optional<AgentPlace> m_place;
    // The camera of its first load, before anybody moved it
    struct Camera { QVector3D eye; float yaw = 0; };
    std::optional<Camera> m_start;
    QTimer m_again;
    int m_looks = 0;
    // Of the look before: a camera that is on its way is waited for
    std::optional<QVector3D> m_lastEye;
};
