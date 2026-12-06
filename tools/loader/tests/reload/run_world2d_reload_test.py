# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""The entities of a 2D world are where they were after a reload (#648).

Two sandboxes in tools/loader/tests/reload/world2d/, neither with
viewState() or applyViewState() on its root:

  Sandbox.qml      eight named crates declared in QML, plus crates the game
                   spawns during play (two at once, one a turn after the
                   restore) and creates again in its own SceneState part
  map/Sandbox.qml  the arena and eight crates loaded from map.svg, named
                   after their SVG element ids, one by its map entry ("hero")

  run_world2d_reload_test.py --loader <clayliveloader> [--sandbox <dir>]

For each, with time paused from the start (--paused) and every step an exact
1/60 s, after the crates moved for a while:

  1. a reload asked for through the inspector puts every named crate back
     within 1 pixel of its place, with its rotation and velocity; nothing
     moves on its own while paused; map crates carry their SVG ids;
  2. Clayground.restoring is true after the reload until the first step,
     and false after it; the sensor's live count of crates inside is right
     again after that step, while its hits - an effect its contact handler
     skips while restoring - do not count the contacts that began again;
  3. a reload caused by saving the sandbox file does the same;
  4. a loader killed after it saved the state, and started again with
     --restore-view, puts every crate back too.

