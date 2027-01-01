// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claynetwork_native.h"
#include "attempt.h"
#include "librarylog.h"
#include "lanaddress.h"
#include "signaling_peerjs.h"
#include "signaling_local.h"
#include "sender.h"
#include "handshake.h"
#include "hostloss.h"
#include "plainvalue.h"
#include "testhooks.h"
#include <rtc/rtc.hpp>
#include <QNetworkProxy>
#include <QTcpSocket>
#include <QThread>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUuid>
#include <QDebug>
#include <QRandomGenerator>
#include <algorithm>
#include <cstring>
#include <utility>

namespace {
// Network codes and LAN secrets use letters and digits that cannot be
// mistaken for each other (no 0/O, 1/I)
const QString kCodeChars = QStringLiteral("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
constexpr int kLanSecretLength = 8;
// A peer quiet for this long gets a ping of its own (#299)
constexpr int kQuietProbeMs = 500;
constexpr int kQuietProbeTickMs = 250;
// Signaling reconnects back off from the first to the last delay
constexpr int kSignalingRetryFirstMs = 1000;
constexpr int kSignalingRetryMaxMs = 4000;
namespace hs = clay::network::handshake;
namespace hostloss = clay::network::hostloss;
namespace attempt = clay::network::attempt;
namespace rs = clay::network::resume;
// What a joiner's try to come back is called in peers_, beside its host (#325)
const QString kTry = QStringLiteral("#try");
}

ClayNetwork::ClayNetwork(QObject *parent)
    : QObject(parent)
    , guard_(std::make_shared<CallbackGuard>())
    , signaling_(std::make_unique<PeerJSSignaling>(this))
    , clientToken_(QUuid::createUuid().toString(QUuid::WithoutBraces))
    , wireVersion_(hs::kWireVersion)
{
    clay::network::logLibraryIfAsked();
    guard_->owner = this;
    clock_.start();
    QObject::connect(signaling_.get(), &PeerJSSignaling::connected,
                     this, &ClayNetwork::onSignalingConnected);
    QObject::connect(signaling_.get(), &PeerJSSignaling::offerReceived,
                     this, &ClayNetwork::onSignalingOffer);
    QObject::connect(signaling_.get(), &PeerJSSignaling::answerReceived,
                     this, &ClayNetwork::onSignalingAnswer);
    QObject::connect(signaling_.get(), &PeerJSSignaling::candidateReceived,
                     this, &ClayNetwork::onSignalingCandidate);
    QObject::connect(signaling_.get(), &PeerJSSignaling::errorOccurred,
                     this, &ClayNetwork::onSignalingError);
    QObject::connect(signaling_.get(), &PeerJSSignaling::rejected,
                     this, &ClayNetwork::onSignalingRejected);
    QObject::connect(signaling_.get(), &PeerJSSignaling::disconnected,
                     this, &ClayNetwork::onSignalingDisconnected);
    QObject::connect(signaling_.get(), &PeerJSSignaling::peerMissing,
                     this, &ClayNetwork::onSignalingPeerMissing);
    QObject::connect(signaling_.get(), &PeerJSSignaling::idTaken,
                     this, [this]() { idTaken_ = true; });
    signalingRetry_.setSingleShot(true);
    QObject::connect(&signalingRetry_, &QTimer::timeout, this, &ClayNetwork::retrySignaling);
    livenessCheck_.setSingleShot(true);
    livenessCheck_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&livenessCheck_, &QTimer::timeout, this, &ClayNetwork::checkLiveness);
    quietProbe_.setInterval(kQuietProbeTickMs);
    quietProbe_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&quietProbe_, &QTimer::timeout, this, &ClayNetwork::probeQuietPeers);
    // Keyed states queued in one pass of the event loop - one frame's
    // updates - leave together, as batches (#302)
    keyedFlush_.setSingleShot(true);
    keyedFlush_.setInterval(0);
    QObject::connect(&keyedFlush_, &QTimer::timeout, this, &ClayNetwork::flushState);
    placeCheck_.setSingleShot(true);
    placeCheck_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&placeCheck_, &QTimer::timeout, this, &ClayNetwork::checkPlaces);
    tryEnds_.setSingleShot(true);
    QObject::connect(&tryEnds_, &QTimer::timeout, this,
                     [this]() { tryFailed(QStringLiteral("no answer in time")); });
    tryAgain_.setSingleShot(true);
    QObject::connect(&tryAgain_, &QTimer::timeout, this, &ClayNetwork::comeBack);
    syncBurst_.setInterval(clay::network::sessionclock::kBurstIntervalMs);
    syncBurst_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&syncBurst_, &QTimer::timeout, this, &ClayNetwork::syncBurst);
    setupReplicas();
}

void ClayNetwork::setupReplicas()
{
    namespace rp = clay::network::replica;
    rp::Io io;
    io.sendTo = [this](const QString &nodeId, const QJsonObject &op) {
        if (!peers_.contains(nodeId) || !peers_[nodeId].admitted)
            return;
        QJsonObject out = op;
        CLAY_NETWORK_OBJECT_OP_HOOK(out);
        sendJson(nodeId, out);
    };
    io.broadcast = [this](const QJsonObject &op, const QString &except) {
        const QString json = QString::fromUtf8(QJsonDocument(op).toJson(QJsonDocument::Compact));
        for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
            if (it.key() != except && it->takesPart())
                sendToPeer(it.key(), json);
    };
    io.isNode = [this](const QString &nodeId) { return nodes_.contains(nodeId); };
    io.diag = [this](const QString &detail) { emitDiag("objects", detail); };
    io.spawned = [this](const rp::Object &o) {
        emit objectSpawned(o.id, o.type, o.owner, o.props);
    };
    io.despawned = [this](const rp::Object &o) { emit objectDespawned(o.id, o.type); };
    io.ownerChanged = [this](const QString &id, const QString &owner) {
        emit objectOwnerChanged(id, owner);
    };
    io.state = [this](const QString &id, const QVariantMap &data, double sentAt) {
        emit objectStateReceived(id, data, sentAt);
    };
    io.sessionProperty = [this](const QString &name, const QVariant &value) {
        // The map first: a handler of the one property reads the map (#375)
        emit sessionPropertiesChanged();
        emit sessionPropertyChanged(name, value);
    };
    replicas_.setIo(io);
}

ClayNetwork::~ClayNetwork()
{
    {
        // Waits for a callback that is using the object right now
        std::lock_guard<std::recursive_mutex> lock(guard_->mutex);
        guard_->owner = nullptr;
    }
    leave();
}

QString ClayNetwork::networkId() const { return networkId_; }
QString ClayNetwork::nodeId() const { return nodeId_; }
QString ClayNetwork::hostId() const { return hostId_; }
bool ClayNetwork::isHost() const { return isHost_; }
bool ClayNetwork::connected() const { return connected_; }
int ClayNetwork::nodeCount() const { return nodes_.size() + 1; }
QStringList ClayNetwork::nodes() const { return nodes_; }
int ClayNetwork::maxNodes() const { return maxNodes_; }
void ClayNetwork::setMaxNodes(int max) {
    if (maxNodes_ != max) {
        maxNodes_ = max;
        emit maxNodesChanged();
    }
}
ClayNetwork::Topology ClayNetwork::topology() const { return topology_; }
void ClayNetwork::setTopology(Topology t) {
    if (topology_ != t) {
        topology_ = t;
        emit topologyChanged();
    }
}
ClayNetwork::Status ClayNetwork::status() const { return status_; }
bool ClayNetwork::autoRelay() const { return autoRelay_; }
void ClayNetwork::setAutoRelay(bool relay) {
    if (autoRelay_ != relay) {
        autoRelay_ = relay;
        emit autoRelayChanged();
    }
}

ClayNetwork::SignalingMode ClayNetwork::signalingMode() const { return signalingMode_; }
void ClayNetwork::setSignalingMode(SignalingMode mode) {
    if (signalingMode_ != mode) {
        signalingMode_ = mode;
        emit signalingModeChanged();
    }
}

QVariantList ClayNetwork::iceServers() const { return iceServers_; }
void ClayNetwork::setIceServers(const QVariantList &servers) {
    if (iceServers_ != servers) {
        iceServers_ = servers;
        emit iceServersChanged();
    }
}

QString ClayNetwork::signalingUrl() const { return signalingUrl_; }
void ClayNetwork::setSignalingUrl(const QString &url) {
    if (signalingUrl_ != url) {
        signalingUrl_ = url;
        emit signalingUrlChanged();
    }
}

bool ClayNetwork::verifySignalingCertificate() const { return verifySignalingCertificate_; }
void ClayNetwork::setVerifySignalingCertificate(bool verify) {
    if (verifySignalingCertificate_ != verify) {
        verifySignalingCertificate_ = verify;
        signaling_->setVerifyCertificate(verify);
        emit verifySignalingCertificateChanged();
    }
}

bool ClayNetwork::verbose() const { return verbose_; }
void ClayNetwork::setVerbose(bool v) {
    if (verbose_ != v) {
        verbose_ = v;
        emit verboseChanged();
    }
}

QString ClayNetwork::connectionPhase() const { return connectionPhase_; }
QVariantMap ClayNetwork::phaseTiming() const { return phaseTiming_; }
int ClayNetwork::latency() const { return latency_; }

QVariantMap ClayNetwork::peerStats() const {
    QVariantMap stats;
    for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it) {
        if (it.key() == kTry)
            continue;
        QVariantMap ps;
        ps["latency"] = it->latency;
        ps["msgSent"] = it->msgSent;
        ps["msgRecv"] = it->msgRecv;
        ps["bytesSent"] = it->bytesSent;
        ps["bytesRecv"] = it->bytesRecv;
        ps["stateSent"] = it->stateSent;
        ps["stateRecv"] = it->stateRecv;
        ps["stateChannel"] = it->stateReady ? "unreliable" : "fallback";
        ps["stateBacklog"] = it->dcState && it->dcState->isOpen()
            ? static_cast<qint64>(it->dcState->bufferedAmount()) : 0;
        // What the channel state travels on says it is - the reliable one
        // while there is no state channel (#363)
        const bool lossy = it->stateReady && it->dcState;
        const rtc::Reliability rel = lossy ? it->dcState->reliability() : rtc::Reliability{};
        ps["stateOrdered"] = !rel.unordered;
        ps["stateMaxRetransmits"] = rel.maxRetransmits ? static_cast<int>(*rel.maxRetransmits) : -1;
        stats[it.key()] = ps;
    }
    return stats;
}

QVariantMap ClayNetwork::syncStats() const {
    // Per ORIGIN node (covers relayed senders, not just direct peers)
    QVariantMap stats;
    qint64 now = clock_.elapsed();
    for (auto it = stateLastMs_.constBegin(); it != stateLastMs_.constEnd(); ++it) {
        QVariantMap ss;
        ss["seq"] = stateSeqIn_.value(it.key(), 0);
        ss["recv"] = stateRecvCount_.value(it.key(), 0);
        ss["dropped"] = stateDropCount_.value(it.key(), 0);
        ss["ageMs"] = static_cast<qint64>(now - it.value());
        keyedIn_.addStats(it.key(), ss, now);
        stats[it.key()] = ss;
    }
    return stats;
}

QVariantMap ClayNetwork::linkConditions() const { return conditioner_.conditions(); }

void ClayNetwork::setLinkConditions(const QVariantMap &conditions)
{
    const bool wasDropped = conditioner_.dropSignaling();
    conditioner_.setConditions(conditions);
    // Cut a live Cloud signaling connection the way a server or network
    // drop would, so it ends in signalingLost like the real thing (#320)
    if (!wasDropped && conditioner_.dropSignaling() && signaling_->isConnected())
        signaling_->drop();
    emit linkConditionsChanged();
}

int ClayNetwork::gracePeriod() const { return gracePeriod_; }
void ClayNetwork::setGracePeriod(int ms) {
    if (gracePeriod_ != ms) {
        gracePeriod_ = ms;
        armLivenessCheck();
        emit gracePeriodChanged();
    }
}

void ClayNetwork::setHoldTime(int ms) {
    if (holdTime_ != ms) {
        holdTime_ = ms;
        emit holdTimeChanged();
        checkPlaces();
    }
}

