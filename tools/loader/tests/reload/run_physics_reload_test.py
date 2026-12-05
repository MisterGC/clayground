# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Physics bodies are put back after a reload (#646).

The sandbox tools/loader/tests/reload/physics/ hands its crates over by hand
through viewState() and applyViewState(): position and rotation written to
each item, the velocities to its body, once, after creation. This test says
whether that is enough, and measures what the scene-state work needs to know.

  run_physics_reload_test.py --loader <clayliveloader> [--sandbox <dir>]
                             [--report <file.json>]

With the clock paused from the start (--paused) and every step an exact
1/60 s, the test spawns three crates the way a game does during play (two at
once, one "later") and steps 200 frames. A first loader does that and steps
on 120 frames: the run that is never interrupted. A second one does the same
- both reach the same situation - and then:

  1. reloads: every crate is back within 1 pixel, with its rotation and its
     velocity; the spawned ones were created again inside applyViewState()
     or after it and took their state; the joint holds the new scene's
     crates, and keeps the pair at its length once stepped; nothing moves on its
     own while paused (no feedback between item and body); every body was
     made once, in the new scene's world;
  2. steps one frame: the contacts that existed begin again - the sensor's
     live count comes back right, a count carried in the state grows by the
     crates that were inside;
  3. restores the same state three times by reload and once in place, each
     stepped 120 frames, and compares the end positions with each other and
     with the run never interrupted;
  4. spawns up to 200 crates and times capture and apply and measures the
     state; a reload of the 200 comes back within 1 pixel too.

Last, a third loader reloads BareBody.qml four times and reports where a
qml-box2d Body without a world was made and whether it still falls.

The numbers go to stdout as INFO lines and, with --report, to a JSON file.
The sandbox is copied into a temporary directory.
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
REPORT = {}

# the crates spawned during play: two at once, one by the game later on
SPAWNS = [
    {"name": "s0", "w": 1, "h": 1, "x": 30, "y": 20, "vx": -3, "vy": 6},
    {"name": "s1", "w": 0.8, "h": 1.4, "x": 6, "y": 16, "vx": 5, "vy": -4},
    {"name": "s2", "w": 1.2, "h": 0.6, "x": 20, "y": 26, "vx": 7, "vy": 1, "later": True},
]
WARMUP = 200     # frames before the state is taken
RUN = 120        # frames after each restore
PIXEL = 1.0      # the issue's limit for a body's place
JOINT = 3.0      # the distance joint's length, world units (Sandbox.qml)
JOINT_TOL = 0.05 # how far the pair may be off it after a run: 1 px at 20 px/wu
BODIES = 200     # for the size and timing measurement


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def info(key, value):
    REPORT[key] = value
    print(f"INFO  {key}: {json.dumps(value)}")


def ev_json(ld, expr):
    out = ld.ev(expr)
    return None if out is None else json.loads(out)


def probe(ld, expect=None):
    """The sandbox's probe(); with expect, waits up to 2 s until that many
    crates are there - a crate the game creates later comes a turn or more
    after the restore."""
    end = time.time() + 2.0
    while True:
        p = ev_json(ld, "JSON.stringify(probe())")
        if expect is None or p is None or len(p["crates"]) >= expect or time.time() > end:
            return p
        time.sleep(0.02)


def step(ld, frames):
    return (ld.request({"action": "time", "step": frames}) or {}).get("stepped")


def reload(ld, generation):
    if ld.request({"action": "reload"}) is None:
        return None
    return ld.wait_for_generation(generation)


def deviation(a, b):
    """Largest difference between two probes' crates, in pixels, degrees and
    world units per second; and the names missing from b."""
    d = {"px": 0.0, "r": 0.0, "v": 0.0, "w": 0.0}
    missing = [n for n in a if n not in b]
    for name, s in a.items():
        t = b.get(name)
        if t is None:
            continue
        d["px"] = max(d["px"], abs(s["px"] - t["px"]), abs(s["py"] - t["py"]))
        d["r"] = max(d["r"], abs(s["r"] - t["r"]))
        d["v"] = max(d["v"], abs(s["vx"] - t["vx"]), abs(s["vy"] - t["vy"]))
        d["w"] = max(d["w"], abs(s["w"] - t["w"]))
    return d, missing


