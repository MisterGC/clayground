// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <cadstore.h>

#include <QObject>
#include <QString>
#include <QUrl>
#include <memory>

class QQmlComponent;
class QQmlEngine;
class QQuickItem;

// What a sandbox finds under the name ClayLiveLoader, as in the dojo: resources
// are looked up through it, Clayground.resource() included.
class SandboxInfo : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString sandboxDir MEMBER dir CONSTANT)
    Q_PROPERTY(QUrl sandboxUrl MEMBER url CONSTANT)
    Q_PROPERTY(int numRestarts MEMBER restarts CONSTANT)

public:
    using QObject::QObject;
    QString dir;
    QUrl url;
    int restarts = 0;
};

// Loads one version of a sandbox after the other and puts its 3D scene onto the
// stage, an XrStage, which stays (#676). A version that does not load leaves
// the one before standing.
//
// The sandbox never has a window. That is not only because a headset app has
// none: a View3D that was drawn once keeps what has geometry of its own.
class LiveScene : public QObject
{
    Q_OBJECT

public:
    explicit LiveScene(QObject* stage, QObject* parent = nullptr);
    ~LiveScene() override;

    // Replaces a load that is still going on.
    void load(const QString& versionFolder, const QString& entryFile);
    // What the scenes loaded from now on are called: the notes a person leaves
    // in the headset are kept under it (#735).
    void setName(const QString& name) { m_name = name; }
    void clear();

    QQuickItem* root() const;
    // The CAD files that did not come with the sandbox, a line each (#856)
    QStringList missing() const { return m_cad.missing(); }

    // What to add to Qt's "module ... is not installed", for somebody who
    // does not know what is built into this app. Empty for any other error.
    static QString whyMissing(const QString& error);

signals:
    // The scene of this folder is on the stage
    void shown(const QString& versionFolder);
    void failed(const QString& why);

private:
    struct Loaded;
    void onCompiled();
    void take(std::unique_ptr<Loaded> next);
    void fail(const QString& why);

    // Before the scenes, which ask it while they are there
    CadStore m_cad;
    QObject* m_stage = nullptr;
    std::unique_ptr<Loaded> m_shown;
    std::unique_ptr<Loaded> m_next;
    QString m_name;
    int m_loads = 0;
};
