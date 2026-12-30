// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "claynetwork_wasm.h"
#include "sender.h"
#include "handshake.h"
#include "hostloss.h"
#include "plainvalue.h"
#include "resume.h"
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRandomGenerator>
#include <QUuid>

namespace hs = clay::network::handshake;
namespace hostloss = clay::network::hostloss;
namespace rs = clay::network::resume;

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/val.h>
#include <map>
#include "link_conditioner_js.h"  // generated from link_conditioner.js
#include "delivery_js.h"          // generated from delivery.js

// Global registry for callback routing
static std::map<int, ClayNetwork*> g_networkRegistry;
int ClayNetwork::nextInstanceId_ = 0;

// JavaScript: Load PeerJS library dynamically (CDN with local fallback)
EM_JS(void, js_load_peerjs, (), {
    if (Module.clayPeerJSLoaded) return;
    if (Module.clayPeerJSLoading) return;

    Module.clayPeerJSLoading = true;
    Module.clayPeerJSReady = new Promise((resolve, reject) => {
        // Already loaded externally (e.g. via <script> tag)?
        if (typeof Peer !== 'undefined') {
            Module.clayPeerJSLoaded = true;
            Module.clayPeerJSLoading = false;
            console.log('[ClayNetwork] PeerJS already available');
            resolve();
            return;
        }

        var onLoaded = function(src) {
            Module.clayPeerJSLoaded = true;
            Module.clayPeerJSLoading = false;
            console.log('[ClayNetwork] PeerJS loaded from ' + src);
            resolve();
        };

        var script = document.createElement('script');
        script.src = 'https://unpkg.com/peerjs@1.5.4/dist/peerjs.min.js';
        script.onload = function() { onLoaded('CDN'); };
        script.onerror = function() {
            // Fallback: load vendored local copy
            console.warn('[ClayNetwork] CDN unavailable, trying local fallback');
            var local = document.createElement('script');
            local.src = '/demo/webdojo/peerjs.min.js';
            local.onload = function() { onLoaded('local'); };
            local.onerror = function(e) {
                Module.clayPeerJSLoading = false;
                console.error('[ClayNetwork] Failed to load PeerJS', e);
                reject(e);
            };
            document.head.appendChild(local);
        };
        document.head.appendChild(script);
    });
});

// JavaScript: Evaluate the link conditioner (link_conditioner.js) once per page
EM_JS(void, js_install_conditioner, (const char* source), {
    if (Module.clayLinkConditioner) return;
    const module = { exports: {} };
    (new Function('module', UTF8ToString(source)))(module);
    Module.clayLinkConditioner = module.exports;
});

// JavaScript: The same with the count of reliable messages (delivery.js, #325)
EM_JS(void, js_install_delivery, (const char* source), {
    if (Module.clayDelivery) return;
    const module = { exports: {} };
    (new Function('module', UTF8ToString(source)))(module);
    Module.clayDelivery = module.exports;
});

// JavaScript: Initialize network instance
EM_JS(void, js_init_network, (int instanceId), {
    if (!Module.clayNetwork) {
        Module.clayNetwork = {};
    }

    Module.clayNetwork[instanceId] = {
        peer: null,
        connections: new Map(),
        // Per node that has a place (#325), the count of the reliable
        // messages with it; it outlives the connection
        places: new Map(),
        // Per peer, the lossy state channel: a second RTCDataChannel
        // (label 'state', unordered, no retransmits) on that peer's
        // connection, like the native backend's - not a PeerJS connection
        // of its own (#307)
        stateConns: new Map(),
        networkId: null,
        nodeId: null,
        isHost: false,
        topology: 0, // 0 = Star, 1 = Mesh
        maxNodes: 8,
        autoRelay: true,
        verbose: false,
        iceServers: null,
        pingTimers: new Map(),
        // The signaling connection of a live network dropped and is being
        // re-established under the same id (#299)
        sessionUp: false,
        signalingDown: false,
        retryTimer: null,
        retryDelay: 0,
        // Simulated link (#301): every send() and every 'data' event of the
        // node's connections passes through it
        conditioner: Module.clayLinkConditioner.create(),
        // performance.now() when this node created its network, -1 when it
        // hosts none: a pong from the host carries the session time (#304)
        sessionOrigin: -1
    };
});

// JavaScript: The clock the session clock and the pings read (#304). Not
// emscripten_get_now(): with threads that counts from the epoch, and the
// pings and pongs are stamped in JS
EM_JS(double, js_now, (), {
    return performance.now();
});

// JavaScript: The host's session clock starts at origin, -1 ends it (#304)
EM_JS(void, js_set_session_origin, (int instanceId, double origin), {
    const state = Module.clayNetwork[instanceId];
    if (state) state.sessionOrigin = origin;
});

// JavaScript: Set the simulated link's conditions (normalized by C++)
EM_JS(void, js_set_link_conditions, (int instanceId, const char* json), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;
    const wasDropped = state.conditioner.dropSignaling();
    state.conditioner.setConditions(JSON.parse(UTF8ToString(json)));
    // Cut the signaling connection the way a server or network drop would;
    // the data connections stay, like they do on a real drop
    if (!wasDropped && state.conditioner.dropSignaling() && state.peer
        && !state.peer.disconnected && !state.peer.destroyed) {
        state.peer.disconnect();
    }
});

// JavaScript: Set autoRelay property
EM_JS(void, js_set_auto_relay, (int instanceId, int autoRelay), {
    const state = Module.clayNetwork[instanceId];
    if (state) {
        state.autoRelay = autoRelay !== 0;
    }
});

// JavaScript: Set verbose mode
EM_JS(void, js_set_verbose, (int instanceId, int verbose), {
    const state = Module.clayNetwork[instanceId];
    if (state) {
        state.verbose = verbose !== 0;
    }
});

// JavaScript: Set ICE servers configuration
EM_JS(void, js_set_ice_servers, (int instanceId, const char* iceJson), {
    const state = Module.clayNetwork[instanceId];
    if (state) {
        const json = UTF8ToString(iceJson);
        state.iceServers = json ? JSON.parse(json) : null;
    }
});

// JavaScript: Set custom signaling URL
EM_JS(void, js_set_signaling_url, (int instanceId, const char* urlStr), {
    const state = Module.clayNetwork[instanceId];
    if (state) {
        state.signalingUrl = UTF8ToString(urlStr) || '';
    }
});

// JavaScript: Send ping to all peers
EM_JS(void, js_ping, (int instanceId), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;

    state.connections.forEach((conn) => {
        if (Module.clayIsNode(conn)) Module.clayPing(state, conn);
    });
});

// JavaScript: Ping one peer (a quiet one, #299)
EM_JS(void, js_ping_peer, (int instanceId, const char* peerId), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;
    const conn = state.connections.get(UTF8ToString(peerId));
    if (conn && Module.clayIsNode(conn)) Module.clayPing(state, conn);
});

