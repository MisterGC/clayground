# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""The entities of a 3D world are where they were after a reload (#661).

Two sandboxes in tools/loader/tests/reload/world3d/, neither with
viewState() or applyViewState() on its root, both without gravity:

  Sandbox.qml      four named balls, a named kinematic lift, a named
                   character controller and a named static wall declared in
                   QML, plus a ball the game spawns and creates again a turn
                   after the restore
  map/Sandbox.qml  balls, a character controller and a static pillar loaded
                   from map.svg, named after their SVG element ids, one ball
                   by its map entry ("runner")

  run_world3d_reload_test.py --loader <clayliveloader> [--sandbox <dir>]

A 3D physics world cannot be stepped: it runs in real time while the clock
is not paused. For each sandbox, started paused, the game sets everything
going, the clock runs for a while and is paused again; then

  1. a reload asked for through the inspector puts every named moving entity
     back within 1 cm of its place and 1 degree of its rotation (a world unit
     is a metre), the late ball too; a static body stands where the code puts
     it, not where play moved it; Clayground.restoring is true while paused;
  2. once the clock runs again, every dynamic body flies on from there within
     5 % of its speed before the reload - measured by the sandbox from the
     last two physics frames - and Clayground.restoring is false;
  3. a reload caused by saving the sandbox file does the same.