bool ClayNetwork::acceptingJoins() const { return acceptingJoins_; }
void ClayNetwork::setAcceptingJoins(bool accepting) {
    if (acceptingJoins_ != accepting) {
        acceptingJoins_ = accepting;
        emit acceptingJoinsChanged();
    }
}

QString ClayNetwork::password() const { return password_; }
void ClayNetwork::setPassword(const QString &password) {
    if (password_ != password) {
        password_ = password;
        emit passwordChanged();
    }
}

QString ClayNetwork::appId() const { return appId_; }
void ClayNetwork::setAppId(const QString &appId) {
    if (appId_ != appId) {
        appId_ = appId;
        emit appIdChanged();
    }
}

QString ClayNetwork::clientToken() const { return clientToken_; }
void ClayNetwork::setClientToken(const QString &token) {
    if (clientToken_ != token) {
        clientToken_ = token;
        emit clientTokenChanged();
    }
}

QVariantMap ClayNetwork::clientTokens() const { return clientTokens_; }

int ClayNetwork::wireVersion() const { return wireVersion_; }
void ClayNetwork::setWireVersion(int version) {
    if (wireVersion_ != version) {
        wireVersion_ = version;
        emit wireVersionChanged();
    }
}

void ClayNetwork::setHostCode(const QString &code) {
    if (hostCode_ != code) {
        hostCode_ = code;
        emit hostCodeChanged();
    }
}

double ClayNetwork::localMs() const { return clock_.nsecsElapsed() / 1e6; }
QVariantMap ClayNetwork::sessionProperties() const { return replicas_.sessionProperties(); }
double ClayNetwork::sessionTime() const { return session_.time(localMs()); }
bool ClayNetwork::sessionTimeSynced() const { return session_.synced(); }

double ClayNetwork::transitMs(const QString &nodeId) const
{
    const double now = localMs();
    return transit_.transit(nodeId, session_.offset(now));
}

bool ClayNetwork::refuseWhileSignalingDropped()
{
    if (!conditioner_.dropSignaling())
        return false;
    status_ = Error;
    emit statusChanged();
    const QString message = QStringLiteral("Signaling server unreachable (link conditioner)");
    emit attemptFailed(attempt::noServer(), message);
    emit errorOccurred(message);
    return true;
}

int ClayNetwork::stateAgeMs(const QString &nodeId) const {
    if (!stateLastMs_.contains(nodeId))
        return -1;
    return static_cast<int>(clock_.elapsed() - stateLastMs_.value(nodeId));
}

int ClayNetwork::keyedStateAgeMs(const QString &nodeId, const QString &key) const {
    return keyedIn_.ageMs(nodeId, key, clock_.elapsed());
}

void ClayNetwork::setConnectionPhase(const QString &phase) {
    if (connectionPhase_ != phase) {
        connectionPhase_ = phase;
        emit connectionPhaseChanged();
    }
}

void ClayNetwork::emitDiag(const QString &phase, const QString &detail) {
    if (verbose_) {
        emit diagnosticMessage(phase, detail);
    }
}

void ClayNetwork::createRoom()
{
    if (connected_) {
        leave();
    }

    // A Local host is its own signaling server, there is nothing to reach
    const bool ownServer = signalingMode_ == Local && signalingUrl_.isEmpty();
    if (!ownServer && refuseWhileSignalingDropped())
        return;

    setHostLostReason(QString());
    isHost_ = true;
    status_ = Connecting;
    emit statusChanged();
    emit isHostChanged();
    // The session starts with the network: its time is the host's (#304)
    session_.start(localMs());
    emit sessionClockChanged();

    // Start phase timing
    phaseTimer_.start();
    totalStartMs_ = 0;
    signalingStartMs_ = 0;
    phaseTiming_.clear();
    setConnectionPhase("signaling");
    emitDiag("signaling", "Connecting to signaling...");

    if (!signalingUrl_.isEmpty()) {
        // Custom signaling server: use Cloud mode via custom URL
        signaling_->setServerUrl(signalingUrl_);
        networkId_ = hostCode_.isEmpty() ? generateNetworkCode() : hostCode_;
        emit networkIdChanged();
        signaling_->connect(networkId_);
    } else if (signalingMode_ == Local) {
        // Start local signaling server
        localServer_ = std::make_unique<LocalSignalingServer>(this);
        lanSecret_ = generateLanSecret();
        localServer_->setSecret(lanSecret_);
        if (!localServer_->start(0)) {  // 0 = auto-select port
            status_ = Error;
            emit statusChanged();
            emit errorOccurred("Failed to start local signaling server");
            return;
        }

        // Generate LAN code from local IP, port and a random secret that
        // the signaling server demands from every joiner (#293)
        QString localIp = clay::network::lanAddress().toString();
        networkId_ = encodeLanCode(localIp, localServer_->port(), lanSecret_);
        emit networkIdChanged();

        // Connect local client to own server for signaling
        connectLocalSignaling();
    } else {
        // Cloud mode: use PeerJS signaling
        networkId_ = hostCode_.isEmpty() ? generateNetworkCode() : hostCode_;
        emit networkIdChanged();

        // Connect to signaling server with networkId as peerId (host uses networkId)
        signaling_->connect(networkId_);
    }
}

void ClayNetwork::joinRoom(const QString &networkId)
{
    qDebug() << "ClayNetwork: joinRoom called with networkId:" << networkId;

    if (networkId.isEmpty()) {
        qWarning() << "ClayNetwork: Cannot join with empty networkId";
        return;
    }

    if (connected_) {
        qDebug() << "ClayNetwork: Already connected, leaving first";
        leave();
    }

    if (refuseWhileSignalingDropped())
        return;

    setHostLostReason(QString());
    isHost_ = false;
    networkId_ = networkId;
    status_ = Connecting;

    emit statusChanged();
    emit isHostChanged();
    emit networkIdChanged();

    // Start phase timing
    phaseTimer_.start();
    totalStartMs_ = 0;
    signalingStartMs_ = 0;
    phaseTiming_.clear();
    setConnectionPhase("signaling");
    emitDiag("signaling", "Connecting to signaling...");

    if (!signalingUrl_.isEmpty()) {
        // Custom signaling server: use Cloud mode via custom URL
        qDebug() << "ClayNetwork: Using custom signaling:" << signalingUrl_;
        signaling_->setServerUrl(signalingUrl_);
        signaling_->connect();
    } else {
        // Check if this is a LAN code
        QString host;
        uint16_t port;
        QString secret;
        if (isLanCode(networkId)) {
            // A mistyped LAN code fails here, not as a connect to a wrong
            // address or a cloud lookup of a code nobody hosts
            if (!decodeLanCode(networkId, host, port, secret)) {
                qWarning() << "ClayNetwork: Malformed LAN code" << networkId;
                status_ = Error;
                emit statusChanged();
                emit errorOccurred("Invalid LAN code");
                return;
            }
            // Local mode: connect to local signaling server
            qDebug() << "ClayNetwork: Decoded LAN code - connecting to" << host << ":" << port;
            signalingMode_ = Local;
            emit signalingModeChanged();
            connectLocalSignaling();
        } else {
            // Cloud mode: use PeerJS signaling
            qDebug() << "ClayNetwork: Connecting to signaling server as client...";
            signalingMode_ = Cloud;
            emit signalingModeChanged();
            signaling_->connect();
        }
    }
}

void ClayNetwork::leave()
{
    sendGoodbye();
    tearDown();
}

void ClayNetwork::sendGoodbye()
{
    // Without it a peer learns of a clean leave only when its connection
    // times out (#299). Written past the link conditioner, which leave()
    // clears: a goodbye still waiting there would never be sent.
    QJsonObject bye;
    bye["t"] = "y";
    bye["sys"] = "bye";
    const QByteArray utf8 = QJsonDocument(bye).toJson(QJsonDocument::Compact);
    for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
        if (it->there())
            writeToLink(it->link, utf8, false);
}

void ClayNetwork::tearDown()
{
    // Nothing still on the simulated link outlives the network it was for
    conditioner_.clear();
    signalingRetry_.stop();
    livenessCheck_.stop();
    quietProbe_.stop();
    placeCheck_.stop();
    tryEnds_.stop();
    tryAgain_.stop();
    knock_.reset();
    holdMs_ = 0;
    tries_ = 0;
    cutReason_.clear();
    cutMessage_.clear();
    signalId_.clear();
    signalingDown_ = false;
    signalingRetryMs_ = 0;

    // Close all peer connections
    for (const QString &peerId : peers_.keys()) {
        cleanupPeer(peerId);
    }
    peers_.clear();
    nodes_.clear();
    const bool hadAway = !awayNodes_.isEmpty();
    awayNodes_.clear();

    // Clean up signaling
    if (localClient_) {
        localClient_->disconnect();
        localClient_.reset();
    }
    if (localServer_) {
        localServer_->stop();
        localServer_.reset();
    }
    signaling_->disconnect();

    networkId_.clear();
    nodeId_.clear();
    hostId_.clear();
    isHost_ = false;
    connected_ = false;
    status_ = Disconnected;
    connectionPhase_.clear();
    phaseTiming_.clear();
    latency_ = -1;
    stateSeqOut_ = 0;
    stateSeqIn_.clear();
    stateLastMs_.clear();
    stateRecvCount_.clear();
    stateDropCount_.clear();
    keyedOut_.clear();
    keyedIn_.clear();
    keyedFlush_.stop();
    clientTokens_.clear();
    setAcceptingJoins(false);
    session_.reset();
    transit_.clear();
    syncBurst_.stop();
    syncBurstLeft_ = 0;
    objectsOut_.clear();
    const bool hadSession = !replicas_.sessionProperties().isEmpty();

    emit networkIdChanged();
    emit nodeIdChanged();
    emit hostIdChanged();
    emit isHostChanged();
    emit connectedChanged();
    emit statusChanged();
    emit nodeCountChanged();
    emit nodesChanged();
    if (hadAway)
        emit awayNodesChanged();
    emit connectionPhaseChanged();
    emit phaseTimingChanged();
    emit latencyChanged();
    emit peerStatsChanged();
    emit clientTokensChanged();
    emit sessionClockChanged();
    // Without a network no object lives: each despawns, last of all (#306)
    replicas_.reset();
    if (hadSession)
        emit sessionPropertiesChanged();
}

void ClayNetwork::broadcast(const QVariant &data)
{
    QJsonObject msg;
    msg["t"] = "m";  // message
    // Send time on the session clock (#304), delivered as sentAt
    if (session_.valid())
        msg["ts"] = sessionTime();
    msg["d"] = QJsonObject::fromVariantMap(data.toMap());
    QString json = QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact));

    for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
        if (it->takesPart())
            sendToPeer(it.key(), json);
}

void ClayNetwork::broadcastState(const QVariant &data)
{
    QJsonObject msg;
    msg["t"] = "s";  // state
    msg["q"] = static_cast<qint64>(++stateSeqOut_);
    // Send time, so receivers can place the snapshot on the sender's
    // timeline instead of its arrival time (StateInterpolator, #290) - on
    // the session clock, which no NTP adjustment moves (#304)
    msg["ts"] = sessionTime();
    msg["d"] = QJsonObject::fromVariantMap(data.toMap());
    QString json = QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact));

    for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
        if (it->takesPart())
            sendStateToPeer(it.key(), json);
}

void ClayNetwork::broadcastKeyedState(const QVariant &data, const QString &key)
{
    keyedOut_.put(key, data.toMap());
    if (!keyedFlush_.isActive())
        keyedFlush_.start();
}

