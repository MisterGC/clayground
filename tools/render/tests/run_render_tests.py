#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""clayrender checks (issue #164).

Renders fixture sandboxes and asserts on the produced PNGs and exit codes:
0 = rendered clean, 1 = never loaded, 2 = rendered but the scene complained.

clayrender needs a real graphics session - it renders through the GPU into a
window that is never shown. Where that is unavailable (bare ssh, CI without a
session) the whole run reports SKIP (exit 77) rather than a false failure.
"""

import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
import zlib

CHECKS = []


def check(name, ok, detail=""):
    CHECKS.append((name, ok, detail))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def png_size(path):
    """Width/height straight from the IHDR - no image library needed."""
    with open(path, "rb") as f:
        head = f.read(24)
    if head[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    return struct.unpack(">II", head[16:24])


def png_pixels(path):
    """Decode an 8-bit RGB/RGBA PNG into a list of (r, g, b) rows-major."""
    with open(path, "rb") as f:
        data = f.read()
    pos, idat, width, height, depth, color = 8, b"", 0, 0, 0, 0
    while pos < len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        ctype = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        if ctype == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
        elif ctype == b"IDAT":
            idat += body
        pos += 12 + length
    if depth != 8 or color not in (2, 6):
        return None, 0, 0
    channels = 3 if color == 2 else 4
    raw = zlib.decompress(idat)
    stride = width * channels
    out, prev = [], bytearray(stride)
    at = 0
    for _ in range(height):
        filt = raw[at]
        line = bytearray(raw[at + 1:at + 1 + stride])
        at += 1 + stride
        for i in range(stride):
            a = line[i - channels] if i >= channels else 0
            b = prev[i]
            c = prev[i - channels] if i >= channels else 0
            if filt == 1:
                line[i] = (line[i] + a) & 0xFF
            elif filt == 2:
                line[i] = (line[i] + b) & 0xFF
            elif filt == 3:
                line[i] = (line[i] + (a + b) // 2) & 0xFF
            elif filt == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 0xFF
        for x in range(width):
            o = x * channels
            out.append((line[o], line[o + 1], line[o + 2]))
        prev = line
    return out, width, height


def write(path, text):
    with open(path, "w") as f:
        f.write(text)


def run(binary, args, cwd=None):
    proc = subprocess.run([binary] + args, capture_output=True, text=True,
                          cwd=cwd, timeout=120)
    return proc.returncode, proc.stdout, proc.stderr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--clayrender", required=True)
    args = ap.parse_args()
    # Absolute, so a check may start it from another folder (cwd=).
    args.clayrender = os.path.abspath(args.clayrender)

    tmp = tempfile.mkdtemp(prefix="clayrender_test_")

    # A sandbox with nothing but a known colour, so a pixel assertion is exact.
    write(os.path.join(tmp, "Flat.qml"), """
import QtQuick
Item {
    property color fill: "#00d9ff"
    Rectangle { anchors.fill: parent; color: parent.fill }
}
""")
    # A named panel in a known place, so "crop to this thing" can be asserted
    # against a size nobody typed as a pixel rectangle.
    write(os.path.join(tmp, "Named.qml"), """
import QtQuick
Item {
    Rectangle { anchors.fill: parent; color: "#101010" }
    Rectangle {
        objectName: "panel"
        x: 20; y: 10; width: 60; height: 40
        color: "#ff3366"
    }
    Item { objectName: "sizeless" }
}
""")
    write(os.path.join(tmp, "Broken.qml"), """
import QtQuick
Item { Component.onCompleted: thisFunctionDoesNotExist() }
""")
    write(os.path.join(tmp, "Syntax.qml"), """
import QtQuick
Item { this is not qml }
""")

    out = os.path.join(tmp, "flat.png")
    code, _, err = run(args.clayrender,
                       [os.path.join(tmp, "Flat.qml"), "--out", out,
                        "--size", "120x80"])

    if code == 1 and "graphics session" in err:
        print("SKIP  clayrender cannot reach a GPU here:\n      " + err.strip())
        return 77

    ok = check("flat sandbox renders", code == 0, err.strip()[:120])
    if ok:
        check("size honoured", png_size(out) == (120, 80), str(png_size(out)))
        pixels, w, h = png_pixels(out)
        centre = pixels[(h // 2) * w + w // 2] if pixels else None
        check("pixels are the colour the sandbox asked for",
              centre == (0, 0xD9, 0xFF), str(centre))

    # --set must reach the running scene, not just be accepted.
    out_set = os.path.join(tmp, "set.png")
    code, _, err = run(args.clayrender,
                       [os.path.join(tmp, "Flat.qml"), "--out", out_set,
                        "--size", "120x80", "--set", 'fill="#ff3366"'])
    check("--set applies before capture", code == 0, err.strip()[:120])
    pixels, w, h = png_pixels(out_set)
    centre = pixels[(h // 2) * w + w // 2] if pixels else None
    check("--set changed the pixels", centre == (0xFF, 0x33, 0x66), str(centre))

    # Reaching a state that is not the sandbox's default (issue #174):
    # --set can only assign, so calls need --eval/--script, and a state that
    # builds over time needs --wait-for.
    write(os.path.join(tmp, "State.qml"), """
