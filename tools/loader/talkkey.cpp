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

namespace {
// The key itself and not what it writes, which can be another letter by the
// time it is let go
quint32 placeOf(const QKeyEvent& key)
{
#ifdef Q_OS_MACOS
    // Its first one is 0
    if (key.nativeVirtualKey())
        return key.nativeVirtualKey();
#else
    if (key.nativeScanCode())
        return key.nativeScanCode();
#endif
    return quint32(key.key());
}

bool isModifier(int key)
{
    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Meta:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
        return true;
    default:
        return false;
    }
}
} // namespace

TalkKey::TalkKey(QObject* parent, Reach reach)
    : QObject(parent)
    , m_reach(reach)
{
    // Before any window has it: which one has the keyboard does not matter
    qApp->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            return;
        breakOff();
        m_down = false;
        m_held.clear();
    });
}

bool TalkKey::eventFilter(QObject*, QEvent* event)
{
    switch (event->type()) {
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress: {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() != kKey) {
            if (event->type() == QEvent::KeyPress)
                note(*key, true);
            breakOff();
            return false;
        }
        // It is part of something else then, and stays that until it is let go
        if (!m_down && (key->isAutoRepeat() || somethingIsHeld(*key)))
            return false;
        if (event->type() == QEvent::KeyPress && !m_down) {
            m_down = true;
            m_alone = true;
            emit pressed();
        }
        return m_reach == Takes;
    }
    case QEvent::KeyRelease: {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() != kKey && !key->isAutoRepeat())
            note(*key, false);
        if (key->key() != kKey || !m_down)
            return false;
        // Some systems repeat it while it is held
        if (key->isAutoRepeat())
            return m_reach == Takes;
        m_down = false;
        if (std::exchange(m_alone, false))
            emit released();
        return m_reach == Takes;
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

void TalkKey::note(const QKeyEvent& key, bool down)
{
    constexpr Qt::KeyboardModifiers kCommands = Qt::ControlModifier | Qt::MetaModifier;
    if (key.key() == Qt::Key_Control || key.key() == Qt::Key_Meta) {
        // While Command is held macOS does not say which keys are let go, and
        // one of them would be held for ever
        m_held.clear();
    } else if (isModifier(key.key())) {
        return;
    } else if (!down) {
        m_held.remove(placeOf(key));
    } else if (!(key.modifiers() & kCommands)) {
        m_held.insert(placeOf(key));
    }
}

bool TalkKey::somethingIsHeld(const QKeyEvent& key) const
{
    return (key.modifiers() & ~kModifier) != Qt::NoModifier || !m_held.isEmpty()
        || QGuiApplication::mouseButtons() != Qt::NoButton;
}

void TalkKey::breakOff()
{
    if (std::exchange(m_alone, false))
        emit broken();
}