The sandboxes are copied into a temporary directory.
"""
import argparse
import json
import os
import shutil
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_view_reload_test import Loader  # noqa: E402

CHECKS = []

PIXEL = 1.0      # the issue's limit for an entity's place
WARMUP = 150     # frames before the first reload
SPAWNS = [
    {"name": "s0", "x": 30, "y": 20, "vx": -3, "vy": 6},
    {"name": "s1", "x": 6, "y": 16, "vx": 5, "vy": -4},
    {"name": "s2", "x": 20, "y": 26, "vx": 7, "vy": 1, "later": True},
]
QML_CRATES = [f"c{i}" for i in range(8)] + [s["name"] for s in SPAWNS]
MAP_CRATES = [f"crate-{i}" for i in range(1, 8)] + ["hero"]


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def ev_json(ld, expr):
    out = ld.ev(expr)
    return None if out is None else json.loads(out)


def probe(ld, expect=0):
    """The sandbox's probe(); waits up to 2 s until `expect` crates are
    there - a crate the game creates later, or the map, comes a turn or
    more after the restore."""
    end = time.time() + 2.0
    while True:
        p = ev_json(ld, "JSON.stringify(probe())")
        if p is None or len(p["crates"]) >= expect or time.time() > end:
            return p
        time.sleep(0.02)


def step(ld, frames):
    return (ld.request({"action": "time", "step": frames}) or {}).get("stepped")


def deviation(a, b):
    d = {"px": 0.0, "r": 0.0, "v": 0.0, "w": 0.0}
    for name, s in a.items():
        t = b.get(name)
        if t is None:
            continue
        d["px"] = max(d["px"], abs(s["px"] - t["px"]), abs(s["py"] - t["py"]))
        d["r"] = max(d["r"], abs(s["r"] - t["r"]))
        d["v"] = max(d["v"], abs(s["vx"] - t["vx"]), abs(s["vy"] - t["vy"]))
        d["w"] = max(d["w"], abs(s["w"] - t["w"]))
    return d


def came_back(tag, before, after, names):
    """The issue's first box: every named entity within 1 pixel of its
    place, with its velocity."""
    missing = [n for n in names if n not in after["crates"]]
    check(f"{tag}: all {len(names)} named crates are there", not missing, f"missing {missing}")
    d = deviation(before["crates"], after["crates"])
    check(f"{tag}: every crate within {PIXEL} px of its place",
          d["px"] <= PIXEL, f"largest {d['px']:.4f} px")
    check(f"{tag}: every crate with its rotation", d["r"] <= 0.01, f"largest {d['r']:.6f} deg")
    check(f"{tag}: every crate with its velocity",
          d["v"] <= 1e-4 and d["w"] <= 1e-3,
          f"largest {d['v']:.2e} wu/s, {d['w']:.2e} deg/s")


def first_step(tag, ld, before):
    """Restoring until the first step; the sensor's contacts begin again in
    it, and the handler skips their effect."""
    p = probe(ld)
    check(f"{tag}: Clayground.restoring is true until the first step",
          p is not None and p["restoring"] is True, f"{p and p['restoring']}")
    time.sleep(0.3)
    q = probe(ld)
    d = deviation(p["crates"], q["crates"]) if p and q else {"px": -1}
    check(f"{tag}: nothing moves on its own while paused", d["px"] == 0.0, f"{d['px']}")
    check(f"{tag}: one frame stepped", step(ld, 1) == 1)
    q = probe(ld)
    if not check(f"{tag}: the scene answers after the step", q is not None):
        return None
    check(f"{tag}: Clayground.restoring is false after the first step",
          q["restoring"] is False)
    check(f"{tag}: the sensor counts the crates inside again ({before['inside']})",
          q["inside"] == before["inside"], f"{q['inside']}")
    check(f"{tag}: the contacts that began again were skipped, not counted as hits",
          q["hits"] == before["hits"] and q["skipped"] == before["inside"],
          f"hits {before['hits']} -> {q['hits']}, skipped {q['skipped']}")
    return q


def run_one(args, sandbox, work, loaders, tag, names, prepare):
    ld = Loader(args, sandbox, work, ["--paused"], tag)
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check(f"{tag}: the sandbox loaded", gen is not None):
        return
    p = probe(ld, len(names) - (len(SPAWNS) if names is QML_CRATES else 0))
    check(f"{tag}: the root has neither viewState() nor applyViewState()",
          p is not None and not p["hasViewState"])
    if not check(f"{tag}: the game played", prepare(ld)):
        return
    check(f"{tag}: {WARMUP} frames stepped while paused", step(ld, WARMUP) == WARMUP)
    before = probe(ld, len(names))
    if not check(f"{tag}: the crates are there and moving",
                 before is not None and sorted(before["crates"]) == sorted(names)
                 and all(abs(c["vx"]) + abs(c["vy"]) > 0 for c in before["crates"].values()),
                 f"{before and sorted(before['crates'])}"):
        return
    check(f"{tag}: crates are inside the sensor, for the contact check",
          before["inside"] > 0, f"inside {before['inside']}, hits {before['hits']}")
    check(f"{tag}: Clayground.restoring is false during play", before["restoring"] is False)

    # 1. a reload asked for through the inspector
    if ld.request({"action": "reload"}) is None:
        check(f"{tag}, reload: requested", False)
        return
    gen1 = ld.wait_for_generation(gen)
    if not check(f"{tag}, reload: the new scene is up", gen1 is not None):
        return
    after = probe(ld, len(names))
    if not check(f"{tag}, reload: the scene answers", after is not None):
        return
    came_back(f"{tag}, reload", before, after, names)
    if names is MAP_CRATES:
        missing = [n for n in ("wall-top", "sensor", "crate-1") if n not in after["names"]]
        check(f"{tag}, reload: map entities carry their SVG id as objectName",
              not missing, f"missing {missing}")
    stepped = first_step(f"{tag}, reload", ld, before)
    if stepped is None:
        return

    # 3. a reload caused by an edit of the sandbox file
    before = stepped
    with open(sandbox, "a") as f:
        f.write("// edited by run_world2d_reload_test.py\n")
    gen2 = ld.wait_for_generation(gen1)
    if not check(f"{tag}, file saved: the new scene is up", gen2 is not None):
        return
    after = probe(ld, len(names))
    if not check(f"{tag}, file saved: the scene answers", after is not None):
        return
    came_back(f"{tag}, file saved", before, after, names)
    if first_step(f"{tag}, file saved", ld, before) is None:
        return

    # 4. a restart: the state saved to view-state.json comes back
    before = probe(ld, len(names))
    current = ev_json(ld, "JSON.stringify(Clayground.captureState().world)")
    saved = os.path.join(os.path.dirname(sandbox), ".clay", "inspect", "view-state.json")
    end = time.time() + 6.0
    held = None
    while time.time() < end:
        try:
            with open(saved) as f:
                held = (json.load(f).get("viewState") or {}).get("world")
            if held == current:
                break
        except (OSError, ValueError):
            pass
        time.sleep(0.1)
    if not check(f"{tag}: the world's state is saved to view-state.json",
                 current is not None and held == current):
        return
    ld.stop(kill=True)
    ld = Loader(args, sandbox, work, ["--paused", "--restore-view"], tag + "-restart")
    loaders.append(ld)
    if not check(f"{tag}, restart: the scene is up", ld.wait_for_generation(0) is not None):
        return
    after = probe(ld, len(names))
    if not check(f"{tag}, restart: the scene answers", after is not None):
        return
    came_back(f"{tag}, restart", before, after, names)
    ld.stop()


def spawn_crates(ld):
    for rec in SPAWNS:
        if ld.ev("(function () { spawn(%s); return 1 })()" % json.dumps(rec)) != 1:
            return False
    return True


def kick(ld):
    return ld.ev("kick()") == len(MAP_CRATES)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--sandbox", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "world2d"))
    ap.add_argument("--timeout", type=float, default=60.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-world2d-")
    loaders = []
    try:
        sbx_dir = os.path.join(work, "world2d")
        shutil.copytree(args.sandbox, sbx_dir, ignore=shutil.ignore_patterns(".clay"))
        run_one(args, os.path.join(sbx_dir, "Sandbox.qml"), work, loaders,
                "declared in QML", QML_CRATES, spawn_crates)
        run_one(args, os.path.join(sbx_dir, "map", "Sandbox.qml"), work, loaders,
                "loaded from SVG", MAP_CRATES, kick)
    finally:
        for ld in loaders:
            ld.stop()
        if any(not ok for _, ok in CHECKS):
            for ld in loaders:
                print(f"--- last lines of {os.path.basename(ld.log_path)} ---")
                for line in ld.tail():
                    print(line)
        shutil.rmtree(work, ignore_errors=True)
    failed = [n for n, ok in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return 1 if failed or not CHECKS else 0


if __name__ == "__main__":
    sys.exit(main())
