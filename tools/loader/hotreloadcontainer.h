// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QWidget>
#include <QQuickWidget>
#include <QQmlEngine>
#include <QPropertyAnimation>
#include <QGraphicsOpacityEffect>
#include <QGraphicsEffect>
#include <QLabel>
#include <QStringList>
#include <QUrl>
#include <QQmlAbstractUrlInterceptor>
#include <memory>

// Hosts the live sandbox and swaps it on every hot reload.
//
// A reload never touches the running scene until the replacement has proven
// itself: the new QML is loaded into a *candidate* engine and widget that is
// off the layout and invisible. Only a candidate that reaches
// QQuickWidget::Ready is promoted; a candidate that fails is dropped and the
// previous scene keeps running and rendering (issue #170). The price is two
// engines alive for the duration of a load.
class HotReloadContainer : public QWidget
{
    Q_OBJECT

public:
    explicit HotReloadContainer(QWidget *parent = nullptr);
    ~HotReloadContainer();

    void setSource(const QUrl& url);
    QUrl source() const { return m_source; }

    QQmlEngine* engine() const;
    QQmlContext* rootContext() const;
    QQuickItem* rootObject() const;

    void hotReload();
    // Between hotReload() and loadingFinished(); another one meanwhile is not
    // taken
    bool isReloading() const { return m_isReloading; }
    // Ends the sandbox: nothing of it runs or shows any more (#743)
    void unload();

    // A directory outside the sandbox's whose files a reload must read again,
    // like the sandbox's own - the lab kernel's sources under --lab-src (#570).
    void addReloadDir(const QString& dir) { m_extraReloadDirs << dir; }

    // Qt 6.10 workaround (see reloadUrlInterceptor in the .cpp): the marker a
    // reload puts on the sandbox's file URLs, removed again from any text an
    // agent or a person reads - a file:line after it would not parse.
    static QString withoutReloadMarker(QString text);

signals:
    void sourceChanged();
    // A candidate engine exists and is about to parse the sandbox. Everything
    // the QML needs at load time (context properties, import paths) has to be
    // installed here — the engine may never become current.
    void engineAboutToLoad(QQmlEngine* engine);
    // The current engine is being torn down; anything attached to it (the
    // overlays) must go first. Never emitted for a discarded candidate.
    void engineAboutToBeDestroyed();
    // A new engine has become the current one.
    void engineCreated();
    // The new scene is the current one and has not been drawn yet: showing its
    // widget draws it at once, and what the headset takes over must not have
    // been drawn in the window (#700). Comes before loadSucceeded.
    void rootAboutToShow();
    void loadingStarted();
    void loadingFinished();
    void loadSucceeded();
    void loadFailed(const QStringList& errorLines);
    // The candidate of a reload is made, or is not: from its engineAboutToLoad()
    // to here nothing of the current scene ran, and what was logged is the
    // candidate's (#799). What Qt's loading thread logged meanwhile may not have
    // arrived yet.
    void candidateRead();

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool event(QEvent* event) override;

private slots:
    void onFadeInFinished();
    void onQuickWidgetStatusChanged(QQuickWidget::Status status);

private:
    void showLoadingScreen();
    void hideLoadingScreen();
    void startFadeIn();
    void makeEngine();
    void createCandidate();
    void promoteCandidate();
    void discardCandidate();
    void scheduleLoadCompletion();
    void finishLoad();
    void setupQuickWidget(QQuickWidget* widget);

private:
    QUrl m_source;
    // Each engine's URL interceptor (Qt 6.10 workaround, may be null). An
    // engine only holds a raw pointer, so these are declared before the
    // engines: members are destroyed in reverse order, the engines first.
    std::unique_ptr<QQmlAbstractUrlInterceptor> m_interceptor;
    std::unique_ptr<QQmlAbstractUrlInterceptor> m_nextInterceptor;
    std::unique_ptr<QQuickWidget> m_currentWidget;
    std::unique_ptr<QQuickWidget> m_nextWidget;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QQmlEngine> m_nextEngine;

    QLabel* m_loadingLabel;
    QGraphicsEffect* m_currentEffect;
    QGraphicsEffect* m_nextEffect;
    QGraphicsOpacityEffect* m_loadingEffect;

    bool m_isReloading;
    bool m_candidateOk = false;
    bool m_completionScheduled = false;
    int m_reloadSerial = 0;
    QStringList m_pendingErrors;
    QStringList m_extraReloadDirs;
};
