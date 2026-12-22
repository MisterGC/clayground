// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "livesource.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace {
// The server holds a question back for 10 s
constexpr int kTimeoutMs = 20000;
constexpr int kAgainMs = 1000;
// On the reply: what its proof is made over
constexpr const char* kNonce = "clayNonce";
constexpr const char* kTarget = "clayTarget";

bool isHash(const QString& text)
{
    static const QRegularExpression sha256(QStringLiteral("^[0-9a-f]{64}$"));
    return sha256.match(text).hasMatch();
}
} // namespace

LiveSource::LiveSource(const QUrl& server, const QByteArray& word, const QString& folder,
                       QObject* parent)
    : QObject(parent)
    , m_server(server)
    , m_word(word)
    , m_folder(folder)
{
    // What an earlier run left behind is of no use to this one
    QDir(m_folder).removeRecursively();
    QDir().mkpath(m_folder + "/files");
    // A proxy set on the device would take requests to it out of the device
    m_net.setProxy(QNetworkProxy::NoProxy);
    m_again.setSingleShot(true);
    m_again.setInterval(kAgainMs);
    connect(&m_again, &QTimer::timeout, this, &LiveSource::ask);
}

bool LiveSource::isAllowed(const QUrl& server)
{
    return server.isValid() && server.scheme() == QLatin1String("http")
        && server.host() == QLatin1String("127.0.0.1") && server.port() > 0
        && server.userInfo().isEmpty();
}

bool LiveSource::isSafePath(const QString& path)
{
    if (path.isEmpty() || QDir::isAbsolutePath(path) || path.contains(QLatin1Char('\\'))
        || path.contains(QLatin1Char(':')) || path.contains(QChar(0)))
        return false;
    const auto parts = path.split(QLatin1Char('/'));
    for (const QString& part : parts)
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            return false;
    return true;
}

QByteArray LiveSource::proof(const QByteArray& word, const QList<QByteArray>& parts)
{
    QMessageAuthenticationCode mac(QCryptographicHash::Sha256, word);
    for (const QByteArray& part : parts) {
        mac.addData(QByteArray::number(part.size()) + ':');
        mac.addData(part);
    }
    return mac.result().toHex();
}

void LiveSource::start()
{
    ask();
}

QNetworkReply* LiveSource::get(const QString& path, const QString& query)
{
    QUrl url(m_server);
    url.setPath(path);
    url.setQuery(query);
    quint32 random[4];
    QRandomGenerator::system()->fillRange(random);
    const QByteArray nonce = QByteArray(reinterpret_cast<const char*>(random), sizeof random).toHex();
    const QByteArray target = url.toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority);
    QNetworkRequest request(url);
    request.setRawHeader("Clay-Nonce", nonce);
    if (!m_turn.isEmpty())
        request.setRawHeader("Clay-Proof", proof(m_word, {"question", nonce, m_turn, target}));
    request.setTransferTimeout(kTimeoutMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    auto* reply = m_net.get(request);
    reply->setProperty(kNonce, nonce);
    reply->setProperty(kTarget, target);
    m_open.insert(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply] { m_open.remove(reply); });
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    return reply;
}

QByteArray LiveSource::contentOf(QNetworkReply* reply) const
{
    if (reply->error() != QNetworkReply::NoError)
        return {};
    // Empty but not null, for an empty file
    QByteArray content = reply->readAll();
    if (content.isNull())
        content = QByteArray("");
    const QByteArray right = proof(m_word, {"answer", reply->property(kNonce).toByteArray(),
                                            reply->property(kTarget).toByteArray(), content});
    return reply->rawHeader("Clay-Proof") == right ? content : QByteArray();
}

void LiveSource::askForTurn()
{
    auto* reply = get(QStringLiteral("/turn"));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        m_turn = QJsonDocument::fromJson(contentOf(reply)).object().value("turn").toString().toUtf8();
        if (m_turn.isEmpty())
            giveUp(reply);
        else
            ask();
    });
}

void LiveSource::ask()
{
    if (m_turn.isEmpty()) {
        askForTurn();
        return;
    }
    auto* reply = get(QStringLiteral("/state"), QStringLiteral("known=") + m_stamp);
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onState(reply); });
}

