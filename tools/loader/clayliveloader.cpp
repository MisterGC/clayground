// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "clayliveloader.h"
#include "talkkey.h"
#include <clayshaderbaker.h>
#include <clayutf8.h>
#include <utilityfunctions.h>

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLibrary>
#include <QThread>

ClayLiveLoader::ClayLiveLoader(QObject *parent)
    : QObject(parent),
      dwg_(qEnvironmentVariable(ClayDwgConverter::SETTING)),
      dwgWriter_(qEnvironmentVariable(ClayDwgWriter::SETTING)),
      reload_(this),
      altMessage_("N/A")
{
    using Cll = ClayLiveLoader;
    using Cfo = ClayFileSysObserver;

    connect(&fileObserver_, &Cfo::fileChanged, this, &Cll::onFileChanged);
    connect(&fileObserver_, &Cfo::fileAdded, this, &Cll::onFileAdded);
    connect(&fileObserver_, &Cfo::fileRemoved, this, &Cll::onFileRemoved);

    reload_.setSingleShot(true);
    connect(&reload_, &QTimer::timeout, this, &Cll::onTimeToRestart);

    // CadFile finds the converter here, by name: the plugin links nothing of
    // the tools. A .dwg it was asked for is watched wherever it lies, so
    // saving it again reloads the sandbox, which converts it again.
    if (auto* app = QCoreApplication::instance())
        app->setProperty(ClayDwgConverter::APP_PROPERTY,
                         QVariant::fromValue<QObject*>(&dwg_));
    connect(&dwg_, &ClayDwgConverter::fileUsed, this, &Cll::watchDwg);
    // The same way it finds where to keep what it has read (#856). A .dwg that
    // is shown from there is watched as well.
    if (auto* app = QCoreApplication::instance())
        app->setProperty(CadStore::APP_PROPERTY, QVariant::fromValue<QObject*>(&cadStore_));
    connect(&cadStore_, &CadStore::fileUsed, this, &Cll::watchDwg);
    connect(&awaitedDirs_, &QFileSystemWatcher::directoryChanged,
            this, &Cll::onAwaitedDirChanged);
    connect(&dwg_, &ClayDwgConverter::converted, this,
            [](const QString& dwg, const QString& dxf) {
        qInfo().noquote() << "Converted" << dwg << "to" << dxf;
    });
    if (!dwg_.command().isEmpty())
        qInfo().noquote() << "DWG converter:" << dwg_.command();
}

ClayLiveLoader::~ClayLiveLoader()
{
    if (auto* app = QCoreApplication::instance()) {
        app->setProperty(ClayDwgConverter::APP_PROPERTY, QVariant());
        app->setProperty(CadStore::APP_PROPERTY, QVariant());
        app->setProperty("clayCadWriteRefused", QVariant());
    }
}

bool ClayLiveLoader::isQmlPlugin(const QString& path) const
{
    return QLibrary::isLibrary(path);
}

QStringList ClayLiveLoader::sandboxes() const
{
    QStringList sbxs;
    for (auto const& url: allSbxs_)
    {
        sbxs << url.toLocalFile();
    }
    return sbxs;
}

void ClayLiveLoader::setJoins(bool on)
{
    joins_ = on;
    // Somebody else's sandbox: neither this dojo nor the scene itself writes it
    // as a CAD file. CadWriter of Clayground.Cad3d asks for this by name.
    if (auto* app = QCoreApplication::instance())
        app->setProperty("clayCadWriteRefused",
                         on ? QStringLiteral("this scene is somebody else's: who shares it can save it "
                                             "as a CAD file") : QVariant());
}

void ClayLiveLoader::addDynImportDirs(const QStringList &dirs)
{
    for (auto const& dir: dirs)
    {
        addDynImportDir(dir);
    }
}

QString ClayLiveLoader::altMessage() const
{
    return altMessage_;
}

void ClayLiveLoader::setAltMessage(const QString &altMessage)
{
    altMessage_ = altMessage;
    emit altMessageChanged();
}

QString ClayLiveLoader::instanceName() const
{
    return instanceName_;
}

void ClayLiveLoader::setInstanceName(const QString &name)
{
    instanceName_ = name;
}

QString ClayLiveLoader::talkKey() const
{
    return agent_.isValid() ? TalkKey::name() : QString();
}

int ClayLiveLoader::numRestarts() const
{
    return numRestarts_;
}