// JavaScript: Initialize helper functions on Module (called once)
EM_JS(void, js_init_helpers, (), {
    if (Module.clayHelpers) return;
    Module.clayHelpers = true;

    // A connection that carries traffic: open, and past the handshake
    // (#323) - a joiner the host has not taken gets nothing but its answer
    Module.clayIsNode = function(conn) {
        return conn.open && !conn.__clayPending;
    };

    // A connection is kept under the id of its node, conn.__clayNode. That is
    // the PeerJS id of the other end, but for a node that came back (#325): it
    // keeps its id and has a new connection from another PeerJS id.
    Module.clayIsCurrent = function(state, conn) {
        return state.connections.get(conn.__clayNode) === conn;
    };
    // What a joiner's try to come back is kept under, beside its host
    Module.clayTry = '#try';

    // A reliable message to one node. One that both sides count (resume.h)
    // waits for a node that is away.
    Module.clayTell = function(state, nodeId, obj, size) {
        const place = state.places.get(nodeId);
        if (place && Module.clayDelivery.counts(obj))
            place.sent(obj, size === undefined ? JSON.stringify(obj).length : size);
        const conn = state.connections.get(nodeId);
        if (conn && Module.clayIsNode(conn)) conn.send(obj);
    };
    // Every node, those included that are away
    Module.clayNodeIds = function(state) {
        const ids = new Set(state.places.keys());
        state.connections.forEach(function(c, id) { if (Module.clayIsNode(c)) ids.add(id); });
        return ids;
    };
    Module.clayTellAll = function(state, obj, exceptNode) {
        const size = JSON.stringify(obj).length;
        Module.clayNodeIds(state).forEach(function(id) {
            if (id !== exceptNode) Module.clayTell(state, id, obj, size);
        });
    };

    // How many of its messages have come goes with each ping and pong
    Module.clayWithCount = function(state, conn, msg) {
        const place = state.places.get(conn.__clayNode);
        if (place) msg.n = place.tell();
        return msg;
    };
    // Only this node reads ts back, from the pong: its monotonic clock
    Module.clayPing = function(state, conn) {
        conn.send(Module.clayWithCount(state, conn, { t: 'p', ts: performance.now() }));
    };
    // A message over a node's reliable connection: it is counted, or tells
    // how far the other one is
    Module.clayTook = function(state, conn, parsed, size) {
        const place = state.places.get(conn.__clayNode);
        if (!place) return;
        if ((parsed.t === 'p' || parsed.t === 'P') && parsed.n !== undefined)
            place.confirm(parsed.n);
        else if (Module.clayDelivery.counts(parsed) && place.took(size))
            Module.clayPing(state, conn);
    };

    // Ping and pong (not relayed). The pong echoes the ping's time and,
    // from the host, adds its session time; the arrival is read here, not
    // after a queued call into C++, so a joiner's session clock sync
    // measures the round trip and nothing else (#304)
    Module.clayAnswerPing = function(state, conn, parsed) {
        const pong = { t: 'P', ts: parsed.ts };
        if (state.sessionOrigin >= 0) pong.st = performance.now() - state.sessionOrigin;
        conn.send(Module.clayWithCount(state, conn, pong));
    };
    Module.clayOnPong = function(instanceId, peerId, parsed) {
        Module._clay_net_pong(instanceId, stringToNewUTF8(peerId), Number(parsed.ts),
                              typeof parsed.st === 'number' ? parsed.st : -1,
                              performance.now());
    };

    // Build PeerJS config with ICE servers and optional custom signaling
    Module.clayBuildPeerConfig = function(state) {
        var cfg = { debug: 1 };
        if (state.iceServers && state.iceServers.length > 0) {
            cfg.config = { iceServers: state.iceServers.map(function(s) {
                if (typeof s === 'string') return { urls: s };
                return s;
            })};
        }
        if (state.signalingUrl) {
            var url = new URL(state.signalingUrl);
            cfg.host = url.hostname;
            cfg.port = parseInt(url.port) || (url.protocol === 'wss:' ? 443 : 80);
            cfg.path = url.pathname;
            cfg.secure = url.protocol === 'wss:';
            cfg.key = 'peerjs';
        }
        return cfg;
    };

    // A connection's counters - the native backend's per-peer stats (#307).
    // They live on the PeerJS connection, so a peer that connects again
    // starts from zero, as it does natively. Sizes are counted in UTF-16
    // units, which for the ASCII JSON on the wire are its bytes.
    Module.clayStats = function(conn) {
        if (!conn.__clayStats)
            conn.__clayStats = { msgSent: 0, msgRecv: 0, bytesSent: 0, bytesRecv: 0, stateSent: 0 };
        return conn.__clayStats;
    };

    // Route a connection's send() through the node's link conditioner, and
    // count what leaves
    Module.clayConditionSend = function(state, conn) {
        if (conn.__clayRawSend) return;
        const raw = conn.send.bind(conn);
        conn.__clayRawSend = raw;
        conn.send = function(obj) {
            const text = JSON.stringify(obj);
            state.conditioner.offer('out', false, text.length, function() {
                if (!conn.open) return;
                raw(obj);
                const s = Module.clayStats(conn);
                s.msgSent++;
                s.bytesSent += text.length;
            });
        };
    };

    // Wrap a 'data' handler of conn so what arrives passes the link
    // conditioner first, and is counted
    Module.clayConditionData = function(state, stateChannel, conn, handler) {
        return function(data) {
            const text = typeof data === 'string' ? data : JSON.stringify(data);
            state.conditioner.offer('in', stateChannel, text.length, function() {
                const s = Module.clayStats(conn);
                s.msgRecv++;
                s.bytesRecv += text.length;
                handler(text);
            });
        };
    };

    // The state channel's messages are text from a browser and bytes from
    // a native node, which sends them the way PeerJS's JSON mode does
    Module.clayTextDecoder = new TextDecoder();

    // The offering side of a connection opens its state channel on it, once
    // the connection is open (#307). The channel is unordered and never
    // retransmits: a lost state is gone, the next one replaces it. PeerJS's
    // connect() cannot ask for that - it turns reliable: false into
    // {ordered: false} and retransmits - and a second PeerJS connection is
    // a second peer connection, which a native node takes as a replacement
    // of the first. One more channel on the same peer connection needs no
    // new negotiation: it is announced in-band, like the native backend's.
    Module.clayOpenStateChannel = function(instanceId, conn) {
        const pc = conn.peerConnection;
        if (!pc) return;
        let dc;
        try {
            dc = pc.createDataChannel('state', { ordered: false, maxRetransmits: 0 });
        } catch (e) {
            Module.clayDiag(instanceId, 'datachannel', 'No state channel: ' + e);
            return;
        }
        Module.claySetupStateChannel(instanceId, conn, dc);
    };

    // The answering side takes the state channel the other side opened. PeerJS
    // would take any channel that arrives as the connection's own, so the
    // state channel is caught before it gets there.
    Module.clayCatchStateChannel = function(instanceId, conn) {
        const pc = conn.peerConnection;
        if (!pc || pc.__clayCatching) return;
        pc.__clayCatching = true;
        const peerJs = pc.ondatachannel;
        pc.ondatachannel = function(ev) {
            if (ev.channel.label === 'state') {
                Module.claySetupStateChannel(instanceId, conn, ev.channel);
                return;
            }
            if (peerJs) peerJs.call(pc, ev);
        };
    };

    // The state channel of the connection conn
    Module.claySetupStateChannel = function(instanceId, conn, dc) {
        var state = Module.clayNetwork[instanceId];
        if (!state || !Module.clayIsCurrent(state, conn)) return;
        dc.binaryType = 'arraybuffer';
        const prev = state.stateConns.get(conn.__clayNode);
        if (prev && prev !== dc) { try { prev.close(); } catch (e) {} }
        state.stateConns.set(conn.__clayNode, dc);
        dc.__clayConn = conn;
        dc.onmessage = function(ev) {
            const text = typeof ev.data === 'string' ? ev.data
                                                     : Module.clayTextDecoder.decode(ev.data);
            state.conditioner.offer('in', true, text.length, function() {
                // A state that overtook the connection's handover counts for nothing
                if (!Module.clayIsCurrent(state, conn)) return;
                const s = Module.clayStats(conn);
                s.msgRecv++;
                s.bytesRecv += text.length;
                Module.clayOnStateData(instanceId, conn.__clayNode, text);
            });
        };
        // What the browser made of the channel, either side's
        dc.onopen = function() {
            console.log('[ClayNetwork] State channel open with ' + conn.__clayNode + ' - ordered: '
                        + dc.ordered + ', maxRetransmits: ' + dc.maxRetransmits);
        };
        dc.onclose = function() {
            if (state.stateConns.get(conn.__clayNode) === dc) state.stateConns.delete(conn.__clayNode);
        };
        dc.onerror = function() {};
    };

    // An open state channel with peerId, or null
    Module.clayStateChannel = function(state, peerId) {
        const dc = state.stateConns.get(peerId);
        return dc && dc.readyState === 'open' ? dc : null;
    };

    // A state to one node: over the state channel, through the link
    // conditioner as a lossy datagram - or, until that channel is open,
    // over the reliable connection. text is the message, obj() parses it.
    Module.claySendState = function(state, peerId, conn, text, obj) {
        const dc = Module.clayStateChannel(state, peerId);
        if (dc) {
            state.conditioner.offer('out', true, text.length, function() {
                if (dc.readyState !== 'open') return;
                try { dc.send(text); } catch (e) { return; }
                const s = Module.clayStats(conn);
                s.stateSent++;
                s.bytesSent += text.length;
            });
        } else if (conn.open) {
            conn.send(obj());
        }
    };

    // Signaling errors that mean the server connection is gone, not that a
    // request failed: once the session is up they start a reconnect (#299)
    Module.claySignalingErrors = ['network', 'socket-error', 'socket-closed',
                                  'server-error', 'unavailable-id', 'disconnected'];

    // The signaling connection of a live peer dropped: C++ hears of it once
    // per outage, and PeerJS reconnects under the same id until it is back
    Module.clayOnSignalingDown = function(instanceId, peer) {
        var state = Module.clayNetwork[instanceId];
        if (!state || state.peer !== peer || peer.destroyed) return;
        if (!state.signalingDown) {
            state.signalingDown = true;
            state.retryDelay = 0;
            Module._clay_net_signaling_lost(instanceId);
        }
        Module.clayRetrySignaling(instanceId, peer);
    };

    Module.clayRetrySignaling = function(instanceId, peer) {
        var state = Module.clayNetwork[instanceId];
        if (!state || state.retryTimer) return;
        state.retryDelay = state.retryDelay ? Math.min(state.retryDelay * 2, 4000) : 1000;
        state.retryTimer = setTimeout(function() {
            state.retryTimer = null;
            if (state.peer !== peer || peer.destroyed || !state.signalingDown) return;
            // Still dropped by the link conditioner, or a reconnect under way
            if (state.conditioner.dropSignaling() || !peer.disconnected) {
                Module.clayRetrySignaling(instanceId, peer);
                return;
            }
            Module.clayDiag(instanceId, 'signaling', 'Reconnecting to signaling as ' + state.nodeId);
            try {
                peer.reconnect();
            } catch (e) {
                Module.clayRetrySignaling(instanceId, peer);
            }
        }, state.retryDelay);
    };

    // A peer's 'open': true when it is a reconnect, which sets nothing up again
    Module.clayOnSignalingOpen = function(instanceId, peer) {
        var state = Module.clayNetwork[instanceId];
        if (!state || state.peer !== peer || !state.signalingDown) return false;
        state.signalingDown = false;
        state.retryDelay = 0;
        if (state.retryTimer) { clearTimeout(state.retryTimer); state.retryTimer = null; }
        Module._clay_net_signaling_restored(instanceId);
        return true;
    };

    // True when a peer error was a signaling drop and is handled as one
    Module.clayOnPeerError = function(instanceId, peer, err) {
        var state = Module.clayNetwork[instanceId];
        if (!state || state.peer !== peer) return true;
        if (state.sessionUp && Module.claySignalingErrors.indexOf(err.type) >= 0) {
            Module.clayDiag(instanceId, 'signaling', 'Signaling: ' + (err.message || err.type));
            Module.clayOnSignalingDown(instanceId, peer);
            return true;
        }
        return false;
    };

    // Ends the connection of a node without a report of it: it is not the
    // node's any more when it closes
    Module.clayCloseConnection = function(state, nodeId) {
        const conn = state.connections.get(nodeId);
        const sc = state.stateConns.get(nodeId);
        state.connections.delete(nodeId);
        state.stateConns.delete(nodeId);
        if (sc) { try { sc.close(); } catch (e) {} }
        if (conn) { try { conn.close(); } catch (e) {} }
    };
    // conn is from now on the connection of nodeId (#325)
    Module.clayMoveConnection = function(state, conn, nodeId) {
        Module.clayCloseConnection(state, nodeId);
        const sc = state.stateConns.get(conn.__clayNode);
        state.connections.delete(conn.__clayNode);
        state.stateConns.delete(conn.__clayNode);
        conn.__clayNode = nodeId;
        conn.__clayPending = false;
        state.connections.set(nodeId, conn);
        if (sc) state.stateConns.set(nodeId, sc);
    };

    // The host takes a joiner back as nodeId (#325): the welcome, then all it
    // has missed. 0 when the joiner left meanwhile, -1 when it has missed
    // more than there still is.
    Module.clayTakeBack = function(instanceId, peerId, nodeId, welcome, got) {
        var state = Module.clayNetwork[instanceId];
        if (!state) return 0;
        const conn = state.connections.get(peerId);
        if (!conn || !conn.__clayPending || !conn.open) return 0;
        const place = state.places.get(nodeId);
        if (!place || !place.confirm(got)) return -1;
        Module.clayMoveConnection(state, conn, nodeId);
        welcome.re.got = place.tell();
        conn.send(welcome);
        place.kept().forEach(function(m) { conn.send(m); });
        return 1;
    };

    // The host takes a joiner that passed the handshake: the welcome first,
    // then its roster, then everyone else hears of it. False when the
    // joiner left while C++ was judging its hello - there is nobody to take.
    Module.clayAdmit = function(instanceId, peerId, welcome) {
        var state = Module.clayNetwork[instanceId];
        if (!state) return false;
        var conn = state.connections.get(peerId);
        if (!conn || !conn.__clayPending || !conn.open) return false;
        conn.__clayPending = false;
        if (welcome.key) state.places.set(peerId, Module.clayDelivery.create());
        conn.send(welcome);
        var others = [];
        var away = [];
        Module.clayNodeIds(state).forEach(function(id) {
            if (id === peerId) return;
            others.push(id);
            if (!state.connections.has(id)) away.push(id);
        });
        Module.clayTell(state, peerId, { t: 'y', sys: 'roster', nodes: others, away: away });
        Module.clayTellAll(state, { t: 'y', sys: 'node_joined', nodeId: peerId }, peerId);
        return true;
    };

    // The host refuses a joiner: it reads why, then its connection closes
    Module.clayRefuse = function(instanceId, peerId, refusal) {
        var state = Module.clayNetwork[instanceId];
        if (!state) return;
        var conn = state.connections.get(peerId);
        if (!conn || !conn.__clayPending) return;
        state.connections.delete(peerId);
        var sc = state.stateConns.get(peerId);
        state.stateConns.delete(peerId);
        if (sc) { try { sc.close(); } catch (e) {} }
        conn.send(refusal);
        setTimeout(function() { try { conn.close(); } catch (e) {} }, 200);
    };

    // Emit diagnostic from JS
    Module.clayDiag = function(instanceId, phase, detail) {
        var state = Module.clayNetwork ? Module.clayNetwork[instanceId] : null;
        if (state && state.verbose) {
            Module._clay_net_diag(instanceId, stringToNewUTF8(phase), stringToNewUTF8(detail));
        }
    };

    // Relay a state update to all other peers, preferring the lossy state
    // connection and falling back to the reliable one.
    Module.clayRelayState = function(state, parsed, exceptPeer) {
        var text = null;
        state.connections.forEach(function(c, pid) {
            if (pid === exceptPeer || c.__clayPending) return;
            if (text === null) text = JSON.stringify(parsed);
            Module.claySendState(state, pid, c, text, function() { return parsed; });
        });
    };

    // A host that relays nothing still relays objects: every node sees an
    // object, whoever owns it (#306). Receivers take an entry only from
    // the object's owner.
    Module.clayRelayObjects = function(state, parsed, peerId) {
        if (!Array.isArray(parsed.e)) return;
        var objects = parsed.e.filter(function(e) { return e && e.o !== undefined; });
        if (objects.length === 0) return;
        var copy = Object.assign({}, parsed, { e: objects, from: peerId });
        Module.clayRelayState(state, copy, peerId);
    };

    // Shared handler for data arriving on a state connection. Like every
    // message it goes to C++ with the peer at the other end of the link;
    // C++ decides whether a "from" in it counts (attributeSender, #298).
    Module.clayOnStateData = function(instanceId, peerId, data) {
        var state = Module.clayNetwork[instanceId];
        if (!state) return;
        // Only a node's state counts, and only a node's is relayed (#323)
        var link = state.connections.get(peerId);
        if (!link || link.__clayPending) return;
        var msg = typeof data === 'string' ? data : JSON.stringify(data);
        var parsed = JSON.parse(msg);
        if (state.isHost && state.autoRelay && state.topology === 0) {
            parsed.from = peerId;
            Module.clayRelayState(state, parsed, peerId);
            msg = JSON.stringify(parsed);
        } else if (state.isHost && state.topology === 0 && parsed.t === 'b') {
            Module.clayRelayObjects(state, parsed, peerId);
        }
        Module._clay_net_message(instanceId,
            stringToNewUTF8(peerId), stringToNewUTF8(msg), 1);
    };

    // Setup ICE state tracking on a connection
    Module.clayTrackIce = function(instanceId, conn, peerId) {
        var state = Module.clayNetwork ? Module.clayNetwork[instanceId] : null;
        if (!state) return;
        try {
            var pc = conn.peerConnection;
            if (!pc) return;

            pc.addEventListener('iceconnectionstatechange', function() {
                Module.clayDiag(instanceId, 'ice', 'Peer ' + peerId.substring(0, 8) + ': ' + pc.iceConnectionState);
            });

            pc.addEventListener('icecandidate', function(event) {
                if (event.candidate) {
                    var c = event.candidate.candidate;
                    var type = 'unknown';
                    if (c.indexOf('typ host') >= 0) type = 'host';
                    else if (c.indexOf('typ srflx') >= 0) type = 'srflx';
                    else if (c.indexOf('typ relay') >= 0) type = 'relay';
                    else if (c.indexOf('typ prflx') >= 0) type = 'prflx';
                    Module.clayDiag(instanceId, 'ice', 'Candidate: ' + type + ' (' + peerId.substring(0, 8) + ')');
                }
            });
        } catch (e) {}
    };
});

