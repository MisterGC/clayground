// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

#include <QObject>
#include <QString>
#include <QVariant>
#include <QStringList>
#include <QHash>
#include <QElapsedTimer>
#include <QTimer>
#include <qqmlregistration.h>
#include <memory>
#include <mutex>
#include "link_conditioner.h"
#include "statebatch.h"
#include "replica.h"
#include "resume.h"
#include "sessionclock.h"

namespace rtc {
    class PeerConnection;
    class DataChannel;
    struct IceServer;
}

class PeerJSSignaling;
class LocalSignalingServer;
class LocalSignalingClient;
class QTcpSocket;

/*!
    \qmltype ClayNetworkBackend
    \nativetype ClayNetwork
    \inqmlmodule Clayground.Network
    \brief C++ backend for WebRTC P2P networking via libdatachannel (Desktop/Mobile).

    This is the native implementation using libdatachannel for WebRTC.
    Uses PeerJS signaling server for peer discovery.

    \sa Network
*/
class ClayNetwork : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_NAMED_ELEMENT(ClayNetworkBackend)

    Q_PROPERTY(QString roomId READ networkId NOTIFY networkIdChanged)
    Q_PROPERTY(QString playerId READ nodeId NOTIFY nodeIdChanged)
    Q_PROPERTY(QString hostId READ hostId NOTIFY hostIdChanged)
    Q_PROPERTY(bool isHost READ isHost NOTIFY isHostChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString hostLostReason READ hostLostReason NOTIFY hostLostReasonChanged)
    Q_PROPERTY(int playerCount READ nodeCount NOTIFY nodeCountChanged)
    Q_PROPERTY(QStringList players READ nodes NOTIFY nodesChanged)
    Q_PROPERTY(int maxPlayers READ maxNodes WRITE setMaxNodes NOTIFY maxNodesChanged)
    Q_PROPERTY(Topology topology READ topology WRITE setTopology NOTIFY topologyChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool autoRelay READ autoRelay WRITE setAutoRelay NOTIFY autoRelayChanged)
    Q_PROPERTY(SignalingMode signalingMode READ signalingMode WRITE setSignalingMode NOTIFY signalingModeChanged)
    Q_PROPERTY(QVariantList iceServers READ iceServers WRITE setIceServers NOTIFY iceServersChanged)
    Q_PROPERTY(QString signalingUrl READ signalingUrl WRITE setSignalingUrl NOTIFY signalingUrlChanged)
    Q_PROPERTY(bool verifySignalingCertificate READ verifySignalingCertificate WRITE setVerifySignalingCertificate NOTIFY verifySignalingCertificateChanged)
    Q_PROPERTY(bool verbose READ verbose WRITE setVerbose NOTIFY verboseChanged)
    Q_PROPERTY(QString connectionPhase READ connectionPhase NOTIFY connectionPhaseChanged)
    Q_PROPERTY(QVariantMap phaseTiming READ phaseTiming NOTIFY phaseTimingChanged)
    Q_PROPERTY(int latency READ latency NOTIFY latencyChanged)
    Q_PROPERTY(QVariantMap peerStats READ peerStats NOTIFY peerStatsChanged)
    Q_PROPERTY(QVariantMap syncStats READ syncStats NOTIFY syncStatsChanged)
    Q_PROPERTY(QVariantMap linkConditions READ linkConditions WRITE setLinkConditions NOTIFY linkConditionsChanged)
    Q_PROPERTY(int gracePeriod READ gracePeriod WRITE setGracePeriod NOTIFY gracePeriodChanged)
    // How long the host keeps the place of a joiner whose connection dropped,
    // in ms (#325), and the nodes whose connection is gone right now
    Q_PROPERTY(int holdTime READ holdTime WRITE setHoldTime NOTIFY holdTimeChanged)
    Q_PROPERTY(QStringList awayNodes READ awayNodes NOTIFY awayNodesChanged)
    Q_PROPERTY(bool acceptingJoins READ acceptingJoins NOTIFY acceptingJoinsChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY passwordChanged)
    Q_PROPERTY(QString appId READ appId WRITE setAppId NOTIFY appIdChanged)
    Q_PROPERTY(QString clientToken READ clientToken WRITE setClientToken NOTIFY clientTokenChanged)
    Q_PROPERTY(QVariantMap clientTokens READ clientTokens NOTIFY clientTokensChanged)
    // The host's clock, shared by every node (#304). Read live: it changes
    // every ms but notifies only when it is set, synced or reset
    Q_PROPERTY(double sessionTime READ sessionTime NOTIFY sessionClockChanged)
    Q_PROPERTY(bool sessionTimeSynced READ sessionTimeSynced NOTIFY sessionClockChanged)
    // Host-owned session properties, the same on every node (#306)
    Q_PROPERTY(QVariantMap sessionProperties READ sessionProperties NOTIFY sessionPropertiesChanged)
    // For the Dojo's sessions (#796): the code a Cloud host is found under;
    // empty for a random one
    Q_PROPERTY(QString hostCode READ hostCode WRITE setHostCode NOTIFY hostCodeChanged)
    // Test hook: a joiner that speaks another wire version (#323)
    Q_PROPERTY(int wireVersion READ wireVersion WRITE setWireVersion NOTIFY wireVersionChanged)

