// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "livescene.h"

#include <clayscenequery.h>

#include <QCoreApplication>
#include <QDebug>
#include <QFileInfo>
#include <QJsonValue>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTimer>
#include <QVariant>

namespace {
// The window the 2D parts of a sandbox lay themselves out for
constexpr QSizeF kWindow(1280, 800);

// A root that carries its state by functions of its own decides alone, as in
// the dojo; carrying that is part of the reload code of #645.
bool carriesItsOwnState(QQuickItem* root)
{
    return ClayScene::hasFunction(root, QStringLiteral("viewState"))
        && ClayScene::hasFunction(root, QStringLiteral("applyViewState"));
}
} // namespace

// In the order they are made; destroyed the other way round
struct LiveScene::Loaded
{
    QString folder;
    SandboxInfo info;
    std::unique_ptr<QQmlEngine> engine;
    std::unique_ptr<QQmlComponent> component;
    std::unique_ptr<QObject> root;

    QQuickItem* item() const { return qobject_cast<QQuickItem*>(root.get()); }

    // What a scene says about the load itself, without the folder it is in
    QString errors() const
    {
        QStringList lines;
        const auto errors = component->errors();
        for (const auto& error : errors)
            lines << error.toString().remove(QUrl::fromLocalFile(folder).toString() + '/');
        return lines.join('\n');
    }
};

LiveScene::LiveScene(QObject* stage, QObject* parent)
    : QObject(parent)
    , m_stage(stage)
{
}

LiveScene::~LiveScene()
{
    clear();
}

QQuickItem* LiveScene::root() const
{
    return m_shown ? m_shown->item() : nullptr;
}

void LiveScene::clear()
{
    m_next.reset();
    if (m_shown)
        QMetaObject::invokeMethod(m_stage, "letGo");
    m_shown.reset();
}

void LiveScene::load(const QString& versionFolder, const QString& entryFile)
{
    m_next = std::make_unique<Loaded>();
    auto& next = *m_next;
    next.folder = versionFolder;
    next.info.dir = QFileInfo(entryFile).absolutePath();
    next.info.url = QUrl::fromLocalFile(entryFile);
    next.info.restarts = m_loads++;
    next.engine = std::make_unique<QQmlEngine>();
    next.engine->addImportPath(QStringLiteral(":/"));
#ifndef Q_OS_ANDROID
    next.engine->addImportPath(QCoreApplication::applicationDirPath() + "/qml");
#endif
    next.engine->rootContext()->setContextProperty(QStringLiteral("ClayLiveLoader"), &next.info);
    // Compiled beside the running scene, which goes on being drawn
    next.component = std::make_unique<QQmlComponent>(next.engine.get(), next.info.url,
                                                     QQmlComponent::Asynchronous);
    if (next.component->isLoading())
        connect(next.component.get(), &QQmlComponent::statusChanged, this, &LiveScene::onCompiled,
                Qt::QueuedConnection);
    else
        QTimer::singleShot(0, next.component.get(), [this] { onCompiled(); });
}

void LiveScene::onCompiled()
{
    // A queued word from a load that another one replaced
    if (!m_next || m_next->component->isLoading())
        return;
    auto next = std::move(m_next);
    if (!next->component->isReady()) {
        fail(next->errors());
        return;
    }
    next->root.reset(next->component->create());
    if (!next->root) {
        fail(next->errors());
        return;
    }
    take(std::move(next));
}

void LiveScene::take(std::unique_ptr<Loaded> next)
{
    auto* root = next->item();
    auto* view = root ? ClayScene::findView3D(root) : nullptr;
    if (!view) {
        fail(QStringLiteral("%1 has no View3D, so there is nothing to show in a headset")
                 .arg(next->info.url.fileName()));
        return;
    }
    root->setSize(kWindow);

    QJsonValue state;
    if (auto* old = this->root(); old && !carriesItsOwnState(old))
        state = ClayScene::captureDeclaredState(old);

    const bool start = !m_shown;
    QMetaObject::invokeMethod(m_stage, "letGo");
    QMetaObject::invokeMethod(m_stage, "takeOver",
                              Q_ARG(QVariant, QVariant::fromValue<QObject*>(view)),
                              Q_ARG(QVariant, start));
    m_shown = std::move(next);

    QString why;
    if (state.isObject() && !carriesItsOwnState(root)
        && !ClayScene::applyDeclaredState(root, state, &why))
        qWarning().noquote() << "xr-live: the scene's state did not come back:" << why;

    QVariant at;
    QMetaObject::invokeMethod(m_stage, "place", Q_RETURN_ARG(QVariant, at));
    qInfo().noquote() << "xr-live:" << m_shown->info.url.fileName()
                      << (start ? QStringLiteral("shows")
                                : "changed around you, you stand at " + at.toString());
    emit shown(m_shown->folder);
}

void LiveScene::fail(const QString& why)
{
    qWarning().noquote() << "xr-live:" << why;
    emit failed(why);
}
