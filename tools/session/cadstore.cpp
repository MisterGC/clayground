// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "cadstore.h"

#include <dxfreader.h>
#include <readyfile.h>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QThreadPool>
#include <algorithm>
#include <tuple>

using namespace Clayground::Cad;

namespace {
constexpr int kMostWhy = 400;
// As CadFile has it: what is larger, or takes longer, is not waited for
constexpr qint64 kAtOnceBytes = 1 << 20;
constexpr double kAtOnceSeconds = 1;

bool isDwg(const QString& path) { return path.endsWith(QLatin1String(".dwg"), Qt::CaseInsensitive); }

QString hashed(const QString& text, int digits)
{
    return QString::fromLatin1(QCryptographicHash::hash(
        text.normalized(QString::NormalizationForm_C).toUtf8(), QCryptographicHash::Sha256).toHex().left(digits));
}

// Why a file could not be read, for somebody else: without where it is on this
// computer, and without what a converter has said, which can name anything
QString forOthers(const QString& path, QString why)
{
    if (why.isEmpty())
        return why;
    if (isDwg(path))
        return QStringLiteral("it could not be converted there");
    const QFileInfo file(path);
    for (const QString& place : {file.absolutePath(), file.canonicalPath(), QDir::homePath()}) {
        // A root alone is a letter of other words
        if (place.size() < 4)
            continue;
        why.replace(place + u'/', QString(), Qt::CaseInsensitive);
        why.replace(QDir::toNativeSeparators(place + u'/'), QString(), Qt::CaseInsensitive);
        why.replace(place, QStringLiteral("..."), Qt::CaseInsensitive);
    }
    return why;
}

struct Made
{
    bool interrupted = false;
    QString why;
};
Made make(const QString& from, const QString& to, double tolerance, double seconds)
{
    ReadOptions options;
    options.tolerance = tolerance;
    if (seconds > 0)
        options.maxSeconds = seconds;
    const QByteArray made = madeFrom(from, tolerance);
    const ReadResult r = readDxfFile(from, options);
    Made out{r.interrupted, r.error};
    if (r.ok)
        writeReadyFile(to, r.drawing, made, &out.why);
    return out;
}
} // namespace

CadStore::~CadStore() = default;

void CadStore::keepFor(const QString& folder)
{
    m_folder = folder.isEmpty() ? QString() : QDir(folder).absolutePath();
    m_given = false;
    m_used.clear();
    m_prepared.clear();
}

void CadStore::givenIn(const QString& folder)
{
    keepFor(folder);
    m_given = true;
}

QString CadStore::tail(double tolerance)
{
    return tolerance > 0 ? u'-' + QString::number(tolerance, 'g', 17) : QString();
}

QString CadStore::keyOf(const QString& path, double tolerance)
{
    return path + u'|' + tail(tolerance);
}

// Beside what a converter makes of a DWG, and named as that is
QString CadStore::keptAt(const QString& path, double tolerance) const
{
    return QDir(m_folder).filePath(QStringLiteral(".clay/cad/%1-%2%3%4")
        .arg(QFileInfo(path).completeBaseName(), hashed(path, 8), tail(tolerance), QLatin1String(kReadySuffix)));
}

// By where it is from the sandbox, which is the same at the others. One outside of
// it may be named by its whole path in the scene, and that stays the same, too.
// Hashed: neither is for the others to read.
QStringList CadStore::namesOf(const QString& path) const
{
    const QString near = QDir(m_folder).relativeFilePath(path);
    QStringList out{QLatin1String(FOLDER) + u'/' + hashed(near, 24)};
    if (near.startsWith(QLatin1String("..")) || QDir::isAbsolutePath(near))
        out << QLatin1String(FOLDER) + u'/' + hashed(path, 24);
    return out;
}

QVariantMap CadStore::ready(const QString& given, double tolerance)
{
    if (m_folder.isEmpty())
        return {};
    const QString path = QDir::cleanPath(QFileInfo(given).absoluteFilePath());
    if (!m_given) {
        m_used.insert(keyOf(path, tolerance), {path, tolerance, Reading, {}});
        if (isDwg(path))
            emit fileUsed(path);
        QDir().mkpath(QDir(m_folder).filePath(QStringLiteral(".clay/cad")));
        return {{QStringLiteral("file"), keptAt(path, tolerance)}};
    }
    // What came over the cable (quest-run --sbx) has its CAD files
    if (QFileInfo::exists(path))
        return {};
    const QDir folder(m_folder);
    const QString name = QFileInfo(path).fileName();
    for (const QString& base : namesOf(path)) {
        const QFileInfo exact(folder.filePath(base + tail(tolerance) + QLatin1String(kReadySuffix)));
        QFileInfoList all{exact};
        // Read for another tolerance, it is still the same thing
        all += exact.dir().entryInfoList({QFileInfo(base).fileName() + u'*' + QLatin1String(kReadySuffix)},
                                         QDir::Files, QDir::Name);
        for (const QFileInfo& file : std::as_const(all))
            if (file.isFile())
                return {{QStringLiteral("file"), file.filePath()}, {QStringLiteral("given"), true}};
        QFile why(folder.filePath(base + QStringLiteral(".why")));
        if (why.open(QIODevice::ReadOnly))
            return {{QStringLiteral("error"), readWhy(why.read(4 * kMostWhy))}};
    }
    return {{QStringLiteral("error"),
             QStringLiteral("%1 is not in this session. Whoever shares the scene has not opened it").arg(name)}};
}