void ClayNetwork::flushState()
{
    keyedFlush_.stop();
    if (keyedOut_.isEmpty() && objectsOut_.isEmpty())
        return;
    // Keyed batches count on the same sequence as unkeyed states: a
    // receiver compares them per key, so the gaps do no harm
    const double now = sessionTime();
    QList<clay::network::statebatch::Entry> objects;
    for (const auto &e : objectsOut_.take()) {
        const auto *o = replicas_.find(e.first);
        if (o && o->owner == nodeId_)
            objects.append(e);
    }
    QList<quint32> objectSeqs;
    const auto batches = clay::network::statebatch::pack(
        keyedOut_.take(), objects, stateSeqOut_, now,
        clay::network::statebatch::kDatagramBytes - clay::network::statebatch::kRelayHeadroom,
        &objectSeqs);
    // What the owner sent last is what the host serves late joiners
    for (qsizetype i = 0; i < objects.size(); ++i)
        replicas_.sending(objects[i].first, objects[i].second, objectSeqs[i], now);
    for (const QByteArray &batch : batches) {
        const QString json = QString::fromUtf8(batch);
        for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
            if (it->takesPart())
                sendStateToPeer(it.key(), json);
    }
}

void ClayNetwork::sendTo(const QString &nodeId, const QVariant &data)
{
    if (!peers_.contains(nodeId) || !peers_[nodeId].admitted) {
        qWarning() << "ClayNetwork: Unknown peer" << nodeId;
        return;
    }

    QJsonObject msg;
    msg["t"] = "m";
    if (session_.valid())
        msg["ts"] = sessionTime();
    msg["d"] = QJsonObject::fromVariantMap(data.toMap());
    QString json = QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact));
    sendToPeer(nodeId, json);
}

QString ClayNetwork::connectionFingerprints(const QString &nodeId) const
{
    const auto peer = peers_.constFind(nodeId);
    if (peer == peers_.constEnd() || !peer->pc)
        return {};
    QStringList ends;
    for (const auto &description : {peer->pc->localDescription(), peer->pc->remoteDescription()}) {
        const auto fingerprint = description ? description->fingerprint() : std::nullopt;
        // Not isValid(): libdatachannel does not export it from its DLL
        if (!fingerprint || fingerprint->value.empty())
            return {};
        ends << QString::fromStdString(fingerprint->value).toUpper();
    }
    // One side's local is the other's remote
    ends.sort();
    return ends.join(QLatin1Char(' '));
}

// A host that is reached through its relay can get through before the joiner has
// heard of that address from the signaling server, and then stays somebody the
// joiner knows from nowhere. By the time anybody asks, it has been told.
static bool isToldRelay(const rtc::PeerConnection &pc, const rtc::Candidate &there)
{
    const auto told = pc.remoteDescription();
    if (there.type() != rtc::Candidate::Type::PeerReflexive || !told)
        return false;
    const auto all = told->candidates();
    return std::any_of(all.cbegin(), all.cend(), [&there](const rtc::Candidate &one) {
        return one.type() == rtc::Candidate::Type::Relayed
            && one.address() == there.address() && one.port() == there.port();
    });
}

QString ClayNetwork::routeTo(const QString &nodeId) const
{
    const auto peer = peers_.constFind(nodeId);
    if (peer == peers_.constEnd() || !peer->pc)
        return {};
    rtc::Candidate here, there;
    if (!peer->pc->getSelectedCandidatePair(&here, &there))
        return {};
    if (here.type() == rtc::Candidate::Type::Relayed || there.type() == rtc::Candidate::Type::Relayed
        || isToldRelay(*peer->pc, there))
        return QStringLiteral("relay");
    const QHostAddress address(QString::fromStdString(there.address().value_or(std::string())));
    return clay::network::isNearby(address) ? QStringLiteral("local") : QStringLiteral("direct");
}

bool ClayNetwork::relayThrough(const QString &url, const QString &username, const QString &password)
{
    relay_.reset();
    if (!url.isEmpty()) {
        try {
            relay_ = std::make_unique<rtc::IceServer>(url.toStdString());
        } catch (const std::exception &) {
            return false;
        }
        if (relay_->type != rtc::IceServer::Type::Turn) {
            relay_.reset();
            return false;
        }
        relay_->username = username.toStdString();
        relay_->password = password.toStdString();
    }
    askRelay();
    return true;
}

void ClayNetwork::askRelay()
{
    if (relayAsked_)
        relayAsked_->close();
    relayAsked_.reset();
    if (!relay_)
        return;
    rtc::Configuration config;
    config.iceServers.push_back(*relay_);
    relayAsked_ = std::make_shared<rtc::PeerConnection>(config);
    const std::weak_ptr<rtc::PeerConnection> asked = relayAsked_;
    relayAsked_->onLocalCandidate([this, guard = guard_, asked](rtc::Candidate candidate) {
        if (candidate.candidate().find("typ relay") != std::string::npos)
            post(guard, [this, asked]() { relayTold(asked, true); });
    });
    relayAsked_->onGatheringStateChange([this, guard = guard_, asked](rtc::PeerConnection::GatheringState state) {
        if (state == rtc::PeerConnection::GatheringState::Complete)
            post(guard, [this, asked]() { relayTold(asked, false); });
    });
    QTimer::singleShot(attempt::kRelayMs, this, [this, asked]() { relayTold(asked, false); });
    // Nothing is looked for before there is something to connect
    relayAsked_->createDataChannel("relay");
}

void ClayNetwork::relayTold(const std::weak_ptr<rtc::PeerConnection> &asked, bool answers)
{
    // The first of the three that says something
    if (!relayAsked_ || asked.lock() != relayAsked_)
        return;
    relayAsked_->close();
    relayAsked_.reset();
    emit relayAnswered(answers);
}

void ClayNetwork::sendRaw(const QString &nodeId, const QString &json)
{
    // As it is, and counted as the other end counts it (#325)
    if (rs::counts(QJsonDocument::fromJson(json.toUtf8()).object()))
        sendToPeer(nodeId, json);
    else if (peers_.contains(nodeId))
        offerToLink(peers_[nodeId].link, json.toUtf8());
}

void ClayNetwork::holdNode(const QString &nodeId)
{
    if (isHost_ && peers_.contains(nodeId))
        peers_[nodeId].held = true;
}

void ClayNetwork::releaseNode(const QString &nodeId)
{
    if (!isHost_ || !peers_.contains(nodeId) || !peers_[nodeId].held)
        return;
    peers_[nodeId].held = false;
    if (topology_ == Star)
        introduceNode(nodeId);
}

void ClayNetwork::removeNode(const QString &nodeId)
{
    if (!isHost_ || !peers_.contains(nodeId) || !peers_[nodeId].admitted)
        return;
    // Past the link conditioner, like a goodbye: it has no place to come back
    // to, and is not to try (#325)
    writeToLink(peers_[nodeId].link, "{\"t\":\"y\",\"sys\":\"out\"}", false);
    dropPeer(nodeId);
}

QString ClayNetwork::spawnObject(const QString &type, const QVariantMap &props,
                                 const QString &owner, const QString &onOwnerLeft)
{
    if (!connected_)
        return {};
    if (topology_ != Star) {
        emit errorOccurred("Replicated objects need the Star topology");
        return {};
    }
    return replicas_.spawn(type, props, owner,
                           clay::network::replica::ownerLeftFrom(onOwnerLeft));
}

bool ClayNetwork::despawnObject(const QString &id)
{
    return replicas_.despawn(id);
}

bool ClayNetwork::setObjectOwner(const QString &id, const QString &owner)
{
    return replicas_.setOwner(id, owner);
}

void ClayNetwork::sendObjectState(const QString &id, const QVariant &data)
{
    const auto *o = replicas_.find(id);
    if (!o || o->owner != nodeId_)
        return;
    objectsOut_.put(id, data.toMap());
    if (!keyedFlush_.isActive())
        keyedFlush_.start();
}

void ClayNetwork::settleObjectState(const QString &id, const QVariant &data)
{
    // Queued lossy states of it go first, so the settled one is the newest
    flushState();
    const QVariantMap map = data.toMap();
    const quint32 seq = ++stateSeqOut_;
    const double now = sessionTime();
    if (!replicas_.sending(id, map, seq, now))
        return;
    const QJsonObject op = clay::network::replica::stateOp(id, map, seq, now);
    if (isHost_) {
        QJsonObject relayed = op;
        relayed["by"] = nodeId_;
        const QString json = QString::fromUtf8(QJsonDocument(relayed).toJson(QJsonDocument::Compact));
        for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
            if (it->admitted)
                sendToPeer(it.key(), json);
    } else if (peers_.contains(hostId_) && peers_[hostId_].admitted) {
        sendJson(hostId_, op);
    }
}

bool ClayNetwork::setSessionProperty(const QString &name, const QVariant &value)
{
    // A JS object or array arrives as a QJSValue, which JSON makes null (#375)
    return replicas_.setSessionProperty(name, clay::network::plainVariant(value));
}

QVariantList ClayNetwork::objects() const
{
    QVariantList list;
    for (const auto &o : replicas_.objects())
        list.append(o.toMap());
    return list;
}

QVariantMap ClayNetwork::objectInfo(const QString &id) const
{
    const auto *o = replicas_.find(id);
    return o ? o->toMap() : QVariantMap();
}

int ClayNetwork::objectSequenceEntries() const
{
    return replicas_.trackedKeys();
}

void ClayNetwork::onSignalingConnected(const QString &peerId)
{
    qDebug() << "ClayNetwork: Signaling connected, peerId:" << peerId << "isHost:" << isHost_;
    signalId_ = peerId;

    if (cutOff()) {
        // A node that comes back keeps its own id (#325)
        setupPeerConnection(kTry, hostId_, true);
        return;
    }

    if (signalingDown_) {
        // Back under the id the network knows us by: nothing to set up again
        signalingDown_ = false;
        signalingRetryMs_ = 0;
        signalingRetry_.stop();
        emitDiag("signaling", "Signaling restored");
        setAcceptingJoins(isHost_);
        return;
    }

    nodeId_ = peerId;
    emit nodeIdChanged();

    qint64 signalingMs = phaseTimer_.elapsed();
    phaseTiming_["signaling"] = signalingMs;
    emit phaseTimingChanged();
    emitDiag("signaling", QString("Signaling ready (%1ms)").arg(signalingMs));

    if (isHost_) {
        // Host is ready, announce network
        hostId_ = nodeId_;
        emit hostIdChanged();
        connected_ = true;
        status_ = Connected;
        setAcceptingJoins(true);
        setConnectionPhase("");
        phaseTiming_["total"] = signalingMs;
        emit phaseTimingChanged();
        emit connectedChanged();
        emit statusChanged();
        replicas_.start(nodeId_, hostId_, true);
        emit roomCreated(networkId_);
        qDebug() << "ClayNetwork: Hosting network" << networkId_;
    } else {
        // Client: initiate connection to host
        setConnectionPhase("ice");
        iceStartMs_ = phaseTimer_.elapsed();
        // Over the embedded LAN signaling the host registers as "HOST"; over a
        // PeerJS server (the public one or a custom signalingUrl) it registers
        // with the network code - the same id the host reports as its nodeId
        hostId_ = localClient_ ? QStringLiteral("HOST") : networkId_;
        emit hostIdChanged();
        qDebug() << "ClayNetwork: Client connected to signaling, now connecting to host:" << hostId_;
        setupPeerConnection(hostId_, hostId_, true);
    }
}

