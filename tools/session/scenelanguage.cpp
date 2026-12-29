// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "scenelanguage.h"

#include <QMetaMethod>
#include <QMetaProperty>
#include <QVariant>

namespace {
constexpr const char* kProperty = "agentLanguage";
} // namespace

void SceneLanguage::of(QObject* root)
{
    if (!root)
        return;
    if (m_root)
        disconnect(m_root, nullptr, this, nullptr);
    m_root = root;
    const auto property = root->metaObject()->property(root->metaObject()->indexOfProperty(kProperty));
    if (property.hasNotifySignal())
        connect(root, property.notifySignal(), this, metaObject()->method(metaObject()->indexOfSlot("changed()")));
    emit said(root->property(kProperty).toString().trimmed(), false);
}

void SceneLanguage::changed()
{
    if (m_root)
        emit said(m_root->property(kProperty).toString().trimmed(), true);
}