import QtQuick
Item {
    id: root
    property color fill: "#101820"
    property int spawned: 0
    property bool ready: spawned >= 3
    function applyScenario(name) { fill = (name === "hot") ? "#ff3366" : "#00d9ff" }
    Timer { interval: 60; repeat: true; running: true; onTriggered: root.spawned++ }
    Rectangle { anchors.fill: parent; color: root.fill }
}
""")
    write(os.path.join(tmp, "setup.js"), 'applyScenario("hot");\nspawned = 1;\n')
    state = os.path.join(tmp, "State.qml")

    def centre_of(path):
        pixels, w, h = png_pixels(path)
        return pixels[(h // 2) * w + w // 2] if pixels else None

    out_eval = os.path.join(tmp, "eval.png")
    code, _, err = run(args.clayrender,
                       [state, "--out", out_eval, "--size", "60x40",
                        "--eval", 'applyScenario("hot")'])
    check("--eval calls into the scene", code == 0 and centre_of(out_eval) == (0xFF, 0x33, 0x66),
          f"exit {code} {centre_of(out_eval)}")

    out_script = os.path.join(tmp, "script.png")
    code, _, err = run(args.clayrender,
                       [state, "--out", out_script, "--size", "60x40",
                        "--script", os.path.join(tmp, "setup.js")])
    check("--script runs a file in the same context",
          code == 0 and centre_of(out_script) == (0xFF, 0x33, 0x66),
          f"exit {code} {centre_of(out_script)}")

    # --result: the value of each fragment, not just "it did not throw" (#207).
    def results_of(argv):
        code, out, err = run(args.clayrender, argv + ["--result", "-"])
        # The JSON array is written before the "shot.png (WxH)" line, so it is
        # everything up to and including the closing bracket.
        end = out.rfind("]")
        try:
            return code, json.loads(out[:end + 1]), err
        except ValueError:
            return code, None, out + err

    code, got, err = results_of([state, "--out", os.path.join(tmp, "res.png"),
                                 "--size", "60x40", "--eval", "spawned"])
    check("--result gives an expression its value, not null",
          code == 0 and got == [{"source": "spawned", "value": 0}], str(got)[:160])

    code, got, _ = results_of([state, "--out", os.path.join(tmp, "res.png"),
                               "--size", "60x40",
                               "--eval", 'applyScenario("hot")',
                               "--eval", "({ fill: String(fill), n: [1, 2] })"])
    check("--result keeps one entry per fragment, in command-line order",
          code == 0 and len(got) == 2 and got[0]["value"] is None
          and got[1]["value"]["n"] == [1, 2], str(got)[:200])

    # Several statements are not an expression, so the value is what the
    # fragment RETURNS - and a fragment that returns nothing answers null.
    code, got, _ = results_of([state, "--out", os.path.join(tmp, "res.png"),
                               "--size", "60x40",
                               "--eval", "var x = 2; return x * 3"])
    check("a multi-statement fragment answers with what it returns",
          code == 0 and got[0]["value"] == 6, str(got)[:160])

    code, got, _ = results_of([state, "--out", os.path.join(tmp, "res.png"),
                               "--size", "60x40", "--eval", "root"])
    check("a value JSON cannot carry comes back as a readable string",
          code == 0 and isinstance(got[0]["value"], str)
          and got[0]["value"] != "", str(got)[:160])

    # --result takes a different route into the scene, so the failure has to
    # be checked on that route too: a throw is exit 1 with the message, never
    # a null value quietly written into the array.
    code, out, err = run(args.clayrender,
                         [state, "--out", os.path.join(tmp, "res.png"),
                          "--size", "60x40", "--result", "-",
                          "--eval", "noSuchFunction()"])
    check("a broken --eval under --result still fails loudly",
          code == 1 and "noSuchFunction" in err and "value" not in out,
          f"exit {code} {err.strip()[:80]}")

    res_file = os.path.join(tmp, "result.json")
    code, _, err = run(args.clayrender,
                       [state, "--out", os.path.join(tmp, "res.png"),
                        "--size", "60x40", "--eval", "spawned",
                        "--result", res_file])
    check("--result <file> writes the same array to disk",
          code == 0 and json.load(open(res_file))[0]["value"] == 0,
          f"exit {code} {err.strip()[:80]}")

    # A sandbox with a sim clock, so --paused can be checked on the thing it
    # exists for: sim time that has already moved by the first --eval.
    write(os.path.join(tmp, "Clocked.qml"), """