void ClayNetwork::onSignalingOffer(const QString &fromId, const QString &sdp, const QString &connectionId)
{
    qDebug() << "ClayNetwork: Received offer from" << fromId << "connectionId:" << connectionId;

    if (!isHost_) {
        qWarning() << "ClayNetwork: Non-host received offer, ignoring";
        return;
    }

    // Every join has an id of its own, and so has every try to come back
    // (#325). Another offer in the name of a node that is in, or away, or from
    // where one has come back would take its place. Nor is a joiner called what
    // this file calls a try.
    const PeerConn *known = peerAt(fromId);
    if (fromId == kTry || (known && known->admitted) || (peers_.contains(fromId) && peers_[fromId].admitted)) {
        qWarning() << "ClayNetwork: Offer under an id that is taken, ignoring" << fromId;
        return;
    }

    // Joiners still in the handshake hold a place too. For each node that is
    // away one more is heard: it may be that one, and says so in its hello.
    const auto away = std::count_if(peers_.cbegin(), peers_.cend(),
                                    [](const PeerConn &p) { return p.awaySinceMs >= 0; });
    if (peers_.size() - away + 1 >= maxNodes_ && !peers_.contains(fromId)) {
        qWarning() << "ClayNetwork: Max nodes reached, rejecting" << fromId;
        emitDiag("signaling", QString("Rejected %1 (network full)").arg(fromId.left(8)));
        // Send rejection
        if (signalingMode_ == Local && localClient_) {
            localClient_->sendReject(fromId, connectionId);
        } else {
            signaling_->sendReject(fromId, connectionId);
        }
        return;
    }

    emitDiag("ice", QString("Offer from %1, negotiating...").arg(fromId.left(8)));
    setupPeerConnection(fromId, fromId, false);

    if (peers_.contains(fromId) && peers_[fromId].pc) {
        // For the answer and the candidates
        const LinkPtr link = peers_[fromId].link;
        link->connectionId = connectionId;
        try {
            peers_[fromId].pc->setRemoteDescription(rtc::Description(sdp.toStdString(), rtc::Description::Type::Offer));
        } catch (const std::exception &e) {
            brokenMessage(link, "offer", e);
            return;
        }
        // One that never gets through does not keep its place (#796)
        QTimer::singleShot(attempt::kJoinerMs, this, [this, link]() {
            const PeerConn *peer = peerOf(link);
            if (peer && !peer->ready)
                neverConnected(link->peer, attempt::noConnection(), QString());
        });
    }
}

void ClayNetwork::onSignalingAnswer(const QString &fromId, const QString &sdp)
{
    qDebug() << "ClayNetwork: Received answer from" << fromId;

    const PeerConn *peer = peerAt(fromId);
    if (!peer)
        return;
    try {
        peer->pc->setRemoteDescription(rtc::Description(sdp.toStdString(), rtc::Description::Type::Answer));
    } catch (const std::exception &e) {
        brokenMessage(peer->link, "answer", e);
    }
}

void ClayNetwork::onSignalingCandidate(const QString &fromId, const QString &candidate, const QString &mid)
{
    const PeerConn *peer = peerAt(fromId);
    if (!peer)
        return;
    try {
        peer->pc->addRemoteCandidate(rtc::Candidate(candidate.toStdString(), mid.toStdString()));
    } catch (const std::exception &e) {
        brokenMessage(peer->link, "candidate", e);
    }
}

void ClayNetwork::brokenMessage(LinkPtr link, const char *what, const std::exception &error)
{
    qWarning() << "ClayNetwork: Ignoring a broken" << what << "from" << link->address << "-" << error.what();
    // Whoever is connected needs the server no more, and need not be the one
    // who said it there
    const PeerConn *peer = peerOf(link);
    if (!peer || peer->ready)
        return;
    // A host says nothing of it: anybody can send it one
    if (isHost_)
        cleanupPeer(link->peer);
    else
        peerGone(link->peer, hostloss::connectionLost(), QString());
}

void ClayNetwork::onSignalingError(const QString &error)
{
    if (cutOff()) {
        idTaken_ = false;
        tryFailed(error);
        return;
    }
    if (signalingDown_) {
        // A reconnect that did not get through - the server may still hold
        // our old id for a while (ID-TAKEN) or be unreachable: try again
        idTaken_ = false;
        emitDiag("signaling", QString("Reconnect failed: %1").arg(error));
        scheduleSignalingRetry();
        return;
    }
    qWarning() << "ClayNetwork: Signaling error:" << error;
    // The network stands without the server. When the connection to it is lost,
    // that is said by onSignalingDisconnected.
    if (connected_) {
        idTaken_ = false;
        return;
    }
    status_ = Error;
    emit statusChanged();
    emit attemptFailed(std::exchange(idTaken_, false) ? attempt::codeTaken() : attempt::noServer(), error);
    emit errorOccurred(error);
}

void ClayNetwork::onSignalingPeerMissing(const QString &peerId)
{
    if (cutOff()) {
        // Its own signaling may be down as well, so it can be back in a moment
        if (peerId == hostId_ && peers_.contains(kTry) && !peers_[kTry].ready)
            tryFailed(QStringLiteral("the host is not at the signaling server"));
        return;
    }
    // Once connected nobody needs the server to reach the other
    if (peers_.contains(peerId) && !peers_[peerId].ready)
        neverConnected(peerId, attempt::nobodyThere(), QStringLiteral("Nobody hosts a network with this code"));
}

void ClayNetwork::onSignalingRejected(const QString &reason)
{
    // A full native host refuses at signaling, a full browser host on the
    // data channel: either way the joiner hears joinRefused("refused")
    if (cutOff())
        tryFailed(reason);
    if (isHost_ || status_ != Connecting)
        return;
    refusedByHost(hs::refused(), reason);
}

void ClayNetwork::onSignalingDisconnected()
{
    qWarning() << "ClayNetwork: Signaling connection lost";
    emitDiag("signaling", "Signaling connection lost");
    if (cutOff()) {
        // Each try has a connection of its own to the server
        tryFailed(QStringLiteral("the signaling connection was lost"));
        return;
    }
    if (signalingDown_) {
        // A reconnect got as far as OPEN and dropped again
        scheduleSignalingRetry();
        return;
    }
    // The network goes on over the data channels; only a joiner that is
    // still to come needs the server, so get back to it under the same id
    const bool inNetwork = connected_ || status_ == Connecting;
    if (inNetwork && !nodeId_.isEmpty()) {
        signalingDown_ = true;
        setAcceptingJoins(false);
        scheduleSignalingRetry();
    }
    emit signalingLost();
}

void ClayNetwork::scheduleSignalingRetry()
{
    if (!signalingDown_ || signalingRetry_.isActive())
        return;
    signalingRetryMs_ = signalingRetryMs_ == 0
        ? kSignalingRetryFirstMs : qMin(signalingRetryMs_ * 2, kSignalingRetryMaxMs);
    signalingRetry_.start(signalingRetryMs_);
}

void ClayNetwork::retrySignaling()
{
    if (!signalingDown_)
        return;
    if (conditioner_.dropSignaling()) {
        emitDiag("signaling", "Signaling server unreachable (link conditioner)");
        scheduleSignalingRetry();
        return;
    }
    emitDiag("signaling", QString("Reconnecting to signaling as %1").arg(signalId_));
    signaling_->connect(signalId_);
}

ClayNetwork::PeerConn *ClayNetwork::peerOf(const LinkPtr &link)
{
    if (!link)
        return nullptr;
    const auto peer = peers_.find(link->peer);
    return peer != peers_.end() && peer->link == link ? &*peer : nullptr;
}

ClayNetwork::PeerConn *ClayNetwork::peerAt(const QString &address)
{
    for (PeerConn &peer : peers_)
        if (peer.link && peer.pc && peer.link->address == address)
            return &peer;
    return nullptr;
}

void ClayNetwork::setupPeerConnection(const QString &peerId, const QString &address, bool isOfferer)
{
    qDebug() << "ClayNetwork: Setting up peer connection to" << peerId << (isOfferer ? "(offerer)" : "(answerer)");

    rtc::Configuration config;

    // Configure ICE servers
    if (iceServers_.isEmpty()) {
        // Default: two STUN servers for fallback
        config.iceServers.emplace_back("stun:stun.l.google.com:19302");
        config.iceServers.emplace_back("stun:stun1.l.google.com:19302");
    } else {
        for (const QVariant &entry : iceServers_) {
            if (entry.typeId() == QMetaType::QString) {
                config.iceServers.emplace_back(entry.toString().toStdString());
            } else if (entry.typeId() == QMetaType::QVariantMap) {
                QVariantMap obj = entry.toMap();
                QString urls = obj["urls"].toString();
                QString username = obj.value("username").toString();
                QString credential = obj.value("credential").toString();
                if (!urls.isEmpty()) {
                    rtc::IceServer server(urls.toStdString());
                    if (!username.isEmpty()) {
                        server.username = username.toStdString();
                        server.password = credential.toStdString();
                    }
                    config.iceServers.emplace_back(std::move(server));
                }
            }
        }
    }

    if (relay_)
        config.iceServers.push_back(*relay_);

    emitDiag("ice", QString("ICE config: %1 server(s)").arg(config.iceServers.size()));

    auto pc = std::make_shared<rtc::PeerConnection>(config);
    qDebug() << "ClayNetwork: PeerConnection created";

    const auto link = std::make_shared<Link>(Link{peerId, address, {}});
    PeerConn &peer = peers_[peerId];
    peer.link = link;
    peer.pc = pc;
    peer.ready = false;
    peer.admitted = false;
    peer.held = false;
    peer.refused = false;

    // The name of the peer is read on the Qt thread, as it can become another
    // one there (#325)
    pc->onStateChange([this, guard = guard_, peerId, link](rtc::PeerConnection::State state) {
        qDebug() << "ClayNetwork: Peer" << peerId << "state:" << static_cast<int>(state);

        static const char* stateNames[] = {
            "New", "Connecting", "Connected", "Disconnected", "Failed", "Closed"
        };
        int idx = static_cast<int>(state);
        const char* name = (idx >= 0 && idx <= 5) ? stateNames[idx] : "Unknown";

        if (state == rtc::PeerConnection::State::Closed)
            CLAY_NETWORK_CLOSE_HOOK(this);
        post(guard, [this, link, state, name]() {
            emitDiag("ice", QString("Peer %1: %2").arg(link->peer.left(8), name));

            // Disconnected can recover, so it is not a leave: a peer that
            // stays unreachable leaves its pings unanswered and is dropped
            // after the grace period (#299)
            if (state == rtc::PeerConnection::State::Failed ||
                state == rtc::PeerConnection::State::Closed) {
                // Not that of an earlier try under the same id
                if (peerOf(link))
                    peerGone(link->peer, hostloss::connectionLost(),
                             QStringLiteral("The connection to the host failed"));
            }
        });
    });

    pc->onGatheringStateChange([this, guard = guard_, peerId](rtc::PeerConnection::GatheringState state) {
        if (state == rtc::PeerConnection::GatheringState::Complete) {
            post(guard, [this, peerId]() {
                emitDiag("ice", QString("ICE gathering complete for %1").arg(peerId.left(8)));
            });
        }
    });

    // Signaling and peers_ belong to the Qt thread: the description and the
    // candidates hop over to it, in the order they came
    pc->onLocalDescription([this, guard = guard_, peerId, link, isOfferer](rtc::Description desc) {
        QString sdp = QString::fromStdString(std::string(desc));
        qDebug() << "ClayNetwork: Local description generated, type:" << (isOfferer ? "offer" : "answer") << "for peer:" << peerId;
        post(guard, [this, link, isOfferer, sdp]() {
            // A try that is over has nothing to say at the server
            if (!peerOf(link))
                return;
            const QString address = link->address;
            if (isOfferer) {
                qDebug() << "ClayNetwork: Sending offer to" << address;
                if (signalingMode_ == Local && localClient_) {
                    localClient_->sendOffer(address, sdp);
                } else {
                    signaling_->sendOffer(address, sdp);
                }
            } else {
                const QString connectionId = link->connectionId;
                qDebug() << "ClayNetwork: Sending answer to" << address << "with connectionId:" << connectionId;
                if (signalingMode_ == Local && localClient_) {
                    localClient_->sendAnswer(address, sdp, connectionId);
                } else {
                    signaling_->sendAnswer(address, sdp, connectionId);
                }
            }
        });
    });

    pc->onLocalCandidate([this, guard = guard_, link](rtc::Candidate candidate) {
        QString candidateStr = QString::fromStdString(candidate.candidate());
        // Parse candidate type for diagnostics
        QString candidateType = "unknown";
        if (candidateStr.contains("typ host")) candidateType = "host";
        else if (candidateStr.contains("typ srflx")) candidateType = "srflx";
        else if (candidateStr.contains("typ relay")) candidateType = "relay";
        else if (candidateStr.contains("typ prflx")) candidateType = "prflx";

        const QString mid = QString::fromStdString(candidate.mid());
        post(guard, [this, link, candidateType, candidateStr, mid]() {
            if (!peerOf(link))
                return;
            emitDiag("ice", QString("Candidate: %1 (%2)").arg(candidateType, link->peer.left(8)));
            if (signalingMode_ == Local && localClient_)
                localClient_->sendCandidate(link->address, candidateStr, mid);
            else
                signaling_->sendCandidate(link->address, candidateStr, mid, link->connectionId);
        });
    });

    pc->onDataChannel([this, guard = guard_, peerId, link](std::shared_ptr<rtc::DataChannel> dc) {
        qDebug() << "ClayNetwork: Data channel received from" << peerId
                 << QString::fromStdString(dc->label());
        // The channel's callbacks are set up right here, on this thread -
        // with the object held alive while that happens
        std::lock_guard<std::recursive_mutex> lock(guard->mutex);
        if (!guard->owner)
            return;
        if (dc->label() == "state")
            setupStateChannel(link, dc);
        else
            setupDataChannel(link, dc);
    });

    if (isOfferer) {
        qDebug() << "ClayNetwork: Creating data channels as offerer";
        auto dc = pc->createDataChannel("data");
        setupDataChannel(link, dc);
        // State channel: unordered, no retransmits - stale positions are
        // dropped by the network instead of delaying fresh ones.
        rtc::DataChannelInit stateInit;
        stateInit.reliability.unordered = true;
        stateInit.reliability.maxRetransmits = 0;
        auto dcState = pc->createDataChannel("state", stateInit);
        setupStateChannel(link, dcState);
    }

    qDebug() << "ClayNetwork: Peer connection setup complete for" << peerId;
}