void ClayLiveLoader::postMessage(const QString &message)
{
    emit messagePosted(message);
}

void ClayLiveLoader::restartSandbox(uint8_t sbxIdx)
{
    setSbxIndex(sbxIdx);
}

void ClayLiveLoader::addSandboxes(const QStringList &sbxFiles)
{
    for (auto const& sbx: sbxFiles)
    {
        QFileInfo sbxTest(sbx);
        if (!sbxTest.exists())
        {
            qInfo().noquote() << "\n\nSandbox file" << sbx << "doesn't exist.\n";
            continue;
        }
        else
        {
            // Not quoted: that doubles the backslashes of a Windows path
            qInfo().noquote() << "\n\nAdd Sandbox: " << sbx;
            auto const dir = sbxTest.absoluteDir().absolutePath();
            reloadIgnoreFor(dir);
            bakeShaders(dir);
            fileObserver_.observeDir(dir);

            // Also watch the sandbox file itself
            fileObserver_.observeFile(sbxTest.absoluteFilePath());

            auto const url = QUrl::fromLocalFile(sbxTest.filePath());
            allSbxs_ << url;
            qInfo() << "\n";
        }
    }
    emit sandboxesChanged();
}

void ClayLiveLoader::reloadIgnoreFor(const QString &sandboxDir)
{
    ignoreFile_ = QDir(sandboxDir).filePath(".dojoignore");
    // Note: even when there is no .dojoignore, load() keeps the built-in
    // default rules armed and remembers the root - so editor/OS noise never
    // reaches the reload path.
    if (ignore_.load(ignoreFile_, sandboxDir)) {
        qInfo().noquote() << "Loaded .dojoignore with"
                          << ignore_.ruleCount() << "rule(s) from" << ignoreFile_
                          << "- plus" << ignore_.defaultRuleCount() << "built-in default rule(s)";
    } else {
        qInfo().noquote() << "No .dojoignore in" << sandboxDir << "-"
                          << ignore_.defaultRuleCount() << "built-in default rule(s) active";
    }
    // Watch the ignore file so edits take effect without a dojo restart.
    if (QFileInfo::exists(ignoreFile_))
        fileObserver_.observeFile(ignoreFile_);
}

void ClayLiveLoader::bakeShaders(const QString &sandboxDir)
{
    auto const r = ClayShaderBaker::bakeStale(sandboxDir);
    if (r.baked > 0)
        qInfo().noquote() << "Baked" << r.baked << "shader(s) in" << sandboxDir;
    for (auto const& err: r.errors) {
        qWarning().noquote() << err;
        postMessage(err);
    }
}

void ClayLiveLoader::addDynImportDir(const QString &path)
{
    fileObserver_.observeDir(path);
}

namespace {
bool isUnder(const QString &dir, const QString &path)
{
    return !dir.isEmpty()
        && !QDir(dir).relativeFilePath(path).startsWith(QLatin1String(".."));
}
} // namespace

void ClayLiveLoader::watchDwg(const QString &dwg)
{
    if (QFileInfo(dwg).isFile()) {
        fileObserver_.observeFile(dwg);
        return;
    }
    // Not there yet - a sandbox written before its drawing is delivered.
    // The nearest existing folder above it is watched; when it changes, the
    // drawing may have arrived, or a folder on the way to it.
    awaitedDwgs_.insert(dwg);
    // By path, not with QDir::cdUp(), which refuses to step into a parent
    // that does not exist either
    QString dir = QFileInfo(dwg).absolutePath();
    while (!QFileInfo(dir).isDir()) {
        const QString up = QFileInfo(dir).path();
        if (up == dir)
            return;
        dir = up;
    }
    if (!awaitedDirs_.directories().contains(dir)) {
        awaitedDirs_.addPath(dir);
        qInfo().noquote() << "Waiting for" << dwg << "in" << dir;
    }
}

void ClayLiveLoader::onAwaitedDirChanged()
{
    bool arrived = false;
    const auto awaited = awaitedDwgs_;
    for (auto const& dwg: awaited) {
        if (QFileInfo(dwg).isFile()) {
            awaitedDwgs_.remove(dwg);
            fileObserver_.observeFile(dwg);
            qInfo().noquote() << "Arrived:" << dwg;
            arrived = true;
        }
    }
    // Watch again from the nearest existing folder of what is still awaited:
    // a folder on the way may have been created
    if (!awaitedDirs_.directories().isEmpty())
        awaitedDirs_.removePaths(awaitedDirs_.directories());
    const auto still = awaitedDwgs_;
    for (auto const& dwg: still)
        watchDwg(dwg);
    if (arrived)
        reload_.start(RAPID_CHANGE_CATCHTIME);
}

