// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "clayshaderbaker.h"

#include <QCoreApplication>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QProcess>
#include <QRegularExpression>

bool ClayShaderBaker::isShaderSource(const QString& path)
{
    if (!path.endsWith(".frag") && !path.endsWith(".vert"))
        return false;
    // What a CustomMaterial of Qt Quick 3D names is a piece that Qt completes
    // and compiles when it draws. Qsb can only refuse it (#789).
    static const QRegularExpression piece(QStringLiteral("\\bvoid\\s+MAIN\\s*\\("));
    QFile source(path);
    return !source.open(QIODevice::ReadOnly) || !QString::fromUtf8(source.readAll()).contains(piece);
}

QString ClayShaderBaker::qsbTool()
{
    auto const env = qEnvironmentVariable("CLAY_QSB");
    if (!env.isEmpty()) return env;
#ifdef Q_OS_WIN
    auto const exe = QStringLiteral("qsb.exe");
#else
    auto const exe = QStringLiteral("qsb");
#endif
    // Beside the program first: a packaged Dojo brings its qsb along, and there
    // is no Qt installation to look in (#783). Then in Qt, which ships qsb in
    // bin/; some distributions move tools to libexec/.
    for (auto const& dir: {QCoreApplication::applicationDirPath(),
                           QLibraryInfo::path(QLibraryInfo::BinariesPath),
                           QLibraryInfo::path(QLibraryInfo::LibraryExecutablesPath)}) {
        QFileInfo const candidate(dir + "/" + exe);
        if (candidate.isFile() && candidate.isExecutable())
            return candidate.filePath();
    }
    return {};
}

bool ClayShaderBaker::bake(const QString& source, QString* error)
{
    auto const tool = qsbTool();
    if (tool.isEmpty()) {
        if (error) *error = QStringLiteral(
            "cannot bake %1: no qsb found beside this program or in Qt (set CLAY_QSB)").arg(source);
        return false;
    }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(tool, {"--glsl", "100 es,120,150,300 es", "--hlsl", "50", "--msl", "12",
                   "-o", source + ".qsb", source});
    // Apart from the timeout below: waitForFinished() is false for both, and a
    // tool that is missing or no program at all never ran
    if (!p.waitForStarted()) {
        if (error) *error = QStringLiteral("cannot bake %1: cannot start %2: %3")
                .arg(source, tool, p.errorString());
        return false;
    }
    // A shader compiles in well under a second; the ceiling only guards
    // against a hung tool blocking the reload forever.
    if (!p.waitForFinished(20000)) {
        p.kill();
        if (error) *error = QStringLiteral("qsb timed out on %1").arg(source);
        return false;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        if (error) *error = QStringLiteral("qsb failed on %1:\n%2")
                .arg(source, QString::fromLocal8Bit(p.readAll()).trimmed());
        return false;
    }
    return true;
}

ClayShaderBaker::Result ClayShaderBaker::bakeStale(const QString& dir)
{
    Result r;
    QDirIterator it(dir, {"*.frag", "*.vert"}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        auto const src = it.next();
        if (src.contains("/.clay/") || !isShaderSource(src)) continue;
        QFileInfo const out(src + ".qsb");
        if (out.exists() && out.lastModified() >= QFileInfo(src).lastModified())
            continue;
        QString err;
        if (bake(src, &err)) ++r.baked;
        else r.errors << err;
    }
    return r;
}