// The offerer calls setupDataChannel/setupStateChannel on the Qt thread; the
// answerer gets them from pc->onDataChannel on libdatachannel's thread. The
// callbacks have to be registered right there (libdatachannel fires onOpen
// synchronously after onDataChannel returns), but peers_ belongs to the Qt
// thread, so the bookkeeping hops over like every other callback (#292).
void ClayNetwork::assignChannel(const LinkPtr &link, std::shared_ptr<rtc::DataChannel> dc, bool isState)
{
    auto assign = [this, link, dc, isState]() {
        PeerConn *peer = peerOf(link);
        if (!peer)
            return;
        if (isState)
            peer->dcState = dc;
        else
            peer->dc = dc;
    };
    if (QThread::currentThread() == thread())
        assign();
    else
        post(guard_, assign);
}

void ClayNetwork::setupDataChannel(const LinkPtr &link, std::shared_ptr<rtc::DataChannel> dc)
{
    assignChannel(link, dc, false);

    dc->onOpen([this, guard = guard_, link]() {
        post(guard, [this, link]() {
            const QString peerId = link->peer;
            qDebug() << "ClayNetwork: Data channel open with" << peerId;
            if (!peerOf(link))
                return;
            PeerConn &peer = *peerOf(link);
            peer.ready = true;
            peer.lastHeardMs = clock_.elapsed();

            // The peer is no node yet: the joiner says hello, the host
            // waits for it (#323) - and refuses a joiner that never does
            if (isHost_) {
                QTimer::singleShot(hs::kTimeoutMs, this, [this, link]() {
                    const PeerConn *silent = peerOf(link);
                    if (!silent || silent->admitted || silent->refused)
                        return;
                    const auto v = hs::judgeHello(QJsonObject(), wireVersion_, appId_, password_);
                    refuseJoiner(link->peer, v.reason, v.message);
                });
            } else if (peerId == kTry) {
                sendHelloAgain();
            } else if (!connected_) {
                phaseTiming_["ice"] = phaseTimer_.elapsed() - iceStartMs_;
                phaseTiming_["datachannel"] = 0;
                emit phaseTimingChanged();
                emitDiag("datachannel", QString("Data channel open (%1ms), saying hello")
                         .arg(phaseTimer_.elapsed()));
                setConnectionPhase("handshake");
                handshakeStartMs_ = phaseTimer_.elapsed();
                saidToken_ = clientToken_;
                sendJson(peerId, hs::hello(wireVersion_, appId_, password_, clientToken_));
            }
        });
    });

    dc->onMessage([this, guard = guard_, link](auto message) {
        if (std::holds_alternative<std::string>(message)) {
            post(guard, [this, link, text = std::get<std::string>(message)]() {
                handleDataChannelMessage(link, text, false);
            });
        } else if (std::holds_alternative<rtc::binary>(message)) {
            // Handle binary messages (from PeerJS JSON mode)
            const auto& bytes = std::get<rtc::binary>(message);
            std::string str(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            post(guard, [this, link, str]() { handleDataChannelMessage(link, str, false); });
        }
    });

    dc->onClosed([this, guard = guard_, link]() {
        post(guard, [link]() {
            qDebug() << "ClayNetwork: Data channel closed with" << link->peer;
        });
    });
}

void ClayNetwork::setupStateChannel(const LinkPtr &link, std::shared_ptr<rtc::DataChannel> dc)
{
    assignChannel(link, dc, true);

    dc->onOpen([this, guard = guard_, link]() {
        post(guard, [this, link]() {
            if (PeerConn *peer = peerOf(link)) {
                peer->stateReady = true;
                emitDiag("datachannel", QString("State channel open (%1)").arg(link->peer.left(8)));
            }
        });
    });

    dc->onMessage([this, guard = guard_, link](auto message) {
        if (std::holds_alternative<std::string>(message)) {
            post(guard, [this, link, text = std::get<std::string>(message)]() {
                handleDataChannelMessage(link, text, true);
            });
        } else if (std::holds_alternative<rtc::binary>(message)) {
            const auto& bytes = std::get<rtc::binary>(message);
            std::string str(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            post(guard, [this, link, str]() { handleDataChannelMessage(link, str, true); });
        }
    });

    dc->onClosed([this, guard = guard_, link]() {
        post(guard, [this, link]() {
            if (PeerConn *peer = peerOf(link))
                peer->stateReady = false;
        });
    });
}

void ClayNetwork::sendToPeer(const QString &peerId, const QString &message)
{
    const auto peer = peers_.find(peerId);
    if (peer == peers_.end())
        return;
    const QByteArray utf8 = message.toUtf8();
    if (!peer->key.isEmpty())
        peer->delivery.sent(utf8);
    offerToLink(peer->link, utf8);
}

void ClayNetwork::offerToLink(const LinkPtr &link, const QByteArray &utf8)
{
    if (link)
        conditioner_.offer(clay::network::LinkConditioner::Outgoing, false, utf8.size(),
                           [this, link, utf8]() { writeToLink(link, utf8, false); });
}

void ClayNetwork::sendStateToPeer(const QString &peerId, const QString &message)
{
    if (!peers_.contains(peerId) || !peers_[peerId].link)
        return;
    const PeerConn &peer = peers_[peerId];
    // Prefer the lossy state channel; fall back to the reliable one while the
    // state channel is still negotiating (or when a peer doesn't offer one).
    const bool lossy = peer.stateReady && peer.dcState && peer.dcState->isOpen();
    const QByteArray utf8 = message.toUtf8();
    conditioner_.offer(clay::network::LinkConditioner::Outgoing, lossy, utf8.size(),
                       [this, link = peer.link, utf8, lossy]() { writeToLink(link, utf8, lossy); });
}

void ClayNetwork::writeToLink(const LinkPtr &link, const QByteArray &utf8, bool stateChannel)
{
    // What was held up on a connection that is gone does not go over the next
    // one (#325)
    if (!peerOf(link))
        return;
    PeerConn &peer = *peerOf(link);
    const auto &dc = stateChannel ? peer.dcState : peer.dc;
    if (!dc || !dc->isOpen())
        return;
    // Send as binary (bytes) for PeerJS JSON mode compatibility
    std::vector<std::byte> bytes(utf8.size());
    std::memcpy(bytes.data(), utf8.constData(), utf8.size());
    // isOpen() can still say yes when the peer's side is already gone, and
    // libdatachannel then throws (EPIPE, ECONNRESET) - out of ~ClayNetwork's
    // goodbye that is std::terminate (#357). The message is lost like any
    // other to a peer that left; the liveness check notices the peer.
    try {
        dc->send(bytes);
    } catch (const std::exception &e) {
        qWarning() << "ClayNetwork: Sending to" << link->peer << "failed:" << e.what();
        return;
    }
    if (stateChannel)
        peer.stateSent++;
    else
        peer.msgSent++;
    peer.bytesSent += utf8.size();
}

void ClayNetwork::handleDataChannelMessage(const LinkPtr &link, const std::string &message,
                                           bool stateChannel)
{
    conditioner_.offer(clay::network::LinkConditioner::Incoming, stateChannel,
                       qsizetype(message.size()),
                       [this, link, message, stateChannel]() {
                           if (peerOf(link))
                               processMessage(link->peer, message, stateChannel);
                       });
}

void ClayNetwork::processMessage(const QString &fromId, const std::string &message,
                                 bool stateChannel)
{
    if (peers_.contains(fromId)) {
        peers_[fromId].msgRecv++;
        peers_[fromId].bytesRecv += message.size();
        peers_[fromId].unansweredSinceMs = -1;
        peers_[fromId].lastHeardMs = clock_.elapsed();
    }

    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(message));
    if (!doc.isObject()) {
        return;
    }

    QJsonObject obj = doc.object();
    QString type = obj["t"].toString();

    // Nothing but the handshake passes before it is done (#323). A state
    // that overtook the host's welcome on the unordered channel is no
    // answer to the hello: it is dropped, not judged.
    if (peers_.contains(fromId) && !peers_[fromId].admitted) {
        if (!stateChannel)
            handshakeMessage(fromId, obj);
        return;
    }

    // Which of the reliable messages have got through, both ways (#325)
    if (peers_.contains(fromId) && !peers_[fromId].key.isEmpty()) {
        PeerConn &peer = peers_[fromId];
        if (obj.contains("n") && (type == "p" || type == "P"))
            peer.delivery.confirm(qint64(obj["n"].toDouble(-1)));
        else if (!stateChannel && rs::counts(obj) && peer.delivery.took(qint64(message.size())))
            sendPing(fromId);
    }

    // Handle ping/pong (not relayed)
    if (type == "p") {
        // Respond with pong, echo timestamp and add our session time - the
        // host's is what a joiner syncs its clock to (#304)
        QJsonObject pong;
        pong["t"] = "P";
        pong["ts"] = obj["ts"];
        if (session_.valid())
            pong["st"] = sessionTime();
        sendJson(fromId, withCount(fromId, pong));
        return;
    }
    if (type == "P") {
        // Pong received, calculate RTT
        const double sentTs = obj["ts"].toDouble();
        const double now = localMs();
        int rtt = static_cast<int>(now - sentTs);
        if (!isHost_ && fromId == hostId_ && obj.contains("st")) {
            const bool wasSynced = session_.synced();
            session_.sample(sentTs, obj["st"].toDouble(), now);
            if (!wasSynced && session_.synced())
                emitDiag("datachannel", QString("Session clock synced (fastest round trip %1 ms)")
                         .arg(session_.bestRtt(), 0, 'f', 1));
            emit sessionClockChanged();
        }
        if (peers_.contains(fromId)) {
            int prev = peers_[fromId].latency;
            // Exponential moving average (70/30)
            peers_[fromId].latency = (prev < 0) ? rtt : static_cast<int>(prev * 0.7 + rtt * 0.3);

            // Update best latency across all peers
            int best = -1;
            for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it) {
                if (it->latency >= 0 && (best < 0 || it->latency < best))
                    best = it->latency;
            }
            if (latency_ != best) {
                latency_ = best;
                emit latencyChanged();
            }
            emit peerStatsChanged();
            emit syncStatsChanged();
        }
        return;
    }

    // Handle rejection from host
    if (type == "R") {
        QString reason = obj["r"].toString();
        emit errorOccurred(reason.isEmpty() ? "Connection rejected" : reason);
        return;
    }

    // A peer that leaves says so (#299)
    if (type == "y" && obj["sys"].toString() == "bye") {
        peerGone(fromId, hostloss::hostLeft(), QStringLiteral("The host left the network"));
        return;
    }

    // The host has ended this connection, and there is no coming back (#325)
    if (type == "y" && obj["sys"].toString() == "out") {
        if (!isHost_ && fromId == hostId_) {
            peers_[hostId_].key.clear();
            peerGone(hostId_, hostloss::connectionLost(),
                     QStringLiteral("The connection to the host failed"));
        }
        return;
    }

    // Roster updates from the host (Star topology)
    if (type == "y") {
        handleSystemMessage(obj);
        return;
    }

    // Held: a message is the host's own business, anything else is not taken
    const bool held = peers_.contains(fromId) && peers_[fromId].held;
    if (held && type != "m")
        return;

    // An object operation (#306): the table judges where it came from and
    // who sent it, and the host sends it on itself - never relayed as is
    if (type == "o") {
        replicas_.receiveOp(fromId, obj);
        return;
    }

    QJsonObject dataObj = obj["d"].toObject();
    QVariant data = dataObj.toVariantMap();

    // The link vouches for the sender, not the message: only the host's
    // relay may name another node, and that node must be in the roster
    QString actualFromId = clay::network::attributeSender(
        fromId, obj["from"].toString(), isHost_, hostId_, nodes_);
    if (actualFromId.isEmpty()) {
        emitDiag("datachannel", QString("Dropped message over %1 from unknown node %2")
                 .arg(fromId.left(8), obj["from"].toString().left(8)));
        return;
    }

    // State updates carry a per-sender sequence number; the state channel
    // is unordered, so anything at or behind the newest accepted seq is
    // stale and gets dropped instead of rewinding the entity.
    if (type == "s" && obj.contains("q")) {
        auto seq = static_cast<quint32>(obj["q"].toDouble());
        if (stateSeqIn_.contains(actualFromId)
            && seq <= stateSeqIn_.value(actualFromId)) {
            stateDropCount_[actualFromId]++;
            return;
        }
        stateSeqIn_[actualFromId] = seq;
    }
    if (type == "s") {
        stateRecvCount_[actualFromId]++;
        stateLastMs_[actualFromId] = clock_.elapsed();
        if (peers_.contains(fromId))
            peers_[fromId].stateRecv++;
    }

    // A batch of keyed states (#302): each entry is sequenced on its own
    // key, so one that overtook another of a different key stays
    struct Keyed { QString key; QVariant data; };
    QList<Keyed> keyed;
    // Object entries (#306) the table took, and all there were
    int objectsTaken = 0;
    QJsonArray objectEntries;
    if (type == "b") {
        const qint64 now = clock_.elapsed();
        const auto seq = static_cast<quint32>(obj["q"].toDouble());
        const double sentAt = obj.contains("ts") ? obj["ts"].toDouble() : -1.0;
        keyedIn_.batch(actualFromId, qint64(message.size()));
        for (const auto &v : obj["e"].toArray()) {
            const QJsonObject e = v.toObject();
            if (e.contains("o")) {
                // Only its owner's, over a link that passed the handshake
                objectEntries.append(e);
                if (replicas_.receiveState(fromId, actualFromId, e["o"].toString(), seq,
                                           e["d"].toObject().toVariantMap(), sentAt, now))
                    objectsTaken++;
                continue;
            }
            const QString key = e["k"].toString();
            if (keyedIn_.accept(actualFromId, key, seq, now))
                keyed.append({key, e["d"].toObject().toVariantMap()});
        }
        if (peers_.contains(fromId))
            peers_[fromId].stateRecv++;
        if (keyed.isEmpty() && objectsTaken == 0)
            return;
        stateLastMs_[actualFromId] = now;
    }

    // A host that relays nothing still relays objects: every node sees an
    // object, whoever owns it (#306)
    if (isHost_ && !autoRelay_ && topology_ == Star && objectsTaken > 0) {
        QJsonObject objectsOnly = obj;
        objectsOnly["e"] = objectEntries;
        objectsOnly["from"] = fromId;
        const QString relayJson = QString::fromUtf8(QJsonDocument(objectsOnly).toJson(QJsonDocument::Compact));
        for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
            if (it.key() != fromId && it->takesPart())
                sendStateToPeer(it.key(), relayJson);
    }

    // Host in Star topology: relay to other peers
    if (isHost_ && autoRelay_ && topology_ == Star && !held) {
        // Add "from" field and relay to all OTHER peers; state goes over
        // the lossy channel, messages stay reliable
        obj["from"] = fromId;
        QString relayJson = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it) {
            if (it.key() == fromId || !it->takesPart())
                continue;
            if (type == "s" || type == "b")
                sendStateToPeer(it.key(), relayJson);
            else
                sendToPeer(it.key(), relayJson);
        }
    }

    // Emit signal to application
    const double sentAt = obj.contains("ts") ? obj["ts"].toDouble() : -1.0;
    if (type == "s" || type == "b")
        transit_.note(actualFromId, sentAt, localMs());
    if (type == "m") {
        emit messageReceived(actualFromId, data, sentAt);
    } else if (type == "s") {
        emit stateReceived(actualFromId, data, sentAt, QString());
    } else if (type == "b") {
        for (const Keyed &k : keyed)
            emit stateReceived(actualFromId, k.data, sentAt, k.key);
    }
}

