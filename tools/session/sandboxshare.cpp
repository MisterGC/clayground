// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "sandboxshare.h"
#include "livesource.h"

#include <claysandboxname.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <algorithm>

namespace {
constexpr int kHoldSeconds = 10;    // a question for news is held back
constexpr int kMaxWaiting = 4;      // for each peer
constexpr int kMaxSending = 16;

bool same(const QByteArray& a, const QByteArray& b)
{
    // As long whatever the first difference
    int diff = a.size() ^ b.size();
    for (qsizetype i = 0; i < a.size(); ++i)
        diff |= a[i] ^ (i < b.size() ? b[i] : 0);
    return diff == 0;
}

QByteArray compact(const QJsonObject& object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}
} // namespace

SandboxShare::SandboxShare(QObject* parent)
    : QObject(parent)
{
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &SandboxShare::tick);
    clear();
}

bool SandboxShare::staysHere(const QString& path)
{
    const auto parts = path.split(u'/');
    for (const QString& part : parts)
        if (part.startsWith(u'.'))
            return true;
    // Built code: it runs with more rights than QML, and only on a computer
    // like this one
    static const QRegularExpression library(QStringLiteral("\\.(so(\\.[0-9.]+)?|dylib|dll|a|lib|exe)$"),
                                            QRegularExpression::CaseInsensitiveOption);
    return library.match(path).hasMatch();
}

// What git has in this folder or would take into it. So whatever a person told
// git to leave alone stays here, too.
QStringList SandboxShare::list(const QString& folder, QString* why)
{
    QProcess git;
    auto environment = QProcessEnvironment::systemEnvironment();
    // Set while git runs a hook, and then about another checkout
    for (const char* name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_PREFIX"})
        environment.remove(QString::fromLatin1(name));
    git.setProcessEnvironment(environment);
    git.setWorkingDirectory(folder);
    git.setStandardErrorFile(QProcess::nullDevice());
    git.start(QStringLiteral("git"), {"ls-files", "-z", "--cached", "--others", "--exclude-standard"});
    if (!git.waitForStarted(5000)) {
        *why = QStringLiteral("git does not run here, and it says what in %1 is not for others").arg(folder);
        return {};
    }
    if (!git.waitForFinished(10000) || git.exitStatus() != QProcess::NormalExit || git.exitCode() != 0) {
        *why = QStringLiteral("%1 is in no git checkout, so nothing says what in it is not for others. "
                              "\"git init\" in it is enough").arg(folder);
        return {};
    }

    const auto names = git.readAllStandardOutput().split('\0');
    const QSet<QByteArray> known(names.cbegin(), names.cend());
    const QString real = QFileInfo(folder).canonicalFilePath() + u'/';
    QStringList out;
    auto take = [&](const QString& path) {
        const QFileInfo file(folder + u'/' + path);
        // Gone since, a folder behind a link, or a link that leads elsewhere
        if (staysHere(path) || !file.isFile() || !file.canonicalFilePath().startsWith(real))
            return;
        // What a link inside the folder leads to goes by its own name, too
        const QString target = file.canonicalFilePath().mid(real.size());
        if (file.isSymLink() && (staysHere(target) || !known.contains(target.toUtf8())))
            return;
        out << path;
    };
    for (const QByteArray& name : names) {
        if (name.isEmpty())
            continue;
        const QString path = QString::fromUtf8(name);
        take(path);
        // Made from a shader that goes, and git is often told to ignore it.
        // A headset cannot make it.
        if (path.endsWith(QLatin1String(".frag")) || path.endsWith(QLatin1String(".vert")))
            take(path + QLatin1String(".qsb"));
    }
    out.sort();
    out.removeDuplicates();
    return out;
}

bool SandboxShare::take(const QString& entry, QString* why)
{
    QString reason;
    const QString folder = QFileInfo(entry).absolutePath();
    const QString before = m_folder;
    const QStringList old = paths();
    const QStringList now = list(folder, &reason);

    qint64 all = 0;
    for (const QString& path : now)
        all += QFileInfo(folder + u'/' + path).size();
    if (reason.isEmpty() && now.size() > kMaxFiles)
        reason = QStringLiteral("%1 has %2 files, more than %3").arg(folder).arg(now.size()).arg(kMaxFiles);
    if (reason.isEmpty() && all > kMaxBytes)
        reason = QStringLiteral("%1 has %2 MB, more than %3").arg(folder)
                     .arg(double(all) / 1e6, 0, 'f', 0).arg(kMaxBytes / 1'000'000);
    if (reason.isEmpty() && !now.contains(QFileInfo(entry).fileName()))
        reason = QStringLiteral("git ignores %1").arg(QFileInfo(entry).fileName());
    if (!reason.isEmpty()) {
        if (why)
            *why = reason;
        clear();
        return false;
    }

    QMap<QString, File> files;
    QHash<QString, QByteArray> content;
    for (const QString& path : now) {
        const QFileInfo info(folder + u'/' + path);
        File file{info.lastModified().toMSecsSinceEpoch(), info.size(), {}};
        const File known = before == folder ? m_files.value(path) : File();
        if (!known.sha256.isEmpty() && known.changed == file.changed && known.size == file.size) {
            file = known;
            content.insert(file.sha256, m_content.value(file.sha256));
        } else {
            QFile in(info.filePath());
            if (!in.open(QIODevice::ReadOnly))
                continue;       // gone since it was listed
            const QByteArray read = in.readAll();
            file.size = read.size();
            file.sha256 = QString::fromLatin1(
                QCryptographicHash::hash(read, QCryptographicHash::Sha256).toHex());
            content.insert(file.sha256, read);
        }
        files.insert(path, file);
    }
    m_folder = folder;
    m_files = files;
    m_content = content;
    m_added.clear();
    if (before == folder)
        for (const QString& path : files.keys())
            if (!old.contains(path))
                m_added << path;
    findOutside();
    publish(entry);
    return true;
}

void SandboxShare::clear()
{
    m_folder.clear();
    m_files.clear();
    m_content.clear();
    m_added.clear();
    m_outside.clear();
    m_state = {{"version", QString()}, {"stamp", QStringLiteral("none-%1").arg(++m_versions)}};
    tellNews();
}

qint64 SandboxShare::bytes() const
{
    qint64 all = 0;
    for (const File& file : m_files)
        all += file.size;
    return all;
}

void SandboxShare::findOutside()
{
    // import "folder", import "file.js" as X, and .import "file.js" as X
    static const QRegularExpression import(QStringLiteral("^\\s*\\.?import\\s+\"([^\"]+)\""),
                                           QRegularExpression::MultilineOption);
    m_outside.clear();
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        if (!it.key().endsWith(QLatin1String(".qml")) && !it.key().endsWith(QLatin1String(".js"))
            && !it.key().endsWith(QLatin1String(".mjs")))
            continue;
        const QString text = QString::fromUtf8(m_content.value(it->sha256));
        auto matches = import.globalMatch(text);
        while (matches.hasNext()) {
            const QString name = matches.next().captured(1);
            if (name.contains(u':'))
                continue;       // qrc:, http:, file:
            const QString target = QDir::cleanPath(QFileInfo(it.key()).path() + u'/' + name);
            if (target == QLatin1String("..") || target.startsWith(QLatin1String("../")))
                m_outside << it.key() + QStringLiteral(" imports ") + name;
        }
    }
}

