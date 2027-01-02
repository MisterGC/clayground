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
#include <QSaveFile>
#include <QThreadPool>
#include <QTimer>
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
QString whyForOthers(const QString& path, QString why)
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
Made make(const QString& from, const QString& to, const QByteArray& made, double tolerance, double seconds)
{
    ReadOptions options;
    options.tolerance = tolerance;
    if (seconds > 0)
        options.maxSeconds = seconds;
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
    m_last.clear();
    m_prepared.clear();
    m_notMade.clear();
}

void CadStore::begin()
{
    // Not once more, when one load is broken off by the next
    if (m_last.isEmpty())
        m_last = m_used;
    m_used.clear();
}

void CadStore::ended(bool loaded)
{
    if (!loaded) {
        m_used = m_last;
        // One of them may have been read meanwhile, and nobody was told
        QTimer::singleShot(0, this, &CadStore::changed);
    }
    m_last.clear();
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
        // One that is ready to draw is read as it is
        if (isReadyFile(path))
            return {};
        m_used.insert(keyOf(path, tolerance), {path, tolerance, Reading, {}, {}});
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
    bool isKnown = false;
    for (auto* all : {&m_used, &m_last}) {
        const auto used = all->find(keyOf(path, tolerance));
        // Of a scene that is gone
        if (used == all->end())
            continue;
        used->state = why.isEmpty() ? There : Failed;
        used->why = why;
        isKnown = true;
    }
    if (isKnown)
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
            all << Used{path, 0, Unopened, {}, {}};
            continue;
        }
        if (isReadyFile(path)) {
            all << Used{path, 0, Given, {}, {}};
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
        QString notMade;
        const QString at = keptAt(used.path, used.tolerance);
        if (used.state == There)
            k.file = forOthers(at, readyMadeFrom(at), at, &notMade);
        else if (used.state == Given)
            // What is written in it need not tell one save from the next
            k.file = forOthers(used.path, madeFrom(used.path, 0), at, &notMade);
        k.waits = used.state == Reading
            || ((used.state == There || used.state == Given) && k.file.isEmpty() && notMade.isEmpty());
        k.why = k.waits ? QStringLiteral("it is still being read, and follows")
            : used.state == Unopened ? QStringLiteral("nobody has opened it there yet")
            : used.state == Failed ? whyForOthers(used.path, used.why) : whyForOthers(used.path, notMade);
        k.names = namesOf(used.path);
        k.tail = tail(used.tolerance);
        out << k;
    }
    std::sort(out.begin(), out.end(), [](const Kept& a, const Kept& b) { return std::tie(a.names, a.tail) < std::tie(b.names, b.tail); });
    return out;
}

bool CadStore::isReadyFile(const QString& path)
{
    if (path.endsWith(QLatin1String(kReadySuffix), Qt::CaseInsensitive))
        return true;
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && isReady(file.read(16));
}

QString CadStore::forOthers(const QString& file, const QByteArray& from, const QString& keptAs, QString* why)
{
    // By what the file was made from: another one has another name. The number says
    // how it is made, and is raised when something else is left out.
    if (from.isEmpty()) {
        *why = QStringLiteral("it could not be kept ready to draw");
        return {};
    }
    const QFileInfo kept(keptAs);
    const QString stem = kept.completeBaseName() + QStringLiteral("-for-others-1-");
    const QDir folder(kept.dir().filePath(QStringLiteral("shared")));
    const QString to = folder.filePath(stem + QString::fromLatin1(from.left(16)) + QLatin1String(kReadySuffix));
    if (QFileInfo::exists(to))
        return to;
    if (m_notMade.contains(to)) {
        *why = m_notMade.value(to);
        return {};
    }
    if (m_making.contains(to))
        return {};
    const auto make = [file, to, stem]() -> QString {
        QDir folder(QFileInfo(to).dir());
        folder.mkpath(QStringLiteral("."));
        // The older ones of the same file
        const auto old = folder.entryList({stem + u'*'}, QDir::Files);
        for (const QString& name : old)
            folder.remove(name);
        QFile in(file);
        if (!in.open(QIODevice::ReadOnly))
            return in.errorString();
        QString error;
        // As the scene would: a larger one is not read at all
        if (const qint64 most = ReadOptions().maxBytes; in.size() > most)
            return QStringLiteral("it is too large: %1 MB, and at most %2 MB are read").arg(in.size() >> 20).arg(most >> 20);
        const QByteArray content = readyForOthers(in.readAll(), &error);
        if (content.isNull())
            return error;
        QSaveFile out(to);
        if (!out.open(QIODevice::WriteOnly) || out.write(content) != content.size() || !out.commit())
            return out.errorString();
        return {};
    };
    if (QFileInfo(file).size() <= kAtOnceBytes) {
        if (const QString failed = make(); !failed.isEmpty()) {
            m_notMade.insert(to, failed);
            *why = failed;
            return {};
        }
        return to;
    }
    m_making.insert(to);
    QThreadPool::globalInstance()->start([self = QPointer<CadStore>(this), make, to] {
        const QString failed = make();
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, to, failed] {
            if (!self)
                return;
            self->m_making.remove(to);
            if (!failed.isEmpty())
                self->m_notMade.insert(to, failed);
            emit self->changed();
        }, Qt::QueuedConnection);
    });
    return {};
}

void CadStore::prepare(const QString& path)
{
    const QString to = keptAt(path, 0);
    const QByteArray made = madeFrom(path, 0);
    // Nor one that could not be read, until it is saved again: whoever is told that it
    // failed asks once more
    if (const auto known = m_prepared.constFind(path); known != m_prepared.cend()
        && (known->state == Reading || (known->state == Failed && known->from == made)))
        return;
    Used& entry = m_prepared[path] = {path, 0, There, {}, made};
    if (readyMadeFrom(to) == made)
        return;
    QDir().mkpath(QFileInfo(to).path());
    if (QFileInfo(path).size() <= kAtOnceBytes) {
        const Made now = make(path, to, made, 0, kAtOnceSeconds);
        if (!now.interrupted) {
            entry.why = now.why;
            entry.state = now.why.isEmpty() ? There : Failed;
            return;
        }
    }
    entry.state = Reading;
    QThreadPool::globalInstance()->start([self = QPointer<CadStore>(this), path, to, made] {
        const Made later = make(path, to, made, 0, 0);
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