void ClayNetwork::sendJson(const QString &peerId, const QJsonObject &msg)
{
    const QByteArray utf8 = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    if (rs::counts(msg))
        sendToPeer(peerId, QString::fromUtf8(utf8));
    else if (peers_.contains(peerId))
        offerToLink(peers_[peerId].link, utf8);
}

void ClayNetwork::handshakeMessage(const QString &fromId, const QJsonObject &obj)
{
    if (isHost_) {
        if (peers_[fromId].refused)
            return;
        if (obj.contains("re")) {
            takeBack(fromId, obj);
            return;
        }
        auto v = hs::judgeHello(obj, wireVersion_, appId_, password_);
        // It was heard because it might have been one of those who are away
        if (v.ok() && nodes_.size() + 1 >= maxNodes_)
            v = {hs::refused(), hs::networkFull()};
        if (v.ok())
            admitJoiner(fromId, obj["tok"].toString());
        else
            refuseJoiner(fromId, v.reason, v.message);
        return;
    }
    if (fromId == kTry) {
        welcomedBack(obj);
        return;
    }
    // A joiner has one link, the one to the host
    if (fromId != hostId_)
        return;
    const auto v = hs::judgeReply(obj, hostId_, wireVersion_);
    if (v.ok()) {
        if (obj.contains("st"))
            session_.seed(obj["st"].toDouble(), localMs());
        peers_[hostId_].key = obj["key"].toString();
        holdMs_ = obj["hold"].toInt();
        joinedHost();
    } else
        refusedByHost(v.reason, v.message);
}

void ClayNetwork::admitJoiner(const QString &peerId, const QString &clientToken)
{
    PeerConn &peer = peers_[peerId];
    peer.admitted = true;
    peer.lastHeardMs = clock_.elapsed();
    clientTokens_[peerId] = clientToken;
    emit clientTokensChanged();
    emitDiag("datachannel", QString("Admitted %1").arg(peerId.left(8)));
    // The welcome goes first: the joiner takes nothing else before it
    QJsonObject welcome = hs::welcome(nodeId_, wireVersion_, sessionTime());
    if (holdTime_ > 0 && topology_ == Star) {
        // For when it has to come back (#325)
        peer.key = rs::makeKey();
        welcome["key"] = peer.key;
        welcome["hold"] = holdTime_;
    }
    sendJson(peerId, welcome);
    if (gracePeriod_ > 0 && !quietProbe_.isActive())
        quietProbe_.start();

    nodes_.append(peerId);
    emit nodeCountChanged();
    emit nodesChanged();
    emit playerJoined(peerId);

    // Star topology: the host owns the roster - tell the new node about
    // everyone and everyone about the new node, so joiners can see each
    // other despite only connecting to us.
    if (topology_ == Star && peers_.contains(peerId) && !peers_[peerId].held)
        introduceNode(peerId);
}

void ClayNetwork::introduceNode(const QString &peerId)
{
    sendRosterTo(peerId);
    QJsonObject joined;
    joined["t"] = "y";
    joined["sys"] = "node_joined";
    joined["nodeId"] = peerId;
    hostBroadcastSystem(joined, peerId);
    // Every live object and the session properties, before anything
    // that happens to them later (#306)
    replicas_.admitted(peerId);
}

void ClayNetwork::refuseJoiner(const QString &peerId, const QString &reason,
                               const QString &message)
{
    PeerConn &peer = peers_[peerId];
    peer.refused = true;
    qWarning() << "ClayNetwork: Refused" << peerId << "-" << message;
    emitDiag("datachannel", QString("Refused %1: %2").arg(peerId.left(8), message));
    QJsonObject refusal = hs::refusal({reason, message});
    sendJson(peerId, refusal);
    // Closed once the refusal is out; a new connection under the same id
    // is not this one
    QTimer::singleShot(hs::kCloseDelayMs, this, [this, link = peer.link]() {
        if (peerOf(link))
            cleanupPeer(link->peer);
    });
}

void ClayNetwork::joinedHost()
{
    PeerConn &peer = peers_[hostId_];
    peer.admitted = true;
    peer.lastHeardMs = clock_.elapsed();
    if (gracePeriod_ > 0 && !quietProbe_.isActive())
        quietProbe_.start();
    nodes_.append(hostId_);
    emit nodeCountChanged();
    emit nodesChanged();
    emit playerJoined(hostId_);

    const qint64 totalMs = phaseTimer_.elapsed();
    phaseTiming_["handshake"] = totalMs - handshakeStartMs_;
    phaseTiming_["total"] = totalMs;
    emit phaseTimingChanged();
    setConnectionPhase("");
    emitDiag("datachannel", QString("Welcomed by the host (total: %1ms)").arg(totalMs));

    connected_ = true;
    status_ = Connected;
    replicas_.start(nodeId_, hostId_, false);
    emit connectedChanged();
    emit statusChanged();
    emit sessionClockChanged();

    // Fill the session clock's window now, not over a minute of 2 s pings
    syncBurstLeft_ = clay::network::sessionclock::kBurstPings;
    syncBurst();
    syncBurst_.start();
}

void ClayNetwork::refusedByHost(const QString &reason, const QString &message)
{
    qWarning() << "ClayNetwork: The host refused this node -" << message;
    tearDown();
    status_ = Error;
    emit statusChanged();
    emit joinRefused(reason, message);
    emit errorOccurred(message);
}

void ClayNetwork::handleSystemMessage(const QJsonObject &obj)
{
    if (isHost_)
        return;  // The host is the roster authority; nothing to apply

    QString sys = obj["sys"].toString();
    if (sys == "roster") {
        // Authoritative list of all OTHER joiners (the host is already
        // in nodes_ since its welcome)
        QStringList updated = nodes_;
        for (const auto &v : obj["nodes"].toArray()) {
            QString id = v.toString();
            if (id != nodeId_ && !updated.contains(id))
                updated.append(id);
        }
        if (updated != nodes_) {
            QStringList added;
            for (const QString &id : updated)
                if (!nodes_.contains(id))
                    added.append(id);
            nodes_ = updated;
            emit nodeCountChanged();
            emit nodesChanged();
            for (const QString &id : added)
                emit playerJoined(id);
        }
        for (const auto &v : obj["away"].toArray())
            setAway(v.toString(), true);
    } else if (sys == "node_joined") {
        QString id = obj["nodeId"].toString();
        if (!id.isEmpty() && id != nodeId_ && !nodes_.contains(id)) {
            nodes_.append(id);
            emit nodeCountChanged();
            emit nodesChanged();
            emit playerJoined(id);
        }
    } else if (sys == "node_away" || sys == "node_back") {
        setAway(obj["nodeId"].toString(), sys == "node_away");
    } else if (sys == "node_left") {
        QString id = obj["nodeId"].toString();
        if (nodes_.removeAll(id) > 0) {
            if (awayNodes_.removeAll(id) > 0)
                emit awayNodesChanged();
            forgetSender(id);
            emit nodeCountChanged();
            emit nodesChanged();
            emit playerLeft(id);
        }
    }
}

void ClayNetwork::sendRosterTo(const QString &peerId)
{
    QJsonObject msg;
    msg["t"] = "y";
    msg["sys"] = "roster";
    QJsonArray arr, away;
    for (const QString &id : nodes_) {
        if (id == peerId || peers_.value(id).held)
            continue;
        arr.append(id);
        if (awayNodes_.contains(id))
            away.append(id);
    }
    msg["nodes"] = arr;
    if (!away.isEmpty())
        msg["away"] = away;
    sendToPeer(peerId, QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)));
}