import QtQuick
import Clayground.Lab
Item {
    SimClock { id: clock; sampleInterval: 0.1 }
    Rectangle { anchors.fill: parent; color: "#101820" }
}
""")
    clocked = os.path.join(tmp, "Clocked.qml")
    code, got, err = results_of([clocked, "--out", os.path.join(tmp, "clk.png"),
                                 "--size", "60x40", "--eval", "clock.time"])
    ticked = got[0]["value"] if got else None
    check("without --paused the frame ticker has already moved sim time",
          code == 0 and isinstance(ticked, (int, float)) and ticked > 0,
          f"exit {code} {ticked} {err.strip()[:80]}")

    code, got, err = results_of([clocked, "--out", os.path.join(tmp, "clk.png"),
                                 "--size", "60x40", "--paused",
                                 "--eval", "clock.time"])
    check("--paused means the first --eval sees clock.time === 0",
          code == 0 and got and got[0]["value"] == 0,
          f"exit {code} {str(got)[:120]} {err.strip()[:80]}")

    # Lab.runFlow through clayrender: the whole point of the three flags
    # together is that a lesson can be walked and asked what broke (#207).
    write(os.path.join(tmp, "Flowed.qml"), """
import QtQuick
import Clayground.Lab
Item {
    id: root
    property int taps: 0
    function flowActions() { return { "tap": () => { root.taps += 1; return root.taps } } }
    function flows() { return [demoFlow.flowId] }
    function startFlow(id) {
        if (id === demoFlow.flowId) { demoFlow.start(); return true }
        return false
    }
    function viewState() { return { taps: root.taps } }
    function applyViewState(s) { root.taps = s.taps }
    SimClock { id: clock; sampleInterval: 0.1 }
    Flow {
        id: demoFlow
        lab: root
        flowId: "demo"
        FlowStep { key: "tap"; dwell: 0.3; demo: [["tap"]] }
        FlowStep {
            key: "again"
            task: ({ "until": () => root.taps === 2, "solve": [["tap"]] })
        }
        FlowStep { key: "check"; dwell: 0.3; expect: () => root.taps === 2 }
    }
    Rectangle { anchors.fill: parent; color: "#101820" }
}
""")
    code, got, err = results_of([os.path.join(tmp, "Flowed.qml"), "--out",
                                 os.path.join(tmp, "flow.png"), "--size",
                                 "60x40", "--paused",
                                 "--eval", 'Lab.runFlow("demo")'])
    ran = got[0]["value"] if got else None
    check("Lab.runFlow walks a flow headless and reports a clean run",
          code == 0 and ran and ran["finished"] is True
          and ran["failedExpects"] == [] and ran["failedTasks"] == []
          and ran["unresolvedVerbs"] == [],
          f"exit {code} {str(ran)[:160]} {err.strip()[:80]}")

    # The order on the command line is the order of application - the parser
    # groups values per option, so this is the check that keeps it honest.
    out_a = os.path.join(tmp, "order_a.png")
    run(args.clayrender, [state, "--out", out_a, "--size", "60x40",
                          "--set", 'fill="#00ff00"',
                          "--eval", 'applyScenario("hot")'])
    out_b = os.path.join(tmp, "order_b.png")
    run(args.clayrender, [state, "--out", out_b, "--size", "60x40",
                          "--eval", 'applyScenario("hot")',
                          "--set", 'fill="#00ff00"'])
    check("--set and --eval apply in command-line order",
          centre_of(out_a) == (0xFF, 0x33, 0x66) and centre_of(out_b) == (0, 0xFF, 0),
          f"{centre_of(out_a)} then {centre_of(out_b)}")

    code, _, err = run(args.clayrender,
                       [state, "--out", os.path.join(tmp, "wait.png"),
                        "--size", "60x40", "--wait-for", "ready"])
    check("--wait-for waits for a state that builds over time", code == 0,
          f"exit {code} {err.strip()[:80]}")

    out_never = os.path.join(tmp, "never.png")
    code, _, err = run(args.clayrender,
                       [state, "--out", out_never, "--size", "60x40",
                        "--wait-for", "spawned > 100000",
                        "--wait-timeout", "400"])
    check("a state that never arrives exits 3 and writes no image",
          code == 3 and not os.path.exists(out_never), f"exit {code}")

    code, _, err = run(args.clayrender,
                       [state, "--out", os.path.join(tmp, "bad.png"),
                        "--size", "60x40", "--eval", "noSuchFunction()"])
    check("a broken --eval fails with the QML message, not a picture",
          code == 1 and "noSuchFunction" in err, f"exit {code} {err.strip()[:80]}")

    code, _, err = run(args.clayrender,
                       [state, "--out", os.path.join(tmp, "bad2.png"),
                        "--size", "60x40", "--wait-for", "noSuchThing.x",
                        "--wait-timeout", "400"])
    check("a broken --wait-for is an error, not a timeout",
          code == 1 and "noSuchThing" in err, f"exit {code} {err.strip()[:80]}")

    # --trace: the scene over time, one sample per rendered frame (#219). A
    # property that an animation moves is the smallest thing that must show
    # up as a changing series and cannot be read off a single picture.
    write(os.path.join(tmp, "Moving.qml"), """
