// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "livesource.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace {
constexpr int kAgainMs = 1000;

bool isHash(const QString& text)
{
    static const QRegularExpression sha256(QStringLiteral("^[0-9a-f]{64}$"));
    return sha256.match(text).hasMatch();
}
} // namespace

LiveSource::LiveSource(Carrier* carrier, const QByteArray& word, const QString& folder,
                       QObject* parent)
    : QObject(parent)
    , m_carrier(carrier)
    , m_word(word)
    , m_folder(folder)
{
    // What an earlier run left behind is of no use to this one
    QDir(m_folder).removeRecursively();
    QDir().mkpath(m_folder + "/files");
    m_again.setSingleShot(true);
    m_again.setInterval(kAgainMs);
    connect(&m_again, &QTimer::timeout, this, &LiveSource::ask);
    connect(m_carrier, &Carrier::answered, this, [this](quint64 id, Carrier::Answer answer) {
        const auto open = m_open.constFind(id);
        if (open == m_open.cend())
            return;
        const Open asked = *open;
        m_open.erase(open);
        // The content is null when it is not what somebody with the word
        // answered; empty but not null, for an empty file
        const QByteArray right = proof(m_word, {"answer", asked.nonce, asked.target, answer.body});
        if (answer.code != 200 || answer.proof != right)
            answer.body = QByteArray();
        else if (answer.body.isNull())
            answer.body = QByteArray("");
        asked.take(answer);
    });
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
    m_running = true;
    ask();
}

void LiveSource::stop()
{
    m_running = false;
    m_again.stop();
    drop();
    setConnected(false);
}

void LiveSource::accept()
{
    m_accepted = true;
    // Asked anew, as what was offered may be an older version by now - and as
    // if nothing was known, or the answer waits until something changes
    m_stamp.clear();
    if (m_running)
        ask();
}

void LiveSource::askAgain()
{
    m_accepted = false;
    // Fetched and shown anew, also when it is the same
    m_version.clear();
}

void LiveSource::forget()
{
    stop();
    m_accepted = false;
    m_version.clear();
    m_state = {};
    keepOnly({});
}

void LiveSource::get(const QByteArray& target, const Taker& take)
{
    quint32 random[4];
    QRandomGenerator::system()->fillRange(random);
    const QByteArray nonce = QByteArray(reinterpret_cast<const char*>(random), sizeof random).toHex();
    const quint64 id = ++m_lastId;
    m_open.insert(id, {nonce, target, take});
    m_carrier->ask(id, {target, nonce, m_turn.isEmpty()
                        ? QByteArray() : proof(m_word, {"question", nonce, m_turn, target})});
}

void LiveSource::askForTurn()
{
    get("/turn", [this](const Carrier::Answer& answer) {
        m_turn = QJsonDocument::fromJson(answer.body).object().value("turn").toString().toUtf8();
        if (m_turn.isEmpty())
            giveUp(answer);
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
    get(("/state?known=" + m_stamp + m_introduction).toUtf8(),
        [this](const Carrier::Answer& answer) { onState(answer); });
}

void LiveSource::drop()
{
    m_missing.clear();
    m_stamp.clear();
    m_turn.clear();
    // What is still asked belongs to a try that is over
    m_open.clear();
    m_carrier->drop();
}

void LiveSource::askLater()
{
    drop();
    m_again.start();
}

void LiveSource::giveUp(const Carrier::Answer& answer)
{
    if (m_connected)
        qWarning().noquote() << "live: the computer with the sandbox does not answer:"
                             << (answer.error.isEmpty() ? QStringLiteral("that was not its answer")
                                                        : answer.error);
    setConnected(false);
    m_carrier->forgetConnections();
    askLater();
    emit unanswered();
}

void LiveSource::onState(const Carrier::Answer& answer)
{
    const auto doc = QJsonDocument::fromJson(answer.body);
    if (!doc.isObject()) {
        giveUp(answer);
        return;
    }
    m_state = doc.object();
    m_stamp = m_state.value("stamp").toString();
    emit told();
    setConnected(true);
    const bool install = m_state.value("install").toBool();
    if (install != m_needsInstall) {
        m_needsInstall = install;
        emit needsInstallChanged();
    }
    const QString version = m_state.value("version").toString();
    // Without one there is nothing to show yet, and the next news brings it
    if (version.isEmpty() || version == m_version) {
        ask();
        return;
    }
    if (m_asksFirst && !m_accepted) {
        // accept() goes on
        emit offered();
        return;
    }
    fetchMissing();
}

bool LiveSource::isRefused(const QString& path, const QString& stored) const
{
    return !isSafePath(path) || (m_refuses && m_refuses(path, stored));
}

void LiveSource::fetchMissing()
{
    m_missing.clear();
    const QJsonArray files = m_state.value("files").toArray();
    for (const auto& file : files) {
        const QString hash = file.toObject().value("sha256").toString();
        const QString path = file.toObject().value("path").toString();
        if (!isHash(hash) || isRefused(path)) {
            qWarning().noquote() << "live: refused a file named" << path;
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
        get("/file/" + hash.toLatin1(),
            [this, hash](const Carrier::Answer& answer) { onFile(answer, hash); });
    }
}

void LiveSource::onFile(const Carrier::Answer& answer, const QString& hash)
{
    // One of this version failed already, and the version was given up
    if (!m_missing.contains(hash))
        return;
    const QByteArray& content = answer.body;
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
    const QJsonArray files = m_state.value("files").toArray();
    const QString entry = m_state.value("entry").toString();
    QString refused = isRefused(entry) ? entry : QString();
    for (const auto& file : files) {
        const QString path = file.toObject().value("path").toString();
        if (isRefused(path, blob(file.toObject().value("sha256").toString())))
            refused = path;
    }
    if (!refused.isNull()) {
        qWarning().noquote() << "live: refused a file named" << refused;
        askLater();
        return;
    }
    const QString version = m_folder + "/version-" + QString::number(++m_loads);
    bool whole = true;
    for (const auto& file : files) {
        const QString path = version + '/' + file.toObject().value("path").toString();
        QDir().mkpath(QFileInfo(path).absolutePath());
        whole = whole && QFile::copy(blob(file.toObject().value("sha256").toString()), path);
    }
    if (!whole || !QFile::exists(version + '/' + entry)) {
        qWarning() << "live: the sandbox could not be stored on this device";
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
