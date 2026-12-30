// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include "agentglide.h"
#include "agentplace.h"
#include "agentstay.h"

#include <QElapsedTimer>
#include <QJsonValue>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <functional>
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
    // behind something, it comes to where it is seen
    void beSeen();
    // Whom it comes along with (#771)
    struct Asker
    {
        std::optional<AgentLook> look;
        QString who;                // another one is somebody else
        // It follows somebody who walks about in a headset. A camera at a window
        // flies through a scene, and there it comes when it is asked.
        bool inHeadset = false;
        bool shows = false;         // it points at something and stays for that
    };
    void setAsker(const std::function<Asker()>& asker) { m_asker = asker; }
    bool glides() const { return m_glide.isOn(); }
    // For the tests, where nothing is drawn: what a ray meets, as in AgentPlace::Scene
    using Meets = decltype(AgentPlace::Scene::meets);
    void setMeets(const Meets& meets) { m_meets = meets; }
    // In the sandbox that is shown; nothing while it is looked for, and in one
    // without a 3D view
    std::optional<AgentPlace> place() const { return m_place; }
    // Another number whenever it is somewhere at once and does not go there
    int arrival() const { return m_arrival; }

    // What has a name in the scene, and where one of them is
    QStringList things() const;
    // `asked` is the spot they pointed at with their question: it is shown when it
    // is on such a thing (#771). Else the nearest place on one.
    std::optional<QVector3D> find(const QString& name, const std::optional<QVector3D>& asked = {}) const;
    // The middle of the one that is nearest to `from`, to look at it (#798)
    std::optional<QVector3D> middleOf(const QString& name, const QVector3D& from) const;

signals:
    void placed();
    // On its way
    void moved();

private:
    void enter();
    void leave();
    void begin();
    void look();
    void follow();
    std::optional<AgentPlace> placeBeside(const AgentLook& who);
    AgentPlace::Scene askable(QQuickItem* shown) const;
    AgentPlace::Scene onStage() const;
    AgentPlace::Scene here() const;
    void take(const AgentPlace& place);
    void go(const AgentPlace& place, const AgentLook& who);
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
    int m_arrival = 0;
    std::function<Asker()> m_asker;
    Meets m_meets;
    AgentGlide m_glide;
    QTimer m_follows;
    QElapsedTimer m_lastStep;
    AgentStay m_stay;
    QString m_who;
    QElapsedTimer m_since;      // for m_stay
    // Where they were and how they looked when there was no place for it beside them
    std::optional<AgentLook> m_noPlace;
    int m_aims = 0;             // once more, for who had turned when it arrived
    // The camera of its first load, before anybody moved it
    struct Camera { QVector3D eye; float yaw = 0; };
    std::optional<Camera> m_start;
    QTimer m_again;
    int m_looks = 0;
    // Of the look before: a camera that is on its way is waited for
    std::optional<QVector3D> m_lastEye;
};
