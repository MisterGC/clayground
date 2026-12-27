// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <memory>

class HotReloadContainer;
class QQmlEngine;

// --xr (#700): the 3D scene of the sandbox shows in a VR headset and keeps
// hot reload.
//
// One XrStage (Clayground.Xr) lives in an engine of its own for as long as the
// headset is on. A reload never touches it: each new sandbox root hands the
// scene of its View3D over before its window draws, so the person stays where
// they are, and a save that does not load leaves the old scene standing. The
// loader links nothing of Qt's VR module; the type is found by name when it is
// asked for.
class XrMode : public QObject
{
    Q_OBJECT

public:
    explicit XrMode(HotReloadContainer* container, QObject* parent = nullptr);
    ~XrMode() override;

    // Opens the headset. Without a VR runtime, or in a build without
    // Clayground.Xr, it says so and the sandbox shows in the window.
    void start();

    // Whether the sandbox shown now is in the headset, and the line that tells
    // the person at the desk.
    bool inHeadset() const { return m_inHeadset; }
    QString line() const { return m_line; }

    // The XrStage, null while there is no headset. For the tests.
    QObject* stage() const { return m_stage.get(); }

    // What the stage is made in; null before start()
    QQmlEngine* engine() const { return m_engine.get(); }

    // Whether a sandbox file is a headset view itself. There can be only one
    // in a process, so such a file cannot go into this one.
    static bool isHeadsetFile(const QString& file);

signals:
    void changed();
    // The scene was in the headset and the headset is gone: load the sandbox
    // again, into the window.
    void reloadNeeded();

private slots:
    void takeOver();
    void letGo();
    void onLoadFailed();
    void onArrived();
    void onSessionEnded();
    void onInitializeFailed(const QString& error);

private:
    void giveUp(const QString& why);
    void tell(bool inHeadset, const QString& line);
    QString sandboxName() const;
    void nameNotes(const QString& scene);
    QString place() const;

    HotReloadContainer* m_container = nullptr;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QObject> m_stage;
    // What the person was started in; another sandbox starts them anew
    QUrl m_startedIn;
    QString m_runtime;
    QString m_whyNot;
    QString m_line;
    bool m_inHeadset = false;
};