public:
    enum Topology {
        Star,
        Mesh
    };
    Q_ENUM(Topology)

    enum Status {
        Disconnected,
        Connecting,
        Connected,
        Error
    };
    Q_ENUM(Status)

    enum SignalingMode {
        Cloud,  // Internet: Uses PeerJS server for peer discovery
        Local   // LAN: Host runs embedded signaling server (no internet needed)
    };
    Q_ENUM(SignalingMode)

    explicit ClayNetwork(QObject *parent = nullptr);
    ~ClayNetwork() override;

    QString networkId() const;
    QString nodeId() const;
    QString hostId() const;
    bool isHost() const;
    bool connected() const;
    QString hostLostReason() const { return hostLostReason_; }
    int nodeCount() const;
    QStringList nodes() const;
    int maxNodes() const;
    void setMaxNodes(int max);
    Topology topology() const;
    void setTopology(Topology t);
    Status status() const;
    bool autoRelay() const;
    void setAutoRelay(bool relay);
    SignalingMode signalingMode() const;
    void setSignalingMode(SignalingMode mode);
    QVariantList iceServers() const;
    void setIceServers(const QVariantList &servers);
    QString signalingUrl() const;
    void setSignalingUrl(const QString &url);
    bool verifySignalingCertificate() const;
    void setVerifySignalingCertificate(bool verify);
    bool verbose() const;
    void setVerbose(bool v);
    QString connectionPhase() const;
    QVariantMap phaseTiming() const;
    int latency() const;
    QVariantMap peerStats() const;
    QVariantMap syncStats() const;
    QVariantMap linkConditions() const;
    void setLinkConditions(const QVariantMap &conditions);
    int gracePeriod() const;
    void setGracePeriod(int ms);
    int holdTime() const { return holdTime_; }
    void setHoldTime(int ms);
    QStringList awayNodes() const { return awayNodes_; }
    bool acceptingJoins() const;
    QString password() const;
    void setPassword(const QString &password);
    QString appId() const;
    void setAppId(const QString &appId);
    QString clientToken() const;
    void setClientToken(const QString &token);
    QVariantMap clientTokens() const;
    QString hostCode() const { return hostCode_; }
    void setHostCode(const QString &code);
    int wireVersion() const;
    void setWireVersion(int version);
    double sessionTime() const;
    bool sessionTimeSynced() const;
    QVariantMap sessionProperties() const;

