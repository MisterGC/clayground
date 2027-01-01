// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "picturerate.h"

#include <QDebug>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>

PictureRate::PictureRate(QObject* parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(kCountMs);
    connect(&m_timer, &QTimer::timeout, this, &PictureRate::finish);
    // In step with what moves in the scene by itself, so that it is not drawn for
    // each of the two, and as often as that would be drawn
    m_draws.setStartValue(0);
    m_draws.setEndValue(1000);
    m_draws.setDuration(1000);
    m_draws.setLoopCount(-1);
    connect(&m_draws, &QVariantAnimation::valueChanged, this, [this] {
        if (m_window)
            m_window->update();
    });
}

PictureRate::~PictureRate() = default;

void PictureRate::begin(const Done& done)
{
    m_done = done;
    m_pictures = 0;
    m_since.start();
    m_timer.start();
}

void PictureRate::ofWindow(QQuickWindow* window, const Done& done)
{
    stop();
    begin(done);
    if (!window)
        return;
    m_window = window;
    connect(window, &QQuickWindow::afterRendering, this, [this] { ++m_pictures; });
    m_draws.start();
}

void PictureRate::ofHeadset(QQmlEngine* engine, const Done& done)
{
    stop();
    if (engine) {
        QQmlComponent component(engine);
        component.setData("import QtQuick\nFrameAnimation { running: true }", QUrl());
        m_ticks.reset(component.create());
        if (!m_ticks)
            qWarning().noquote() << "agent: the pictures cannot be counted -" << component.errorString().trimmed();
    }
    begin(done);
}

void PictureRate::stop()
{
    m_timer.stop();
    m_draws.stop();
    m_done = nullptr;
    m_ticks.reset();
    if (m_window)
        disconnect(m_window, nullptr, this, nullptr);
    m_window = nullptr;
}

void PictureRate::finish()
{
    const int pictures = m_ticks ? m_ticks->property("currentFrame").toInt() : m_pictures;
    // A scene that is too heavy lets this come late as well
    const int rate = qRound(pictures * 1000. / qMax<qint64>(1, m_since.elapsed()));
    const Done done = std::exchange(m_done, nullptr);
    stop();
    if (done)
        done(rate);
}
