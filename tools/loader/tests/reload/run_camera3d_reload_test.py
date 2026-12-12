# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""A 3D scene's cameras look where they looked after a reload (#662).

The sandbox tools/loader/tests/reload/camera3d/ has no viewState() and no
applyViewState() on its root. It holds five cameras:

  world  the free camera of a ClayWorld3d          kept by the world
  still  a ClayWorld3d with keepCameraState: false  starts where its code puts it
  orbit  an OrbitCamera3D with a stateName          kept: pivot, yaw, pitch, distance
  plain  an OrbitCamera3D without one               starts where its code puts it
  persp  a plain PerspectiveCamera                  kept by a SceneState part of
                                                     its own, the manual's example

  run_camera3d_reload_test.py --loader <clayliveloader> [--sandbox <dir>]

After the game moved every camera - the orbit rig caught in its glide:

  1. a reload asked for through the inspector brings the kept cameras back
     within 1 cm of their place and 1 degree of their direction, the orbit
     rig with the pivot, yaw, pitch and distance it was going to, at once;
     the others start where their code puts them;
  2. a reload caused by saving the sandbox file does the same;
  3. a loader killed after it saved the state, and started again with
     --restore-view, comes back to it;
  4. a reload with `fresh` starts every camera where its code puts it.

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

CM = 0.01        # the issue's limit for a place, in world units (metres)
DEGREE = 1.0     # ... for a direction
KEPT = ["world", "persp"]
FRESH = ["still", "plain"]
GOAL = {"yaw": 70, "pitch": 55, "distance": 42, "pivot": [3, 1, -2]}


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def probe(ld):
    out = ld.ev("JSON.stringify(probe())")
    return None if out is None else json.loads(out)


def turn_deg(a, b):
    """The angle between two rotations given as quaternions, w first."""
    dot = abs(sum(x * y for x, y in zip(a, b)))
    return math.degrees(2 * math.acos(min(1.0, dot)))


def off(a, b):
    return max(abs(x - y) for x, y in zip(a, b))


def same_node(a, b):
    return off(a["p"], b["p"]) <= CM and turn_deg(a["q"], b["q"]) <= DEGREE


def node_detail(a, b):
    return f"{off(a['p'], b['p']) * 100:.4f} cm, {turn_deg(a['q'], b['q']):.4f} deg"