import QtQuick
Item {
    id: root
    property real pos: 0
    NumberAnimation on pos { from: 0; to: 100; duration: 400; running: true }
    Rectangle { anchors.fill: parent; color: "#101820" }
}
""")
    moving = os.path.join(tmp, "Moving.qml")

    def trace_lines(path):
        try:
            with open(path) as f:
                return [json.loads(line) for line in f if line.strip()]
        except (OSError, ValueError):
            return None

    trace_file = os.path.join(tmp, "trace.jsonl")
    code, _, err = run(args.clayrender,
                       [moving, "--out", os.path.join(tmp, "trace.png"),
                        "--size", "60x40", "--frames", "6",
                        "--trace", "pos", "--trace", "noSuchThing.x",
                        "--trace-out", trace_file])
    lines = trace_lines(trace_file) or []
    meta, samples = (lines[0] if lines else {}), lines[1:]
    check("--trace with a throwing expression still exits 0",
          code == 0, f"exit {code} {err.strip()[:80]}")
    check("the trace opens with the loader's meta line",
          meta.get("meta") == "trace_start" and isinstance(meta.get("epochMs"), (int, float))
          and meta.get("watch") == ["pos", "noSuchThing.x"], json.dumps(meta)[:160])
    check("one sample per rendered frame, at least --frames of them",
          len(samples) >= 6 and all("frame" in s and "t" in s and "values" in s for s in samples),
          f"{len(samples)} samples")
    ts = [s.get("t", -1) for s in samples]
    check("t never runs backwards",
          bool(ts) and ts[0] == 0 and all(a <= b for a, b in zip(ts, ts[1:])), str(ts)[:120])
    series = [s["values"].get("pos") for s in samples]
    check("the traced value moves over the run",
          len(set(series)) > 1 and all(isinstance(v, (int, float)) for v in series),
          str(series)[:120])
    errors = [s["values"].get("noSuchThing.x") for s in samples]
    check("a throwing expression yields an error object in every sample",
          errors and all(isinstance(e, dict) and "noSuchThing" in e.get("error", "")
                         for e in errors), str(errors[:1])[:120])

    code, _, err = run(args.clayrender,
                       [moving, "--out", os.path.join(tmp, "trace.png"),
                        "--size", "60x40", "--trace", "pos"])
    check("--trace without --trace-out is a usage error",
          code == 1 and "--trace-out" in err, f"exit {code} {err.strip()[:80]}")

    # A state that never arrives still leaves its trace: that is the evidence
    # of what the scene did instead, and exit 3 must not throw it away.
    late_trace = os.path.join(tmp, "late.jsonl")
    code, _, _ = run(args.clayrender,
                     [moving, "--out", os.path.join(tmp, "late.png"),
                      "--size", "60x40", "--trace", "pos",
                      "--trace-out", late_trace,
                      "--wait-for", "pos > 1000", "--wait-timeout", "300"])
    late = trace_lines(late_trace) or []
    check("a --wait-for that exits 3 still writes the trace so far",
          code == 3 and len(late) >= 3 and late[0].get("meta") == "trace_start",
          f"exit {code} {len(late)} lines")

    # Crop and scale, applied in that order.
    out_crop = os.path.join(tmp, "crop.png")
    code, _, _ = run(args.clayrender,
                     [os.path.join(tmp, "Flat.qml"), "--out", out_crop,
                      "--size", "200x100", "--crop", "50,25,100,50",
                      "--scale", "0.5"])
    check("crop then scale", code == 0 and png_size(out_crop) == (50, 25),
          str(png_size(out_crop)))

    # A crop outside the viewport is an error, not a silently clamped picture
    # of the wrong thing.
    code, _, err = run(args.clayrender,
                       [os.path.join(tmp, "Flat.qml"), "--out",
                        os.path.join(tmp, "nope.png"), "--size", "100x100",
                        "--crop", "500,500,10,10"])
    check("crop outside the viewport fails loudly",
          code != 0 and "outside" in err, err.strip()[:120])

    # --crop by name. The whole point is that nobody measured 20,10,60x40 by
    # hand: the panel says where it is, so the figure survives a resize.
    named = os.path.join(tmp, "Named.qml")
    out_named = os.path.join(tmp, "named.png")
    code, _, err = run(args.clayrender,
                       [named, "--out", out_named, "--size", "200x100",
                        "--crop", "panel"])
    check("crop to a named item", code == 0 and png_size(out_named) == (60, 40),
          f"exit {code} {png_size(out_named)} {err.strip()[:80]}")

    out_pad = os.path.join(tmp, "named-pad.png")
    code, _, _ = run(args.clayrender,
                     [named, "--out", out_pad, "--size", "200x100",
                      "--crop", "panel", "--crop-pad", "5"])
    check("crop-pad grows it on every side", png_size(out_pad) == (70, 50),
          str(png_size(out_pad)))

    # Padding off the edge is clipped rather than refused - the panel sits at
    # x=20,y=10, so 40 px of padding runs past two edges.
    out_clip = os.path.join(tmp, "named-clip.png")
    code, _, _ = run(args.clayrender,
                     [named, "--out", out_clip, "--size", "200x100",
                      "--crop", "panel", "--crop-pad", "40"])
    check("crop-pad clips at the viewport", png_size(out_clip) == (120, 90),
          str(png_size(out_clip)))

    # A name that matches nothing must not quietly become the whole frame: a
    # figure showing the wrong thing is worse than one that failed to render.
    code, _, err = run(args.clayrender,
                       [named, "--out", os.path.join(tmp, "unnamed.png"),
                        "--size", "200x100", "--crop", "noSuchPanel"])
    check("an unknown crop name fails loudly",
          code != 0 and "noSuchPanel" in err
          and not os.path.exists(os.path.join(tmp, "unnamed.png")),
          f"exit {code} {err.strip()[:100]}")

    code, _, err = run(args.clayrender,
                       [named, "--out", os.path.join(tmp, "sizeless.png"),
                        "--size", "200x100", "--crop", "sizeless"])
    check("a zero-sized item is refused, not cropped to nothing",
          code != 0 and "no size" in err, f"exit {code} {err.strip()[:100]}")

    code, _, err = run(args.clayrender,
                       [named, "--out", os.path.join(tmp, "padonly.png"),
                        "--size", "200x100", "--crop-pad", "5"])
    check("crop-pad without crop is refused",
          code != 0 and "nothing to grow" in err, err.strip()[:100])

    # The three outcomes must be distinguishable by exit code alone.
    code, _, err = run(args.clayrender,
                       ["/does/not/exist.qml", "--out", os.path.join(tmp, "x.png")])
    check("missing sandbox exits 1", code == 1, f"exit {code}")

    code, _, err = run(args.clayrender,
                       [os.path.join(tmp, "Syntax.qml"), "--out",
                        os.path.join(tmp, "x.png")])
    check("QML that does not parse exits 1 with the error on stderr",
          code == 1 and "Syntax.qml" in err, f"exit {code}")

    out_broken = os.path.join(tmp, "broken.png")
    code, _, err = run(args.clayrender,
                       [os.path.join(tmp, "Broken.qml"), "--out", out_broken])
    check("a scene that throws at runtime exits 2 and still writes the image",
          code == 2 and os.path.exists(out_broken), f"exit {code}")

    # Scene queries: the numeric answers that used to be pixel-squinting.
    write(os.path.join(tmp, "Scene3D.qml"), """