void SandboxShare::publish(const QString& entry)
{
    QJsonArray files;
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it)
        files.append(QJsonObject{{"path", it.key()}, {"size", it->size}, {"sha256", it->sha256}});
    const QString name = QFileInfo(entry).fileName();
    const QByteArray version = QCryptographicHash::hash(
        QJsonDocument(QJsonArray{m_folder, name, files}).toJson(QJsonDocument::Compact),
        QCryptographicHash::Sha256).toHex();
    if (m_state.value("version").toString() == QString::fromLatin1(version))
        return;
    m_state = {{"version", QString::fromLatin1(version)},
               {"stamp", QStringLiteral("%1-%2").arg(QString::fromLatin1(version.left(16))).arg(++m_versions)},
               {"entry", name},
               {"files", files},
               // Tells this sandbox from another one, for the notes of whoever
               // stands in it (#735)
               {"scene", ClayScene::sandboxName(entry)},
               {"install", false}};
    tellNews();
}

// ---------------------------------------------------------------------------
// Answers
// ---------------------------------------------------------------------------

void SandboxShare::admit(const QString& peer, const QByteArray& word)
{
    dismiss(peer);
    if (word.isEmpty())
        return;
    quint32 random[4];
    QRandomGenerator::system()->fillRange(random);
    m_peers.insert(peer, {word, QByteArray(reinterpret_cast<const char*>(random), sizeof random).toHex()});
}

void SandboxShare::dismiss(const QString& peer)
{
    m_peers.remove(peer);
    m_sending.remove(peer);
    m_waiting.removeIf([&](const Question& q) { return q.peer == peer; });
}

