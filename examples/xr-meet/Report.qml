// (c) Clayground Contributors - MIT License, see "LICENSE" file

// What the log says every five seconds while two are together: how often the
// other one's pose came, how far behind them they are shown, and what went
// wrong on the way.
//
// When the other one is the made-up person (--made-up), their hands' true
// place at any moment is known here too, and the report says how far off the
// shown hand is: `off` from where it was that far back, and `stray`, the
// fastest it moved beyond what the real one did - a jump is a very fast one.

import QtQuick
import "poses.js" as Poses

QtObject {
    id: report

    required property Meeting meeting
    property bool againstMadeUp: false
    property int every: 5000
    readonly property Person who: meeting && meeting.people.length > 0 ? meeting.people[0] : null
    // The last one, as numbers
    property var last: null
    signal reported(var numbers)

    property var _off: []
    property real _stray: 0
    property int _pictures: 0
    property real _since: 0
    property var _before: null

    onWhoChanged: _startOver()
    function _startOver() {
        _off = []; _stray = 0; _pictures = 0; _before = null; _since = Date.now();
        if (who) who.resetCounts();
        if (timer.running) timer.restart();
    }

    // Every picture, also one in which nothing new was shown: a jump comes
    // after hands that stood still
    property FrameAnimation _look: FrameAnimation {
        running: report.who !== null && report.who.body !== null
        onTriggered: {
            report._pictures++;
            if (!report.againstMadeUp) return;
            const then = report.meeting.net.sessionTime - report.who.behindMs;
            const real = Poses.madeUp(then).right.p;
            const seen = report.who.body.right.p;
            report._off.push(seen.minus(real).length());
            // Over a picture's length at least: a busy machine draws two within
            // a millisecond, and any movement is fast over that
            if (report._before && then - report._before.then < 12) return;
            if (report._before) {
                const moved = seen.minus(report._before.seen).length();
                const extra = moved - real.minus(report._before.real).length();
                const ms = then - report._before.then;
                report._stray = Math.max(report._stray, extra * 10 / ms);
            }
            report._before = { seen: seen, real: real, then: then };
        }
    }

    property Timer _timer: Timer {
        id: timer
        interval: report.every
        repeat: true
        running: report.who !== null
        onTriggered: {
            const c = report.who;
            const s = (Date.now() - report._since) / 1000;
            const n = { poses: c.taken / s, pictures: report._pictures / s,
                        behindMs: report.who.behindMs, longestWaitMs: c.longestWait, gaps: c.gaps,
                        roundTripMs: report.meeting.net.latency };
            let line = "xr-meet: " + n.poses.toFixed(0) + " poses a second, shown "
                     + n.behindMs.toFixed(0) + " ms behind, longest wait " + n.longestWaitMs.toFixed(0)
                     + " ms, " + n.gaps + " gaps, " + n.pictures.toFixed(0)
                     + " pictures a second, round trip " + n.roundTripMs + " ms";
            if (report.againstMadeUp && report._off.length > 0) {
                const off = report._off.slice().sort((a, b) => a - b);
                n.offMedian = off[Math.floor(off.length / 2)];
                // Nine of ten pictures are nearer than this
                n.offMostly = off[Math.floor((off.length - 1) * 0.9)];
                n.offMost = off[off.length - 1];
                n.stray = report._stray;
                line += "; right hand off by " + n.offMedian.toFixed(1) + " cm, 90 % within "
                      + n.offMostly.toFixed(1) + " cm, at most "
                      + n.offMost.toFixed(1) + " cm, strays at up to " + n.stray.toFixed(1) + " m/s";
            }
            console.log(line);
            report.last = n;
            report.reported(n);
            report._startOver();
        }
    }
}