// JavaScript: Create a network (become host)
EM_JS(void, js_create_network, (int instanceId, const char* networkCode, int topology, int maxNodes,
                                int handshakeTimeoutMs), {
    const networkId = UTF8ToString(networkCode);
    const state = Module.clayNetwork[instanceId];
    state.topology = topology;
    state.maxNodes = maxNodes;
    state._startTime = Date.now();

    Module.clayDiag(instanceId, 'signaling', 'Connecting to signaling...');

    Module.clayPeerJSReady.then(() => {
        const cfg = Module.clayBuildPeerConfig(state);
        // Host uses network code as peer ID for easy discovery
        const peer = new Peer(networkId, cfg);
        state.peer = peer;

        peer.on('open', (id) => {
            if (Module.clayOnSignalingOpen(instanceId, peer)) return;
            if (state.peer !== peer) return;
            state.sessionUp = true;
            console.log('[ClayNetwork] Network created:', id);
            state.networkId = id;
            state.nodeId = id;
            state.isHost = true;
            const sigMs = Date.now() - state._startTime;
            Module.clayDiag(instanceId, 'signaling', 'Signaling ready (' + sigMs + 'ms)');
            Module._clay_net_created(instanceId, stringToNewUTF8(id));
        });

        peer.on('connection', (conn) => {
            if (state.peer !== peer) return;
            // A build before #307 opened its state channel as a second
            // connection; taken as one, it would replace the node's own
            if (conn.label === 'clay_state') {
                Module.clayDiag(instanceId, 'datachannel',
                    'Closed a state connection from ' + conn.peer.substring(0, 8) + ', an older build');
                try { conn.close(); } catch (e) {}
                return;
            }

            // Every join has an id of its own, and so has every try to come
            // back (#325); another connection in the name of a node that is in
            // or away would take its place
            const nodeIds = Module.clayNodeIds(state);
            if (nodeIds.has(conn.peer) || conn.peer === Module.clayTry) {
                console.log('[ClayNetwork] Closed a second connection of', conn.peer);
                try { conn.close(); } catch (e) {}
                return;
            }

            // For each node that is away one more is heard: it may be that
            // one, and says so in its hello
            let pending = 0;
            let away = 0;
            state.connections.forEach((c) => { if (c.__clayPending) pending++; });
            nodeIds.forEach((id) => { if (!state.connections.has(id)) away++; });
            if (nodeIds.size + pending - away >= state.maxNodes - 1) {
                console.log('[ClayNetwork] Network full, rejecting:', conn.peer);
                Module.clayDiag(instanceId, 'signaling', 'Rejected ' + conn.peer.substring(0, 8) + ' (network full)');
                // Send rejection before closing
                conn.on('open', () => {
                    conn.send({ t: 'R', r: 'Network full' });
                    setTimeout(() => conn.close(), 100);
                });
                return;
            }

            console.log('[ClayNetwork] Node connecting:', conn.peer);
            conn.__clayNode = conn.peer;
            state.connections.set(conn.peer, conn);
            Module.clayConditionSend(state, conn);
            Module.clayCatchStateChannel(instanceId, conn);
            Module.clayTrackIce(instanceId, conn, conn.peer);

            // No node until it passed the handshake (#323): its first
            // message goes to C++, which admits or refuses it - and so
            // does silence (Module.clayAdmit, Module.clayRefuse)
            conn.__clayPending = true;
            const judge = (msg) => {
                if (conn.__clayJudging) return;
                conn.__clayJudging = true;
                Module._clay_net_hello(instanceId, stringToNewUTF8(conn.peer), stringToNewUTF8(msg));
            };
            conn.on('open', () => {
                console.log('[ClayNetwork] Node connected, awaiting its hello:', conn.peer);
                setTimeout(() => {
                    if (conn.__clayPending && Module.clayIsCurrent(state, conn)) judge('{}');
                }, handshakeTimeoutMs);
            });

            conn.on('data', Module.clayConditionData(state, false, conn, (data) => {
                // Not after the node was dropped, or has another connection
                if (!Module.clayIsCurrent(state, conn)) return;
                const msg = typeof data === 'string' ? data : JSON.stringify(data);
                if (conn.__clayPending) {
                    judge(msg);
                    return;
                }
                const parsed = JSON.parse(msg);
                const node = conn.__clayNode;
                Module.clayTook(state, conn, parsed, msg.length);

                // Handle ping/pong (not relayed)
                if (parsed.t === 'p') {
                    Module.clayAnswerPing(state, conn, parsed);
                    return;
                }
                if (parsed.t === 'P') {
                    Module.clayOnPong(instanceId, node, parsed);
                    return;
                }
                if (parsed.t === 'y') {
                    // A joiner that leaves says so (#299)
                    if (parsed.sys === 'bye') Module._clay_net_bye(instanceId, stringToNewUTF8(node));
                    return;
                }

                // Host in Star topology: relay to other peers if autoRelay is
                // on. Object operations are the host's to send on (#306).
                let outMsg = msg;
                if (state.isHost && !state.autoRelay && state.topology === 0 && parsed.t === 'b')
                    Module.clayRelayObjects(state, parsed, node);
                if (state.isHost && state.autoRelay && state.topology === 0 && parsed.t !== 'o') {
                    // Add "from" field for receivers to know original sender
                    parsed.from = node;
                    outMsg = JSON.stringify(parsed);
                    if (parsed.t === 's' || parsed.t === 'b')
                        Module.clayRelayState(state, parsed, node);
                    else
                        Module.clayTellAll(state, parsed, node);
                }

                const isState = (parsed.t === 's' || parsed.t === 'b');
                Module._clay_net_message(instanceId,
                    stringToNewUTF8(node),
                    stringToNewUTF8(outMsg),
                    isState ? 1 : 0);
            }));

            conn.on('close', () => {
                // Not ours any more: dropped already, or the network was left
                if (!Module.clayIsCurrent(state, conn)) return;
                const node = conn.__clayNode;
                console.log('[ClayNetwork] Connection closed:', node);
                Module.clayCloseConnection(state, node);
                // Gone in the handshake: it never was a node
                if (conn.__clayPending) return;
                // Whether it has left or is away is C++'s to say, also to the
                // others
                Module._clay_net_link_lost(instanceId, stringToNewUTF8(node));
            });

            conn.on('error', (err) => {
                console.error('[ClayNetwork] Connection error:', err);
            });
        });

        peer.on('error', (err) => {
            if (Module.clayOnPeerError(instanceId, peer, err)) return;
            console.error('[ClayNetwork] Peer error:', err);
            Module._clay_net_error(instanceId, stringToNewUTF8(err.message || err.type));
        });

        // Only the server connection: the joiners' data connections stay
        peer.on('disconnected', () => {
            console.log('[ClayNetwork] Disconnected from signaling');
            Module.clayOnSignalingDown(instanceId, peer);
        });
    }).catch((err) => {
        Module._clay_net_error(instanceId, stringToNewUTF8('Failed to load PeerJS'));
    });
});