bool ClayLiveLoader::isOutsideSandboxes(const QString &path) const
{
    // Every sandbox's folder, the one shown first among them: a new file in
    // any of them is what the sandbox or a tool wrote there, not a delivery
    for (auto const& url: allSbxs_) {
        if (url.isLocalFile()
            && isUnder(QFileInfo(url.toLocalFile()).absolutePath(), path))
            return false;
    }
    return true;
}

void ClayLiveLoader::addWatchDirs(const QStringList &dirs)
{
    for (auto const& dir: dirs) {
        const QFileInfo fi(dir);
        if (!fi.isDir()) {
            qWarning().noquote() << "--watch: no such directory:" << dir;
            continue;
        }
        qInfo().noquote() << "Watching" << fi.absoluteFilePath();
        fileObserver_.observeDir(fi.absoluteFilePath());
    }
}

void ClayLiveLoader::setLabSource(const QString &importDir, const QString &sourceDir)
{
    labSrcImportDir_ = importDir;
    labSrcDir_ = sourceDir;
    // Watched like a sandbox's own directory: an edit to a kernel file is
    // then an ordinary reload, which reads it from here.
    fileObserver_.observeDir(sourceDir);
    qInfo().noquote() << "Clayground.Lab from source:" << sourceDir;
}

void ClayLiveLoader::addDynPluginDir(const QString &path)
{
    // Just observe the directory for changes
    fileObserver_.observeDir(path);
}

void ClayLiveLoader::onTimeToRestart()
{
    qInfo() << "Reloading sandbox...";
    
    // Increment restart counter
    numRestarts_++;
    
    // Simply emit the restarted signal
    emit restarted();
    
    qInfo() << "Sandbox reloaded, total restarts:" << numRestarts_;
}

bool ClayLiveLoader::restartIfDifferentSbx(const QString& path)
{
    auto const dir = QFileInfo(path).absoluteDir().absolutePath();
    for (size_t i = 0; i<allSbxs_.size(); ++i)
    {
       const auto& el = allSbxs_[static_cast<qsizetype>(i)];
       if(!el.isLocalFile()) continue;
       auto const sbxDir = QFileInfo(el.toLocalFile())
               .absoluteDir().absolutePath();
       if (sbxDir == dir)
       {
           if (i == sbxIdx_) break;
           else {
               restartSandbox(i);
               return true;
           }
       }
    }
    return false;
}

void ClayLiveLoader::onFileChanged(const QString &path)
{
    // Editing .dojoignore itself updates the rules without reloading.
    if (!ignoreFile_.isEmpty() && path == ignoreFile_) {
        qInfo() << ".dojoignore changed, re-reading rules";
        ignore_.load(ignoreFile_, QFileInfo(ignoreFile_).absolutePath());
        return;
    }

    switch (ignore_.decide(path)) {
    case DojoIgnore::Decision::IgnoredByDefault:
        qInfo().noquote() << "Ignored (built-in default rule):" << path;
        return;
    case DojoIgnore::Decision::IgnoredByUserRule:
        qInfo().noquote() << "Ignored (per .dojoignore):" << path;
        return;
    case DojoIgnore::Decision::NotIgnored:
        break;
    }
    // A watched directory outside the sandbox's folder gets the same
    // protection from editor and OS noise as the folder itself: a Finder
    // writing .DS_Store into it must not reload the scene. Inside the folder
    // ignore_ has decided already, a negation in .dojoignore included.
    if (!isUnder(ignore_.rootDir(), path) && noise_.matches(path)) {
        qInfo().noquote() << "Ignored (built-in default rule):" << path;
        return;
    }

    qInfo() << "File changed:" << path;

    // A shader source is baked before the reload so the scene picks up the
    // new .qsb; its errors go where QML errors go, or a typo in a shader
    // would look like an effect that just stopped drawing.
    if (ClayShaderBaker::isShaderSource(path)) {
        QString err;
        if (ClayShaderBaker::bake(path, &err))
            qInfo().noquote() << "Baked shader:" << path + ".qsb";
        else {
            qWarning().noquote() << err;
            postMessage(err);
        }
    }

    if (restartIfDifferentSbx(path)) {
        qInfo() << "Switching to different sandbox";
        return;
    }

    if (isQmlPlugin(path)) {
        qInfo() << "Plugin changed, quitting application";
        QGuiApplication::quit();
        return;
    }

    // Check if this is the current sandbox file
    if (sbxIdx_ >= 0 && sbxIdx_ < allSbxs_.size()) {
        auto currentUrl = allSbxs_[sbxIdx_];
        if (currentUrl.isLocalFile() && currentUrl.toLocalFile() == path) {
            qInfo() << "Current sandbox file changed, scheduling reload in" << RAPID_CHANGE_CATCHTIME << "ms";
        }
    }

    reload_.start(RAPID_CHANGE_CATCHTIME);
}

