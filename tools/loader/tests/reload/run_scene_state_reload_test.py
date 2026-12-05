# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""A scene keeps the state it declares in SceneState parts across a reload (#647).

The sandbox tools/loader/tests/reload/scenestate/ has no viewState() and no
applyViewState() on its root. It declares a part "player" (four listed
properties of the player, a fifth bound one left out), a part "spawned"
with save and load that creates the enemies of the game again, and one part
per enemy, named after it.

  run_scene_state_reload_test.py --loader <clayliveloader> [--sandbox <dir>]

After the game changed the player and spawned three enemies (one of them
marked `later`, which its load creates a turn after the restore):

  1. a reload asked for through the inspector brings back the listed
     properties; the bound one follows the restored health; the enemies are
     created again inside the "spawned" part's load - and the `later` one
     after it - and each has its own state; state.json says "restored" for
     the new generation;
  2. a reload caused by saving the sandbox file does the same;
  3. a loader killed after it saved the state, and started again with
     --restore-view, comes back to it;
  4. a reload with `fresh` starts with the sandbox's declared values and no
     enemies;
  5. HalfRoot.qml, a root with viewState() but no applyViewState(), keeps
     the state of its "player" part - its viewState() object, which has a
     "player" key too, is neither captured nor handed to the part - and the
     loader warns that the root's view state is not carried.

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

PLAYER = {"health": 42, "label": "changed", "inventory": ["key", {"gem": 3}], "speed": 7.5}
ENEMIES = [
    {"name": "e1", "kind": "orc", "later": False, "hp": 3, "px": 120},
    {"name": "e2", "kind": "bat", "later": False, "hp": 7, "px": 0},
    {"name": "e3", "kind": "ghost", "later": True, "hp": 1, "px": -5},
]
DEFAULTS = {"health": 100, "label": "fresh", "inventory": [], "speed": 2}


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def probe(ld, enemies=None):
    """The sandbox's probe(); with enemies, waits up to 2 s until that many
    are there - the `later` one comes a turn after the restore."""
    end = time.time() + 2.0
    while True:
        out = ld.ev("JSON.stringify(probe())")
        p = None if out is None else json.loads(out)
        if enemies is None or p is None or len(p["enemies"]) >= enemies or time.time() > end:
            return p
        time.sleep(0.02)


def play(ld):
    """What the game does during play: the player changes, enemies spawn."""
    js = ["player.%s = %s" % (k, json.dumps(v)) for k, v in PLAYER.items()]
    for e in ENEMIES:
        js.append("var e = spawn(%s, %s, %s); e.hp = %d; e.px = %s"
                  % (json.dumps(e["name"]), json.dumps(e["kind"]),
                     json.dumps(e["later"]), e["hp"], json.dumps(e["px"])))
    return ld.ev("(function () { %s; return 1 })()" % "; ".join(js))


def restored(tag, p):
    """The declared state is back, and the bound property follows it."""
    if not check(f"{tag}: the scene answers", p is not None):
        return
    pl = p["player"]
    check(f"{tag}: the listed player properties are back",
          all(pl[k] == v for k, v in PLAYER.items()),
          json.dumps({k: pl[k] for k in PLAYER}))
    check(f"{tag}: the bound property is not carried but follows the restored health",
          pl["shown"] == 2 * PLAYER["health"], f"shown {pl['shown']}")
    names = sorted(p["enemies"])
    check(f"{tag}: the spawned part created all three enemies again",
          names == [e["name"] for e in ENEMIES], f"{names}")
    for e in ENEMIES:
        got = p["enemies"].get(e["name"])
        if got is None:
            continue
        check(f"{tag}: {e['name']} has its own state back",
              got["hp"] == e["hp"] and got["px"] == e["px"] and got["kind"] == e["kind"],
              json.dumps(got))
        where = "after it" if e["later"] else "inside it"
        check(f"{tag}: {e['name']} was created {where}, the spawned part's load",
              got["createdInLoad"] == (not e["later"]))


