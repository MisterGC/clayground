// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QPointF>
#include <QPointer>
#include <functional>
#include <optional>

class AgentPresence;
class HotReloadContainer;
class QMouseEvent;
class QQuickWidget;

// The character is taken hold of with the mouse, at the window of whoever has the
// agent (#810). A press on it is never the sandbox's, nor is what follows until the
// button is let go: a short one does nothing at all, and a drag moves the character.
// Everything else goes on to the sandbox as ever.
class AgentMouse : public QObject
{
    Q_OBJECT

public:
    AgentMouse(AgentPresence* presence, HotReloadContainer* container, QObject* parent = nullptr);

    // Whether the mouse has another use now
    void setBusy(const std::function<bool()>& busy) { m_busy = busy; }

signals:
    // Where it is while the sandbox does not hear of it
    void at(const QPointF& place);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void watch(bool on);
    bool take(QMouseEvent* event);

    AgentPresence* m_presence;
    HotReloadContainer* m_container;
    std::function<bool()> m_busy;
    QPointer<QQuickWidget> m_watched;
    std::optional<QPointF> m_press;
    bool m_drags = false;
};
