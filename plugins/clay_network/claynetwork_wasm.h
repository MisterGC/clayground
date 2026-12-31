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
#include "link_conditioner.h"
#include "statebatch.h"
#include "replica.h"
#include "resume.h"
#include "sessionclock.h"

/*!
    \qmltype ClayNetworkBackend
    \nativetype ClayNetwork
    \inqmlmodule Clayground.Network
    \brief C++ backend for WebRTC P2P networking via PeerJS (WASM).

    This is the WASM implementation using browser-native WebRTC.
    Native platforms use a different backend with the same QML API.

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
    // Kept so Network.qml can set it on every platform; the browser checks
    // the signaling server's certificate itself and offers no opt-out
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
    // Test hook: a joiner that speaks another wire version (#323)
    // Host-owned session properties, the same on every node (#306)
    Q_PROPERTY(QVariantMap sessionProperties READ sessionProperties NOTIFY sessionPropertiesChanged)
    Q_PROPERTY(int wireVersion READ wireVersion WRITE setWireVersion NOTIFY wireVersionChanged)

public:
    enum Topology {
        Star,   // Nodes connect only to host
        Mesh    // Everyone connects to everyone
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
        Cloud,  // Internet: Uses PeerJS server (only mode supported in WASM)
        Local   // LAN: Not supported in WASM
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
    // Sends a ping to every peer. A peer that leaves one unanswered, and
    // sends nothing else either, for gracePeriod ms is dropped (#299)
    void ping();
    int stateAgeMs(const QString &nodeId) const;
    int keyedStateAgeMs(const QString &nodeId, const QString &key) const;
    // How long the fastest state from nodeId in the last 3 s took, in
    // session ms; NaN before one arrived (#304)
    double transitMs(const QString &nodeId) const;

    // Replicated objects (#306), see replica.h and the native backend
    QString spawnObject(const QString &type, const QVariantMap &props, const QString &owner,
                        const QString &onOwnerLeft);
    bool despawnObject(const QString &id);
    bool setObjectOwner(const QString &id, const QString &owner);
    void sendObjectState(const QString &id, const QVariant &data);
    void settleObjectState(const QString &id, const QVariant &data);
    bool setSessionProperty(const QString &name, const QVariant &value);
    QVariantList objects() const;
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
    // A joiner lost its host (#376); reason is one of hostloss.h's codes,
    // already in hostLostReason when connected turned false.
    // errorOccurred(message) follows
    void hostLost(const QString &reason, const QString &message);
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
    // The PeerJS server connection dropped after it was up; the data
    // connections stay and PeerJS reconnects under the same id (#299)
    void signalingLost();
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
    void wireVersionChanged();
    void sessionClockChanged();

public:
    // Callbacks from JavaScript (via Emscripten)
    void onNetworkCreated(const char* networkId);
    void onConnectedToNetwork(const char* nodeId);
    void onNodeJoined(const char* nodeId);
    void onNodeLeft(const char* nodeId);
    void onMessage(const char* linkPeerId, const char* data, bool isState);
    void onSystem(const char* json);
    void onError(const char* errorMsg);
    // A node's connection closed without a goodbye, and with one
    void onLinkLost(const char* nodeId);
    void onBye(const char* nodeId);
    // Coming back (#325): what a joiner says on its new connection, what the
    // host's answer to that is worth - 1 for back, 0 for another try, -1 for
    // no more of them - and how it went
    QByteArray helloAgain() const;
    int judgeBack(const char* json) const;
    void onBack(int holdMs);
    void onTryFailed(bool giveUp, const char* why);
    void onSignalingLost();
    void onSignalingRestored();
    void onDiagnostic(const char* phase, const char* detail);
    // A pong arrived: sentLocal is the ping's send time and receivedLocal
    // the pong's arrival, both on performance.now(); hostTime the session
    // time the peer answered with, -1 if it gave none (#304)
    void onPong(const char* peerId, double sentLocal, double hostTime, double receivedLocal);
    // The join handshake (#323): a pending joiner's first message on the
    // host, the host's first answer on a joiner
    void onHello(const char* peerId, const char* json);
    void onHandshakeReply(const char* nodeId, const char* json);
    // A joiner reached a connection phase; ms is how long the one before took
    void onPhase(const char* phase, int ms);

private:
    void initPeerJS();
    QString generateNetworkCode() const;
    void setConnectionPhase(const QString &phase);
    void emitDiag(const QString &phase, const QString &detail);
    // True (after reporting the error) when linkConditions.dropSignaling
    // makes the signaling server unreachable
    bool refuseWhileSignalingDropped();
    void heard(const QString &linkPeer);
    void checkLiveness();
    void armLivenessCheck();
    // Pings a link peer that has gone quiet, so its deadline starts right
    // after the silence does and not at the next 2 s ping
    void probeQuietPeers();
    // A joiner's host left, went silent or its link closed: the network
    // is over, every node it knew is reported gone
    // By value: tearDown() clears where they come from (#325)
    void loseHost(QString reason, QString message);
    // ---- Coming back (#325) ----
    struct Place {
        QString key;
        // clock_ time since when its node is away, -1 while it is not
        qint64 awaySinceMs = -1;
    };
    // To every node but one, those included that are away
    void tell(const QJsonObject &msg, const QString &exceptNode = QString());
    // The nodes this one has a connection to
    QStringList links() const;
    QString fingerprints(const QString &nodeId) const;
    void refuse(const QString &peer, const QString &reason, const QString &message);
    void linkGone(const QString &nodeId, const QString &reason, const QString &message);
    void dropNode(const QString &nodeId);
    void letGo(const QString &nodeId);
    void setAway(const QString &nodeId, bool away);
    void checkPlaces();
    void takeBack(const QString &peer, const QJsonObject &hello);
    bool cutOff() const;
    void comeBack();
    // Empty while the host is not lost, cleared by createRoom()/joinRoom()
    void setHostLostReason(const QString &reason);
    void removeNode(const QString &nodeId);
    // leave() without the goodbye: everything back to Disconnected
    void tearDown(bool goodbye);
    void setAcceptingJoins(bool accepting);
    void setupReplicas();
    // Reliable, to one node
    void sendJson(const QString &nodeId, const QJsonObject &msg);
    // The pings that sync a joiner's session clock right after the welcome
    void syncBurst();
    // performance.now(), what the session clock and the pings read
    double localMs() const;

    QString networkId_;
    QString nodeId_;
    QString hostId_;  // node id of the host, the same on every node
    bool isHost_ = false;
    bool connected_ = false;
    QString hostLostReason_;
    int maxNodes_ = 8;
    Topology topology_ = Star;
    Status status_ = Disconnected;
    bool autoRelay_ = true;
    SignalingMode signalingMode_ = Cloud;  // WASM only supports Cloud
    QStringList nodes_;

    // Custom signaling
    QString signalingUrl_;
    bool verifySignalingCertificate_ = true;

    // ICE configuration
    QVariantList iceServers_;

    // Diagnostics
    bool verbose_ = false;
    QString connectionPhase_;
    QVariantMap phaseTiming_;
    int latency_ = -1;
    QVariantMap peerLatencies_;
    // States that came over each peer's link, as the native peerStats
    // counts them (#307)
    QHash<QString, qint64> peerStateRecv_;

    // State sync bookkeeping - keyed by ORIGIN node id
    void forgetSender(const QString &nodeId);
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

    // Holds the simulated link's conditions (#301). The traffic itself is
    // conditioned in JS by link_conditioner.js, which sees every packet -
    // relays and pongs never pass through C++ here.
    clay::network::LinkConditioner conditions_;

    // A peer that leaves a ping unanswered this long counts as gone (#299).
    // Keyed by the peer at the other end of a link: the clock_ time of the
    // first ping sent since it was last heard from.
    int gracePeriod_ = 5000;
    QHash<QString, qint64> unansweredSinceMs_;
    QHash<QString, qint64> lastHeardMs_;
    QTimer livenessCheck_;
    QTimer quietProbe_;
    bool acceptingJoins_ = false;

    // Coming back after a dropout (#325): on the host the place of each
    // joiner, on a joiner its own under the host's id
    int holdTime_ = clay::network::resume::kHoldMs;
    QHash<QString, Place> places_;
    QStringList awayNodes_;
    QTimer placeCheck_;
    int holdMs_ = 0;        // what the host said
    QString saidToken_;     // the client token it joined with
    QString cutReason_;
    QString cutMessage_;
    int tries_ = 0;
    QTimer tryEnds_;
    QTimer tryAgain_;
    bool signalingDown_ = false;

    // The join handshake (#323)
    QString password_;
    QString appId_;
    QString clientToken_;
    int wireVersion_;
    QVariantMap clientTokens_;  // host: each joiner's token, by node id

    // clock_ times of host()/join() and of the hello, for phaseTiming
    qint64 connectStartMs_ = 0;
    qint64 handshakeStartMs_ = -1;

    int instanceId_ = -1;
    static int nextInstanceId_;
};