The sandboxes are copied into a temporary directory.
"""
import argparse
import json
import math
import os
import shutil
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_view_reload_test import Loader  # noqa: E402

CHECKS = []

CM = 0.01          # the issue's limit for a place, in metres
DEGREE = 1.0       # ... for a rotation
SPEED_SHARE = 0.05 # ... for a dynamic body's speed
RUN_S = 0.6        # real time the clock runs before a reload and after it

QML_NAMES = ["b0", "b1", "b2", "b3", "lift", "hero", "s0"]
QML_STATIC = {"wall": [-10, 5, -10]}
MAP_NAMES = ["ball-1", "ball-2", "ball-3", "runner", "hero"]
MAP_STATIC = {"pillar": None}   # its code place is read before the game moves it


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def ev_json(ld, expr):
    out = ld.ev(expr)
    return None if out is None else json.loads(out)


EARLY = []  # probes that found an entity there but its state still waiting


def probe(ld, names=()):
    """The sandbox's probe(); waits up to 2 s until the named entities are
    there and no saved state waits for its entity any more. The late ball and
    the map come a turn or more after the restore, and an entity the game
    creates takes its state a turn after it is created: a probe between the
    two finds it where its code put it."""
    end = time.time() + 2.0
    while True:
        p = ev_json(ld, "JSON.stringify(probe())")
        if p is None or time.time() > end:
            return p
        there = all(n in p["entities"] for n in names)
        if there and p["waiting"] == 0:
            return p
        if there:
            EARLY.append(p["waiting"])
        time.sleep(0.02)


def run_clock(ld, seconds):
    """Lets the clock run, then pauses it and waits until no physics frame
    comes any more."""
    ok = ld.request({"action": "time", "paused": False}) is not None
    time.sleep(seconds)
    ok = ld.request({"action": "time", "paused": True}) is not None and ok
    time.sleep(0.2)
    return ok


def turn_deg(a, b):
    """The angle between two rotations given as quaternions, w first."""
    dot = abs(sum(x * y for x, y in zip(a, b)))
    return math.degrees(2 * math.acos(min(1.0, dot)))


def came_back(tag, before, after, names, statics):
    ents = after["entities"]
    missing = [n for n in names if n not in ents]
    check(f"{tag}: all {len(names)} named moving entities are there", not missing,
          f"missing {missing}")
    dp, dr, worst = 0.0, 0.0, ""
    for n in names:
        s, t = before["entities"].get(n), ents.get(n)
        if not s or not t:
            continue
        d = max(abs(x - y) for x, y in zip(s["p"], t["p"]))
        if d > dp:
            dp, worst = d, n
        dr = max(dr, turn_deg(s["q"], t["q"]))
    check(f"{tag}: every entity within 1 cm of its place", dp <= CM,
          f"largest {dp * 100:.4f} cm ({worst})")
    check(f"{tag}: every entity within 1 degree of its rotation", dr <= DEGREE,
          f"largest {dr:.4f} deg")
    for n, code in statics.items():
        t = ents.get(n)
        moved = before["entities"].get(n)
        check(f"{tag}: the static '{n}' stands where the code puts it, not where play moved it",
              t is not None and max(abs(x - y) for x, y in zip(t["p"], code)) < 1e-4
              and max(abs(x - y) for x, y in zip(moved["p"], code)) > 0.5,
              f"{t and t['p']} vs code {code}, played {moved and moved['p']}")
    check(f"{tag}: Clayground.restoring is true while paused", after["restoring"] is True,
          f"{after['restoring']}")


def flies_on(tag, ld, before, names):
    """Every dynamic body at its speed of before the reload, from its
    restored place onwards."""
    check(f"{tag}: the clock ran", run_clock(ld, RUN_S))
    q = probe(ld, names)
    if not check(f"{tag}: the scene answers after running", q is not None):
        return None
    check(f"{tag}: Clayground.restoring is false once the world ran", q["restoring"] is False)
    worst, share = "", 0.0
    for n in names:
        s, t = before["entities"].get(n), q["entities"].get(n)
        if not s or not t or s["kind"] != "dynamic":
            continue
        if t["speed"] is None or not s["speed"]:
            share, worst = float("inf"), n
            break
        e = abs(t["speed"] - s["speed"]) / s["speed"]
        if e > share:
            share, worst = e, n
    check(f"{tag}: every dynamic body flies at its speed of before the reload",
          share <= SPEED_SHARE, f"largest {share * 100:.3f} % ({worst})")
    moved = [n for n in names if before["entities"][n]["kind"] == "dynamic"
             and max(abs(x - y) for x, y in zip(before["entities"][n]["p"],
                                                 q["entities"][n]["p"])) > 0.1]
    check(f"{tag}: the dynamic bodies moved on",
          len(moved) == sum(1 for n in names if before["entities"][n]["kind"] == "dynamic"),
          f"moved {moved}")
    return q


def run_one(args, sandbox, work, loaders, tag, names, statics):
    ld = Loader(args, sandbox, work, ["--paused"], tag)
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check(f"{tag}: the sandbox loaded", gen is not None):
        return
    start = probe(ld, [n for n in names if n != "s0"])
    if not check(f"{tag}: the root has neither viewState() nor applyViewState()",
                 start is not None and not start["hasViewState"]):
        return
    statics = {n: (code if code is not None else start["entities"][n]["p"])
               for n, code in statics.items()}
    kicked = ld.ev("kick()")
    if not check(f"{tag}: the game played", kicked == len(names), f"kick() {kicked}"):
        return
    check(f"{tag}: the clock ran", run_clock(ld, RUN_S))
    before = probe(ld, names)
    if not check(f"{tag}: the entities are there, the dynamic ones flying",
                 before is not None and all(n in before["entities"] for n in names)
                 and all((e["speed"] or 0) > 0.5 for e in before["entities"].values()
                         if e["kind"] == "dynamic"),
                 f"{before and {n: e['speed'] for n, e in before['entities'].items()}}"):
        return
    check(f"{tag}: Clayground.restoring is false during play", before["restoring"] is False)
    print(f"      speeds before the reload: "
          + ", ".join(f"{n} {e['speed']:.4f}" for n, e in before["entities"].items()
                      if e["kind"] == "dynamic"))

    # 1. and 2. a reload asked for through the inspector
    if ld.request({"action": "reload"}) is None:
        check(f"{tag}, reload: requested", False)
        return
    gen1 = ld.wait_for_generation(gen)
    if not check(f"{tag}, reload: the new scene is up", gen1 is not None):
        return
    after = probe(ld, names)
    if not check(f"{tag}, reload: the scene answers", after is not None):
        return
    came_back(f"{tag}, reload", before, after, names, statics)
    moved = flies_on(f"{tag}, reload", ld, before, names)
    if moved is None:
        return

    # 3. a reload caused by an edit of the sandbox file; play moves the
    # static bodies again first
    for n in statics:
        ld.ev("(function () { const w = find(%s); w.position = Qt.vector3d(w.position.x + 2, "
              "w.position.y, w.position.z); return 1 })()" % json.dumps(n))
    before = probe(ld, names)
    if not check(f"{tag}, file saved: the scene answers before", before is not None):
        return
    with open(sandbox, "a") as f:
        f.write("// edited by run_world3d_reload_test.py\n")
    gen2 = ld.wait_for_generation(gen1)
    if not check(f"{tag}, file saved: the new scene is up", gen2 is not None):
        return
    after = probe(ld, names)
    if not check(f"{tag}, file saved: the scene answers", after is not None):
        return
    came_back(f"{tag}, file saved", before, after, names, statics)
    flies_on(f"{tag}, file saved", ld, before, names)
    ld.stop()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--sandbox", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "world3d"))
    ap.add_argument("--timeout", type=float, default=60.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-world3d-")
    loaders = []
    try:
        sbx_dir = os.path.join(work, "world3d")
        shutil.copytree(args.sandbox, sbx_dir, ignore=shutil.ignore_patterns(".clay"))
        run_one(args, os.path.join(sbx_dir, "Sandbox.qml"), work, loaders,
                "declared in QML", QML_NAMES, QML_STATIC)
        run_one(args, os.path.join(sbx_dir, "map", "Sandbox.qml"), work, loaders,
                "loaded from SVG", MAP_NAMES, MAP_STATIC)
    finally:
        for ld in loaders:
            ld.stop()
        if any(not ok for _, ok in CHECKS):
            for ld in loaders:
                print(f"--- last lines of {os.path.basename(ld.log_path)} ---")
                for line in ld.tail():
                    print(line)
        shutil.rmtree(work, ignore_errors=True)
    if EARLY:
        print(f"      {len(EARLY)} probe(s) found the entities there with a state still waiting")
    failed = [n for n, ok in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return 1 if failed or not CHECKS else 0


if __name__ == "__main__":
    sys.exit(main())