def apply_in_place(ld, state):
    return ld.ev("(function () { applyViewState(%s); return 1 })()" % json.dumps(state))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--sandbox", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "physics"))
    ap.add_argument("--report", help="write the measured numbers to this JSON file")
    ap.add_argument("--timeout", type=float, default=60.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-physreload-")
    loaders = []
    code = 1
    try:
        sbx_dir = os.path.join(work, "physics")
        shutil.copytree(args.sandbox, sbx_dir, ignore=shutil.ignore_patterns(".clay"))
        code = run(args, os.path.join(sbx_dir, "Sandbox.qml"), work, loaders)
    finally:
        for ld in loaders:
            ld.stop()
        if any(not ok for _, ok in CHECKS):
            for ld in loaders:
                print(f"--- last lines of {os.path.basename(ld.log_path)} ---")
                for line in ld.tail():
                    print(line)
        shutil.rmtree(work, ignore_errors=True)
    if args.report:
        with open(args.report, "w") as f:
            json.dump(REPORT, f, indent=2, sort_keys=True)
    failed = [n for n, ok in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return code if code else (1 if failed else 0)


def start(args, sandbox, work, loaders, tag):
    """A loader paused from the start, with the game's spawns made and the
    warm-up stepped. Returns (loader, generation, state, probe)."""
    ld = Loader(args, sandbox, work, ["--paused"], tag)
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check(f"{tag}: the sandbox loaded", gen is not None):
        return None
    for rec in SPAWNS:
        ld.ev("(function () { spawn(%s); return 1 })()" % json.dumps(rec))
    stepped = step(ld, WARMUP)
    check(f"{tag}: {WARMUP} frames stepped while paused", stepped == WARMUP, f"{stepped}")
    state = ev_json(ld, "JSON.stringify(viewState())")
    return ld, gen, state, probe(ld)


def restored_like(tag, before, after, names):
    """The issue's first box: every body within 1 pixel, with its velocity."""
    d, missing = deviation(before, after)
    check(f"{tag}: all {len(names)} crates are there", not missing, f"missing {missing}")
    check(f"{tag}: every crate within {PIXEL} px of its place",
          d["px"] <= PIXEL, f"largest {d['px']:.4f} px")
    check(f"{tag}: every crate with its rotation", d["r"] <= 0.01, f"largest {d['r']:.6f} deg")
    check(f"{tag}: every crate with its velocity",
          d["v"] <= 1e-4 and d["w"] <= 1e-3,
          f"largest {d['v']:.2e} wu/s, {d['w']:.2e} deg/s")
    return d


def made_once_in_own_world(tag, p, names):
    """What crosses from the old scene: a body Box2D made in another world,
    or made more than once."""
    odd = {n: (p["crates"][n]["world"] == p["world"], p["crates"][n]["bodies"])
           for n in names}
    bad = {n: v for n, v in odd.items() if v != (True, 1)}
    check(f"{tag}: every body was made once, in the new scene's world", not bad, f"{bad}")


def run(args, sandbox, work, loaders):
    # ---- the run that is never interrupted, as reference -------------------
    started = start(args, sandbox, work, loaders, "reference")
    if not started:
        return 1
    ref, _, _, q0 = started
    step(ref, RUN)
    never = probe(ref)["crates"]
    # one loader at a time: two on one sandbox read the same request file
    ref.stop()

    # ---- the situation ----------------------------------------------------
    started = start(args, sandbox, work, loaders, "first")
    if not started:
        return 1
    ld, gen, state, p0 = started
    names = sorted(p0["crates"])
    d0, _ = deviation(q0["crates"], p0["crates"])
    check(f"two fresh starts stepped {WARMUP} frames reach the same situation",
          d0["px"] == 0 and d0["v"] == 0, f"{d0}")
    check("the scene has 13 crates that keep their state (8 + the pair + 3 spawned)",
          len(names) == 13, f"{names}")
    check("crates are inside the sensor when the state is taken", p0["inside"] > 0,
          f"{p0['inside']} inside, {p0['begins']} begins so far")
    first_world = p0["world"]

    # ---- 1. a reload ------------------------------------------------------
    gen = reload(ld, gen)
    if not check("the reload became the root", gen is not None):
        return 1
    st = ld.state() or {}
    check("the loader says the state is restored",
          st.get("viewRestore") == "restored", f"{st.get('viewRestore')}")
    p1 = probe(ld, len(names))
    d1 = restored_like("after the reload", p0["crates"], p1["crates"], names)
    info("reload_deviation", d1)

    how = p1["pickedUp"]
    check("the declared crates took their state in applyViewState()",
          all(how.get(n) == "apply" for n in names if not n.startswith("s")), f"{how}")
    check("s0 and s1, created inside applyViewState(), took theirs as they completed",
          how.get("s0") == "creation" and how.get("s1") == "creation", f"{how}")
    check("s2, created after applyViewState() returned, took its own then",
          how.get("s2") == "late", f"{how.get('s2')}")
    check(f"before the reload the joint holds the pair {JOINT} wu apart",
          abs(p0["jointGap"] - JOINT) <= JOINT_TOL, f"{p0['jointGap']:.4f} wu")
    check("after the reload the joint holds the new scene's two crates", p1["jointBodies"],
          f"{p1['jointBodies']}")

    # Q1: feedback between item and body
    changes = p1["restoreChanges"]
    worst = {k: max(c[k] for c in changes.values()) for k in ("x", "y", "rotation", "xWu", "yWu")}
    info("changes_per_restore_write", worst)
    check("a restore changes each coordinate at most once (no echo)",
          all(v <= 1 for v in worst.values()), f"{worst}")
    exact = all(abs(p1["crates"][n]["x"] - state["bodies"][n]["x"]) == 0
                and abs(p1["crates"][n]["y"] - state["bodies"][n]["y"]) == 0 for n in names)
    check("the world units read back exactly as written", exact)
    time.sleep(0.5)
    p1b = probe(ld)
    still = all(p1b["crates"][n]["changes"] == p1["crates"][n]["changes"]
                and p1b["crates"][n]["px"] == p1["crates"][n]["px"]
                and p1b["crates"][n]["py"] == p1["crates"][n]["py"] for n in names)
    check("half a second later, paused, nothing has moved or changed", still)

    # Q4: what crosses between the old and the new scene
    made_once_in_own_world("after the reload", p1, names)
    check("the new scene has a world of its own", p1["world"] != first_world,
          f"{first_world} -> {p1['world']}")

    # ---- 2. contacts begin again -------------------------------------------
    info("sensor_before_reload", {"inside": p0["inside"], "begins": p0["begins"]})
    info("sensor_after_restore_before_step", {"inside": p1["inside"], "begins": p1["begins"]})
    step(ld, 1)
    p2 = probe(ld)
    info("sensor_after_first_step", {"inside": p2["inside"], "begins": p2["begins"]})
    check("the sensor counts no crate before the first step", p1["inside"] == 0, f"{p1['inside']}")
    check("after the first step its live count is back",
          abs(p2["inside"] - p0["inside"]) <= 1, f"{p0['inside']} -> {p2['inside']}")
    rebegun = p2["begins"] - p0["begins"]
    check("a count carried in the state grows by the crates inside (contacts begin again)",
          rebegun >= p0["inside"] - 1 and rebegun >= 1,
          f"begins {p0['begins']} -> {p2['begins']}, {p0['inside']} were inside")

    # ---- 3. the same state, restored again and again -----------------------
    def joint_held(tag, p):
        """Positions alone come back from the state; only a run shows the
        joint pulling: unjoined, the pair drifts apart within 120 frames."""
        check(f"{tag}, {RUN} frames on, the joint keeps the pair {JOINT} wu apart",
              abs(p["jointGap"] - JOINT) <= JOINT_TOL, f"{p['jointGap']:.4f} wu")

    step(ld, RUN - 1)
    pr = probe(ld)
    joint_held("after reload 1", pr)
    c = {"reload1": pr["crates"]}
    apply_in_place(ld, state)
    step(ld, RUN)
    pr = probe(ld)
    joint_held("after the restore in place", pr)
    c["in place"] = pr["crates"]
    for k in (2, 3):
        apply_in_place(ld, state)
        gen = reload(ld, gen)
        if not check(f"reload {k} became the root", gen is not None):
            return 1
        pk = probe(ld, len(names))
        restored_like(f"after reload {k}", p0["crates"], pk["crates"], names)
        made_once_in_own_world(f"after reload {k}", pk, names)
        check(f"after reload {k} the joint holds the new scene's two crates", pk["jointBodies"])
        step(ld, RUN)
        pr = probe(ld)
        joint_held(f"after reload {k}", pr)
        c[f"reload{k}"] = pr["crates"]
    c["never interrupted"] = never

    spread = {}
    keys = list(c)
    for i, a in enumerate(keys):
        for b in keys[i + 1:]:
            spread[f"{a} vs {b}"] = round(deviation(c[a], c[b])[0]["px"], 6)
    info(f"end_positions_after_{RUN}_frames_largest_px_difference", spread)
    check(f"three restores by reload, each stepped {RUN} frames, end in the same positions",
          spread["reload1 vs reload2"] <= 1e-6 and spread["reload2 vs reload3"] <= 1e-6,
          f"{spread['reload1 vs reload2']} and {spread['reload2 vs reload3']} px")

    # ---- 4. 200 bodies -------------------------------------------------------
    have = ld.ev("(function () { return crates().length })()")
    total = ld.ev("(function () { return spawnMany(%d) })()" % (BODIES - have))
    check(f"the scene holds {BODIES} crates", total == BODIES, f"{total}")
    step(ld, 30)
    m = ev_json(ld, "JSON.stringify(measure(20))")
    info("measure_200_in_scene", m)
    big = probe(ld)
    t0 = time.time()
    gen = reload(ld, gen)
    took = time.time() - t0
    if not check(f"the reload of {BODIES} crates became the root", gen is not None):
        return 1
    big2 = probe(ld, len(big["crates"]))
    d4 = restored_like(f"after the reload of {BODIES}", big["crates"], big2["crates"],
                       sorted(big["crates"]))
    rs = [e for e in ld.events() if e.get("type") == "view_state_restored"]
    saved = os.path.join(ld.inspect, "view-state.json")
    info("reload_200", {
        "applyMsByLoader": rs[-1]["data"].get("ms") if rs else None,
        "reloadRequestToRestoredS": round(took, 3),
        "viewStateFileBytes": os.path.getsize(saved) if os.path.exists(saved) else None,
        "deviation": d4})
    ld.stop()

    # ---- a qml-box2d Body without a world, beside the PhysicsItem ones -----
    bare = Loader(args, os.path.join(os.path.dirname(sandbox), "BareBody.qml"), work,
                  ["--paused"], "bare")
    loaders.append(bare)
    g = bare.wait_for_generation(0)
    seen = []
    for k in range(5):
        if g is None:
            break
        seen.append({"generation": g, "madeInOwnWorld": bare.ev("madeInOwnWorld"),
                     "fallPxIn30Steps": bare.ev("fall()")})
        if k < 4:
            g = reload(bare, g)
    info("bare_body_per_generation", seen)
    check("the loader survives four reloads of a bare Body", len(seen) == 5, f"{len(seen)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