void LiveSource::askLater()
{
    m_missing.clear();
    m_stamp.clear();
    m_turn.clear();
    // What is still asked belongs to a try that is over
    const auto open = std::exchange(m_open, {});
    for (auto* reply : open) {
        reply->disconnect(this);
        reply->abort();
    }
    m_again.start();
}

void LiveSource::giveUp(QNetworkReply* reply)
{
    if (m_connected)
        qWarning().noquote() << "xr-live: the Mac does not answer:"
                             << (reply->error() == QNetworkReply::NoError
                                     ? QStringLiteral("not an answer of quest-run") : reply->errorString());
    setConnected(false);
    // The other connections kept open lead to the same server that is gone,
    // and each would cost another try
    m_net.clearConnectionCache();
    askLater();
}

void LiveSource::onState(QNetworkReply* reply)
{
    const auto doc = QJsonDocument::fromJson(contentOf(reply));
    if (!doc.isObject()) {
        giveUp(reply);
        return;
    }
    setConnected(true);
    m_state = doc.object();
    m_stamp = m_state.value("stamp").toString();
    const bool install = m_state.value("install").toBool();
    if (install != m_needsInstall) {
        m_needsInstall = install;
        emit needsInstallChanged();
    }
    if (m_state.value("version").toString() == m_version)
        ask();
    else
        fetchMissing();
}

void LiveSource::fetchMissing()
{
    m_missing.clear();
    const QJsonArray files = m_state.value("files").toArray();
    for (const auto& file : files) {
        const QString hash = file.toObject().value("sha256").toString();
        const QString path = file.toObject().value("path").toString();
        if (!isHash(hash) || !isSafePath(path)) {
            qWarning().noquote() << "xr-live: refused a file named" << path;
            askLater();
            return;
        }
        if (!QFile::exists(blob(hash)))
            m_missing.insert(hash);
    }
    if (m_missing.isEmpty()) {
        assemble();
        return;
    }
    const auto missing = m_missing;
    for (const QString& hash : missing) {
        auto* reply = get(QStringLiteral("/file/") + hash);
        connect(reply, &QNetworkReply::finished, this, [this, reply, hash] { onFile(reply, hash); });
    }
}

void LiveSource::onFile(QNetworkReply* reply, const QString& hash)
{
    // One of this version failed already, and the version was given up
    if (!m_missing.contains(hash))
        return;
    const QByteArray content = contentOf(reply);
    const bool good = !content.isNull()
        && QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex() == hash.toLatin1();
    QFile file(blob(hash));
    if (!good || !file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) {
        file.remove();
        // Saved again meanwhile, or the connection broke: the next answer tells
        askLater();
        return;
    }
    file.close();
    m_missing.remove(hash);
    if (m_missing.isEmpty())
        assemble();
}

void LiveSource::assemble()
{
    const QString version = m_folder + "/version-" + QString::number(++m_loads);
    bool whole = true;
    const QJsonArray files = m_state.value("files").toArray();
    for (const auto& file : files) {
        const QString path = version + '/' + file.toObject().value("path").toString();
        QDir().mkpath(QFileInfo(path).absolutePath());
        whole = whole && QFile::copy(blob(file.toObject().value("sha256").toString()), path);
    }
    const QString entry = m_state.value("entry").toString();
    if (!whole || !isSafePath(entry) || !QFile::exists(version + '/' + entry)) {
        qWarning() << "xr-live: the sandbox could not be stored on this device";
        QDir(version).removeRecursively();
        askLater();
        return;
    }
    m_version = m_state.value("version").toString();
    emit ready(version, version + '/' + entry);
    ask();
}

void LiveSource::keepOnly(const QString& versionFolder)
{
    QDir dir(m_folder);
    const auto versions = dir.entryList({QStringLiteral("version-*")}, QDir::Dirs);
    for (const QString& name : versions)
        if (dir.filePath(name) != versionFolder)
            QDir(dir.filePath(name)).removeRecursively();

    QSet<QString> needed;
    const QJsonArray files = m_state.value("files").toArray();
    for (const auto& file : files)
        needed.insert(file.toObject().value("sha256").toString());
    QDir store(m_folder + "/files");
    const auto stored = store.entryList(QDir::Files);
    for (const QString& hash : stored)
        if (!needed.contains(hash))
            store.remove(hash);
}

void LiveSource::setConnected(bool on)
{
    if (m_connected == on)
        return;
    m_connected = on;
    emit connectedChanged();
}