def came_back(tag, start, before, after):
    if not check(f"{tag}: the scene answers", after is not None):
        return
    check(f"{tag}: the world's camera is still free", after["worldFree"] is True)
    for n in KEPT:
        check(f"{tag}: '{n}' looks where it looked, within 1 cm and 1 degree",
              same_node(before[n], after[n]), node_detail(before[n], after[n]))
    for n in FRESH:
        cam_a = after[n] if "cam" not in after[n] else after[n]["cam"]
        cam_s = start[n] if "cam" not in start[n] else start[n]["cam"]
        check(f"{tag}: '{n}' starts where its code puts it",
              same_node(cam_s, cam_a), node_detail(cam_s, cam_a))
    o = after["orbit"]
    check(f"{tag}: the orbit rig has the pivot, yaw, pitch and distance it was going to",
          abs(o["yaw"] - GOAL["yaw"]) < 1e-3 and abs(o["pitch"] - GOAL["pitch"]) < 1e-3
          and abs(o["distance"] - GOAL["distance"]) < 1e-3 and off(o["pivot"], GOAL["pivot"]) < 1e-4,
          f"yaw {o['yaw']}, pitch {o['pitch']}, distance {o['distance']}, pivot {o['pivot']}")
    g = before["orbit"]["goalCam"]
    dp, de = off(g["p"], o["cam"]["p"]), off(g["e"], o["cam"]["e"])
    check(f"{tag}: the orbit camera is there at once, within 1 cm and 1 degree, no glide",
          dp <= CM and de <= DEGREE, f"{dp * 100:.4f} cm, {de:.4f} deg")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--sandbox", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "camera3d"))
    ap.add_argument("--timeout", type=float, default=60.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-camera3d-")
    loaders = []
    try:
        sbx_dir = os.path.join(work, "camera3d")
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
    start = probe(ld)
    if not check("the root has neither viewState() nor applyViewState()",
                 start is not None and not start["hasViewState"]):
        return
    parts = ld.ev("JSON.stringify(Object.keys(Clayground.captureState()).sort())")
    check("the scene's parts: the two worlds, the named orbit rig and the camera",
          parts is not None and json.loads(parts) == ["camera", "orbit", "still", "world"],
          f"{parts}")

    # the game moves every camera; the reload catches the orbit rig mid-glide
    check("the game moved the cameras", ld.ev("move()") == 1)
    before = probe(ld)
    gliding = before is not None and abs(before["orbit"]["yaw"] - GOAL["yaw"]) > 1e-3
    print(f"      orbit yaw when the state is taken: {before and before['orbit']['yaw']}"
          f" ({'mid-glide' if gliding else 'already there'})")
    w = ld.ev("JSON.stringify(Clayground.captureState().world.camera)")
    check("the world's part holds its camera as plain numbers",
          w is not None and len(json.loads(w)["position"]) == 3, f"{w}")
    if ld.request({"action": "reload"}) is None:
        check("reload: requested", False)
        return
    # where the orbit camera sits at the end of its glide, computed from the
    # goal as the rig does it
    before["orbit"]["goalCam"] = rig_node(GOAL)
    gen1 = ld.wait_for_generation(gen)
    if not check("reload: the new scene is up", gen1 is not None):
        return
    came_back("reload", start, before, probe(ld))

    # 2. a reload caused by an edit of the sandbox file
    with open(sandbox, "a") as f:
        f.write("// edited by run_camera3d_reload_test.py\n")
    gen2 = ld.wait_for_generation(gen1)
    if not check("file saved: the new scene is up", gen2 is not None):
        return
    came_back("file saved", start, before, probe(ld))

    # 3. a restart: the state saved to view-state.json comes back
    saved = os.path.join(os.path.dirname(sandbox), ".clay", "inspect", "view-state.json")
    end = time.time() + 6.0
    held = None
    while time.time() < end:
        try:
            with open(saved) as f:
                held = json.load(f).get("viewState")
            if held and "camera" in held and held.get("world", {}).get("camera"):
                break
        except (OSError, ValueError):
            pass
        time.sleep(0.1)
    check("the cameras are saved to view-state.json",
          bool(held) and "camera" in held and "orbit" in held
          and bool(held.get("world", {}).get("camera")), f"{held and sorted(held)}")
    ld.stop(kill=True)
    ld = Loader(args, sandbox, work, ["--restore-view"], "restart")
    loaders.append(ld)
    gen3 = ld.wait_for_generation(0)
    if not check("restart with --restore-view: the scene is up", gen3 is not None):
        return
    came_back("restart", start, before, probe(ld))

    # 4. fresh: every camera where its code puts it
    resp = ld.request({"action": "reload", "fresh": True})
    check("fresh reload: requested, echoes fresh", bool(resp) and resp.get("fresh") is True)
    gen4 = ld.wait_for_generation(gen3)
    if not check("fresh reload: the new scene is up", gen4 is not None):
        return
    p = probe(ld)
    if not check("fresh reload: the scene answers", p is not None):
        return
    for n in ["world", "still", "persp"]:
        check(f"fresh reload: '{n}' starts where its code puts it",
              same_node(start[n], p[n]), node_detail(start[n], p[n]))
    for n in ["orbit", "plain"]:
        check(f"fresh reload: the rig '{n}' starts where its code puts it",
              same_node(start[n]["cam"], p[n]["cam"]),
              node_detail(start[n]["cam"], p[n]["cam"]))
    ld.stop()


def rig_node(g):
    """The camera node of an OrbitCamera3D at pose g, as OrbitCamera3D.qml
    computes it: position on the sphere around the pivot, eulerRotation
    (-pitch, yaw, 0)."""
    a, b = math.radians(g["yaw"]), math.radians(g["pitch"])
    pv = g["pivot"]
    p = [pv[0] + g["distance"] * math.cos(b) * math.sin(a),
         pv[1] + g["distance"] * math.sin(b),
         pv[2] + g["distance"] * math.cos(b) * math.cos(a)]
    return {"p": p, "e": [-g["pitch"], g["yaw"], 0]}


if __name__ == "__main__":
    sys.exit(main())
