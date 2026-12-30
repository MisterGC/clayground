// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantAnimation>
#include <functional>
#include <memory>

class QQmlEngine;
class QQuickWindow;

// How many pictures a second somebody gets of a scene (#799), counted for a
// second.
//
// A window draws only when something in it changes, so a scene that stands still
// would have none. While it is counted, the window draws one after the other. A
// headset does that always, and there an animation of Qt goes on once with each.
class PictureRate : public QObject
{
    Q_OBJECT

public:
    static constexpr int kCountMs = 1000;

    explicit PictureRate(QObject* parent = nullptr);
    ~PictureRate() override;

    // 0 when nothing was drawn: a minimised window, a headset nobody wears
    using Done = std::function<void(int rate)>;
    // Either of them ends one that goes on, whose Done is not called then
    void ofWindow(QQuickWindow* window, const Done& done);
    // The engine the headset's stage was made in
    void ofHeadset(QQmlEngine* engine, const Done& done);
    void stop();
    bool counts() const { return m_timer.isActive(); }

private:
    void begin(const Done& done);
    void finish();

    QTimer m_timer;
    QVariantAnimation m_draws;              // has a window draw
    QElapsedTimer m_since;
    Done m_done;
    QPointer<QQuickWindow> m_window;
    int m_pictures = 0;
    std::unique_ptr<QObject> m_ticks;       // a FrameAnimation, for a headset
};
