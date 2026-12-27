// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

/*!
    \internal
    While active, tells macOS that the app is at work although none of its
    windows is in front: App Nap otherwise slows an app that renders only for a
    headset. Does nothing on other platforms.
*/
class KeepAwake : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    explicit KeepAwake(QObject *parent = nullptr);
    ~KeepAwake() override;

    bool active() const { return m_active; }
    void setActive(bool active);

signals:
    void activeChanged();

private:
    void begin();
    void end();

    bool m_active = false;
    void *m_activity = nullptr;
};
