// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "lanrooms.h"
#include "lanaddress.h"

#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <algorithm>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniObject>
#endif

namespace {

constexpr int kSearchMs = 1000;
constexpr qint64 kForgetMs = 3500;
constexpr int kMaxName = 40;
constexpr int kMaxFound = 32;      // whatever answers, the list stays one
constexpr int kMaxBytes = 1024;
constexpr int kVersion = 1;

// L<address>-<port>-<secret>, see ClayNetwork::encodeLanCode()
const QRegularExpression &lanCode()
{
    static const QRegularExpression re(
        QStringLiteral("^L[0-9A-Z]{1,7}-([0-9A-Z]{1,4}-[A-HJ-NP-Z2-9]{8})$"));
    return re;
}

QByteArray message(const char *kind, const QString &appId, QJsonObject more = {})
{
    more["clay"] = QLatin1String(kind);
    more["v"] = kVersion;
    more["app"] = appId;
    return QJsonDocument(more).toJson(QJsonDocument::Compact);
}

// Empty unless it is that kind of message for this app
QJsonObject parse(const QByteArray &data, const char *kind, const QString &appId)
{
    if (data.size() > kMaxBytes)
        return {};
    const QJsonObject o = QJsonDocument::fromJson(data).object();
    if (o["clay"].toString() != QLatin1String(kind) || o["v"].toInt() != kVersion
        || o["app"].toString() != appId)
        return {};
    return o;
}

} // namespace

// Android hands broadcasts to an app only while it holds this lock
struct LanRooms::Broadcasts
{
#ifdef Q_OS_ANDROID
    Broadcasts()
    {
        const QJniObject context = QNativeInterface::QAndroidApplication::context();
        const QJniObject wifi = context.callObjectMethod(
            "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
            QJniObject::fromString(QStringLiteral("wifi")).object<jstring>());
        if (wifi.isValid()) {
            lock = wifi.callObjectMethod(
                "createMulticastLock",
                "(Ljava/lang/String;)Landroid/net/wifi/WifiManager$MulticastLock;",
                QJniObject::fromString(QStringLiteral("clayground-lan-rooms")).object<jstring>());
        }
        if (lock.isValid())
            lock.callMethod<void>("acquire");
        held = lock.isValid() && lock.callMethod<jboolean>("isHeld");
        if (!held)
            qWarning() << "LanRooms: Android holds broadcasts back, so others find this device by"
                          " its number only. Does the app have the permission"
                          " CHANGE_WIFI_MULTICAST_STATE?";
    }
    ~Broadcasts()
    {
        if (lock.isValid() && lock.callMethod<jboolean>("isHeld"))
            lock.callMethod<void>("release");
    }
    QJniObject lock;
    bool held = false;
#else
    const bool held = true;
#endif
};

LanRooms::LanRooms(QObject *parent)
    : QObject(parent)
{
    clock_.start();
    tick_.setInterval(kSearchMs);
    connect(&tick_, &QTimer::timeout, this, &LanRooms::search);
    updateOwnNumber();
}

LanRooms::~LanRooms() = default;

void LanRooms::setAppId(const QString &appId)
{
    if (appId_ == appId)
        return;
    appId_ = appId;
    rooms_.clear();
    publish();
    emit appIdChanged();
}

void LanRooms::setCode(const QString &code)
{
    if (code_ == code)
        return;
    code_ = code;
    emit codeChanged();
}

void LanRooms::setName(const QString &name)
{
    const QString kept = name.left(kMaxName);
    if (name_ == kept)
        return;
    name_ = kept;
    emit nameChanged();
}

void LanRooms::setPort(int port)
{
    if (port_ == port || port <= 0 || port > 0xFFFF)
        return;
    port_ = port;
    if (open_)
        listen();
    emit portChanged();
}

void LanRooms::setOpen(bool open)
{
    if (open_ == open)
        return;
    open_ = open;
    updateOwnNumber();
    if (open) {
        listen();
    } else {
        host_.reset();
        broadcasts_.reset();
        setTrouble(NoTrouble);
    }
    emit openChanged();
}