public slots:
    void createRoom();
    void joinRoom(const QString &networkId);
    void leave();
    void broadcast(const QVariant &data);
    void broadcastState(const QVariant &data);
    // Queues a keyed state (#302); the queue goes out as batches when
    // control is back in the event loop, or at flushState()
    void broadcastKeyedState(const QVariant &data, const QString &key);
    void flushState();
    void sendTo(const QString &nodeId, const QVariant &data);
    // Test hook: puts json on the wire to nodeId as it is, bypassing the
    // message envelope - the net gym forges a sender id with it (#298)
    void sendRaw(const QString &nodeId, const QString &json);
    // Host, for the Dojo's sessions (#743). A node held while playerJoined is
    // emitted takes no part: what is broadcast or relayed passes it by, what
    // it sends reaches this host's messageReceived and nobody else, and it
    // hears of no other node. releaseNode() makes it a node like any other,
    // removeNode() ends its connection.
    void holdNode(const QString &nodeId);
    void releaseNode(const QString &nodeId);
    void removeNode(const QString &nodeId);
    // Sends a ping to every peer. A peer that leaves one unanswered, and
    // sends nothing else either, for gracePeriod ms has lost its connection
    // (#299): it is away for holdTime ms, and then gone (#325)
    void ping();
    int stateAgeMs(const QString &nodeId) const;
    int keyedStateAgeMs(const QString &nodeId, const QString &key) const;
    // How long the fastest state from nodeId in the last 3 s took, in
    // session ms; NaN before one arrived (#304)
    double transitMs(const QString &nodeId) const;
    // The certificate fingerprints of both ends of the encrypted connection
    // to nodeId, the same text on either side; empty for a node this one has
    // no connection to (#743)
    QString connectionFingerprints(const QString &nodeId) const;

    // How the connection to nodeId goes (#796): "local" to an address of this
    // network, "direct" to one outside it, "relay" through a relay server;
    // empty for a node this one has no connection to
    QString routeTo(const QString &nodeId) const;
    // For the same (#797): the TURN server this node gets an address at for
    // whoever cannot reach it directly, beside those of iceServers. It is asked
    // at once whether it does that, see relayAnswered(). No property, as
    // iceServers can be read by all that gets hold of the network, and nothing
    // here gives the login back. An empty url takes the server away; false for
    // one that is none.
    bool relayThrough(const QString &url, const QString &username, const QString &password);

    // Replicated objects (#306), see replica.h. A spawn returns the new
    // object's id, empty when refused; owner empty means this node, and
    // onOwnerLeft is "despawn" or "host".
    QString spawnObject(const QString &type, const QVariantMap &props, const QString &owner,
                        const QString &onOwnerLeft);
    bool despawnObject(const QString &id);
    bool setObjectOwner(const QString &id, const QString &owner);
    // The owner's state of an object: queued with the keyed states, lossy
    void sendObjectState(const QString &id, const QVariant &data);
    // ... or now and reliably, for a state that must arrive - the last one
    // of an object that came to rest
    void settleObjectState(const QString &id, const QVariant &data);
    bool setSessionProperty(const QString &name, const QVariant &value);
    QVariantList objects() const;
    // {id, type, owner, props, onOwnerLeft[, state]}, empty for no object
    QVariantMap objectInfo(const QString &id) const;
    // Test hook: the sequence entries kept for object states (#306)
    int objectSequenceEntries() const;

signals:
    void roomCreated(const QString &networkId);
    void playerJoined(const QString &nodeId);
    void playerLeft(const QString &nodeId);
    // The connection of a node is gone, and it still has its place; and it is
    // back as the same node (#325). On a joiner whose own connection is gone
    // that node is the host.
    void playerAway(const QString &nodeId);
    void playerBack(const QString &nodeId);
    // sentAt: the session time (#304) when the sender sent it, or -1 when
    // the sender did not include one
    void messageReceived(const QString &fromId, const QVariant &data, double sentAt);
    // sentAt: the session time (#304) when the update was broadcast, or -1
    // when the sender did not include one. key is the key it was broadcast
    // with, empty for an unkeyed state (#302).
    void stateReceived(const QString &fromId, const QVariant &data, double sentAt,
                       const QString &key);
    void errorOccurred(const QString &message);
    // The host refused this joiner in the handshake (#323); reason is one
    // of handshake.h's codes, errorOccurred(message) follows
    void joinRefused(const QString &reason, const QString &message);
    // No network came about (#796), with one of the reasons of attempt.h;
    // errorOccurred(message) follows
    void attemptFailed(const QString &reason, const QString &message);
    // Host: somebody found this network, and no connection to them came about
    void joinerFailed(const QString &nodeId);
    // Whether the server of relayThrough() gave this node an address when it
    // was asked last
    void relayAnswered(bool answers);
    // A joiner lost its host (#376); reason is one of hostloss.h's codes,
    // already in hostLostReason when connected turned false.
    // errorOccurred(message) follows
    void hostLost(const QString &reason, const QString &message);
    // The Cloud signaling connection dropped after it was up. Peers already
    // connected stay; the node reconnects under the same id, and a host
    // takes no new joiners until it is back (acceptingJoins, #299)
    void signalingLost();
    void diagnosticMessage(const QString &phase, const QString &detail);
    // Replicated objects (#306)
    void objectSpawned(const QString &id, const QString &type, const QString &owner,
                       const QVariantMap &props);
    void objectDespawned(const QString &id, const QString &type);
    void objectOwnerChanged(const QString &id, const QString &owner);
    void objectStateReceived(const QString &id, const QVariantMap &data, double sentAt);
    void sessionPropertyChanged(const QString &name, const QVariant &value);
    void sessionPropertiesChanged();

    void networkIdChanged();
    void nodeIdChanged();
    void hostIdChanged();
    void isHostChanged();
    void connectedChanged();
    void hostLostReasonChanged();
    void nodeCountChanged();
    void nodesChanged();
    void maxNodesChanged();
    void topologyChanged();
    void statusChanged();
    void autoRelayChanged();
    void signalingModeChanged();
    void iceServersChanged();
    void signalingUrlChanged();
    void verifySignalingCertificateChanged();
    void verboseChanged();
    void connectionPhaseChanged();
    void phaseTimingChanged();
    void latencyChanged();
    void peerStatsChanged();
    void syncStatsChanged();
    void linkConditionsChanged();
    void gracePeriodChanged();
    void holdTimeChanged();
    void awayNodesChanged();
    void acceptingJoinsChanged();
    void passwordChanged();
    void appIdChanged();
    void clientTokenChanged();
    void clientTokensChanged();
    void hostCodeChanged();
    void wireVersionChanged();
    void sessionClockChanged();

