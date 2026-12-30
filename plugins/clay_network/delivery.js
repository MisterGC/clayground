// (c) Clayground Contributors - MIT License, see "LICENSE" file
//
// The browser backend's count of the reliable messages between this node and
// one other, so that nothing is lost or comes twice when the connection drops
// (#325). The same rules as Delivery and counts() in resume.h, which says what
// they are for. Plain JS without the browser: claynetwork_wasm.cpp embeds this
// file, and node checks it (delivery.test.js).

const MOST_KEPT = 16 * 1024 * 1024;
const TELL_AFTER = 1024 * 1024;

function counts(msg) {
    if (['p', 'P', 'h', 'H', 'R', 's', 'b'].indexOf(msg.t) >= 0) return false;
    return msg.t !== 'y' || (msg.sys !== 'bye' && msg.sys !== 'out');
}

function create(most) {
    const limit = most === undefined ? MOST_KEPT : most;
    // Messages as objects, each with its size: PeerJS makes the text
    let kept = [];
    let sent = 0, got = 0, untold = 0, bytes = 0;

    function reaches(n) {
        return Number.isInteger(n) && n <= sent && n >= sent - kept.length;
    }
    return {
        sent: function(message, size) {
            sent++;
            kept.push({ message: message, size: size });
            bytes += size;
            while (bytes > limit) bytes -= kept.shift().size;
        },
        confirm: function(n) {
            if (!reaches(n)) return false;
            for (const gone of kept.splice(0, n - (sent - kept.length))) bytes -= gone.size;
            return true;
        },
        reaches: reaches,
        kept: function() { return kept.map(one => one.message); },
        took: function(size) {
            got++;
            untold += size;
            return untold >= TELL_AFTER;
        },
        tell: function() { untold = 0; return got; },
    };
}

module.exports = { create, counts };