void LanRooms::listen()
{
    host_ = std::make_unique<QUdpSocket>();
    connect(host_.get(), &QUdpSocket::readyRead, this, &LanRooms::answer);
    // On every address: a socket bound to one gets no broadcast on Android.
    // Shared, so that two hosts on one computer do not shut each other out.
    const bool bound = host_->bind(QHostAddress::AnyIPv4, quint16(port_),
                                   QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    if (!bound)
        qWarning() << "LanRooms: cannot be found, port" << port_ << "is taken:"
                   << host_->errorString();
    if (!broadcasts_)
        broadcasts_ = std::make_unique<Broadcasts>();
    setTrouble(!bound ? PortTaken : !broadcasts_->held ? NoBroadcasts : NoTrouble);
}

void LanRooms::setTrouble(Trouble trouble)
{
    if (trouble_ == trouble)
        return;
    trouble_ = trouble;
    emit troubleChanged();
}

void LanRooms::answer()
{
    while (host_ && host_->hasPendingDatagrams()) {
        const QNetworkDatagram question = host_->receiveDatagram(kMaxBytes + 1);
        if (parse(question.data(), "rooms?", appId_).isEmpty() || !lanCode().match(code_).hasMatch())
            continue;
        host_->writeDatagram(message("room", appId_, {{"name", name_}, {"code", code_}}),
                             question.senderAddress(), quint16(question.senderPort()));
    }
}

void LanRooms::setSearching(bool searching)
{
    if (searching_ == searching)
        return;
    searching_ = searching;
    if (searching) {
        seeker_ = std::make_unique<QUdpSocket>();
        connect(seeker_.get(), &QUdpSocket::readyRead, this, &LanRooms::hear);
        if (!seeker_->bind(QHostAddress::AnyIPv4, 0))
            qWarning() << "LanRooms: cannot search:" << seeker_->errorString();
        tick_.start();
        search();
    } else {
        tick_.stop();
        seeker_.reset();
        rooms_.clear();
        asked_.clear();
        publish();
    }
    emit searchingChanged();
}

void LanRooms::search()
{
    updateOwnNumber();
    // This device's own networks, and itself: two apps on one computer
    QSet<QHostAddress> targets = asked_;
    targets.insert(QHostAddress(QHostAddress::LocalHost));
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &interface : interfaces) {
        const auto flags = interface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || flags.testFlag(QNetworkInterface::IsLoopBack))
            continue;
        const QList<QNetworkAddressEntry> entries = interface.addressEntries();
        for (const QNetworkAddressEntry &entry : entries)
            if (clay::network::isPrivateIPv4(entry.ip()) && !entry.broadcast().isNull())
                targets.insert(entry.broadcast());
    }
    const QByteArray question = message("rooms?", appId_);
    for (const QHostAddress &target : std::as_const(targets))
        seeker_->writeDatagram(question, target, quint16(port_));

    const qint64 now = clock_.elapsed();
    if (rooms_.removeIf([now](auto it) { return now - it->heardAt > kForgetMs; }) > 0)
        publish();
}

void LanRooms::hear()
{
    bool changed = false;
    while (seeker_ && seeker_->hasPendingDatagrams()) {
        const QNetworkDatagram answer = seeker_->receiveDatagram(kMaxBytes + 1);
        const QJsonObject o = parse(answer.data(), "room", appId_);
        const auto code = lanCode().match(o["code"].toString());
        if (!code.hasMatch())
            continue;
        // The code names the first address the host found on itself, which on
        // a computer can be a VPN's; the one its answer came from is one that
        // reaches it
        const QHostAddress address(answer.senderAddress().toIPv4Address());
        const QString rest = code.captured(1);
        const auto known = rooms_.find(rest);
        // One that was asked for by its address is found under that one
        if (known != rooms_.end() && known->address != address && !asked_.contains(address)) {
            known->heardAt = clock_.elapsed();
            continue;
        }
        if (known == rooms_.end() && rooms_.size() >= kMaxFound)
            continue;
        const QString name = o["name"].toString().left(kMaxName);
        changed = changed || known == rooms_.end() || known->name != name || known->address != address;
        rooms_[rest] = {name,
                        QStringLiteral("L%1-%2").arg(
                            QString::number(address.toIPv4Address(), 36).toUpper(), rest),
                        address, clock_.elapsed()};
    }
    if (changed)
        publish();
}

void LanRooms::publish()
{
    QList<Room> rooms = rooms_.values();
    std::sort(rooms.begin(), rooms.end(), [](const Room &a, const Room &b) {
        return a.name != b.name ? a.name < b.name : a.code < b.code;
    });
    QVariantList found;
    for (const Room &room : std::as_const(rooms))
        found << QVariantMap{{"name", room.name}, {"code", room.code},
                             {"address", room.address.toString()}};
    if (found == found_)
        return;
    found_ = found;
    emit foundChanged();
}

bool LanRooms::ask(const QString &address)
{
    bool isNumber = false;
    const int last = address.trimmed().toInt(&isNumber);
    QHostAddress target;
    if (isNumber) {
        const QHostAddress own = clay::network::lanAddress();
        if (last < 1 || last > 254 || own.isLoopback())
            return false;
        target = QHostAddress((own.toIPv4Address() & 0xFFFFFF00u) | quint32(last));
    } else if (!target.setAddress(address.trimmed())
               || target.protocol() != QAbstractSocket::IPv4Protocol) {
        return false;
    }
    asked_ = {target};
    if (searching_)
        search();
    return true;
}

void LanRooms::updateOwnNumber()
{
    const QHostAddress own = clay::network::lanAddress();
    const int number = own.isLoopback() ? 0 : int(own.toIPv4Address() & 0xFFu);
    if (number == ownNumber_)
        return;
    ownNumber_ = number;
    emit ownNumberChanged();
}
