# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Which entities a 2D world keeps across a reload, and how long their state
waits (#657).

The sandbox tools/loader/tests/reload/world2dkeys/Sandbox.qml names all its
enemies "enemy" - objectName is its type tag - and tells the world to file
their state under stateKey (entityKey). A decoy opts out with keepState:
false. The game creates its spawned crates again after a reload, but not a
transient one.

  run_world2d_keys_test.py --loader <clayliveloader> [--sandbox <dir>]

With time paused from the start (--paused) and every step an exact 1/60 s,
after the crates moved for a while, a reload asked for through the inspector:

  1. puts every enemy back by its stateKey - all of them, although they
     share one objectName - and every crate the game created again, within
     1 pixel of its place and at its velocity;
  2. puts the decoy where its code declares it, not where it was;
  3. keeps the transient crate's state waiting, and drops it once the
     world's stateWaitMs (real time, which runs while paused) is over: then
     the world watches no entity any more;
  4. a crate the game spawns after that under the transient crate's key
     starts at its own place and does not raise Clayground.restoring;
  5. crates spawned during play after that are not watched: the list does
     not grow.

The sandbox is copied into a temporary directory.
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

PIXEL = 1.0
WARMUP = 150
PPU = 20         # the sandbox's pixelPerUnit
ENEMIES = ["e0", "e1", "e2", "e3"]
SPAWNS = [
    {"key": "s0", "x": 30, "y": 20, "vx": -3, "vy": 6},
    {"key": "s1", "x": 6, "y": 16, "vx": 5, "vy": -4},
]
TRANSIENT = {"key": "t0", "x": 12, "y": 10, "vx": 4, "vy": 7, "transient": True}
KEPT = ENEMIES + [s["key"] for s in SPAWNS]
DECOY_AT = (20, 15)   # the decoy's declared place, in world units


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def ev_json(ld, expr):
    out = ld.ev(expr)
    return None if out is None else json.loads(out)


def probe(ld, expect=0):
    end = time.time() + 2.0
    while True:
        p = ev_json(ld, "JSON.stringify(probe())")
        if p is None or len(p["crates"]) >= expect or time.time() > end:
            return p
        time.sleep(0.02)


def step(ld, frames):
    return (ld.request({"action": "time", "step": frames}) or {}).get("stepped")


def spawn(ld, rec):
    return ld.ev("(function () { spawn(%s); return 1 })()" % json.dumps(rec)) == 1


def run(args, sandbox, work, loaders):
    ld = Loader(args, sandbox, work, ["--paused"], "keys")
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check("the sandbox loaded", gen is not None):
        return
    p = probe(ld, len(ENEMIES) + 1)
    if not check("the world keys its entities by stateKey and waits 1000 ms",
                 p is not None and p["stateWaitMs"] == 1000):
        return
    names = ev_json(ld, "JSON.stringify(theWorld.room.children"
                        ".filter(c => c && c.stateKey).map(c => c.objectName))")
    check("the enemies share one objectName, as a type tag",
          names is not None and len(names) == len(ENEMIES) + 1 and set(names) == {"enemy"},
          f"{names}")
    if not check("the game played",
                 all(spawn(ld, r) for r in SPAWNS) and spawn(ld, TRANSIENT)):
        return
    check(f"{WARMUP} frames stepped while paused", step(ld, WARMUP) == WARMUP)
    before = probe(ld)
    decoy = before["crates"].get("decoy")
    check("the decoy moved away from its declared place",
          decoy is not None and abs(decoy["xWu"] - DECOY_AT[0]) + abs(decoy["yWu"] - DECOY_AT[1]) > 1,
          f"{decoy and (decoy['xWu'], decoy['yWu'])}")
    check("nothing waits and nothing is watched during play",
          before["waiting"] == 0 and before["watched"] == 0,
          f"waiting {before['waiting']}, watched {before['watched']}")

    # 1. a reload asked for through the inspector
    if ld.request({"action": "reload"}) is None:
        check("reload: requested", False)
        return
    if not check("reload: the new scene is up", ld.wait_for_generation(gen) is not None):
        return
    after = probe(ld, len(KEPT) + 1)
    if not check("reload: the scene answers", after is not None):
        return
    t_restored = time.time()
    missing = [k for k in KEPT if k not in after["crates"]]
    check(f"reload: every enemy and every crate created again is there ({len(KEPT)})",
          not missing, f"missing {missing}")
    worst_px, worst_v = 0.0, 0.0
    for k in KEPT:
        a, b = before["crates"][k], after["crates"].get(k)
        if b is None:
            continue
        worst_px = max(worst_px, abs(a["px"] - b["px"]), abs(a["py"] - b["py"]))
        worst_v = max(worst_v, abs(a["vx"] - b["vx"]), abs(a["vy"] - b["vy"]))
    check(f"reload: every one within {PIXEL} px of its place, by its stateKey",
          worst_px <= PIXEL, f"largest {worst_px:.4f} px")
    check("reload: every one at its velocity", worst_v <= 1e-4, f"largest {worst_v:.2e} wu/s")
    d = after["crates"].get("decoy")
    check("reload: the decoy (keepState: false) is where its code puts it",
          d is not None and abs(d["xWu"] - DECOY_AT[0]) < 1e-3 and abs(d["yWu"] - DECOY_AT[1]) < 1e-3,
          f"{d and (d['xWu'], d['yWu'])}")
    check("reload: the transient crate's state waits for an entity",
          after["waiting"] == 1, f"waiting {after['waiting']}")
    check("reload: Clayground.restoring until the first step", after["restoring"] is True)
    check("reload: one frame stepped", step(ld, 1) == 1)
    q = probe(ld)
    check("reload: Clayground.restoring is false after it", q is not None and q["restoring"] is False)

    # 3. the waiting state is dropped after stateWaitMs, paused or not
    end = t_restored + 3.0
    while time.time() < end:
        q = probe(ld)
        if q is None or q["waiting"] == 0:
            break
        time.sleep(0.05)
    waited = time.time() - t_restored
    check("the transient crate's state is dropped after stateWaitMs",
          q is not None and q["waiting"] == 0, f"after {waited:.2f} s")
    check("... not before about stateWaitMs passed", waited >= 0.9, f"{waited:.2f} s")
    check("then the world watches no entity", q is not None and q["watched"] == 0,
          f"watched {q and q['watched']}")

    # 4. spawned later under the old key: its own place, no restoring
    if not check("the game spawns a crate under the transient crate's key",
                 spawn(ld, TRANSIENT)):
        return
    q = probe(ld)
    t = q["crates"].get("t0") if q else None
    check("it starts at its own place",
          t is not None and abs(t["xWu"] - TRANSIENT["x"]) < 1e-3 and abs(t["yWu"] - TRANSIENT["y"]) < 1e-3,
          f"{t and (t['xWu'], t['yWu'])}, saved there {before['crates']['t0']['xWu']:.3f}, "
          f"{before['crates']['t0']['yWu']:.3f}")
    check("with its own velocity",
          t is not None and abs(t["vx"] - TRANSIENT["vx"]) < 1e-4 and abs(t["vy"] - TRANSIENT["vy"]) < 1e-4,
          f"{t and (t['vx'], t['vy'])}")
    check("and does not raise Clayground.restoring", q is not None and q["restoring"] is False)

    # 5. play goes on: the watch list does not grow
    for i in range(20):
        spawn(ld, {"key": f"p{i}", "x": 5 + i, "y": 5, "vx": 1, "vy": 2, "transient": True})
    step(ld, 10)
    q = probe(ld)
    check("20 crates spawned during play: the world watches none of them",
          q is not None and q["watched"] == 0 and q["waiting"] == 0 and len(q["crates"]) >= 27,
          f"watched {q and q['watched']}, crates {q and len(q['crates'])}")
    ld.stop()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--sandbox", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "world2dkeys"))
    ap.add_argument("--timeout", type=float, default=60.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-world2dkeys-")
    loaders = []
    try:
        sbx_dir = os.path.join(work, "world2dkeys")
        shutil.copytree(args.sandbox, sbx_dir, ignore=shutil.ignore_patterns(".clay"))
        run(args, os.path.join(sbx_dir, "Sandbox.qml"), work, loaders)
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
