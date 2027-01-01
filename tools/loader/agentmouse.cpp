// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "agentmouse.h"
#include "agentpresence.h"
#include "hotreloadcontainer.h"

#include <QApplication>
#include <QMouseEvent>
#include <QQuickWidget>

AgentMouse::AgentMouse(AgentPresence* presence, HotReloadContainer* container, QObject* parent)
    : QObject(parent)
    , m_presence(presence)
    , m_container(container)
{
    connect(m_container, &HotReloadContainer::rootAboutToShow, this, [this] { watch(true); });
    connect(m_container, &HotReloadContainer::engineAboutToBeDestroyed, this, [this] { watch(false); });
    if (m_container->rootObject())
        watch(true);
}

void AgentMouse::watch(bool on)
{
    if (m_watched)
        m_watched->removeEventFilter(this);
    m_watched = nullptr;
    m_press.reset();
    m_presence->putDown(AgentPresence::Mouse);
    if (!on)
        return;
    const auto widgets = m_container->findChildren<QQuickWidget*>();
    for (auto* widget : widgets) {
        if (!widget->rootObject() || widget->rootObject() != m_container->rootObject())
            continue;
        m_watched = widget;
        widget->installEventFilter(this);
    }
}

bool AgentMouse::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_watched) {
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            return take(static_cast<QMouseEvent*>(event));
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

bool AgentMouse::take(QMouseEvent* event)
{
    const QPointF at = event->position();
    if (!m_press) {
        const bool begins = event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick;
        if (!begins || event->button() != Qt::LeftButton || event->buttons() != Qt::LeftButton
            || (m_busy && m_busy()) || !m_presence->isUnder(at))
            return false;
        m_press = at;
        m_drags = false;
        return true;
    }
    emit this->at(at);
    const auto carryTo = [this](const QPointF& place) {
        if (const auto ray = m_presence->rayAt(place))
            m_presence->carry(AgentPresence::Mouse, *ray);
    };
    if (!m_drags && (at - *m_press).manhattanLength() >= QApplication::startDragDistance()) {
        m_drags = true;
        carryTo(*m_press);
    }
    if (m_drags)
        carryTo(at);
    // Also when nobody said that it was let go
    if (!(event->buttons() & Qt::LeftButton)) {
        m_press.reset();
        m_presence->putDown(AgentPresence::Mouse);
        return event->type() == QEvent::MouseButtonRelease;
    }
    return true;
}