def view_restored(tag, ld, gen):
    s = ld.state() or {}
    check(f"{tag}: state.json says restored for generation {gen}",
          s.get("viewRestore") == "restored" and s.get("viewRestoredGeneration") == gen,
          f"{s.get('viewRestore')} / {s.get('viewRestoredGeneration')}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--sandbox", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "scenestate"))
    ap.add_argument("--timeout", type=float, default=60.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-scenestate-")
    loaders = []
    try:
        sbx_dir = os.path.join(work, "scenestate")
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


def run(args, sandbox, work, loaders):
    ld = Loader(args, sandbox, work, [], "first")
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check("the sandbox loaded", gen is not None):
        return

    p = probe(ld)
    check("the root has neither viewState() nor applyViewState()",
          p is not None and not p["hasViewState"])
    check("it starts with its declared values",
          p is not None and all(p["player"][k] == v for k, v in DEFAULTS.items())
          and not p["enemies"])
    check("the game played: player changed, three enemies spawned", play(ld) == 1)
    parts = ld.ev("JSON.stringify(Object.keys(Clayground.captureState()).sort())")
    check("Clayground.captureState() holds one part per declaration",
          parts is not None and json.loads(parts) == sorted(["player", "spawned", "e1", "e2", "e3"]),
          f"{parts}")

    # 1. a reload asked for through the inspector
    if ld.request({"action": "reload"}) is None:
        check("reload 1: requested", False)
        return
    gen1 = ld.wait_for_generation(gen)
    if not check("reload 1: the new scene is up", gen1 is not None):
        return
    restored("reload 1", probe(ld, len(ENEMIES)))
    view_restored("reload 1", ld, gen1)
    evs = [e for e in ld.events() if e.get("type") == "view_state_restored"]
    check("reload 1: events.jsonl holds view_state_restored, ok",
          bool(evs) and (evs[-1].get("data") or evs[-1]).get("ok") is True, f"{evs[-1:] }")

    # 2. a reload caused by an edit of the sandbox file
    with open(sandbox, "a") as f:
        f.write("// edited by run_scene_state_reload_test.py\n")
    gen2 = ld.wait_for_generation(gen1)
    if not check("reload 2 (file saved): the new scene is up", gen2 is not None):
        return
    restored("reload 2 (file saved)", probe(ld, len(ENEMIES)))
    view_restored("reload 2 (file saved)", ld, gen2)

    # 3. a restart: the state saved to view-state.json comes back
    saved = os.path.join(os.path.dirname(sandbox), ".clay", "inspect", "view-state.json")
    end = time.time() + 6.0
    held = None
    while time.time() < end:
        try:
            with open(saved) as f:
                held = json.load(f).get("viewState")
            if held and held.get("player", {}).get("health") == PLAYER["health"]:
                break
        except (OSError, ValueError):
            pass
        time.sleep(0.1)
    check("the declared state is saved to view-state.json",
          bool(held) and held.get("player", {}).get("health") == PLAYER["health"])
    ld.stop(kill=True)
    ld = Loader(args, sandbox, work, ["--restore-view"], "restart")
    loaders.append(ld)
    gen3 = ld.wait_for_generation(0)
    if not check("restart with --restore-view: the scene is up", gen3 is not None):
        return
    restored("restart", probe(ld, len(ENEMIES)))

    # 4. fresh: none of it
    resp = ld.request({"action": "reload", "fresh": True})
    check("fresh reload: requested, echoes fresh", bool(resp) and resp.get("fresh") is True)
    gen4 = ld.wait_for_generation(gen3)
    if not check("fresh reload: the new scene is up", gen4 is not None):
        return
    time.sleep(0.2)   # a `later` enemy would come a turn after a restore
    p = probe(ld)
    check("fresh reload: the player has its declared values",
          p is not None and all(p["player"][k] == v for k, v in DEFAULTS.items()),
          json.dumps(p and p["player"]))
    check("fresh reload: no enemy came back", p is not None and not p["enemies"],
          json.dumps(p and p["enemies"]))
    s = ld.state() or {}
    check("fresh reload: nothing was restored for that generation",
          s.get("viewRestoredGeneration") != gen4, f"{s.get('viewRestore')} / {s.get('viewRestoredGeneration')}")

    # 5. half of the pair: one rule for capture and restore. The sandbox
    # directory is shared, so the last loader stops first: two loaders would
    # both read .clay/inspect/request.json.
    ld.stop()
    half = os.path.join(os.path.dirname(sandbox), "HalfRoot.qml")
    ld = Loader(args, half, work, [], "halfroot")
    loaders.append(ld)
    gen5 = ld.wait_for_generation(0)
    if not check("half root: the sandbox loaded", gen5 is not None):
        return
    ld.ev("(function () { player.health = 42; return 1 })()")
    if ld.request({"action": "reload"}) is None:
        check("half root: reload requested", False)
        return
    gen6 = ld.wait_for_generation(gen5)
    if not check("half root: the new scene is up", gen6 is not None):
        return
    out = ld.ev("JSON.stringify(probe())")
    health = None if out is None else json.loads(out)["health"]
    check("half root: the part keeps its own state, not the root's viewState() object",
          health == 42, f"health {health}")
    with open(ld.log_path, errors="replace") as f:
        warned = "has only one of viewState() and applyViewState()" in f.read()
    check("half root: the loader warns that the root's view state is not carried", warned)


if __name__ == "__main__":
    sys.exit(main())