void ClayLiveLoader::onFileAdded(const QString &path)
{
    if (ignore_.matches(path)) return;
    qInfo() << "++ FILE ADDED" << path;
    if (isQmlPlugin(path)) {
        QGuiApplication::quit();
        return;
    }
    // In a watched folder outside the sandbox's own, a new file is what was
    // delivered - a sound, a drawing - and the scene is to show it (#461).
    // Inside a sandbox's folder - the shown one's or another --sbx's - an
    // added file reloads nothing, as before: a screenshot written there must
    // not restart the scene, nor switch to the other sandbox.
    if (isOutsideSandboxes(path))
        onFileChanged(path);
}

void ClayLiveLoader::onFileRemoved(const QString &path)
{
    if (ignore_.matches(path)) return;
    qInfo() << "-- FILE REMOVED" << path;
    if (isQmlPlugin(path)) QGuiApplication::quit();
}

QUrl ClayLiveLoader::sandboxUrl() const
{
    return sbxIdx_ >= 0 ? allSbxs_[sbxIdx_] : QUrl();
}

QString ClayLiveLoader::sandboxDir() const
{
    // Before somebody else's sandbox is there, and not the folder this was
    // started in
    if (joins_ && sbxIdx_ < 0)
        return {};
    QFileInfo info(sandboxUrl().toLocalFile());
    return info.absolutePath();
}

// A joined session has the files of somebody else, ready to draw
void ClayLiveLoader::keepCad()
{
    const QString dir = sbxIdx_ >= 0 ? sandboxDir() : QString();
    if (joins_)
        cadStore_.givenIn(dir);
    else
        cadStore_.keepFor(dir);
}

void ClayLiveLoader::showOnly(const QString& sbxFile)
{
    allSbxs_.clear();
    sbxIdx_ = USE_NONE_SBX_IDX;
    if (!sbxFile.isEmpty()) {
        allSbxs_ << QUrl::fromLocalFile(sbxFile);
        sbxIdx_ = 0;
        ClayUtf8::setEnvironment("CLAYGROUND_SBX_DIR", sandboxDir());
        dwg_.setOutputDir(QDir(sandboxDir()).filePath(".clay/cad"));
    }
    keepCad();
    emit sandboxesChanged();
    emit sandboxUrlChanged();
    emit sandboxDirChanged();
}

void ClayLiveLoader::setSbxIndex(int sbxIdx)
{
    if (sbxIdx >= allSbxs_.size()){
        qCritical() << "Sbx Idx out of bounds " << sbxIdx << " len " << allSbxs_.size();
        return;
    }

    if (sbxIdx_ != sbxIdx){
        sbxIdx_ = sbxIdx;
        auto sbxDir = QFileInfo(sandboxDir());
        if (sbxDir.exists()) addDynImportDir(sandboxDir());
        ClayUtf8::setEnvironment("CLAYGROUND_SBX_DIR", sandboxDir());
        dwg_.setOutputDir(QDir(sandboxDir()).filePath(".clay/cad"));
        keepCad();

        // Explicitly watch the sandbox file
        if (sbxIdx_ >= 0 && sbxIdx_ < allSbxs_.size()) {
            auto url = allSbxs_[sbxIdx_];
            if (url.isLocalFile()) {
                QString path = url.toLocalFile();
                fileObserver_.observeFile(path);
            }
        }
        
        emit sandboxUrlChanged();
        emit sandboxDirChanged();
    }
}