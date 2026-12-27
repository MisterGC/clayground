// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "xrmode.h"
#include "hotreloadcontainer.h"
#include "claystorage.h"
#include <claysandboxname.h>
#include <clayscenequery.h>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRegularExpression>

XrMode::XrMode(HotReloadContainer* container, QObject* parent)
    : QObject(parent)
    , m_container(container)
{
    connect(m_container, &HotReloadContainer::rootAboutToShow, this, &XrMode::takeOver);
    // The scene is about to be destroyed, by a reload or by another sandbox
    connect(m_container, &HotReloadContainer::engineAboutToBeDestroyed, this, &XrMode::letGo);
    connect(m_container, &HotReloadContainer::sourceChanged, this, &XrMode::letGo);
    connect(m_container, &HotReloadContainer::loadFailed, this, &XrMode::onLoadFailed);
}

XrMode::~XrMode()
{
    // The stage before its engine
    m_stage.reset();
}

void XrMode::start()
{
    m_engine = std::make_unique<QQmlEngine>();
    m_engine->addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    // The comfort settings live where the sandboxes keep theirs
    ClayScene::applyStorageDir(m_engine.get());

    QQmlComponent component(m_engine.get(), "Clayground.Xr", "XrStage");
    m_stage.reset(component.create());
    if (!m_stage) {
        giveUp(QStringLiteral("this build has no Clayground.Xr (%1)")
                   .arg(component.errorString().trimmed()));
        return;
    }

    QVariant works;
    QMetaObject::invokeMethod(m_stage.get(), "works", Q_RETURN_ARG(QVariant, works));
    if (!works.toBool()) {
        giveUp(QStringLiteral("no VR runtime answers - XR_RUNTIME_JSON names the one to use"));
        return;
    }
    connect(m_stage.get(), SIGNAL(arrived()), this, SLOT(onArrived()));
    connect(m_stage.get(), SIGNAL(sessionEnded()), this, SLOT(onSessionEnded()));
    connect(m_stage.get(), SIGNAL(initializeFailed(QString)),
            this, SLOT(onInitializeFailed(QString)));
    if (auto* info = m_stage->property("runtimeInfo").value<QObject*>())
        m_runtime = info->property("runtimeName").toString();
    qInfo().noquote() << "XR: showing sandboxes through" << m_runtime;
}

bool XrMode::isHeadsetFile(const QString& file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QString text = QString::fromUtf8(f.readAll());
    static const QRegularExpression comments(
        QStringLiteral("/\\*.*?\\*/|//[^\\n]*"), QRegularExpression::DotMatchesEverythingOption);
    text.remove(comments);
    // The first type that opens a brace is the root
    static const QRegularExpression root(QStringLiteral("(?:^|\\s)(?:\\w+\\.)?([A-Z]\\w*)\\s*\\{"));
    const QString type = root.match(text).captured(1);
    return type == QLatin1String("XrScene") || type == QLatin1String("XrStage")
        || type == QLatin1String("XrView");
}

void XrMode::takeOver()
{
    if (!m_stage) {
        tell(false, QStringLiteral("%1 shows here: %2").arg(sandboxName(), m_whyNot));
        return;
    }
    QString why;
    auto* view = ClayScene::findView3D(m_container->rootObject(), QString(), &why);
    if (!view) {
        qWarning().noquote() << "XR:" << sandboxName() << "has no View3D, so it shows in the window only";
        nameNotes({});
        tell(false, QStringLiteral("%1 shows here: it has no View3D").arg(sandboxName()));
        return;
    }
    const bool start = m_startedIn != m_container->source();
    m_startedIn = m_container->source();
    // The same name after a save, so the notes stay, and the open one too
    nameNotes(ClayScene::sandboxName(m_container->source().toLocalFile()));
    if (!QMetaObject::invokeMethod(m_stage.get(), "takeOver",
                                   Q_ARG(QVariant, QVariant::fromValue<QObject*>(view)),
                                   Q_ARG(QVariant, start))) {
        qWarning().noquote() << "XR: the headset did not take" << sandboxName();
        return;
    }
    tell(true, QStringLiteral("%1 shows in the headset (%2)").arg(sandboxName(), m_runtime));
    if (!start)
        qInfo().noquote() << "XR:" << sandboxName() << "changed around you, you stand at" << place();
}

void XrMode::letGo()
{
    if (m_stage)
        QMetaObject::invokeMethod(m_stage.get(), "letGo");
}

void XrMode::onLoadFailed()
{
    // A save that does not load leaves the old scene where it is. A sandbox
    // that is loaded for the first time has none: the headset is empty.
    if (m_container->rootObject())
        return;
    nameNotes({});
    tell(false, m_stage
         ? QStringLiteral("%1 did not load, so the headset is empty").arg(sandboxName())
         : QStringLiteral("%1 did not load").arg(sandboxName()));
}

void XrMode::onArrived()
{
    qInfo().noquote() << "XR:" << sandboxName() << "started, you stand at" << place();
}

void XrMode::onSessionEnded()
{
    const bool shown = m_inHeadset;
    giveUp(QStringLiteral("the headset session ended - start the dojo again to get back into it"));
    // What was in the headset cannot be drawn in the window any more; the
    // sandbox loaded again can.
    if (shown)
        emit reloadNeeded();
}

void XrMode::onInitializeFailed(const QString& error)
{
    if (m_stage)
        giveUp(error);
}

void XrMode::giveUp(const QString& why)
{
    m_whyNot = why;
    qWarning().noquote() << "XR: the sandbox shows in the window:" << why;
    letGo();
    if (m_stage) {
        // Perhaps called from one of its own signals. It must go: without a
        // runtime Qt asks it for news on every frame and logs each failure,
        // 20 MB in five seconds.
        disconnect(m_stage.get(), nullptr, this, nullptr);
        m_stage.release()->deleteLater();
    }
    tell(false, QStringLiteral("%1 shows here: %2").arg(sandboxName(), m_whyNot));
}

void XrMode::tell(bool inHeadset, const QString& line)
{
    m_inHeadset = inHeadset;
    m_line = line;
    emit changed();
}

// The notes a person leaves in the headset belong to the sandbox (#735)
void XrMode::nameNotes(const QString& scene)
{
    if (auto* notes = m_stage ? m_stage->property("notes").value<QObject*>() : nullptr)
        notes->setProperty("scene", scene);
}

QString XrMode::sandboxName() const
{
    const QFileInfo file(m_container->source().toLocalFile());
    return file.fileName().isEmpty() ? QStringLiteral("The sandbox")
                                     : file.dir().dirName() + QLatin1Char('/') + file.fileName();
}

QString XrMode::place() const
{
    QVariant at;
    if (m_stage)
        QMetaObject::invokeMethod(m_stage.get(), "place", Q_RETURN_ARG(QVariant, at));
    return at.toString();
}
