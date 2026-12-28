// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "talkkey.h"

#include <QGuiApplication>
#include <QKeyEvent>

QString TalkKey::name()
{
#ifdef Q_OS_MACOS
    return QStringLiteral("Option (\u2325)");
#else
    return QStringLiteral("Alt");
#endif
}

TalkKey::TalkKey(QObject* parent)
    : QObject(parent)
{
    // Before any window has it: which one has the keyboard does not matter
    qApp->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            return;
        breakOff();
        m_down = false;
    });
}

bool TalkKey::eventFilter(QObject*, QEvent* event)
{
    switch (event->type()) {
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress: {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() != kKey) {
            breakOff();
            return false;
        }
        // With Shift or Ctrl held before it, it is part of something else
        if (!m_down && (key->modifiers() & ~kModifier) != Qt::NoModifier)
            return false;
        if (event->type() == QEvent::KeyPress && !m_down) {
            m_down = true;
            m_alone = true;
            emit pressed();
        }
        return true;
    }
    case QEvent::KeyRelease: {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() != kKey || !m_down)
            return false;
        // Some systems repeat it while it is held
        if (key->isAutoRepeat())
            return true;
        m_down = false;
        if (std::exchange(m_alone, false))
            emit released();
        return true;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::Wheel:
        breakOff();
        return false;
    default:
        return false;
    }
}

void TalkKey::breakOff()
{
    if (std::exchange(m_alone, false))
        emit broken();
}
