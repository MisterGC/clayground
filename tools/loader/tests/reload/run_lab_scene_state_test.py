# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""A lab scene keeps the state it declares in SceneState parts (#656).

A lab's root has viewState() and applyViewState(), and such a root decides
alone what a reload keeps: the loader hands the scene's parts nothing
itself. Lab.viewState() carries them, so they come back through the lab.

  run_lab_scene_state_test.py --loader <clayliveloader> [--sandbox <dir>]

The sandbox tools/loader/tests/reload/labstate/ is a lab root built on
Lab.viewState() with a "player" part (listed properties) and a "camera" part
(save and load), a lab parameter and a toggle of the root's own:

  1. a reload asked for through the inspector brings back both parts, the
     parameter and the toggle; the parts ride in the view state under
     sceneState; the loader warns about no part;
  2. a reload caused by saving the sandbox file does the same;
  3. a reload with `fresh` starts the parts at their declared values;
  4. OwnRoot.qml, a root whose own viewState() leaves its "player" part out,
     keeps its own state, the part starts fresh, and the loader names the
     part in its log once over two reloads.

The sandbox is copied into a temporary directory.
"""
import argparse
import json
import os
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_view_reload_test import Loader  # noqa: E402

CHECKS = []

PLAYED = {"health": 42, "label": "changed", "camera": [12.5, -3, 2.25],
          "gain": 7, "showGrid": True}
DEFAULTS = {"health": 100, "label": "fresh", "camera": [0, 0, 1]}
LOST = "does not carry the SceneState part"


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def probe(ld):
    out = ld.ev("JSON.stringify(probe())")
    return None if out is None else json.loads(out)


def play(ld):
    return ld.ev("(function () { player.health = 42; player.label = 'changed';"
                 " camera.x = 12.5; camera.y = -3; camera.zoom = 2.25;"
                 " Lab.set('gain', 7); root.showGrid = true; return 1 })()")


def restored(tag, p):
    if not check(f"{tag}: the scene answers", p is not None):
        return
    check(f"{tag}: the player part is back",
          p["health"] == PLAYED["health"] and p["label"] == PLAYED["label"],
          f"{p['health']} / {p['label']}")
    check(f"{tag}: the camera part is back", p["camera"] == PLAYED["camera"],
          f"{p['camera']}")
    check(f"{tag}: the lab parameter and the root's toggle are back",
          p["gain"] == PLAYED["gain"] and p["showGrid"] is True,
          f"gain {p['gain']}, showGrid {p['showGrid']}")


def log_text(ld):
    with open(ld.log_path, errors="replace") as f:
        return f.read()


def reload(ld, gen, tag, req=None):
    if ld.request(req or {"action": "reload"}) is None:
        check(f"{tag}: requested", False)
        return None
    new = ld.wait_for_generation(gen)
    check(f"{tag}: the new scene is up", new is not None)
    return new


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--sandbox", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "labstate"))
    ap.add_argument("--timeout", type=float, default=60.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-labstate-")
    loaders = []
    try:
        sbx_dir = os.path.join(work, "labstate")
        shutil.copytree(args.sandbox, sbx_dir, ignore=shutil.ignore_patterns(".clay"))
        run(args, sbx_dir, work, loaders)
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


def run(args, sbx_dir, work, loaders):
    sandbox = os.path.join(sbx_dir, "Sandbox.qml")
    ld = Loader(args, sandbox, work, [], "lab")
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check("the lab sandbox loaded", gen is not None):
        return
    check("the game played: parts, parameter and toggle changed", play(ld) == 1)
    held = ld.ev("JSON.stringify(root.viewState().sceneState)")
    held = None if held is None else json.loads(held)
    check("Lab.viewState() carries both parts under sceneState",
          isinstance(held, dict) and sorted(held) == ["camera", "player"], f"{held}")

    # 1. a reload asked for through the inspector
    gen1 = reload(ld, gen, "reload 1")
    if gen1 is None:
        return
    restored("reload 1", probe(ld))

    # 2. a reload caused by an edit of the sandbox file
    with open(sandbox, "a") as f:
        f.write("// edited by run_lab_scene_state_test.py\n")
    gen2 = ld.wait_for_generation(gen1)
    if not check("reload 2 (file saved): the new scene is up", gen2 is not None):
        return
    restored("reload 2 (file saved)", probe(ld))
    check("the loader warns about no part of the lab", LOST not in log_text(ld))

    # 3. fresh: the parts start at their declared values
    gen3 = reload(ld, gen2, "fresh reload", {"action": "reload", "fresh": True})
    if gen3 is None:
        return
    p = probe(ld)
    check("fresh reload: the parts have their declared values",
          p is not None and all(p[k] == v for k, v in DEFAULTS.items()), json.dumps(p))

    # 4. a root whose own view state leaves its part out. One loader on the
    # directory at a time: both would read .clay/inspect/request.json.
    ld.stop()
    ld = Loader(args, os.path.join(sbx_dir, "OwnRoot.qml"), work, [], "ownroot")
    loaders.append(ld)
    gen4 = ld.wait_for_generation(0)
    if not check("own root: the sandbox loaded", gen4 is not None):
        return
    ld.ev("(function () { player.health = 42; root.mode = 'swim'; return 1 })()")
    gen5 = reload(ld, gen4, "own root, reload 1")
    if gen5 is None:
        return
    p = probe(ld)
    check("own root: the root's own state is back, its part starts fresh",
          p is not None and p["mode"] == "swim" and p["health"] == 100, json.dumps(p))
    ld.ev("(function () { player.health = 42; return 1 })()")
    if reload(ld, gen5, "own root, reload 2") is None:
        return
    lines = [ln for ln in log_text(ld).splitlines() if LOST in ln]
    check("own root: the loader names the lost part once over two reloads",
          len(lines) == 1 and '"player"' in lines[0], f"{len(lines)} lines: {lines[:2]}")


if __name__ == "__main__":
    sys.exit(main())