// JavaScript: The joiner's side of a connection to its host, called once
EM_JS(void, js_init_joining, (), {
    if (Module.clayJoinHost) return;

    // Connects to the host of networkId, through a PeerJS peer of its own. With
    // a hello this node joins. Without one it comes back after a dropout
    // (#325): the connection is a try, kept beside the host's place until the
    // host has said that it still is the node it was.
    Module.clayJoinHost = function(instanceId, networkId, hello) {
        const state = Module.clayNetwork[instanceId];
        if (!state) return;
        const back = !hello;
        let trying = back;
        const cfg = Module.clayBuildPeerConfig(state);
        // Generate random peer ID client-side (avoids HTTP /id request
        // which fails with custom signaling servers)
        const clientId = 'c' + Math.random().toString(36).substring(2, 16);
        const peer = new Peer(clientId, cfg);
        state.peer = peer;

        const failed = (why, giveUp) => {
            if (!trying || state.peer !== peer) return;
            trying = false;
            Module._clay_net_try_failed(instanceId, giveUp ? 1 : 0, stringToNewUTF8(String(why)));
        };

        peer.on('open', (id) => {
            if (!back && Module.clayOnSignalingOpen(instanceId, peer)) return;
            if (back && !trying) {
                Module.clayOnSignalingOpen(instanceId, peer);
                return;
            }
            if (state.peer !== peer) return;
            state.sessionUp = true;
            console.log('[ClayNetwork] Client node ready:', id);
            if (!back) {
                state.nodeId = id;
                state.networkId = networkId;
                state.isHost = false;

                const sigMs = Date.now() - state._startTime;
                state._iceStart = Date.now();
                Module.clayDiag(instanceId, 'signaling', 'Signaling ready (' + sigMs + 'ms)');
                Module._clay_net_phase(instanceId, stringToNewUTF8('ice'), sigMs);
            }
            Module.clayDiag(instanceId, 'ice', 'Connecting to host...');

            // Connect to host - use 'json' serialization for string transfer
            const conn = state.peer.connect(networkId, { reliable: true, serialization: 'json' });
            conn.__clayNode = back ? Module.clayTry : networkId;
            conn.__clayPending = back;
            state.connections.set(conn.__clayNode, conn);
            Module.clayConditionSend(state, conn);
            Module.clayTrackIce(instanceId, conn, networkId);

            // The joiner speaks first, and the host's first answer - its
            // welcome or a refusal - goes to C++ to judge (#323). The host
            // takes no state before its welcome.
            let welcomed = false;
            conn.on('open', () => {
                if (!Module.clayIsCurrent(state, conn)) return;
                if (back) {
                    // Its hello proves something about this very connection
                    conn.send(JSON.parse(UTF8ToString(Module._clay_net_hello_again(instanceId))));
                } else {
                    const totalMs = Date.now() - state._startTime;
                    Module.clayDiag(instanceId, 'datachannel', 'Data channel open (' + totalMs + 'ms), saying hello');
                    Module._clay_net_phase(instanceId, stringToNewUTF8('handshake'),
                                           Date.now() - state._iceStart);
                    conn.send(hello);
                }
                Module.clayOpenStateChannel(instanceId, conn);
            });

            conn.on('data', Module.clayConditionData(state, false, conn, (data) => {
                if (!Module.clayIsCurrent(state, conn)) return;
                const msg = typeof data === 'string' ? data : JSON.stringify(data);
                const parsed = JSON.parse(msg);

                if (!welcomed && back) {
                    // Judged at once and not after a queued call: what comes
                    // next is what this node has missed
                    const good = Module._clay_net_judge_back(instanceId, stringToNewUTF8(msg));
                    const place = state.places.get(networkId);
                    if (good > 0 && !(place && place.confirm(parsed.re.got))) {
                        // The host has missed too much and cannot know it. It
                        // has taken this node back already, so without a
                        // goodbye it would be away once more. The connection
                        // is not the state's from here on: leaving closes
                        // that at once, and the goodbye has to be out first.
                        failed('the host has missed too much', true);
                        state.peer = null;
                        state.connections.delete(conn.__clayNode);
                        const sc = state.stateConns.get(conn.__clayNode);
                        state.stateConns.delete(conn.__clayNode);
                        try { conn.__clayRawSend({ t: 'y', sys: 'bye' }); } catch (e) {}
                        setTimeout(() => {
                            if (sc) { try { sc.close(); } catch (e) {} }
                            try { conn.close(); } catch (e) {}
                            try { peer.destroy(); } catch (e) {}
                        }, 200);
                        return;
                    }
                    if (good <= 0) {
                        failed(parsed.r || 'the host did not take it back', good < 0);
                        return;
                    }
                    welcomed = true;
                    trying = false;
                    console.log('[ClayNetwork] Back in network:', networkId);
                    Module.clayMoveConnection(state, conn, networkId);
                    place.kept().forEach((m) => conn.send(m));
                    Module._clay_net_back(instanceId, parsed.hold | 0);
                    return;
                }
                if (!welcomed) {
                    if (parsed.t === 'H') {
                        welcomed = true;
                        if (parsed.key) state.places.set(networkId, Module.clayDelivery.create());
                        console.log('[ClayNetwork] Connected to network:', networkId);
                    }
                    Module._clay_net_handshake_reply(instanceId, stringToNewUTF8(id), stringToNewUTF8(msg));
                    return;
                }
                Module.clayTook(state, conn, parsed, msg.length);

                // Handle rejection
                if (parsed.t === 'R') {
                    Module._clay_net_error(instanceId, stringToNewUTF8(parsed.r || 'Connection rejected'));
                    return;
                }

                // Roster and mesh bootstrap from the host
                if (parsed.t === 'y') {
                    if (parsed.sys === 'mesh_nodes' && state.topology === 1) {
                        parsed.nodes.forEach((nodeId) => {
                            if (!state.connections.has(nodeId)) {
                                const nodeConn = state.peer.connect(nodeId, { reliable: true, serialization: 'json' });
                                Module.claySetupNodeConnection(instanceId, nodeId, nodeConn, true);
                            }
                        });
                        return;
                    }
                    if (parsed.sys === 'node_joined' && state.topology === 1
                        && !state.connections.has(parsed.nodeId)) {
                        const nodeConn = state.peer.connect(parsed.nodeId, { reliable: true, serialization: 'json' });
                        Module.claySetupNodeConnection(instanceId, parsed.nodeId, nodeConn, true);
                    }
                    if (parsed.sys === 'node_left') {
                        state.connections.delete(parsed.nodeId);
                    }
                    Module._clay_net_system(instanceId, stringToNewUTF8(msg));
                    return;
                }

                // Handle ping/pong (not relayed)
                if (parsed.t === 'p') {
                    Module.clayAnswerPing(state, conn, parsed);
                    return;
                }
                if (parsed.t === 'P') {
                    Module.clayOnPong(instanceId, networkId, parsed);
                    return;
                }

                // The link peer is the host; C++ takes a relayed "from" from it
                const isState = (parsed.t === 's' || parsed.t === 'b');
                Module._clay_net_message(instanceId,
                    stringToNewUTF8(networkId),
                    stringToNewUTF8(msg),
                    isState ? 1 : 0);
            }));

            conn.on('close', () => {
                if (!Module.clayIsCurrent(state, conn)) return;
                Module.clayCloseConnection(state, conn.__clayNode);
                if (back && !welcomed) {
                    failed('the connection closed', false);
                    return;
                }
                console.log('[ClayNetwork] Disconnected from network');
                Module._clay_net_link_lost(instanceId, stringToNewUTF8(networkId));
            });

            conn.on('error', (err) => {
                console.error('[ClayNetwork] Connection error:', err);
                if (back) {
                    failed(err.message || err.type, false);
                    return;
                }
                // One that was welcomed closes next, and may come back
                if (welcomed) return;
                Module._clay_net_error(instanceId, stringToNewUTF8(err.message || 'Connection failed'));
            });
        });

        peer.on('connection', (conn) => {
            if (state.peer !== peer) return;
            // In Star a joiner's only link is to its host, the one that
            // passed the handshake. Anyone else - a stranger that took a
            // node's PeerJS id while that node was reconnecting to
            // signaling - is turned away, so nothing a node trusts (an
            // object's owner, #306) comes over a link without a handshake.
            if (state.topology === 0 && conn.peer !== networkId) {
                console.log('[ClayNetwork] Closed an incoming connection from', conn.peer,
                            '- in Star only the host connects to a joiner');
                Module.clayDiag(instanceId, 'datachannel',
                    'Closed an incoming connection from ' + conn.peer.substring(0, 8) + ', not the host');
                try { conn.close(); } catch (e) {}
                return;
            }
            // A state connection of a build before #307 (see the host's)
            if (conn.label === 'clay_state') {
                try { conn.close(); } catch (e) {}
                return;
            }
            // Accept incoming connections (mesh topology)
            console.log('[ClayNetwork] Incoming mesh connection:', conn.peer);
            Module.claySetupNodeConnection(instanceId, conn.peer, conn, false);
        });

        peer.on('error', (err) => {
            if (trying) {
                failed(err.message || err.type, false);
                return;
            }
            if (Module.clayOnPeerError(instanceId, peer, err)) return;
            console.error('[ClayNetwork] Peer error:', err);
            if (back) return;
            Module._clay_net_error(instanceId, stringToNewUTF8(err.message || err.type));
        });

        peer.on('disconnected', () => {
            console.log('[ClayNetwork] Disconnected from signaling');
            if (trying) {
                failed('disconnected from signaling', false);
                return;
            }
            Module.clayOnSignalingDown(instanceId, peer);
        });
    };

    // Helper to setup node connection handlers
    // offering: this node connected, so it opens the state channel
    Module.claySetupNodeConnection = function(instanceId, nodeId, conn, offering) {
        const state = Module.clayNetwork[instanceId];
        conn.__clayNode = nodeId;
        state.connections.set(nodeId, conn);
        Module.clayConditionSend(state, conn);
        if (!offering) Module.clayCatchStateChannel(instanceId, conn);
        Module.clayTrackIce(instanceId, conn, nodeId);

        conn.on('open', () => {
            console.log('[ClayNetwork] Mesh connected to:', nodeId);
            if (offering) Module.clayOpenStateChannel(instanceId, conn);
        });

        conn.on('data', Module.clayConditionData(state, false, conn, (data) => {
            const msg = typeof data === 'string' ? data : JSON.stringify(data);
            const parsed = JSON.parse(msg);
            if (parsed.t === 'y') return;

            // Handle ping/pong
            if (parsed.t === 'p') {
                Module.clayAnswerPing(state, conn, parsed);
                return;
            }
            if (parsed.t === 'P') {
                Module.clayOnPong(instanceId, nodeId, parsed);
                return;
            }

            // A Mesh link speaks for its own peer only: C++ ignores any
            // "from" in it, the message belongs to nodeId
            const isState = (parsed.t === 's' || parsed.t === 'b');
            Module._clay_net_message(instanceId,
                stringToNewUTF8(nodeId),
                stringToNewUTF8(msg),
                isState ? 1 : 0);
        }));

        conn.on('close', () => {
            state.connections.delete(nodeId);
            Module._clay_net_node_left(instanceId, stringToNewUTF8(nodeId));
        });
    };
});

// JavaScript: Join an existing network
EM_JS(void, js_join_network, (int instanceId, const char* networkCode, int topology,
                              const char* helloJson), {
    const networkId = UTF8ToString(networkCode);
    const hello = JSON.parse(UTF8ToString(helloJson));
    const state = Module.clayNetwork[instanceId];
    state.topology = topology;
    state._startTime = Date.now();

    Module.clayDiag(instanceId, 'signaling', 'Connecting to signaling...');

    Module.clayPeerJSReady.then(() => {
        Module.clayJoinHost(instanceId, networkId, hello);
    }).catch((err) => {
        Module._clay_net_error(instanceId, stringToNewUTF8('Failed to load PeerJS'));
    });
});

// JavaScript: What is left of a try to come back goes, and with start the next
// one begins (#325)
EM_JS(void, js_come_back, (int instanceId, const char* networkCode, int start), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;
    if (state.retryTimer) { clearTimeout(state.retryTimer); state.retryTimer = null; }
    state.signalingDown = false;
    state.retryDelay = 0;
    Module.clayCloseConnection(state, Module.clayTry);
    // Its handlers see that it is not the node's any more
    const before = state.peer;
    state.peer = null;
    if (before) { try { before.destroy(); } catch (e) {} }
    if (start) Module.clayJoinHost(instanceId, UTF8ToString(networkCode), null);
});

// JavaScript: The certificate fingerprints of both ends of a connection, the
// same text on either side and as the native backend has it (#325); empty when
// there is none
EM_JS(char*, js_fingerprints, (int instanceId, const char* nodeId), {
    const state = Module.clayNetwork[instanceId];
    const conn = state && state.connections.get(UTF8ToString(nodeId));
    const pc = conn && conn.peerConnection;
    const ends = [];
    if (pc) [pc.localDescription, pc.remoteDescription].forEach((d) => {
        const found = d && /a=fingerprint:[^ ]+ ([0-9a-f:]+)/i.exec(d.sdp);
        if (found) ends.push(found[1].toUpperCase());
    });
    return stringToNewUTF8(ends.length === 2 ? ends.sort().join(' ') : String());
});

// JavaScript: How many reliable messages of this node have come (#325)
EM_JS(double, js_taken, (int instanceId, const char* nodeId), {
    const state = Module.clayNetwork[instanceId];
    const place = state && state.places.get(UTF8ToString(nodeId));
    return place ? place.tell() : 0;
});

// JavaScript: The connection of a node ends; with forget its place, too (#325)
EM_JS(void, js_close_connection, (int instanceId, const char* nodeId, int forget), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;
    Module.clayCloseConnection(state, UTF8ToString(nodeId));
    if (forget) state.places.delete(UTF8ToString(nodeId));
});

EM_JS(int, js_take_back, (int instanceId, const char* peerId, const char* nodeId,
                          const char* welcomeJson, double got), {
    return Module.clayTakeBack(instanceId, UTF8ToString(peerId), UTF8ToString(nodeId),
                               JSON.parse(UTF8ToString(welcomeJson)), got);
});

// JavaScript: Broadcast message to all connected nodes
EM_JS(void, js_broadcast, (int instanceId, const char* data, const char* exceptNode), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;

    const msg = UTF8ToString(data);
    // Parse JSON so PeerJS doesn't double-encode when using JSON serialization
    Module.clayTellAll(state, JSON.parse(msg), UTF8ToString(exceptNode));
});

// JavaScript: Broadcast a state update - lossy channel where available
EM_JS(void, js_broadcast_state, (int instanceId, const char* data), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;

    const msg = UTF8ToString(data);
    let obj = null;
    const parse = () => obj || (obj = JSON.parse(msg));
    state.connections.forEach((conn, peerId) => {
        if (conn.__clayPending) return;
        Module.claySendState(state, peerId, conn, msg, parse);
    });
});

// JavaScript: Send message to specific node
EM_JS(void, js_send_to, (int instanceId, const char* nodeId, const char* data), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;

    const targetId = UTF8ToString(nodeId);
    const msg = UTF8ToString(data);
    // Parse JSON so PeerJS doesn't double-encode when using JSON serialization
    Module.clayTell(state, targetId, JSON.parse(msg));
});

// JavaScript: Leave network and cleanup. The state is reset at once; with
// goodbye, every open connection is told first and closed a moment later.
EM_JS(void, js_leave, (int instanceId, int goodbye), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return;

    // Nothing still on the simulated link outlives the network it was for
    state.conditioner.clear();
    if (state.retryTimer) { clearTimeout(state.retryTimer); state.retryTimer = null; }
    state.sessionUp = false;
    state.signalingDown = false;
    state.retryDelay = 0;

    // Handlers check that their peer and connections are still the
    // state's, so what closes below reports nothing back
    const peer = state.peer;
    const conns = Array.from(state.connections.values());
    const stateConns = Array.from(state.stateConns.values());
    state.peer = null;
    state.connections.clear();
    state.stateConns.clear();
    state.places.clear();
    state.networkId = null;
    state.nodeId = null;
    state.isHost = false;

    // Past the link conditioner, which was just cleared (#299)
    let said = false;
    if (goodbye) {
        conns.forEach((conn) => {
            if (!conn.open || conn.__clayNode === Module.clayTry) return;
            try {
                (conn.__clayRawSend || conn.send.bind(conn))({ t: 'y', sys: 'bye' });
                said = true;
            } catch (e) {}
        });
    }
    const closeAll = () => {
        stateConns.forEach((conn) => { try { conn.close(); } catch (e) {} });
        conns.forEach((conn) => { try { conn.close(); } catch (e) {} });
        if (peer) { try { peer.destroy(); } catch (e) {} }
    };
    // Closing tears the peer connection down, the goodbye has to be out first
    if (said) setTimeout(closeAll, 200);
    else closeAll();
});

// JavaScript: Take or refuse a joiner after its handshake (host side, #323)
EM_JS(int, js_admit, (int instanceId, const char* peerId, const char* welcomeJson), {
    return Module.clayAdmit(instanceId, UTF8ToString(peerId),
                            JSON.parse(UTF8ToString(welcomeJson))) ? 1 : 0;
});