private slots:
    void onSignalingConnected(const QString &peerId);
    void onSignalingOffer(const QString &fromId, const QString &sdp, const QString &connectionId);
    void onSignalingAnswer(const QString &fromId, const QString &sdp);
    void onSignalingCandidate(const QString &fromId, const QString &candidate, const QString &mid);
    void onSignalingError(const QString &error);
    void onSignalingRejected(const QString &reason);
    void onSignalingDisconnected();
    void onSignalingPeerMissing(const QString &peerId);

private:
    // One connection. Its callbacks hold it instead of the name of a node:
    // when somebody comes back, a connection that was made under another name
    // becomes that of the node they were (#325). Used on the Qt thread only.
    struct Link {
        QString peer;           // its key in peers_
        QString address;        // of the other end, at the signaling server
        QString connectionId;   // of the joiner's offer, on a host; else empty
    };
    using LinkPtr = std::shared_ptr<Link>;

    struct PeerConn {
        // Null while the peer is away
        LinkPtr link;
        std::shared_ptr<rtc::PeerConnection> pc;
        std::shared_ptr<rtc::DataChannel> dc;
        // Second, unordered channel with maxRetransmits=0 - carries state
        // updates so a lost packet can never head-of-line-block newer ones.
        std::shared_ptr<rtc::DataChannel> dcState;
        bool ready = false;
        // Passed the handshake (#323): only now is the peer a node, and
        // only now does anything but the handshake go to or come from it
        bool admitted = false;
        // The host refused it and closes the connection in a moment
        bool refused = false;
        // Admitted, but kept apart from the others for now (#743)
        bool held = false;
        bool takesPart() const { return admitted && !held; }
        // Its place (#325). The key is empty when none is held for it.
        QString key;
        clay::network::resume::Delivery delivery;
        // clock_ time since when it is away, -1 while it is not
        qint64 awaySinceMs = -1;
        bool there() const { return admitted && link; }
        bool stateReady = false;
        // Per-peer stats (always on - the counters are cheap)
        int latency = -1;
        qint64 msgSent = 0;
        qint64 msgRecv = 0;
        qint64 bytesSent = 0;
        qint64 bytesRecv = 0;
        qint64 stateSent = 0;
        qint64 stateRecv = 0;
        // clock_ time of the first ping sent since this peer was last
        // heard from, -1 while nothing is outstanding (#299)
        qint64 unansweredSinceMs = -1;
        // clock_ time of the last message from this peer
        qint64 lastHeardMs = 0;
    };

    // libdatachannel calls back on its own threads, and a closed peer
    // connection still reports Closed from there after close() returned -
    // also after this object is gone (#357). Its callbacks reach the object
    // only through this guard, which the destructor disarms first.
    struct CallbackGuard {
        std::recursive_mutex mutex;
        ClayNetwork *owner = nullptr;
    };
    // Queues fn on the object's thread - or drops it, the object being gone
    template <typename F>
    static void post(const std::shared_ptr<CallbackGuard> &guard, F &&fn)
    {
        std::lock_guard<std::recursive_mutex> lock(guard->mutex);
        if (guard->owner)
            QMetaObject::invokeMethod(guard->owner, std::forward<F>(fn), Qt::QueuedConnection);
    }

    // The peer this is the connection of; null once it has another or none
    PeerConn *peerOf(const LinkPtr &link);
    // The peer that is reached at this address of the signaling server
    PeerConn *peerAt(const QString &address);
    void setupPeerConnection(const QString &peerId, const QString &address, bool isOfferer);
    void setupDataChannel(const LinkPtr &link, std::shared_ptr<rtc::DataChannel> dc);
    void setupStateChannel(const LinkPtr &link, std::shared_ptr<rtc::DataChannel> dc);
    void assignChannel(const LinkPtr &link, std::shared_ptr<rtc::DataChannel> dc, bool isState);
    // One of the messages both sides count (resume.h): a peer that is away
    // gets it when it is back
    void sendToPeer(const QString &peerId, const QString &message);
    void offerToLink(const LinkPtr &link, const QByteArray &utf8);
    void sendStateToPeer(const QString &peerId, const QString &message);
    void writeToLink(const LinkPtr &link, const QByteArray &utf8, bool stateChannel);
    // stateChannel marks the lossy one
    void handleDataChannelMessage(const LinkPtr &link, const std::string &message,
                                  bool stateChannel);
    void processMessage(const QString &fromId, const std::string &message, bool stateChannel);
    // A message from a peer that has not passed the handshake yet (#323)
    void handshakeMessage(const QString &fromId, const QJsonObject &obj);
    void admitJoiner(const QString &peerId, const QString &clientToken);
    // Tells the node about the others and the others about it (Star)
    void introduceNode(const QString &peerId);
    void refuseJoiner(const QString &peerId, const QString &reason, const QString &message);
    void joinedHost();
    void refusedByHost(const QString &reason, const QString &message);
    // Counted or not, as resume.h says
    void sendJson(const QString &peerId, const QJsonObject &msg);
    void handleSystemMessage(const QJsonObject &obj);
    void sendRosterTo(const QString &peerId);
    void hostBroadcastSystem(const QJsonObject &msg, const QString &exceptPeer = QString());
    void forgetSender(const QString &nodeId);
    void cleanupPeer(const QString &peerId);
    // A peer left - said goodbye, went silent or its connection failed. On
    // a Star joiner the host leaving ends the network (loseHost).
    // reason is a hostloss.h code, used when the peer is the host
    void peerGone(const QString &peerId, const QString &reason, const QString &message);
    void dropPeer(const QString &peerId);
    // The connection to a peer never opened
    void neverConnected(const QString &peerId, const QString &reason, const QString &message);
    // Something came for this connection through the signaling server that
    // libdatachannel cannot use (#833)
    void brokenMessage(LinkPtr link, const char *what, const std::exception &error);
    // By value: tearDown() clears where they come from (#325)
    void loseHost(QString reason, QString message);
    // ---- Coming back (#325) ----
    // The connection of a peer is gone and its place is not
    void letGo(const QString &peerId);
    void setAway(const QString &nodeId, bool away);
    void closeConnection(PeerConn &peer);
    // Ends the places whose time is over, and waits for the next one
    void checkPlaces();
    // The connection of `from` is that of `node` from now on
    void moveConnection(const QString &from, const QString &node);
    void sendMissed(const QString &nodeId);
    // Host: somebody says it is a node that was here
    void takeBack(const QString &peerId, const QJsonObject &hello);
    // Joiner: whether its own connection is gone, one try to come back, and
    // that it did not work
    bool cutOff() const;
    void comeBack();
    void sendHelloAgain();
    void welcomedBack(const QJsonObject &welcome);
    void tryFailed(const QString &why);
    void endTry();
    // Empty while the host is not lost, cleared by createRoom()/joinRoom()
    void setHostLostReason(const QString &reason);
    void sendGoodbye();
    void checkLiveness();
    void armLivenessCheck();
    // Pings a peer that has gone quiet, so its deadline starts right after
    // the silence does and not at the next 2 s ping
    void probeQuietPeers();
    // "n" is how many of its messages have come, so the peer can forget them
    QJsonObject withCount(const QString &peerId, QJsonObject msg);
    void sendPing(const QString &peerId);
    // The pings that sync a joiner's session clock right after the welcome
    void syncBurst();
    // This node's monotonic clock in ms, what the session clock reads
    double localMs() const;
    // leave() without the goodbye: everything back to Disconnected
    void tearDown();
    void setAcceptingJoins(bool accepting);
    void setupReplicas();
    void scheduleSignalingRetry();
    void retrySignaling();
    QString generateNetworkCode() const;
    static QString generateLanSecret();
    void connectLocalSignaling();
    void setupLocalSignalingConnections();
    void setConnectionPhase(const QString &phase);
    void emitDiag(const QString &phase, const QString &detail);
    // True (after reporting the error) when linkConditions.dropSignaling
    // makes the signaling server unreachable
    bool refuseWhileSignalingDropped();
    static QString encodeLanCode(const QString &host, uint16_t port, const QString &secret);
    static bool isLanCode(const QString &code);
    static bool decodeLanCode(const QString &code, QString &host, uint16_t &port, QString &secret);

    std::shared_ptr<CallbackGuard> guard_;
    std::unique_ptr<PeerJSSignaling> signaling_;
    std::unique_ptr<LocalSignalingServer> localServer_;
    std::unique_ptr<LocalSignalingClient> localClient_;
    QHash<QString, PeerConn> peers_;

    QString networkId_;
    QString nodeId_;
    QString hostId_;  // node id of the host, the same on every node
    QString lanSecret_;  // random part of a LAN code, checked by the host's signaling server
    bool isHost_ = false;
    bool connected_ = false;
    QString hostLostReason_;
    int maxNodes_ = 8;
    Topology topology_ = Star;
    Status status_ = Disconnected;
    bool autoRelay_ = true;
    SignalingMode signalingMode_ = Cloud;
    QStringList nodes_;

    // Custom signaling
    QString signalingUrl_;
    bool verifySignalingCertificate_ = true;

    // ICE configuration
    QVariantList iceServers_;
    // The one of relayThrough(), and the connection to nobody that asks it
    void askRelay();
    void relayTold(const std::weak_ptr<rtc::PeerConnection> &asked, bool answers);
    std::unique_ptr<rtc::IceServer> relay_;
    std::shared_ptr<rtc::PeerConnection> relayAsked_;

    // Diagnostics
    bool verbose_ = false;
    QString connectionPhase_;
    QVariantMap phaseTiming_;
    int latency_ = -1;
    QElapsedTimer phaseTimer_;
    qint64 signalingStartMs_ = 0;
    qint64 iceStartMs_ = 0;
    qint64 handshakeStartMs_ = 0;
    qint64 totalStartMs_ = 0;

    // State sync bookkeeping - keyed by ORIGIN node id (relayed states come
    // in over the host connection but originate from other nodes).
    quint32 stateSeqOut_ = 0;
    QHash<QString, quint32> stateSeqIn_;
    QHash<QString, qint64> stateLastMs_;
    QHash<QString, qint64> stateRecvCount_;
    QHash<QString, qint64> stateDropCount_;
    QElapsedTimer clock_;
    // Keyed states (#302): sent ones wait in the queue for the flush,
    // received ones are sequenced per sender and key
    clay::network::statebatch::Queue keyedOut_;
    clay::network::statebatch::Tracker keyedIn_;
    QTimer keyedFlush_;
    // Replicated objects (#306): the table every node keeps, and the
    // owner's object states waiting for the flush with the keyed ones
    clay::network::replica::Table replicas_;
    clay::network::statebatch::Queue objectsOut_;

    // The session clock (#304): the host's runs from createRoom, a joiner's
    // is synced from its pings to the host
    clay::network::sessionclock::Clock session_;
    clay::network::sessionclock::TransitTracker transit_;
    QTimer syncBurst_;
    int syncBurstLeft_ = 0;

    // Simulated link for tests (#301): everything sent and received over
    // the data channels passes through it
    clay::network::LinkConditioner conditioner_;

    // A peer unheard for this long counts as gone (#299)
    int gracePeriod_ = 5000;
    QTimer livenessCheck_;
    QTimer quietProbe_;
    bool acceptingJoins_ = false;

    // Coming back after a dropout (#325)
    int holdTime_ = clay::network::resume::kHoldMs;
    QStringList awayNodes_;
    QTimer placeCheck_;
    // On a joiner: how long the host holds its place, why the connection was
    // lost, and its tries to come back
    int holdMs_ = 0;
    QString saidToken_;     // the client token it joined with
    QString cutReason_;
    QString cutMessage_;
    int tries_ = 0;
    QTimer tryEnds_;
    QTimer tryAgain_;
    std::unique_ptr<QTcpSocket> knock_;
    // This node's id at the signaling server: its node id, until it had to
    // come back
    QString signalId_;
    // The Cloud signaling connection of a live network dropped; retries
    // re-register under the same id until it is back (#299)
    bool signalingDown_ = false;
    int signalingRetryMs_ = 0;
    QTimer signalingRetry_;

    // The join handshake (#323)
    QString password_;
    QString appId_;
    QString clientToken_;
    int wireVersion_;
    QString hostCode_;
    bool idTaken_ = false;  // why the signaling error that follows
    QVariantMap clientTokens_;  // host: each joiner's token, by node id
};