void CadStore::settled(const QString& given, double tolerance, const QString& why)
{
    const QString path = QDir::cleanPath(QFileInfo(given).absoluteFilePath());
    const auto used = m_used.find(keyOf(path, tolerance));
    // Of a scene that is gone
    if (used == m_used.end())
        return;
    used->state = why.isEmpty() ? There : Failed;
    used->why = why;
    emit changed();
}

QList<CadStore::Kept> CadStore::kept(const QStringList& alsoThese)
{
    if (m_folder.isEmpty() || m_given)
        return {};
    QList<Used> all(m_used.cbegin(), m_used.cend());
    for (const QString& file : alsoThese) {
        const QString path = QDir::cleanPath(QFileInfo(file).absoluteFilePath());
        if (std::any_of(all.cbegin(), all.cend(), [&](const Used& u) { return u.path == path; }))
            continue;
        if (isDwg(path)) {
            all << Used{path, 0, Unopened, {}};
            continue;
        }
        prepare(path);
        all << m_prepared.value(path);
    }
    QList<Kept> out;
    for (const Used& used : std::as_const(all)) {
        Kept k;
        k.source = used.path;
        k.label = QFileInfo(used.path).fileName();
        k.file = keptAt(used.path, used.tolerance);
        k.waits = used.state == Reading;
        k.why = k.waits ? QStringLiteral("it is still being read, and follows")
            : used.state == Unopened ? QStringLiteral("nobody has opened it there yet")
            : used.state == Failed ? forOthers(used.path, used.why) : QString();
        k.names = namesOf(used.path);
        k.tail = tail(used.tolerance);
        out << k;
    }
    std::sort(out.begin(), out.end(), [](const Kept& a, const Kept& b) { return std::tie(a.names, a.tail) < std::tie(b.names, b.tail); });
    return out;
}

void CadStore::prepare(const QString& path)
{
    const QString to = keptAt(path, 0);
    const QByteArray made = madeFrom(path, 0);
    if (const auto known = m_prepared.constFind(path); known != m_prepared.cend() && known->state == Reading)
        return;
    Used& entry = m_prepared[path] = {path, 0, There, {}};
    if (readyMadeFrom(to) == made)
        return;
    QDir().mkpath(QFileInfo(to).path());
    if (QFileInfo(path).size() <= kAtOnceBytes) {
        const Made now = make(path, to, 0, kAtOnceSeconds);
        if (!now.interrupted) {
            entry.why = now.why;
            entry.state = now.why.isEmpty() ? There : Failed;
            return;
        }
    }
    entry.state = Reading;
    QThreadPool::globalInstance()->start([self = QPointer<CadStore>(this), path, to] {
        const Made later = make(path, to, 0, 0);
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, path, later] {
            if (!self)
                return;
            const auto known = self->m_prepared.find(path);
            if (known == self->m_prepared.end())
                return;
            known->why = later.why;
            known->state = later.why.isEmpty() ? There : Failed;
            emit self->changed();
        }, Qt::QueuedConnection);
    });
}

QByteArray CadStore::whyFile(const QString& label, const QString& why)
{
    return QStringLiteral("%1 is not in this session: %2").arg(label, why).left(kMostWhy).toUtf8();
}

// It comes from somebody else, and a person reads it
QString CadStore::readWhy(const QByteArray& content)
{
    QString out;
    for (const QChar c : QString::fromUtf8(content).left(kMostWhy))
        out += c.isPrint() ? c : QChar(u' ');
    out = out.simplified();
    return out.isEmpty() ? QStringLiteral("a CAD file is not in this session") : out;
}

QStringList CadStore::missing() const
{
    QStringList out;
    if (m_folder.isEmpty() || !m_given)
        return out;
    const QDir folder(QDir(m_folder).filePath(QLatin1String(FOLDER)));
    const auto files = folder.entryInfoList({QStringLiteral("*.why")}, QDir::Files, QDir::Name);
    for (const QFileInfo& info : files) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString why = readWhy(file.read(4 * kMostWhy));
        if (!out.contains(why))
            out << why;
    }
    return out;
}