EM_JS(void, js_refuse, (int instanceId, const char* peerId, const char* refusalJson), {
    Module.clayRefuse(instanceId, UTF8ToString(peerId), JSON.parse(UTF8ToString(refusalJson)));
});

// JavaScript: Get node list
EM_JS(char*, js_get_nodes, (int instanceId), {
    const state = Module.clayNetwork[instanceId];
    if (!state) return stringToNewUTF8('[]');

    const nodes = Array.from(Module.clayNodeIds(state));
    if (state.isHost) {
        nodes.unshift(state.nodeId); // Add self for host
    }
    return stringToNewUTF8(JSON.stringify(nodes));
});

// JavaScript: Per peer connection, what the native backend's peerStats
// counts on its channels (#307); latency and stateRecv are counted in C++
EM_JS(char*, js_peer_stats, (int instanceId), {
    const state = Module.clayNetwork[instanceId];
    const out = {};
    if (state) {
        state.connections.forEach((conn, peerId) => {
            if (peerId === Module.clayTry) return;
            const s = Object.assign({}, Module.clayStats(conn));
            const dc = Module.clayStateChannel(state, peerId);
            s.stateChannel = dc ? 'unreliable' : 'fallback';
            s.stateBacklog = dc ? dc.bufferedAmount : 0;
            // What the browser made of the channel state travels on - the
            // connection's reliable one while there is no state channel (#363)
            s.stateOrdered = dc ? dc.ordered : true;
            s.stateMaxRetransmits = dc && dc.maxRetransmits !== null ? dc.maxRetransmits : -1;
            out[peerId] = s;
        });
    }
    return stringToNewUTF8(JSON.stringify(out));
});

// C callbacks from JavaScript
extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_created(int instanceId, const char* networkId)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, networkId]() {
            net->onNetworkCreated(networkId);
            free((void*)networkId);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_connected(int instanceId, const char* nodeId)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, nodeId]() {
            net->onConnectedToNetwork(nodeId);
            free((void*)nodeId);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_node_joined(int instanceId, const char* nodeId)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, nodeId]() {
            net->onNodeJoined(nodeId);
            free((void*)nodeId);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_node_left(int instanceId, const char* nodeId)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, nodeId]() {
            net->onNodeLeft(nodeId);
            free((void*)nodeId);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_message(int instanceId, const char* fromId, const char* data, int isState)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, fromId, data, isState]() {
            net->onMessage(fromId, data, isState != 0);
            free((void*)fromId);
            free((void*)data);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_system(int instanceId, const char* json)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, json]() {
            net->onSystem(json);
            free((void*)json);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_error(int instanceId, const char* message)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, message]() {
            net->onError(message);
            free((void*)message);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_link_lost(int instanceId, const char* nodeId)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, nodeId]() {
            net->onLinkLost(nodeId);
            free((void*)nodeId);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_bye(int instanceId, const char* nodeId)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, nodeId]() {
            net->onBye(nodeId);
            free((void*)nodeId);
        }, Qt::QueuedConnection);
    }
}

// The next two are answered at once: they change nothing (#325)
extern "C" EMSCRIPTEN_KEEPALIVE
const char* clay_net_hello_again(int instanceId)
{
    // Read before the next call, as this is the browser's one thread
    static QByteArray hello;
    auto it = g_networkRegistry.find(instanceId);
    hello = it == g_networkRegistry.end() ? QByteArray("{}") : it->second->helloAgain();
    return hello.constData();
}

extern "C" EMSCRIPTEN_KEEPALIVE
int clay_net_judge_back(int instanceId, const char* json)
{
    auto it = g_networkRegistry.find(instanceId);
    const int worth = it == g_networkRegistry.end() ? -1 : it->second->judgeBack(json);
    free((void*)json);
    return worth;
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_back(int instanceId, int holdMs)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, holdMs]() {
            net->onBack(holdMs);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_try_failed(int instanceId, int giveUp, const char* why)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, giveUp, why]() {
            net->onTryFailed(giveUp != 0, why);
            free((void*)why);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_signaling_lost(int instanceId)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second]() {
            net->onSignalingLost();
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_signaling_restored(int instanceId)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second]() {
            net->onSignalingRestored();
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_diag(int instanceId, const char* phase, const char* detail)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, phase, detail]() {
            net->onDiagnostic(phase, detail);
            free((void*)phase);
            free((void*)detail);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_hello(int instanceId, const char* peerId, const char* json)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, peerId, json]() {
            net->onHello(peerId, json);
            free((void*)peerId);
            free((void*)json);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_handshake_reply(int instanceId, const char* nodeId, const char* json)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, nodeId, json]() {
            net->onHandshakeReply(nodeId, json);
            free((void*)nodeId);
            free((void*)json);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_phase(int instanceId, const char* phase, int ms)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, phase, ms]() {
            net->onPhase(phase, ms);
            free((void*)phase);
        }, Qt::QueuedConnection);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE
void clay_net_pong(int instanceId, const char* peerId, double sentLocal, double hostTime,
                   double receivedLocal)
{
    auto it = g_networkRegistry.find(instanceId);
    if (it != g_networkRegistry.end()) {
        QMetaObject::invokeMethod(it->second, [net = it->second, peerId, sentLocal, hostTime,
                                               receivedLocal]() {
            net->onPong(peerId, sentLocal, hostTime, receivedLocal);
            free((void*)peerId);
        }, Qt::QueuedConnection);
    }
}

#endif // __EMSCRIPTEN__

ClayNetwork::ClayNetwork(QObject *parent)
    : QObject(parent)
    , clientToken_(QUuid::createUuid().toString(QUuid::WithoutBraces))
    , wireVersion_(hs::kWireVersion)
{
    clock_.start();
    livenessCheck_.setSingleShot(true);
    livenessCheck_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&livenessCheck_, &QTimer::timeout, this, &ClayNetwork::checkLiveness);
    // A link peer quiet for 0.5 s gets a ping of its own, checked every 250 ms
    quietProbe_.setInterval(250);
    quietProbe_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&quietProbe_, &QTimer::timeout, this, &ClayNetwork::probeQuietPeers);
    placeCheck_.setSingleShot(true);
    placeCheck_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&placeCheck_, &QTimer::timeout, this, &ClayNetwork::checkPlaces);
    tryEnds_.setSingleShot(true);
    QObject::connect(&tryEnds_, &QTimer::timeout, this,
                     [this]() { onTryFailed(false, "no answer in time"); });
    tryAgain_.setSingleShot(true);
    QObject::connect(&tryAgain_, &QTimer::timeout, this, &ClayNetwork::comeBack);
    // Keyed states queued in one pass of the event loop - one frame's
    // updates - leave together, as batches (#302)
    keyedFlush_.setSingleShot(true);
    keyedFlush_.setInterval(0);
    QObject::connect(&keyedFlush_, &QTimer::timeout, this, &ClayNetwork::flushState);
    syncBurst_.setInterval(clay::network::sessionclock::kBurstIntervalMs);
    syncBurst_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&syncBurst_, &QTimer::timeout, this, &ClayNetwork::syncBurst);
    setupReplicas();
#ifdef __EMSCRIPTEN__
    instanceId_ = nextInstanceId_++;
    g_networkRegistry[instanceId_] = this;
    js_load_peerjs();
    js_init_helpers();
    js_init_joining();
    js_install_conditioner(kLinkConditionerJs);
    js_install_delivery(kDeliveryJs);
    js_init_network(instanceId_);
#endif
}