void SandboxShare::hear(const QString& peer, const QVariantMap& message)
{
    if (!m_peers.contains(peer) || !message.contains("q"))
        return;
    if (message.contains("g")) {
        question(peer, message);
        return;
    }
    const double id = message.value("q").toDouble();
    const auto sending = m_sending.constFind(peer);
    if (sending != m_sending.cend() && sending->contains(id))
        sendPieces(peer, id, message.value("at").toLongLong());
}

void SandboxShare::question(const QString& peer, const QVariantMap& message)
{
    const Question asked{peer, message.value("q").toDouble(), message.value("n").toString().toUtf8(),
                         message.value("g").toString().toUtf8()};
    const Peer known = m_peers.value(peer);
    if (asked.target == "/turn") {
        // A new start: what was still on its way belongs to one that is over,
        // and nobody will ask for the rest of it
        m_sending.remove(peer);
        m_waiting.removeIf([&](const Question& q) { return q.peer == peer; });
        answer(asked, 200, compact({{"turn", QString::fromLatin1(known.turn)}}));
        return;
    }
    const QByteArray right = LiveSource::proof(known.word, {"question", asked.nonce, known.turn, asked.target});
    if (asked.nonce.isEmpty() || !same(right, message.value("p").toString().toUtf8())) {
        answer(asked, 403);
        emit wrongProof(peer);
        return;
    }
    m_peers[peer].proven = true;

    const QString target = QString::fromUtf8(asked.target);
    if (target.startsWith(QLatin1String("/state?"))) {
        const QUrlQuery query(target.mid(7));
        emit proven(peer, query);
        const auto waiting = std::count_if(m_waiting.cbegin(), m_waiting.cend(),
                                           [&](const Question& q) { return q.peer == peer; });
        if (query.queryItemValue("known") == m_state.value("stamp").toString() && waiting < kMaxWaiting) {
            m_waiting << asked;
            m_tick.start();
            return;
        }
        answerState(asked);
        return;
    }
    if (target.startsWith(QLatin1String("/file/"))) {
        const auto content = m_content.constFind(target.mid(6));
        if (content != m_content.cend()) {
            answer(asked, 200, *content);
            return;
        }
    }
    answer(asked, 404);
}

void SandboxShare::answerState(const Question& question)
{
    QJsonObject about = m_about;
    if (m_aboutFor) {
        const QString target = QString::fromUtf8(question.target);
        const QJsonObject more = m_aboutFor(question.peer, QUrlQuery(target.mid(target.indexOf(u'?') + 1)));
        for (auto it = more.begin(); it != more.end(); ++it)
            about.insert(it.key(), it.value());
    }
    QJsonObject state = m_state;
    state.insert("session", about);
    answer(question, 200, compact(state));
}

void SandboxShare::answer(const Question& question, int code, const QByteArray& body)
{
    QVariantMap message{{"c", code}, {"z", body.size()}};
    if (code != 200) {
        message.insert("a", question.id);
        emit say(question.peer, message);
        return;
    }
    message.insert("p", QString::fromLatin1(LiveSource::proof(
        m_peers.value(question.peer).word, {"answer", question.nonce, question.target, body})));
    auto& sending = m_sending[question.peer];
    if (sending.size() >= kMaxSending) {
        emit say(question.peer, {{"a", question.id}, {"c", 429}, {"z", 0}});
        return;
    }
    sending.insert(question.id, {body});
    sendPieces(question.peer, question.id, 0, message);
}

void SandboxShare::sendPieces(const QString& peer, double id, qsizetype from, QVariantMap first)
{
    const QByteArray body = m_sending.value(peer).value(id).body;
    if (from < 0 || from > body.size())
        return;
    for (int i = 0; i < kAhead; ++i) {
        QVariantMap message = i == 0 ? first : QVariantMap();
        message.insert("a", id);
        message.insert("at", from);
        const QByteArray piece = body.mid(from, kPiece);
        message.insert("d", QString::fromLatin1(piece.toBase64()));
        from += piece.size();
        emit say(peer, message);
        if (from >= body.size()) {
            m_sending[peer].remove(id);
            return;
        }
    }
}

void SandboxShare::tellNews()
{
    const auto waiting = std::exchange(m_waiting, {});
    m_tick.stop();
    for (const Question& question : waiting)
        answerState(question);
}

void SandboxShare::tick()
{
    QList<Question> due, waiting;
    for (Question& question : m_waiting)
        (++question.waited < kHoldSeconds ? waiting : due) << question;
    m_waiting = waiting;
    if (m_waiting.isEmpty())
        m_tick.stop();
    for (const Question& question : std::as_const(due))
        answerState(question);
}