void ClayNetwork::hostBroadcastSystem(const QJsonObject &msg, const QString &exceptPeer)
{
    QString json = QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact));
    for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
        if (it.key() != exceptPeer && it->takesPart())
            sendToPeer(it.key(), json);
}

void ClayNetwork::forgetSender(const QString &nodeId)
{
    stateSeqIn_.remove(nodeId);
    stateLastMs_.remove(nodeId);
    stateRecvCount_.remove(nodeId);
    stateDropCount_.remove(nodeId);
    keyedIn_.forget(nodeId);
    transit_.forget(nodeId);
    // On the host its objects despawn or pass to the host here (#306)
    replicas_.nodeLeft(nodeId);
}

void ClayNetwork::peerGone(const QString &peerId, const QString &reason, const QString &message)
{
    if (!peers_.contains(peerId))
        return;
    if (peerId == kTry) {
        tryFailed(QStringLiteral("no connection to the host came about"));
        return;
    }
    if (!peers_[peerId].ready) {
        neverConnected(peerId, attempt::noConnection(), QStringLiteral("No connection to the host came about"));
        return;
    }
    if (!peers_[peerId].admitted) {
        // Gone in the handshake: no node to report. A joiner has nothing
        // without its host.
        if (!isHost_ && peerId == hostId_)
            loseHost(reason, message);
        else
            cleanupPeer(peerId);
        return;
    }
    // Without a goodbye it may come back (#325). Somebody the host still held
    // apart from the others has no place yet.
    if (reason != hostloss::hostLeft() && !peers_[peerId].key.isEmpty() && !peers_[peerId].held
        && (isHost_ ? holdTime_ : holdMs_) > 0) {
        cutReason_ = reason;
        cutMessage_ = message;
        letGo(peerId);
        return;
    }
    if (!isHost_ && topology_ == Star && peerId == hostId_)
        loseHost(reason, message);
    else
        dropPeer(peerId);
}

void ClayNetwork::neverConnected(const QString &peerId, const QString &reason, const QString &message)
{
    if (isHost_) {
        qWarning() << "ClayNetwork: No connection to" << peerId << "came about";
        cleanupPeer(peerId);
        // It may be gone by now
        if (!relayAsked_)
            askRelay();
        // While somebody is away it is most likely one of their tries (#325),
        // and they make the next one
        if (awayNodes_.isEmpty())
            emit joinerFailed(peerId);
        return;
    }
    if (peerId != hostId_)
        return;
    qWarning() << "ClayNetwork:" << message;
    tearDown();
    status_ = Error;
    emit statusChanged();
    emit attemptFailed(reason, message);
    emit errorOccurred(message);
}

void ClayNetwork::dropPeer(const QString &peerId)
{
    cleanupPeer(peerId);
    nodes_.removeAll(peerId);
    if (awayNodes_.removeAll(peerId) > 0)
        emit awayNodesChanged();
    forgetSender(peerId);
    if (clientTokens_.remove(peerId) > 0)
        emit clientTokensChanged();
    emit nodeCountChanged();
    emit nodesChanged();
    emit peerStatsChanged();
    emit playerLeft(peerId);
    if (isHost_ && topology_ == Star) {
        QJsonObject left;
        left["t"] = "y";
        left["sys"] = "node_left";
        left["nodeId"] = peerId;
        hostBroadcastSystem(left);
    }
}

void ClayNetwork::loseHost(QString reason, QString message)
{
    // Every other node was reached through the host: the network is gone.
    // The reason is set first, so a handler on connected can read it (#376).
    qWarning() << "ClayNetwork:" << message;
    setHostLostReason(reason);
    const QStringList gone = nodes_;
    tearDown();
    for (const QString &id : gone)
        emit playerLeft(id);
    emit hostLost(reason, message);
    emit errorOccurred(message);
}

void ClayNetwork::setHostLostReason(const QString &reason)
{
    if (hostLostReason_ == reason)
        return;
    hostLostReason_ = reason;
    emit hostLostReasonChanged();
}

// A crashed host never says goodbye (#299). Every peer answers a ping
// within a round trip, so one that leaves a ping unanswered and sends nothing
// else for gracePeriod is gone. Counting from the ping, not from the last
// message, lets a link that was out for less than gracePeriod come back
// whatever the ping cadence. A quiet peer is probed after 0.5 s
// (probeQuietPeers), so a crash is noticed within gracePeriod plus about
// 0.75 s.
void ClayNetwork::checkLiveness()
{
    if (gracePeriod_ <= 0)
        return;
    const qint64 now = clock_.elapsed();
    QStringList silent;
    for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
        if (it->there() && it->unansweredSinceMs >= 0
            && now - it->unansweredSinceMs >= gracePeriod_)
            silent.append(it.key());
    for (const QString &peerId : silent) {
        if (!peers_.contains(peerId))
            continue;  // gone with the host
        emitDiag("datachannel", QString("No answer from %1 for %2 ms, dropping it")
                 .arg(peerId.left(8)).arg(now - peers_.value(peerId).unansweredSinceMs));
        peerGone(peerId, hostloss::hostTimeout(),
                 QString("The host did not answer for %1 ms").arg(gracePeriod_));
    }
    armLivenessCheck();
}

void ClayNetwork::armLivenessCheck()
{
    qint64 next = -1;
    if (gracePeriod_ > 0) {
        for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it)
            if (it->there() && it->unansweredSinceMs >= 0
                && (next < 0 || it->unansweredSinceMs + gracePeriod_ < next))
                next = it->unansweredSinceMs + gracePeriod_;
    }
    if (next < 0) {
        livenessCheck_.stop();
        return;
    }
    livenessCheck_.start(int(qMax<qint64>(0, next - clock_.elapsed())));
}

QJsonObject ClayNetwork::withCount(const QString &peerId, QJsonObject msg)
{
    if (peers_.contains(peerId) && !peers_[peerId].key.isEmpty())
        msg["n"] = peers_[peerId].delivery.tell();
    return msg;
}

void ClayNetwork::sendPing(const QString &peerId)
{
    QJsonObject msg;
    msg["t"] = "p";
    // Only this node reads it back, from the pong: its own monotonic clock
    msg["ts"] = localMs();
    sendJson(peerId, withCount(peerId, msg));
}

void ClayNetwork::syncBurst()
{
    if (--syncBurstLeft_ < 0 || !connected_ || !peers_.contains(hostId_)
        || !peers_[hostId_].there()) {
        syncBurst_.stop();
        return;
    }
    // Like any ping it starts the host's liveness deadline if none runs
    PeerConn &host = peers_[hostId_];
    if (host.unansweredSinceMs < 0) {
        host.unansweredSinceMs = clock_.elapsed();
        armLivenessCheck();
    }
    sendPing(hostId_);
}

void ClayNetwork::ping()
{
    if (!connected_) return;

    const qint64 sentAt = clock_.elapsed();
    for (PeerConn &peer : peers_)
        if (peer.there() && peer.unansweredSinceMs < 0)
            peer.unansweredSinceMs = sentAt;
    armLivenessCheck();
    if (gracePeriod_ > 0 && !quietProbe_.isActive())
        quietProbe_.start();

    for (const QString &peerId : peers_.keys())
        if (peers_[peerId].there())
            sendPing(peerId);
}

// Without it a crash right after a ping waits up to the next one, 2 s, for
// its deadline to start. A peer that streams state is never quiet, so in a
// game this sends nothing; in a quiet lobby it pings a peer every ~0.5 s.
void ClayNetwork::probeQuietPeers()
{
    if (!connected_ || gracePeriod_ <= 0) {
        quietProbe_.stop();
        return;
    }
    const qint64 now = clock_.elapsed();
    QStringList quiet;
    for (auto it = peers_.begin(); it != peers_.end(); ++it) {
        if (it->there() && it->unansweredSinceMs < 0 && now - it->lastHeardMs >= kQuietProbeMs) {
            it->unansweredSinceMs = now;
            quiet.append(it.key());
        }
    }
    if (quiet.isEmpty())
        return;
    armLivenessCheck();
    for (const QString &peerId : quiet)
        sendPing(peerId);
}

void ClayNetwork::closeConnection(PeerConn &peer)
{
    // Its callbacks know nobody from here on
    peer.link.reset();
    if (peer.dcState)
        peer.dcState->close();
    if (peer.dc)
        peer.dc->close();
    if (peer.pc)
        peer.pc->close();
    peer.dcState.reset();
    peer.dc.reset();
    peer.pc.reset();
    peer.ready = false;
    peer.stateReady = false;
}

void ClayNetwork::cleanupPeer(const QString &peerId)
{
    if (peers_.contains(peerId)) {
        closeConnection(peers_[peerId]);
        peers_.remove(peerId);
    }
}

// ============================================================================
// Coming back after a dropout (#325), see resume.h
// ============================================================================

void ClayNetwork::letGo(const QString &peerId)
{
    PeerConn &peer = peers_[peerId];
    closeConnection(peer);
    peer.awaySinceMs = clock_.elapsed();
    peer.unansweredSinceMs = -1;
    peer.latency = -1;
    emitDiag("datachannel", QString("The connection to %1 is gone, its place is held")
             .arg(peerId.left(8)));
    checkPlaces();
    if (isHost_) {
        QJsonObject away;
        away["t"] = "y";
        away["sys"] = "node_away";
        away["nodeId"] = peerId;
        hostBroadcastSystem(away, peerId);
    } else {
        syncBurst_.stop();
        tries_ = 0;
        // Not from within a callback of what is replaced
        tryAgain_.start(0);
    }
    setAway(peerId, true);
}

void ClayNetwork::setAway(const QString &nodeId, bool away)
{
    if (!nodes_.contains(nodeId) || awayNodes_.contains(nodeId) == away)
        return;
    if (away)
        awayNodes_.append(nodeId);
    else
        awayNodes_.removeAll(nodeId);
    emit awayNodesChanged();
    if (away)
        emit playerAway(nodeId);
    else
        emit playerBack(nodeId);
}

void ClayNetwork::checkPlaces()
{
    placeCheck_.stop();
    const qint64 now = clock_.elapsed();
    const int hold = isHost_ ? holdTime_ : holdMs_;
    qint64 next = -1;
    QStringList over;
    for (auto it = peers_.constBegin(); it != peers_.constEnd(); ++it) {
        if (it->awaySinceMs < 0)
            continue;
        const qint64 left = it->awaySinceMs + hold - now;
        if (left <= 0)
            over.append(it.key());
        else if (next < 0 || left < next)
            next = left;
    }
    if (next >= 0)
        placeCheck_.start(int(next));
    for (const QString &peerId : over) {
        if (!peers_.contains(peerId) || peers_[peerId].awaySinceMs < 0)
            continue;
        emitDiag("datachannel", QString("%1 did not come back in time").arg(peerId.left(8)));
        if (!isHost_) {
            loseHost(cutReason_, cutMessage_);
            return;
        }
        dropPeer(peerId);
    }
}

void ClayNetwork::moveConnection(const QString &from, const QString &node)
{
    const PeerConn made = peers_.take(from);
    PeerConn &peer = peers_[node];
    peer.link = made.link;
    peer.link->peer = node;
    peer.pc = made.pc;
    peer.dc = made.dc;
    peer.dcState = made.dcState;
    peer.ready = made.ready;
    peer.stateReady = made.stateReady;
    peer.awaySinceMs = -1;
    peer.unansweredSinceMs = -1;
    peer.lastHeardMs = clock_.elapsed();
    checkPlaces();
}

// Both ends know by now how far the other one is
void ClayNetwork::sendMissed(const QString &nodeId)
{
    const auto missed = peers_[nodeId].delivery.kept();
    if (!missed.isEmpty())
        emitDiag("datachannel", QString("%1 has missed %2 messages, sent again")
                 .arg(nodeId.left(8)).arg(missed.size()));
    for (const QByteArray &message : missed)
        offerToLink(peers_[nodeId].link, message);
}