void ClayNetwork::setupReplicas()
{
    namespace rp = clay::network::replica;
    rp::Io io;
    io.sendTo = [this](const QString &nodeId, const QJsonObject &op) { sendJson(nodeId, op); };
    io.broadcast = [this](const QJsonObject &op, const QString &except) {
        // A joiner's one link is to the host; the host's are its nodes
        const QStringList links = isHost_ ? nodes_ : QStringList{hostId_};
        for (const QString &id : links)
            if (id != except)
                sendJson(id, op);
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

void ClayNetwork::sendJson(const QString &nodeId, const QJsonObject &msg)
{
#ifdef __EMSCRIPTEN__
    const QByteArray nodeBytes = nodeId.toUtf8();
    const QByteArray json = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    js_send_to(instanceId_, nodeBytes.constData(), json.constData());
#else
    Q_UNUSED(nodeId)
    Q_UNUSED(msg)
#endif
}

ClayNetwork::~ClayNetwork()
{
#ifdef __EMSCRIPTEN__
    js_leave(instanceId_, 1);
    g_networkRegistry.erase(instanceId_);
#endif
}

QString ClayNetwork::networkId() const
{
    return networkId_;
}

QString ClayNetwork::nodeId() const
{
    return nodeId_;
}

QString ClayNetwork::hostId() const
{
    return hostId_;
}

bool ClayNetwork::isHost() const
{
    return isHost_;
}

bool ClayNetwork::connected() const
{
    return connected_;
}

int ClayNetwork::nodeCount() const
{
    // nodes_ holds all OTHER nodes; self counts on top (matches native)
    return connected_ ? nodes_.size() + 1 : 0;
}

QStringList ClayNetwork::nodes() const
{
    return nodes_;
}

int ClayNetwork::maxNodes() const
{
    return maxNodes_;
}

void ClayNetwork::setMaxNodes(int max)
{
    if (max < 2) max = 2;
    if (max > 8) max = 8;
    if (maxNodes_ == max) return;

    maxNodes_ = max;
    emit maxNodesChanged();
}

ClayNetwork::Topology ClayNetwork::topology() const
{
    return topology_;
}

void ClayNetwork::setTopology(Topology t)
{
    if (topology_ == t) return;
    topology_ = t;
    emit topologyChanged();
}

ClayNetwork::Status ClayNetwork::status() const
{
    return status_;
}

bool ClayNetwork::autoRelay() const
{
    return autoRelay_;
}

void ClayNetwork::setAutoRelay(bool relay)
{
    if (autoRelay_ == relay) return;
    autoRelay_ = relay;
#ifdef __EMSCRIPTEN__
    js_set_auto_relay(instanceId_, relay ? 1 : 0);
#endif
    emit autoRelayChanged();
}

ClayNetwork::SignalingMode ClayNetwork::signalingMode() const
{
    return signalingMode_;
}

void ClayNetwork::setSignalingMode(SignalingMode mode)
{
    // WASM only supports Cloud mode - ignore attempts to set Local
    if (mode == Local) {
        qWarning() << "[ClayNetwork] LAN mode not supported in browser, using Internet mode";
        return;
    }
    if (signalingMode_ != mode) {
        signalingMode_ = mode;
        emit signalingModeChanged();
    }
}

QVariantList ClayNetwork::iceServers() const { return iceServers_; }
void ClayNetwork::setIceServers(const QVariantList &servers) {
    if (iceServers_ != servers) {
        iceServers_ = servers;
#ifdef __EMSCRIPTEN__
        // Convert to JSON array for JS
        QJsonArray arr;
        for (const QVariant &v : servers) {
            if (v.typeId() == QMetaType::QString) {
                arr.append(v.toString());
            } else if (v.typeId() == QMetaType::QVariantMap) {
                arr.append(QJsonObject::fromVariantMap(v.toMap()));
            }
        }
        QByteArray json = QJsonDocument(arr).toJson(QJsonDocument::Compact);
        js_set_ice_servers(instanceId_, json.constData());
#endif
        emit iceServersChanged();
    }
}

QString ClayNetwork::signalingUrl() const { return signalingUrl_; }
void ClayNetwork::setSignalingUrl(const QString &url) {
    if (signalingUrl_ != url) {
        signalingUrl_ = url;
#ifdef __EMSCRIPTEN__
        js_set_signaling_url(instanceId_, url.toUtf8().constData());
#endif
        emit signalingUrlChanged();
    }
}

bool ClayNetwork::verifySignalingCertificate() const { return verifySignalingCertificate_; }
void ClayNetwork::setVerifySignalingCertificate(bool verify) {
    if (verifySignalingCertificate_ != verify) {
        verifySignalingCertificate_ = verify;
        emit verifySignalingCertificateChanged();
    }
}

bool ClayNetwork::verbose() const { return verbose_; }
void ClayNetwork::setVerbose(bool v) {
    if (verbose_ != v) {
        verbose_ = v;
#ifdef __EMSCRIPTEN__
        js_set_verbose(instanceId_, v ? 1 : 0);
#endif
        emit verboseChanged();
    }
}

QString ClayNetwork::connectionPhase() const { return connectionPhase_; }
QVariantMap ClayNetwork::phaseTiming() const { return phaseTiming_; }
int ClayNetwork::latency() const { return latency_; }

QVariantMap ClayNetwork::peerStats() const {
    // The native backend's fields, per peer connection (#307)
    QVariantMap stats;
#ifdef __EMSCRIPTEN__
    char *raw = js_peer_stats(instanceId_);
    const QJsonObject peers = QJsonDocument::fromJson(QByteArray(raw)).object();
    free(raw);
    for (auto it = peers.constBegin(); it != peers.constEnd(); ++it) {
        QVariantMap ps = it.value().toObject().toVariantMap();
        ps["latency"] = peerLatencies_.value(it.key(), -1);
        ps["stateRecv"] = peerStateRecv_.value(it.key(), 0);
        stats[it.key()] = ps;
    }
#endif
    return stats;
}

QVariantMap ClayNetwork::syncStats() const {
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

QVariantMap ClayNetwork::linkConditions() const { return conditions_.conditions(); }

void ClayNetwork::setLinkConditions(const QVariantMap &conditions)
{
    conditions_.setConditions(conditions);
#ifdef __EMSCRIPTEN__
    const QByteArray json = QJsonDocument(QJsonObject::fromVariantMap(conditions_.conditions()))
                                .toJson(QJsonDocument::Compact);
    js_set_link_conditions(instanceId_, json.constData());
#endif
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

void ClayNetwork::heard(const QString &linkPeer) {
    unansweredSinceMs_.remove(linkPeer);
    lastHeardMs_[linkPeer] = clock_.elapsed();
    // From the first link on, not only from the first 2 s ping
    if (gracePeriod_ > 0 && !quietProbe_.isActive())
        quietProbe_.start();
}

double ClayNetwork::localMs() const
{
#ifdef __EMSCRIPTEN__
    return js_now();
#else
    return clock_.nsecsElapsed() / 1e6;
#endif
}

double ClayNetwork::sessionTime() const { return session_.time(localMs()); }
QVariantMap ClayNetwork::sessionProperties() const { return replicas_.sessionProperties(); }
bool ClayNetwork::sessionTimeSynced() const { return session_.synced(); }

double ClayNetwork::transitMs(const QString &nodeId) const
{
    const double now = localMs();
    return transit_.transit(nodeId, session_.offset(now));
}

bool ClayNetwork::refuseWhileSignalingDropped()
{
    if (!conditions_.dropSignaling())
        return false;
    status_ = Error;
    emit statusChanged();
    emit errorOccurred("Signaling server unreachable (link conditioner)");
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

void ClayNetwork::forgetSender(const QString &nodeId) {
    stateSeqIn_.remove(nodeId);
    stateLastMs_.remove(nodeId);
    stateRecvCount_.remove(nodeId);
    stateDropCount_.remove(nodeId);
    keyedIn_.forget(nodeId);
    transit_.forget(nodeId);
    // On the host its objects despawn or pass to the host here (#306)
    replicas_.nodeLeft(nodeId);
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
#ifdef __EMSCRIPTEN__
    if (connected_) {
        qWarning() << "[ClayNetwork] Already connected, leave first";
        return;
    }
    if (refuseWhileSignalingDropped())
        return;

    setHostLostReason(QString());
    status_ = Connecting;
    connectStartMs_ = clock_.elapsed();
    handshakeStartMs_ = -1;
    phaseTiming_.clear();
    setConnectionPhase("signaling");
    emit statusChanged();
    // The session starts with the network: its time is the host's (#304),
    // and JS answers pings with it
    const double origin = localMs();
    session_.start(origin);
    js_set_session_origin(instanceId_, origin);
    emit sessionClockChanged();

    QString networkCode = generateNetworkCode();
    QByteArray codeBytes = networkCode.toUtf8();
    js_create_network(instanceId_, codeBytes.constData(), static_cast<int>(topology_), maxNodes_,
                      hs::kTimeoutMs);
#else
    qWarning() << "[ClayNetwork] WASM backend not available on this platform";
#endif
}

void ClayNetwork::joinRoom(const QString &networkId)
{
#ifdef __EMSCRIPTEN__
    if (connected_) {
        qWarning() << "[ClayNetwork] Already connected, leave first";
        return;
    }
    if (refuseWhileSignalingDropped())
        return;

    // Kept here as well as in JS: the code is the host's PeerJS id
    // (js_create_network), so a joiner's hostId and roster entry come from it
    networkId_ = networkId.toUpper();
    hostId_ = networkId_;
    emit networkIdChanged();
    emit hostIdChanged();

    setHostLostReason(QString());
    status_ = Connecting;
    connectStartMs_ = clock_.elapsed();
    handshakeStartMs_ = -1;
    phaseTiming_.clear();
    setConnectionPhase("signaling");
    emit statusChanged();

    QByteArray codeBytes = networkId_.toUtf8();
    saidToken_ = clientToken_;
    const QByteArray hello = QJsonDocument(
        hs::hello(wireVersion_, appId_, password_, clientToken_)).toJson(QJsonDocument::Compact);
    js_join_network(instanceId_, codeBytes.constData(), static_cast<int>(topology_),
                    hello.constData());
#else
    Q_UNUSED(networkId)
    qWarning() << "[ClayNetwork] WASM backend not available on this platform";
#endif
}

void ClayNetwork::leave()
{
    tearDown(true);
}

void ClayNetwork::tearDown(bool goodbye)
{
#ifdef __EMSCRIPTEN__
    js_leave(instanceId_, goodbye ? 1 : 0);
    unansweredSinceMs_.clear();
    lastHeardMs_.clear();
    livenessCheck_.stop();
    quietProbe_.stop();
    signalingDown_ = false;
    placeCheck_.stop();
    tryEnds_.stop();
    tryAgain_.stop();
    places_.clear();
    const bool hadAway = !awayNodes_.isEmpty();
    awayNodes_.clear();
    holdMs_ = 0;
    tries_ = 0;
    cutReason_.clear();
    cutMessage_.clear();
    setAcceptingJoins(false);

    networkId_.clear();
    nodeId_.clear();
    hostId_.clear();
    isHost_ = false;
    connected_ = false;
    nodes_.clear();
    status_ = Disconnected;
    connectionPhase_.clear();
    phaseTiming_.clear();
    latency_ = -1;
    peerLatencies_.clear();
    peerStateRecv_.clear();
    stateSeqOut_ = 0;
    stateSeqIn_.clear();
    stateLastMs_.clear();
    stateRecvCount_.clear();
    stateDropCount_.clear();
    keyedOut_.clear();
    keyedIn_.clear();
    keyedFlush_.stop();
    clientTokens_.clear();
    session_.reset();
    transit_.clear();
    syncBurst_.stop();
    syncBurstLeft_ = 0;
    js_set_session_origin(instanceId_, -1);
    objectsOut_.clear();
    const bool hadSession = !replicas_.sessionProperties().isEmpty();

    emit networkIdChanged();
    emit nodeIdChanged();
    emit hostIdChanged();
    emit isHostChanged();
    emit connectedChanged();
    emit nodesChanged();
    emit nodeCountChanged();
    if (hadAway)
        emit awayNodesChanged();
    emit statusChanged();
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
#else
    Q_UNUSED(goodbye)
#endif
}

void ClayNetwork::loseHost(QString reason, QString message)
{
    // Every other node was reached through the host: the network is gone.
    // The reason is set first, so a handler on connected can read it (#376).
    qWarning() << "[ClayNetwork]" << message;
    setHostLostReason(reason);
    const QStringList gone = nodes_;
    tearDown(false);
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

void ClayNetwork::removeNode(const QString &nodeId)
{
    unansweredSinceMs_.remove(nodeId);
    lastHeardMs_.remove(nodeId);
    peerStateRecv_.remove(nodeId);
    places_.remove(nodeId);
    if (awayNodes_.removeAll(nodeId) > 0)
        emit awayNodesChanged();
    forgetSender(nodeId);
    if (clientTokens_.remove(nodeId) > 0)
        emit clientTokensChanged();
    if (nodes_.removeOne(nodeId)) {
        emit nodesChanged();
        emit nodeCountChanged();
        emit playerLeft(nodeId);
    }
}

void ClayNetwork::broadcast(const QVariant &data)
{
#ifdef __EMSCRIPTEN__
    // Use same wire format as Desktop: {"t": "m", "ts": session ms, "d": {...}}
    QJsonObject msg;
    msg["t"] = "m";
    if (session_.valid())
        msg["ts"] = sessionTime();
    msg["d"] = QJsonObject::fromVariantMap(data.toMap());
    QByteArray json = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    js_broadcast(instanceId_, json.constData(), "");
#else
    Q_UNUSED(data)
#endif
}

void ClayNetwork::broadcastState(const QVariant &data)
{
#ifdef __EMSCRIPTEN__
    // Same wire format as Desktop: {"t": "s", "q": seq, "ts": session ms, "d": {...}}
    QJsonObject msg;
    msg["t"] = "s";
    msg["q"] = static_cast<qint64>(++stateSeqOut_);
    msg["ts"] = sessionTime();
    msg["d"] = QJsonObject::fromVariantMap(data.toMap());
    QByteArray json = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    js_broadcast_state(instanceId_, json.constData());
#else
    Q_UNUSED(data)
#endif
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
    // Same batches as Desktop, on the sequence unkeyed states count on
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
#ifdef __EMSCRIPTEN__
    for (const QByteArray &batch : batches)
        js_broadcast_state(instanceId_, batch.constData());
#else
    Q_UNUSED(batches)
#endif
}

void ClayNetwork::sendTo(const QString &nodeId, const QVariant &data)
{
#ifdef __EMSCRIPTEN__
    // Use same wire format as Desktop: {"t": "m", "ts": session ms, "d": {...}}
    QJsonObject msg;
    msg["t"] = "m";
    if (session_.valid())
        msg["ts"] = sessionTime();
    msg["d"] = QJsonObject::fromVariantMap(data.toMap());
    QByteArray json = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    QByteArray nodeBytes = nodeId.toUtf8();
    js_send_to(instanceId_, nodeBytes.constData(), json.constData());
#else
    Q_UNUSED(nodeId)
    Q_UNUSED(data)
#endif
}

void ClayNetwork::sendRaw(const QString &nodeId, const QString &json)
{
#ifdef __EMSCRIPTEN__
    QByteArray nodeBytes = nodeId.toUtf8();
    QByteArray jsonBytes = json.toUtf8();
    js_send_to(instanceId_, nodeBytes.constData(), jsonBytes.constData());
#else
    Q_UNUSED(nodeId)
    Q_UNUSED(json)
#endif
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
    QJsonObject op = clay::network::replica::stateOp(id, map, seq, now);
    if (isHost_) {
        op["by"] = nodeId_;
        for (const QString &node : std::as_const(nodes_))
            sendJson(node, op);
    } else {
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

QString ClayNetwork::generateNetworkCode() const
{
    // Generate a 6-character network code (no ambiguous chars)
    const QString chars = QStringLiteral("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
    QString code;
    for (int i = 0; i < 6; ++i) {
        int idx = QRandomGenerator::global()->bounded(chars.length());
        code += chars.at(idx);
    }
    return code;
}

void ClayNetwork::onNetworkCreated(const char* networkId)
{
    networkId_ = QString::fromUtf8(networkId);
    nodeId_ = networkId_;
    // The host's PeerJS id is the network code (js_create_network)
    hostId_ = networkId_;
    isHost_ = true;
    connected_ = true;
    status_ = Connected;
    // As on native: a host's connecting is its signaling
    const qint64 totalMs = clock_.elapsed() - connectStartMs_;
    phaseTiming_["signaling"] = totalMs;
    phaseTiming_["total"] = totalMs;
    emit phaseTimingChanged();
    setConnectionPhase("");
    nodes_.clear();
    setAcceptingJoins(true);

    emit networkIdChanged();
    emit nodeIdChanged();
    emit hostIdChanged();
    emit isHostChanged();
    emit connectedChanged();
    emit nodesChanged();
    emit nodeCountChanged();
    emit statusChanged();
    replicas_.start(nodeId_, hostId_, true);
    emit roomCreated(networkId_);
}

void ClayNetwork::onConnectedToNetwork(const char* nodeId)
{
    nodeId_ = QString::fromUtf8(nodeId);
    connected_ = true;
    status_ = Connected;
    const qint64 now = clock_.elapsed();
    if (handshakeStartMs_ >= 0)
        phaseTiming_["handshake"] = now - handshakeStartMs_;
    phaseTiming_["total"] = now - connectStartMs_;
    emit phaseTimingChanged();
    setConnectionPhase("");
    nodes_.clear();
    nodes_.append(hostId_); // Add host; other joiners arrive via roster
    heard(hostId_);
    replicas_.start(nodeId_, hostId_, false);

    emit nodeIdChanged();
    emit connectedChanged();
    emit nodesChanged();
    emit nodeCountChanged();
    emit statusChanged();
    emit sessionClockChanged();

    // Fill the session clock's window now, not over a minute of 2 s pings
    syncBurstLeft_ = clay::network::sessionclock::kBurstPings;
    syncBurst();
    syncBurst_.start();
}

void ClayNetwork::syncBurst()
{
#ifdef __EMSCRIPTEN__
    if (--syncBurstLeft_ < 0 || !connected_ || isHost_ || cutOff()) {
        syncBurst_.stop();
        return;
    }
    // Like any ping it starts the host's liveness deadline if none runs
    if (!unansweredSinceMs_.contains(hostId_)) {
        unansweredSinceMs_.insert(hostId_, clock_.elapsed());
        armLivenessCheck();
    }
    const QByteArray idBytes = hostId_.toUtf8();
    js_ping_peer(instanceId_, idBytes.constData());
#endif
}

void ClayNetwork::onNodeJoined(const char* nodeId)
{
    QString id = QString::fromUtf8(nodeId);
    heard(id);
    if (!nodes_.contains(id)) {
        nodes_.append(id);
        emit nodesChanged();
        emit nodeCountChanged();
    }
    emit playerJoined(id);
}

void ClayNetwork::onNodeLeft(const char* nodeId)
{
    // Once per node: a dropped peer's close may report it again
    removeNode(QString::fromUtf8(nodeId));
}

void ClayNetwork::onSystem(const char* json)
{
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray(json));
    if (!doc.isObject()) return;
    QJsonObject obj = doc.object();
    QString sys = obj["sys"].toString();
    // Only the host sends system messages, over the joiner's one link
    heard(hostId_);

    if (sys == "bye") {
        loseHost(hostloss::hostLeft(), QStringLiteral("The host left the network"));
    } else if (sys == "out") {
        loseHost(hostloss::connectionLost(), QStringLiteral("Lost the connection to the host"));
    } else if (sys == "node_away" || sys == "node_back") {
        setAway(obj["nodeId"].toString(), sys == "node_away");
    } else if (sys == "roster") {
        QStringList added;
        for (const auto &v : obj["nodes"].toArray()) {
            QString id = v.toString();
            if (id != nodeId_ && !nodes_.contains(id)) {
                nodes_.append(id);
                added.append(id);
            }
        }
        if (!added.isEmpty()) {
            emit nodesChanged();
            emit nodeCountChanged();
            for (const QString &id : added)
                emit playerJoined(id);
        }
        for (const auto &v : obj["away"].toArray())
            setAway(v.toString(), true);
    } else if (sys == "node_joined") {
        QString id = obj["nodeId"].toString();
        if (!id.isEmpty() && id != nodeId_ && !nodes_.contains(id)) {
            nodes_.append(id);
            emit nodesChanged();
            emit nodeCountChanged();
            emit playerJoined(id);
        }
    } else if (sys == "node_left") {
        removeNode(obj["nodeId"].toString());
    }
}

void ClayNetwork::onMessage(const char* linkPeerId, const char* data, bool isState)
{
    QString linkPeer = QString::fromUtf8(linkPeerId);
    QString jsonStr = QString::fromUtf8(data);
    heard(linkPeer);

    QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    if (!doc.isObject()) return;

    QJsonObject obj = doc.object();

    // An object operation (#306): the table judges where it came from and
    // who sent it, and the host sends it on itself - never relayed as is
    if (obj["t"].toString() == QLatin1String("o")) {
        replicas_.receiveOp(linkPeer, obj);
        return;
    }

    // The link vouches for the sender, not the message: only the host's
    // relay may name another node, and that node must be in the roster
    QString from = clay::network::attributeSender(
        linkPeer, obj["from"].toString(), isHost_, hostId_, nodes_);
    if (from.isEmpty()) {
        emitDiag("datachannel", QString("Dropped message over %1 from unknown node %2")
                 .arg(linkPeer.left(8), obj["from"].toString().left(8)));
        return;
    }

    // Handle unified wire format: {"t": "m/s", "d": {...}}
    QString type = obj["t"].toString();
    QVariant msgData;

    if (!type.isEmpty()) {
        // New unified format from Desktop or updated WASM
        msgData = obj["d"].toObject().toVariantMap();
        isState = (type == "s" || type == "b");
    } else {
        // Legacy format (old WASM): raw data with optional _clay_state marker
        obj.remove("_clay_state");
        msgData = obj.toVariantMap();
    }

    if (type == "b") {
        // A batch of keyed states (#302): each entry is sequenced on its
        // own key, so one that overtook another of a different key stays
        const qint64 now = clock_.elapsed();
        const auto seq = static_cast<quint32>(obj["q"].toDouble());
        const double sentAt = obj.contains("ts") ? obj["ts"].toDouble() : -1.0;
        transit_.note(from, sentAt, localMs());
        keyedIn_.batch(from, qint64(qstrlen(data)));
        QList<QPair<QString, QVariant>> keyed;
        int objectsTaken = 0;
        for (const auto &v : obj["e"].toArray()) {
            const QJsonObject e = v.toObject();
            if (e.contains("o")) {
                // Only its owner's, over a link that passed the handshake
                if (replicas_.receiveState(linkPeer, from, e["o"].toString(), seq,
                                           e["d"].toObject().toVariantMap(), sentAt, now))
                    objectsTaken++;
                continue;
            }
            const QString key = e["k"].toString();
            if (keyedIn_.accept(from, key, seq, now))
                keyed.append({key, e["d"].toObject().toVariantMap()});
        }
        peerStateRecv_[linkPeer]++;
        if (keyed.isEmpty() && objectsTaken == 0)
            return;
        stateLastMs_[from] = now;
        for (const auto &k : keyed)
            emit stateReceived(from, k.second, sentAt, k.first);
    } else if (isState) {
        // Unordered channel: drop anything at or behind the newest seq
        if (obj.contains("q")) {
            auto seq = static_cast<quint32>(obj["q"].toDouble());
            if (stateSeqIn_.contains(from) && seq <= stateSeqIn_.value(from)) {
                stateDropCount_[from]++;
                return;
            }
            stateSeqIn_[from] = seq;
        }
        stateRecvCount_[from]++;
        peerStateRecv_[linkPeer]++;
        stateLastMs_[from] = clock_.elapsed();
        double sentAt = obj.contains("ts") ? obj["ts"].toDouble() : -1.0;
        transit_.note(from, sentAt, localMs());
        emit stateReceived(from, msgData, sentAt, QString());
    } else {
        emit messageReceived(from, msgData, obj.contains("ts") ? obj["ts"].toDouble() : -1.0);
    }
}

void ClayNetwork::onHello(const char* peerId, const char* json)
{
#ifdef __EMSCRIPTEN__
    const QString peer = QString::fromUtf8(peerId);
    const QByteArray peerBytes = peer.toUtf8();
    const QJsonObject obj = QJsonDocument::fromJson(QByteArray(json)).object();
    if (obj.contains("re")) {
        takeBack(peer, obj);
        return;
    }
    auto v = hs::judgeHello(obj, wireVersion_, appId_, password_);
    // It was heard because it might have been one of those who are away
    if (v.ok() && nodes_.size() + 1 >= maxNodes_)
        v = {hs::refused(), hs::networkFull()};
    if (!v.ok()) {
        refuse(peer, v.reason, v.message);
        return;
    }
    QJsonObject about = hs::welcome(nodeId_, wireVersion_, sessionTime());
    QString key;
    if (holdTime_ > 0 && topology_ == Star) {
        // For when it has to come back (#325)
        key = rs::makeKey();
        about["key"] = key;
        about["hold"] = holdTime_;
    }
    const QByteArray welcome = QJsonDocument(about).toJson(QJsonDocument::Compact);
    // The hello was judged a queued call after it arrived: a joiner that
    // closed in between is gone, and no close will ever report it as left
    if (!js_admit(instanceId_, peerBytes.constData(), welcome.constData())) {
        emitDiag("datachannel", QString("%1 left during the handshake").arg(peer.left(8)));
        return;
    }
    if (!key.isEmpty())
        places_[peer].key = key;
    clientTokens_[peer] = obj["tok"].toString();
    emit clientTokensChanged();
    emitDiag("datachannel", QString("Admitted %1").arg(peer.left(8)));
    onNodeJoined(peerBytes.constData());
    // Every live object and the session properties, before anything that
    // happens to them later (#306)
    replicas_.admitted(peer);
#else
    Q_UNUSED(peerId)
    Q_UNUSED(json)
#endif
}

void ClayNetwork::onPhase(const char* phase, int ms)
{
    if (status_ != Connecting)
        return;
    const QString p = QString::fromUtf8(phase);
    if (p == QLatin1String("ice")) {
        phaseTiming_["signaling"] = ms;
    } else if (p == QLatin1String("handshake")) {
        phaseTiming_["ice"] = ms;
        phaseTiming_["datachannel"] = 0;
        handshakeStartMs_ = clock_.elapsed();
    } else {
        return;
    }
    emit phaseTimingChanged();
    setConnectionPhase(p);
}

void ClayNetwork::onHandshakeReply(const char* nodeId, const char* json)
{
    if (status_ != Connecting)
        return;
    const QJsonObject obj = QJsonDocument::fromJson(QByteArray(json)).object();
    const auto v = hs::judgeReply(obj, hostId_, wireVersion_);
    if (v.ok()) {
        if (obj.contains("st"))
            session_.seed(obj["st"].toDouble(), localMs());
        if (obj.contains("key")) {
            places_[hostId_].key = obj["key"].toString();
            holdMs_ = obj["hold"].toInt();
        }
        onConnectedToNetwork(nodeId);
        return;
    }
    qWarning() << "[ClayNetwork] The host refused this node -" << v.message;
    tearDown(false);
    status_ = Error;
    emit statusChanged();
    emit joinRefused(v.reason, v.message);
    emit errorOccurred(v.message);
}

void ClayNetwork::onError(const char* message)
{
    status_ = Error;
    emit statusChanged();
    emit errorOccurred(QString::fromUtf8(message));
}

void ClayNetwork::onLinkLost(const char* nodeId)
{
    // The host's connection to a joiner closed, or a joiner's to its host, and
    // with it to every node it knew. A signaling drop does not come here
    // (onSignalingLost, #299).
    if (status_ == Disconnected)
        return;
    linkGone(QString::fromUtf8(nodeId), hostloss::connectionLost(),
             QStringLiteral("Lost the connection to the host"));
}

void ClayNetwork::onBye(const char* nodeId)
{
    dropNode(QString::fromUtf8(nodeId));
}

// ============================================================================
// Coming back after a dropout (#325), see resume.h. JS has the connections and
// counts the messages; who is away, and who may come back, is said here.
// ============================================================================

void ClayNetwork::tell(const QJsonObject &msg, const QString &exceptNode)
{
#ifdef __EMSCRIPTEN__
    const QByteArray json = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    js_broadcast(instanceId_, json.constData(), exceptNode.toUtf8().constData());
#else
    Q_UNUSED(msg)
    Q_UNUSED(exceptNode)
#endif
}

QStringList ClayNetwork::links() const
{
    QStringList all = isHost_ ? nodes_ : QStringList{hostId_};
    for (const QString &id : awayNodes_)
        all.removeAll(id);
    return all;
}

QString ClayNetwork::fingerprints(const QString &nodeId) const
{
    QString text;
#ifdef __EMSCRIPTEN__
    char *raw = js_fingerprints(instanceId_, nodeId.toUtf8().constData());
    text = QString::fromUtf8(raw);
    free(raw);
#else
    Q_UNUSED(nodeId)
#endif
    return text;
}

void ClayNetwork::refuse(const QString &peer, const QString &reason, const QString &message)
{
#ifdef __EMSCRIPTEN__
    qWarning() << "[ClayNetwork] Refused" << peer << "-" << message;
    emitDiag("datachannel", QString("Refused %1: %2").arg(peer.left(8), message));
    const QByteArray refusal = QJsonDocument(hs::refusal({reason, message})).toJson(QJsonDocument::Compact);
    js_refuse(instanceId_, peer.toUtf8().constData(), refusal.constData());
#else
    Q_UNUSED(peer)
    Q_UNUSED(reason)
    Q_UNUSED(message)
#endif
}

// The connection of a node is gone without a goodbye
void ClayNetwork::linkGone(const QString &nodeId, const QString &reason, const QString &message)
{
    if (places_.value(nodeId).awaySinceMs >= 0)
        return;
    if (places_.contains(nodeId) && (isHost_ ? holdTime_ : holdMs_) > 0) {
        cutReason_ = reason;
        cutMessage_ = message;
        letGo(nodeId);
    } else if (isHost_) {
        dropNode(nodeId);
    } else {
        loseHost(reason, message);
    }
}

// Host: a node has left
void ClayNetwork::dropNode(const QString &nodeId)
{
#ifdef __EMSCRIPTEN__
    if (!nodes_.contains(nodeId))
        return;
    js_close_connection(instanceId_, nodeId.toUtf8().constData(), 1);
    removeNode(nodeId);
    tell(QJsonObject{{"t", "y"}, {"sys", "node_left"}, {"nodeId", nodeId}});
#else
    Q_UNUSED(nodeId)
#endif
}

void ClayNetwork::letGo(const QString &nodeId)
{
#ifdef __EMSCRIPTEN__
    js_close_connection(instanceId_, nodeId.toUtf8().constData(), 0);
    places_[nodeId].awaySinceMs = clock_.elapsed();
    unansweredSinceMs_.remove(nodeId);
    lastHeardMs_.remove(nodeId);
    peerLatencies_.remove(nodeId);
    emitDiag("datachannel", QString("The connection to %1 is gone, its place is held")
             .arg(nodeId.left(8)));
    checkPlaces();
    if (isHost_) {
        tell(QJsonObject{{"t", "y"}, {"sys", "node_away"}, {"nodeId", nodeId}}, nodeId);
    } else {
        syncBurst_.stop();
        tries_ = 0;
        tryAgain_.start(0);
    }
    setAway(nodeId, true);
#else
    Q_UNUSED(nodeId)
#endif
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
    for (auto it = places_.constBegin(); it != places_.constEnd(); ++it) {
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
    for (const QString &id : over) {
        if (places_.value(id).awaySinceMs < 0)
            continue;
        emitDiag("datachannel", QString("%1 did not come back in time").arg(id.left(8)));
        if (!isHost_) {
            loseHost(cutReason_, cutMessage_);
            return;
        }
        dropNode(id);
    }
}

void ClayNetwork::takeBack(const QString &peer, const QJsonObject &hello)
{
#ifdef __EMSCRIPTEN__
    // The password was asked for when it came the first time
    const auto v = hs::judgeHello(hello, wireVersion_, appId_, QString());
    if (!v.ok()) {
        refuse(peer, v.reason, v.message);
        return;
    }
    const QJsonObject re = hello["re"].toObject();
    const QString node = re["node"].toString();
    const QString ends = fingerprints(peer);
    const QString token = clientTokens_.value(node).toString();
    const QString key = places_.value(node).key;
    const QString theirs = rs::proof(key, rs::Side::Joiner, node, token, ends);
    const QString goneMessage = QStringLiteral("The place is not held any more");
    if (theirs.isEmpty() || !hs::samePassword(re["proof"].toString(), theirs)) {
        refuse(peer, hs::placeGone(), goneMessage);
        return;
    }
    // It noticed first. For everybody else it was away as well: what it sent
    // on the old connection may be missing.
    if (places_[node].awaySinceMs < 0)
        letGo(node);
    // A handler of that may have changed who is there
    if (!places_.contains(node))
        return;
    QJsonObject about = hs::welcome(nodeId_, wireVersion_, sessionTime());
    about["hold"] = holdTime_;
    about["re"] = rs::about(0, rs::proof(key, rs::Side::Host, node, token, ends));
    const QByteArray welcome = QJsonDocument(about).toJson(QJsonDocument::Compact);
    const int taken = js_take_back(instanceId_, peer.toUtf8().constData(), node.toUtf8().constData(),
                                   welcome.constData(), re["got"].toDouble(-1));
    if (taken == 0)
        return;
    if (taken < 0) {
        // It has missed too much, and has left
        dropNode(node);
        refuse(peer, hs::placeGone(), goneMessage);
        return;
    }
    places_[node].awaySinceMs = -1;
    checkPlaces();
    heard(node);
    replicas_.sendStatesTo(node);
    emitDiag("datachannel", QString("%1 is back").arg(node.left(8)));
    tell(QJsonObject{{"t", "y"}, {"sys", "node_back"}, {"nodeId", node}}, node);
    setAway(node, false);
    emit peerStatsChanged();
#else
    Q_UNUSED(peer)
    Q_UNUSED(hello)
#endif
}

bool ClayNetwork::cutOff() const
{
    return !isHost_ && places_.value(hostId_).awaySinceMs >= 0;
}

void ClayNetwork::comeBack()
{
#ifdef __EMSCRIPTEN__
    if (!cutOff())
        return;
    tryEnds_.start(rs::tryMs(tries_++));
    signalingDown_ = false;
    emitDiag("signaling", QString("Coming back as %1, try %2").arg(nodeId_.left(8)).arg(tries_));
    const bool reachable = !conditions_.dropSignaling();
    js_come_back(instanceId_, networkId_.toUtf8().constData(), reachable ? 1 : 0);
    if (!reachable)
        onTryFailed(false, "signaling server unreachable (link conditioner)");
#endif
}

QByteArray ClayNetwork::helloAgain() const
{
    qint64 got = 0;
#ifdef __EMSCRIPTEN__
    got = qint64(js_taken(instanceId_, hostId_.toUtf8().constData()));
#endif
    QJsonObject hello = hs::hello(wireVersion_, appId_, QString(), QString());
    hello["re"] = rs::about(got, rs::proof(places_.value(hostId_).key, rs::Side::Joiner, nodeId_,
                                           saidToken_, fingerprints(QStringLiteral("#try"))), nodeId_);
    return QJsonDocument(hello).toJson(QJsonDocument::Compact);
}

int ClayNetwork::judgeBack(const char* json) const
{
    if (!cutOff())
        return 0;
    const QJsonObject obj = QJsonDocument::fromJson(QByteArray(json)).object();
    const auto v = hs::judgeReply(obj, hostId_, wireVersion_);
    if (v.reason == hs::placeGone() || v.reason == hs::incompatibleVersion()
        || v.reason == hs::incompatibleApp())
        return -1;
    const QString theirs = rs::proof(places_.value(hostId_).key, rs::Side::Host, nodeId_, saidToken_,
                                     fingerprints(QStringLiteral("#try")));
    return v.ok() && !theirs.isEmpty()
        && hs::samePassword(obj["re"].toObject()["proof"].toString(), theirs) ? 1 : 0;
}

void ClayNetwork::onBack(int holdMs)
{
    if (!cutOff())
        return;
    tryEnds_.stop();
    tryAgain_.stop();
    holdMs_ = holdMs;
    places_[hostId_].awaySinceMs = -1;
    checkPlaces();
    heard(hostId_);
    replicas_.sendStatesTo(hostId_);
    if (!session_.synced()) {
        syncBurstLeft_ = clay::network::sessionclock::kBurstPings;
        syncBurst_.start();
    }
    emitDiag("datachannel", QString("Back as %1").arg(nodeId_.left(8)));
    setAway(hostId_, false);
}

void ClayNetwork::onTryFailed(bool giveUp, const char* why)
{
    if (!cutOff() || tryAgain_.isActive())
        return;
    emitDiag("signaling", QString("Did not come back: %1").arg(QString::fromUtf8(why)));
    tryEnds_.stop();
    if (giveUp)
        loseHost(cutReason_, cutMessage_);
    else
        tryAgain_.start(rs::kPauseMs);
}

void ClayNetwork::onSignalingLost()
{
    if (signalingDown_ || status_ == Disconnected)
        return;
    signalingDown_ = true;
    setAcceptingJoins(false);
    emitDiag("signaling", "Signaling connection lost, reconnecting");
    emit signalingLost();
}

void ClayNetwork::onSignalingRestored()
{
    if (!signalingDown_)
        return;
    signalingDown_ = false;
    setAcceptingJoins(isHost_);
    emitDiag("signaling", "Signaling restored");
}

void ClayNetwork::onDiagnostic(const char* phase, const char* detail)
{
    if (verbose_) {
        emit diagnosticMessage(QString::fromUtf8(phase), QString::fromUtf8(detail));
    }
}

void ClayNetwork::onPong(const char* peerId, double sentLocal, double hostTime,
                         double receivedLocal)
{
    QString id = QString::fromUtf8(peerId);
    heard(id);
    const int rtt = static_cast<int>(receivedLocal - sentLocal);
    if (!isHost_ && id == hostId_ && hostTime >= 0) {
        const bool wasSynced = session_.synced();
        session_.sample(sentLocal, hostTime, receivedLocal);
        if (!wasSynced && session_.synced())
            emitDiag("datachannel", QString("Session clock synced (fastest round trip %1 ms)")
                     .arg(session_.bestRtt(), 0, 'f', 1));
        emit sessionClockChanged();
    }
    int prev = peerLatencies_.value(id, -1).toInt();
    int smoothed = (prev < 0) ? rtt : static_cast<int>(prev * 0.7 + rtt * 0.3);
    peerLatencies_[id] = smoothed;

    // Update best latency across all peers
    int best = -1;
    for (auto it = peerLatencies_.constBegin(); it != peerLatencies_.constEnd(); ++it) {
        int lat = it->toInt();
        if (lat >= 0 && (best < 0 || lat < best))
            best = lat;
    }
    if (latency_ != best) {
        latency_ = best;
        emit latencyChanged();
    }
    emit peerStatsChanged();
    emit syncStatsChanged();
}

// A crashed host never says goodbye (#299). Every peer answers a ping
// within a round trip, so one that leaves a ping unanswered and sends nothing
// else for gracePeriod is gone - counted from the ping, as on native, so a
// link out for less than gracePeriod comes back; with quiet peers probed
// after 0.5 s a crash is noticed within gracePeriod plus about 0.75 s. In a
// Star the links are the host's to each joiner and a joiner's one to the host.
void ClayNetwork::checkLiveness()
{
#ifdef __EMSCRIPTEN__
    if (gracePeriod_ <= 0 || !connected_)
        return;
    const qint64 now = clock_.elapsed();
    for (const QString &id : links()) {
        const qint64 since = unansweredSinceMs_.value(id, -1);
        if (since < 0 || now - since < gracePeriod_)
            continue;
        emitDiag("datachannel", QString("No answer from %1 for %2 ms, dropping it")
                 .arg(id.left(8)).arg(now - since));
        linkGone(id, hostloss::hostTimeout(),
                 QString("The host did not answer for %1 ms").arg(gracePeriod_));
        if (!connected_)
            return;
    }
    armLivenessCheck();
#endif
}

void ClayNetwork::armLivenessCheck()
{
    qint64 next = -1;
    if (gracePeriod_ > 0) {
        for (auto it = unansweredSinceMs_.constBegin(); it != unansweredSinceMs_.constEnd(); ++it)
            if (next < 0 || it.value() + gracePeriod_ < next)
                next = it.value() + gracePeriod_;
    }
    if (next < 0) {
        livenessCheck_.stop();
        return;
    }
    livenessCheck_.start(int(qMax<qint64>(0, next - clock_.elapsed())));
}

void ClayNetwork::ping()
{
#ifdef __EMSCRIPTEN__
    if (!connected_)
        return;

    const qint64 sentAt = clock_.elapsed();
    for (const QString &id : links())
        if (!unansweredSinceMs_.contains(id))
            unansweredSinceMs_.insert(id, sentAt);
    armLivenessCheck();
    if (gracePeriod_ > 0 && !quietProbe_.isActive())
        quietProbe_.start();

    js_ping(instanceId_);
#endif
}

void ClayNetwork::probeQuietPeers()
{
#ifdef __EMSCRIPTEN__
    if (!connected_ || gracePeriod_ <= 0) {
        quietProbe_.stop();
        return;
    }
    const qint64 now = clock_.elapsed();
    bool probed = false;
    for (const QString &id : links()) {
        if (unansweredSinceMs_.contains(id) || now - lastHeardMs_.value(id, now) < 500)
            continue;
        unansweredSinceMs_.insert(id, now);
        QByteArray idBytes = id.toUtf8();
        js_ping_peer(instanceId_, idBytes.constData());
        probed = true;
    }
    if (probed)
        armLivenessCheck();
#endif
}