import QtQuick
import QtQuick3D
Item {
    width: 400; height: 300
    View3D {
        anchors.fill: parent
        camera: cam
        environment: SceneEnvironment { clearColor: "#101820"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera { id: cam; position: Qt.vector3d(0, 0, 400) }
        DirectionalLight {}
        Model {
            objectName: "theCube"
            source: "#Cube"; pickable: true
            materials: PrincipledMaterial { baseColor: "#ffd93d" }
        }
    }
}
""")
    code, out, err = run(args.clayrender,
                         [os.path.join(tmp, "Scene3D.qml"), "--out",
                          os.path.join(tmp, "scene.png"), "--size", "400x300",
                          "--project", "0,0,0"])
    projected = json.loads(out.strip().splitlines()[0]) if out.strip() else {}
    check("--project puts the world origin at the viewport centre",
          projected.get("x") == 200 and projected.get("y") == 150, str(projected))

    code, out, _ = run(args.clayrender,
                       [os.path.join(tmp, "Scene3D.qml"), "--out",
                        os.path.join(tmp, "scene.png"), "--size", "400x300",
                        "--project", "0,0,900"])
    behind = json.loads(out.strip().splitlines()[0]) if out.strip() else {}
    check("a point behind the camera is not reported as inside the viewport",
          behind.get("behindCamera") is True
          and behind.get("insideViewport") is False, str(behind))

    code, out, _ = run(args.clayrender,
                       [os.path.join(tmp, "Scene3D.qml"), "--out",
                        os.path.join(tmp, "scene.png"), "--size", "400x300",
                        "--pick", "200,150"])
    picked = json.loads(out.strip().splitlines()[0]) if out.strip() else {}
    check("--pick names the object under the pixel and its colour",
          picked.get("hit") == "theCube" and "color" in picked, str(picked))

    # An anchor is about the thing in front, whichever surfaces Qt happens to know:
    # it knows that of a mesh from when a model with it was drawn as a pickable one,
    # and of any other model the box around it (#775).
    def anchored(name, models):
        write(os.path.join(tmp, name), """
import QtQuick
import QtQuick3D
Item {
    id: root
    width: 400; height: 300
    property int frames: 0
    FrameAnimation { running: true; onTriggered: ++root.frames }
    component Plain: Model { materials: PrincipledMaterial { baseColor: "#7d8a72" } }
    View3D {
        anchors.fill: parent
        PerspectiveCamera { position: Qt.vector3d(0, 0, 400) }
        DirectionalLight {}
""" + models + """
    }
}
""")
        code, out, err = run(args.clayrender,
                             [os.path.join(tmp, name), "--out",
                              os.path.join(tmp, "anchor3d.png"), "--size", "400x300",
                              "--wait-for", "frames > 10",
                              "--anchor", "195,145,10,10"])
        return json.loads(out.strip().splitlines()[0]) if out.strip() else {"exit": code, "err": err}

    anchor = anchored("Earlier.qml", """
        Plain { objectName: "floor"; source: "#Rectangle"; z: -60; scale: Qt.vector3d(6, 6, 1); pickable: root.frames < 6 }
        Plain { objectName: "wall"; source: "#Cube" }
""")
    check("--anchor names the wall in front of a floor that was pickable before",
          anchor.get("objectName") == "wall", str(anchor))
    anchor = anchored("Elsewhere.qml", """
        Plain { objectName: "ground"; source: "#Cube"; z: -200; scale: Qt.vector3d(4, 4, 1) }
        Plain { objectName: "tower"; source: "#Cylinder" }
        Plain { objectName: "button"; source: "#Cube"; x: 150; scale: Qt.vector3d(0.2, 0.2, 0.2); pickable: true }
""")
    check("--anchor names the tower while another cube than the ground is pickable",
          anchor.get("objectName") == "tower", str(anchor))

    # A selector answers for anything in the scene, hook or no hook (#177).
    write(os.path.join(tmp, "Mixed.qml"), """
import QtQuick
import QtQuick3D
Item {
    width: 400; height: 300
    Rectangle {
        objectName: "hud"; x: 10; y: 20; width: 120; height: 40
        color: "#ffd93d"
        property int score: 7
    }
    View3D {
        anchors.fill: parent
        environment: SceneEnvironment { clearColor: "#101820"; backgroundMode: SceneEnvironment.Color }
        PerspectiveCamera { position: Qt.vector3d(0, 0, 400) }
        DirectionalLight {}
        Model { objectName: "hero"; source: "#Cube"
                materials: PrincipledMaterial { baseColor: "#ff3366" } }
    }
}
""")
    mixed = os.path.join(tmp, "Mixed.qml")
    hud_json = os.path.join(tmp, "hud.json")
    model_json = os.path.join(tmp, "model.json")
    run(args.clayrender, [mixed, "--out", os.path.join(tmp, "mixed.png"),
                          "--size", "400x300",
                          "--dump", f"Rectangle={hud_json}",
                          "--dump", f"Model={model_json}"])
    hud = json.load(open(hud_json))
    # An inline property declaration gives the item a synthesised subclass
    # (QQuickRectangle_QML_42); selecting "Rectangle" has to see through that.
    check("a 2D item with no hook still answers a selector",
          len(hud) == 1 and hud[0]["via"] == "properties"
          and hud[0]["data"]["properties"]["score"] == 7,
          json.dumps(hud)[:120])
    model = json.load(open(model_json))
    check("a 3D object with no hook answers the same way",
          len(model) == 1 and model[0]["objectName"] == "hero",
          json.dumps(model)[:120])

    # A render-control window is never exposed, so its contentItem has to be
    # sized explicitly - otherwise every sandbox whose root anchors to its
    # parent collapses to 0x0 and renders black. That is most 2D examples.
    write(os.path.join(tmp, "Anchored.qml"), """
import QtQuick
Item {
    anchors.fill: parent
    Rectangle { anchors.fill: parent; color: "#00d9ff" }
}
""")
    out_anch = os.path.join(tmp, "anchored.png")
    run(args.clayrender, [os.path.join(tmp, "Anchored.qml"), "--out", out_anch,
                          "--size", "120x80"])
    check("a root anchored to its parent fills the viewport",
          centre_of(out_anch) == (0, 0xD9, 0xFF), str(centre_of(out_anch)))

    # A QML `function clayInspect()` is a metamethod whose metacall yields
    # nothing usable, and a bare-name lookup would let every child of the same
    # file answer for it. Both failure modes are silent, hence this check.
    write(os.path.join(tmp, "Hooked.qml"), """
import QtQuick
Item {
    objectName: "owner"
    function clayInspect() { return { who: "owner", score: 42 } }
    Rectangle { objectName: "kid"; width: 10; height: 10; color: "#ffd93d" }
}
""")
    hooked_json = os.path.join(tmp, "hooked.json")
    run(args.clayrender, [os.path.join(tmp, "Hooked.qml"), "--out",
                          os.path.join(tmp, "hooked.png"), "--size", "60x40",
                          "--dump", f"Item={hooked_json}"])
    hooked = json.load(open(hooked_json))
    owner = [e for e in hooked if e.get("objectName") == "owner"]
    check("a QML-declared clayInspect() answers for its own object",
          len(owner) == 1 and owner[0]["via"] == "hook"
          and owner[0]["data"]["score"] == 42, json.dumps(hooked)[:160])

    kid_json = os.path.join(tmp, "kid.json")
    run(args.clayrender, [os.path.join(tmp, "Hooked.qml"), "--out",
                          os.path.join(tmp, "hooked.png"), "--size", "60x40",
                          "--dump", f"Rectangle={kid_json}"])
    kid = json.load(open(kid_json))
    check("a child does not answer with its parent's hook",
          len(kid) == 1 and kid[0]["via"] == "properties",
          json.dumps(kid)[:160])

    # The sandbox can be named the way the dojo names it, and only once (#200).
    out_sbx = os.path.join(tmp, "sbx.png")
    code, _, err = run(args.clayrender,
                       ["--sbx", os.path.join(tmp, "Flat.qml"), "--out", out_sbx,
                        "--size", "120x80"])
    check("--sbx renders the same as the positional argument",
          code == 0 and centre_of(out_sbx) == (0, 0xD9, 0xFF),
          f"exit {code} {err.strip()[:80]}")

    code, _, err = run(args.clayrender,
                       [os.path.join(tmp, "Flat.qml"),
                        "--sbx", os.path.join(tmp, "Flat.qml"),
                        "--out", os.path.join(tmp, "twice.png")])
    check("naming the sandbox twice is an error, not a guess",
          code == 1 and "twice" in err, f"exit {code} {err.strip()[:80]}")

    # Prefs isolation (#200): what a render persists must not outlive it, or a
    # scripted theme flip leaves the next dojo session dark.
    write(os.path.join(tmp, "Prefs.qml"), """
import QtQuick
import QtQuick.LocalStorage
Item {
    id: root
    property string seen: "<none>"
    property var handle: null
    function db() {
        if (!handle) {
            handle = LocalStorage.openDatabaseSync("clayrender-prefs-check", "0.1", "check", 10000)
            handle.transaction(function(tx) {
                tx.executeSql('CREATE TABLE IF NOT EXISTS kv(key TEXT UNIQUE, value TEXT)') })
        }
        return handle
    }
    function remember(v) {
        db().transaction(function(tx) {
            tx.executeSql('INSERT OR REPLACE INTO kv VALUES (?,?)', ['theme', String(v)]) })
    }
    function clayInspect() { return { seen: root.seen } }
    Component.onCompleted: db().transaction(function(tx) {
        var rs = tx.executeSql('SELECT value FROM kv WHERE key=?', ['theme'])
        if (rs.rows.length === 1) root.seen = rs.rows.item(0).value
    })
}
""")
    probe = os.path.join(tmp, "Prefs.qml")
    shot = os.path.join(tmp, "prefs.png")

    def seen_by(extra):
        report = os.path.join(tmp, "prefs.json")
        if os.path.exists(report):
            os.remove(report)
        run(args.clayrender, [probe, "--out", shot, "--size", "60x40",
                              "--dump", f"Item={report}"] + extra)
        found = json.load(open(report))
        return found[0]["data"]["seen"] if found else None

    seen_by(["--eval", 'remember("dark")'])
    check("an isolated render forgets what it stored", seen_by([]) == "<none>",
          str(seen_by([])))

    store = os.path.join(tmp, "kept-prefs")
    seen_by(["--prefs", store, "--eval", 'remember("dark")'])
    check("--prefs <dir> keeps a store across runs",
          seen_by(["--prefs", store]) == "dark",
          str(seen_by(["--prefs", store])))
    check("the opt-in store is the only one that got written",
          os.path.isdir(os.path.join(store, "Databases")), store)

    # --lab-src (#570): Clayground.Lab from its source directory, so a kernel
    # edit is live without a rebuild. The URL a kernel type was compiled from
    # says which copy the engine took - the source file, not the resource.
    write(os.path.join(tmp, "Kernel.qml"), """
import QtQuick
import Clayground.Lab
Item { Parameter { id: p } }
""")
    kernel_src = os.path.realpath(os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "..",
        "plugins", "clay_lab"))
    url_of = 'Qt.createComponent("Clayground.Lab", "Parameter").url.toString()'
    code, got, err = results_of([os.path.join(tmp, "Kernel.qml"), "--out",
                                 os.path.join(tmp, "kernel.png"), "--size",
                                 "60x40", "--lab-src", "--eval", url_of,
                                 "--eval", "typeof Lab.runFlow"])
    url = got[0]["value"] if got else ""
    # file:///D:/a/... on Windows: a URL turns into a path through url2pathname,
    # not by cutting the scheme off, and both sides are compared normalised.
    parsed = urllib.parse.urlparse(url)
    path = (urllib.request.url2pathname(parsed.path)
            if parsed.scheme == "file" else url)
    def same_file(a, b):
        return (os.path.normcase(os.path.realpath(a))
                == os.path.normcase(os.path.realpath(b)))
    check("--lab-src loads Clayground.Lab from plugins/clay_lab",
          code == 0 and parsed.scheme == "file"
          and same_file(path, os.path.join(kernel_src, "Parameter.qml")),
          f"exit {code}: {url or err.strip()[:160]}")
    check("--lab-src keeps the kernel's singletons",
          code == 0 and got and got[1]["value"] == "function", str(got)[:160])
    code, got, err = results_of([os.path.join(tmp, "Kernel.qml"), "--out",
                                 os.path.join(tmp, "kernel.png"), "--size",
                                 "60x40", "--eval", url_of])
    check("without --lab-src the kernel is the compiled copy",
          code == 0 and got and got[0]["value"].startswith("qrc:"),
          str(got)[:160] if got else err.strip()[:160])

    # --stats (#571): what a frame costs, and whether one is drawn at all.
    write(os.path.join(tmp, "Spin3D.qml"), """
import QtQuick
import QtQuick3D
Item {
    property bool spin: true
    View3D {
        anchors.fill: parent
        PerspectiveCamera { z: 300 }
        DirectionalLight {}
        Model {
            source: "#Cube"
            materials: PrincipledMaterial {}
            NumberAnimation on eulerRotation.y {
                running: spin; from: 0; to: 360; duration: 2000
                loops: Animation.Infinite
            }
        }
    }
}
""")

    def stats_of(argv, cwd=None):
        code, out, err = run(args.clayrender, argv, cwd=cwd)
        for line in out.splitlines():
            if line.startswith("{") and '"rendered"' in line:
                return code, json.loads(line), out, err
        return code, None, out, err

    spin = os.path.join(tmp, "Spin3D.qml")
    runs = [stats_of([spin, "--size", "160x100", "--stats", "60"])
            for _ in range(2)]
    code, moving, _, err = runs[0]
    check("--stats draws every slot of a scene that moves",
          code == 0 and moving and moving["frames"] == 60
          and moving["rendered"] == 60,
          f"exit {code}: {moving or err.strip()[:160]}")
    check("--stats counts the View3D's draw calls and vertices",
          moving and moving["views3d"] == 1
          and moving["drawCalls"]["median"] >= 1
          and moving["vertices"]["median"] > 0
          and moving["cpuMs"]["median"] > 0
          and moving["renderMs"]["median"] > 0, str(moving)[:200])
    instr = moving and moving.get("cpuInstructions")
    if sys.platform == "darwin":
        check("--stats counts the instructions a slot retires (macOS)",
              instr is not None and instr["median"] > 0, str(instr))
    else:
        check("--stats has no instruction count off macOS - null, not 0",
              moving and "cpuInstructions" in moving and instr is None,
              str(instr))
    load = moving and moving.get("loadAverage")
    if sys.platform == "win32":
        check("--stats has no load average on Windows - null, not 0",
              moving and "loadAverage" in moving and load is None, str(load))
    else:
        check("--stats reports the load average beside the CPU time",
              isinstance(load, (int, float)) and load >= 0, str(load))
    other = runs[1][1]
    keys = ("rendered", "drawCalls", "vertices")
    check("two --stats runs of one scene draw the same",
          runs[1][0] == 0 and other
          and all(moving[k] == other[k] for k in keys),
          f"{[moving and moving[k] for k in keys]} vs "
          f"{[other and other[k] for k in keys]}")
    code, still, _, err = stats_of([spin, "--size", "160x100", "--set",
                                    "spin=false", "--stats", "60"])
    check("--stats reports 0 frames for a scene that asks for none",
          code == 0 and still and still["rendered"] == 0
          and still["drawCalls"] is None and still["renderMs"] is None,
          f"exit {code}: {still or err.strip()[:160]}")
    code, flat, _, err = stats_of([os.path.join(tmp, "Flat.qml"), "--size",
                                   "60x40", "--stats", "30"])
    check("without a View3D draw calls are null, not 0",
          code == 0 and flat and flat["views3d"] == 0
          and flat["drawCalls"] is None, str(flat or err.strip()[:160]))
    code, _, err = run(args.clayrender, [spin, "--stats", "none"])
    check("--stats without a frame count is a usage error",
          code == 1 and "--stats" in err, f"exit {code}")

    # A question needs no picture, and no picture lands in the current
    # folder unless asked for (#571).
    here = tempfile.mkdtemp(prefix="clayrender_cwd_", dir=tmp)
    code, asked, out, err = stats_of([spin, "--size", "60x40", "--stats", "5"],
                                     cwd=here)
    check("a run that only asks writes no picture",
          code == 0 and asked and os.listdir(here) == []
          and ".png" not in out, f"exit {code}, {os.listdir(here)}")
    code, out, err = run(args.clayrender, [os.path.join(tmp, "Flat.qml"),
                                           "--size", "60x40"], cwd=here)
    shot = out.strip().split(" (")[0]
    check("without --out the picture goes to the temp directory, not here",
          code == 0 and os.listdir(here) == [] and os.path.isfile(shot)
          and png_size(shot) == (60, 40),
          f"exit {code}, {os.listdir(here)}, {out.strip()}")
    if os.path.isfile(shot):
        os.remove(shot)
    code, out, err = run(args.clayrender, [os.path.join(tmp, "Flat.qml"),
                                           "--size", "60x40", "--stats", "2",
                                           "--width", "30"], cwd=here)
    shaped = [l.split(" (")[0] for l in out.splitlines() if l.endswith(")")
              and not l.startswith("{")]
    check("a picture option still writes a picture next to a question",
          code == 0 and shaped and png_size(shaped[0]) == (30, 20),
          f"exit {code}, {out.strip()[:160]}")
    for path in shaped:
        if os.path.isfile(path):
            os.remove(path)

    # Statelessness is the point: several renders at once must not interfere.
    procs = [subprocess.Popen(
        [args.clayrender, os.path.join(tmp, "Flat.qml"),
         "--out", os.path.join(tmp, f"par{i}.png"), "--size", "80x60"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) for i in range(3)]
    codes = [p.wait() for p in procs]
    check("three renders in parallel all succeed", codes == [0, 0, 0], str(codes))

    failed = [name for name, ok, _ in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