void ClayNetwork::takeBack(const QString &peerId, const QJsonObject &hello)
{
    // The password was asked for when it came the first time
    const auto v = hs::judgeHello(hello, wireVersion_, appId_, QString());
    if (!v.ok()) {
        refuseJoiner(peerId, v.reason, v.message);
        return;
    }
    const QJsonObject re = hello["re"].toObject();
    const QString node = re["node"].toString();
    const QString ends = connectionFingerprints(peerId);
    const auto place = peers_.constFind(node);
    const bool known = place != peers_.constEnd() && place->admitted && !place->held;
    const QString token = clientTokens_.value(node).toString();
    const QString theirs = known ? rs::proof(place->key, rs::Side::Joiner, node, token, ends) : QString();
    const bool same = !theirs.isEmpty() && hs::samePassword(re["proof"].toString(), theirs);
    const qint64 got = qint64(re["got"].toDouble(-1));
    if (!same || !place->delivery.reaches(got)) {
        // Whoever has proven to be it and has missed too much has left
        if (same)
            dropPeer(node);
        if (peers_.contains(peerId))
            refuseJoiner(peerId, hs::placeGone(), QStringLiteral("The place is not held any more"));
        return;
    }
    // It noticed first. For everybody else it was away as well: what it sent
    // on the old connection may be missing.
    if (place->awaySinceMs < 0)
        letGo(node);
    // A handler of that may have changed who is there
    if (!peers_.contains(peerId) || !peers_.contains(node))
        return;

    moveConnection(peerId, node);
    PeerConn &peer = peers_[node];
    peer.delivery.confirm(got);
    QJsonObject welcome = hs::welcome(nodeId_, wireVersion_, sessionTime());
    welcome["hold"] = holdTime_;
    welcome["re"] = rs::about(peer.delivery.tell(),
                              rs::proof(peer.key, rs::Side::Host, node, token, ends));
    sendJson(node, welcome);
    sendMissed(node);
    replicas_.sendStatesTo(node);
    emitDiag("datachannel", QString("%1 is back").arg(node.left(8)));
    QJsonObject back;
    back["t"] = "y";
    back["sys"] = "node_back";
    back["nodeId"] = node;
    hostBroadcastSystem(back, node);
    setAway(node, false);
    emit peerStatsChanged();
}

bool ClayNetwork::cutOff() const
{
    return !isHost_ && peers_.contains(hostId_) && peers_[hostId_].awaySinceMs >= 0;
}

void ClayNetwork::comeBack()
{
    if (!cutOff())
        return;
    endTry();
    tryEnds_.start(rs::tryMs(tries_++));
    emitDiag("signaling", QString("Coming back as %1, try %2").arg(nodeId_.left(8)).arg(tries_));
    if (conditioner_.dropSignaling()) {
        tryFailed(QStringLiteral("signaling server unreachable (link conditioner)"));
        return;
    }
    signalingDown_ = false;
    signalingRetry_.stop();
    if (!localClient_) {
        // Under a new id: the server may hold on to the old one for a while
        signaling_->connect();
        return;
    }
    // A LAN host is its own signaling server. Where its computer refuses the
    // connection, its program has ended, and nobody holds a place there.
    QString host, secret;
    uint16_t port = 0;
    if (!decodeLanCode(networkId_, host, port, secret))
        return;
    knock_ = std::make_unique<QTcpSocket>();
    knock_->setProxy(QNetworkProxy::NoProxy);
    QObject::connect(knock_.get(), &QTcpSocket::connected, this, [this]() {
        knock_->disconnect(this);
        knock_->abort();
        connectLocalSignaling();
    });
    QObject::connect(knock_.get(), &QTcpSocket::errorOccurred, this,
                     [this](QAbstractSocket::SocketError error) {
        knock_->disconnect(this);
        if (error == QAbstractSocket::ConnectionRefusedError)
            // Later: this is a signal of what loseHost() destroys
            QMetaObject::invokeMethod(this, [this]() {
                if (cutOff())
                    loseHost(cutReason_, cutMessage_);
            }, Qt::QueuedConnection);
        else
            tryFailed(knock_->errorString());
    });
    knock_->connectToHost(host, port);
}

void ClayNetwork::sendHelloAgain()
{
    QJsonObject hello = hs::hello(wireVersion_, appId_, QString(), QString());
    hello["re"] = rs::about(peers_[hostId_].delivery.tell(),
                            rs::proof(peers_[hostId_].key, rs::Side::Joiner, nodeId_, saidToken_,
                                      connectionFingerprints(kTry)), nodeId_);
    sendJson(kTry, hello);
}

void ClayNetwork::welcomedBack(const QJsonObject &welcome)
{
    if (!cutOff())
        return;
    const auto v = hs::judgeReply(welcome, hostId_, wireVersion_);
    if (v.reason == hs::placeGone() || v.reason == hs::incompatibleVersion()
        || v.reason == hs::incompatibleApp()) {
        emitDiag("datachannel", v.message);
        loseHost(cutReason_, cutMessage_);
        return;
    }
    const QJsonObject re = welcome["re"].toObject();
    const QString theirs = rs::proof(peers_[hostId_].key, rs::Side::Host, nodeId_, saidToken_,
                                     connectionFingerprints(kTry));
    if (!v.ok() || theirs.isEmpty() || !hs::samePassword(re["proof"].toString(), theirs)) {
        tryFailed(v.ok() ? QStringLiteral("this is not the host it was with") : v.message);
        return;
    }
    if (!peers_[hostId_].delivery.confirm(qint64(re["got"].toDouble(-1)))) {
        // The host has missed too much and cannot know it. It has taken this
        // node back already, so without a goodbye it would be away once more.
        writeToLink(peers_[kTry].link, "{\"t\":\"y\",\"sys\":\"bye\"}", false);
        loseHost(cutReason_, cutMessage_);
        return;
    }
    tryEnds_.stop();
    knock_.reset();
    holdMs_ = welcome["hold"].toInt();
    moveConnection(kTry, hostId_);
    sendMissed(hostId_);
    replicas_.sendStatesTo(hostId_);
    if (!session_.synced()) {
        syncBurstLeft_ = clay::network::sessionclock::kBurstPings;
        syncBurst_.start();
    }
    emitDiag("datachannel", QString("Back as %1").arg(nodeId_.left(8)));
    setAway(hostId_, false);
}

void ClayNetwork::tryFailed(const QString &why)
{
    if (!cutOff() || tryAgain_.isActive())
        return;
    emitDiag("signaling", QString("Did not come back: %1").arg(why));
    tryEnds_.stop();
    // Not from here: what is ended may be what called this
    tryAgain_.start(rs::kPauseMs);
}

void ClayNetwork::endTry()
{
    cleanupPeer(kTry);
    if (knock_) {
        knock_->disconnect(this);
        knock_.reset();
    }
}

QString ClayNetwork::generateNetworkCode() const
{
    const QString chars = kCodeChars;
    QString code;
    for (int i = 0; i < 6; ++i) {
        code += kCodeChars[QRandomGenerator::global()->bounded(int(kCodeChars.size()))];
    }
    return code;
}

QString ClayNetwork::generateLanSecret()
{
    // The secret is all that keeps a stranger on the LAN out: drawn from the
    // system's RNG, 8 of 32 characters = 40 bits
    QString secret;
    for (int i = 0; i < kLanSecretLength; ++i) {
        secret += kCodeChars[QRandomGenerator::system()->bounded(int(kCodeChars.size()))];
    }
    return secret;
}

void ClayNetwork::connectLocalSignaling()
{
    QString host;
    uint16_t port;
    QString secret;

    if (isHost_) {
        // Host connects to its own local server
        host = "127.0.0.1";
        port = localServer_->port();
        secret = lanSecret_;
    } else {
        // Client decodes the LAN code
        if (!decodeLanCode(networkId_, host, port, secret)) {
            status_ = Error;
            emit statusChanged();
            emit errorOccurred("Invalid LAN code");
            return;
        }
    }

    localClient_ = std::make_unique<LocalSignalingClient>(this);
    setupLocalSignalingConnections();

    // Host uses "HOST" as peerId so clients can find it; clients generate unique ID
    QString peerId = isHost_ ? "HOST" : QString();
    localClient_->connect(host, port, peerId, secret);
}

void ClayNetwork::setupLocalSignalingConnections()
{
    QObject::connect(localClient_.get(), &LocalSignalingClient::connected,
                     this, &ClayNetwork::onSignalingConnected);
    QObject::connect(localClient_.get(), &LocalSignalingClient::offerReceived,
                     this, &ClayNetwork::onSignalingOffer);
    QObject::connect(localClient_.get(), &LocalSignalingClient::answerReceived,
                     this, &ClayNetwork::onSignalingAnswer);
    QObject::connect(localClient_.get(), &LocalSignalingClient::candidateReceived,
                     this, &ClayNetwork::onSignalingCandidate);
    QObject::connect(localClient_.get(), &LocalSignalingClient::errorOccurred,
                     this, &ClayNetwork::onSignalingError);
    QObject::connect(localClient_.get(), &LocalSignalingClient::rejected,
                     this, &ClayNetwork::onSignalingRejected);
}

QString ClayNetwork::encodeLanCode(const QString &host, uint16_t port, const QString &secret)
{
    // Encode IP:port plus the join secret as a LAN code
    // Format: "L" + base36(ip_as_uint32) + "-" + base36(port) + "-" + secret
    // Example: 192.168.1.42:9000 -> "L1HGF041-6Y4-K7QP2MXA"

    QStringList parts = host.split('.');
    if (parts.size() != 4) {
        return QString();
    }

    // Convert IP to uint32
    uint32_t ip = 0;
    for (int i = 0; i < 4; ++i) {
        ip = (ip << 8) | (parts[i].toUInt() & 0xFF);
    }

    // Encode as base36
    auto toBase36 = [](uint64_t num) -> QString {
        const QString chars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        if (num == 0) return "0";
        QString result;
        while (num > 0) {
            result.prepend(chars[num % 36]);
            num /= 36;
        }
        return result;
    };

    return QString("L%1-%2-%3").arg(toBase36(ip)).arg(toBase36(port)).arg(secret);
}

bool ClayNetwork::isLanCode(const QString &code)
{
    // Cloud codes have no separator, so 'L' plus one marks a LAN code
    const QString c = code.trimmed().toUpper();
    return c.startsWith('L') && c.contains('-');
}

bool ClayNetwork::decodeLanCode(const QString &code, QString &host, uint16_t &port, QString &secret)
{
    // "L<base36 ip>-<base36 port>-<secret>", nothing more or less: a code
    // that does not parse is refused before anything connects (#321)
    if (!isLanCode(code)) {
        return false;
    }
    const QStringList parts = code.trimmed().toUpper().split('-');
    if (parts.size() != 3) {
        return false;
    }

    auto fromBase36 = [](const QString &str, int maxDigits, uint64_t &out) {
        if (str.isEmpty() || str.size() > maxDigits) {
            return false;
        }
        out = 0;
        for (QChar c : str) {
            out *= 36;
            if (c >= '0' && c <= '9') {
                out += c.unicode() - '0';
            } else if (c >= 'A' && c <= 'Z') {
                out += c.unicode() - 'A' + 10;
            } else {
                return false;
            }
        }
        return true;
    };

    uint64_t ip = 0;
    uint64_t portValue = 0;
    // 36^7 > 2^32 and 36^4 > 2^16, so the digit limits keep both in range
    if (!fromBase36(parts[0].mid(1), 7, ip) || ip > 0xFFFFFFFFu) {
        return false;
    }
    if (!fromBase36(parts[1], 4, portValue) || portValue == 0 || portValue > 0xFFFFu) {
        return false;
    }
    const QString s = parts[2];
    if (s.size() != kLanSecretLength) {
        return false;
    }
    for (QChar c : s) {
        if (!kCodeChars.contains(c)) {
            return false;
        }
    }

    port = static_cast<uint16_t>(portValue);
    secret = s;
    host = QString("%1.%2.%3.%4")
        .arg((ip >> 24) & 0xFF)
        .arg((ip >> 16) & 0xFF)
        .arg((ip >> 8) & 0xFF)
        .arg(ip & 0xFF);

    return true;
}
