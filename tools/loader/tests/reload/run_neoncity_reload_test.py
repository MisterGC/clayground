# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""The neoncity example keeps its camera and its toggles across a reload (#662).

examples/neoncity/Sandbox.qml has no viewState() and no applyViewState(): it
declares two SceneState parts, "camera" (the fly camera's position and
eulerRotation as plain numbers) and "toggles" (overview, lanes, cars,
connections, labels).

  run_neoncity_reload_test.py --loader <clayliveloader> [--example <dir>]

After the camera was flown somewhere and every toggle switched:

  1. a reload asked for through the inspector finds the camera within 1 cm
     of its place and 1 degree of its direction, and every toggle as it was;
  2. a reload caused by saving the sandbox file does the same;
  3. a loader killed after it saved the state, and started again with
     --restore-view, comes back to it;
  4. a reload with `fresh` starts with the camera and toggles of the code.

The example is copied into a temporary directory.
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

CM = 0.01        # the issue's limit for a place (a world unit is a metre)
DEGREE = 1.0     # ... for a direction
TOGGLES = ["overview", "showLanes", "showCars", "showConnections", "showLabels"]

PROBE = """JSON.stringify((function () {
    const p = cityView.cameraPosition, r = cityView.cameraRotation;
    return { p: [p.x, p.y, p.z], e: [r.x, r.y, r.z],
             overview: cityView.overview, showLanes: cityView.showLanes,
             showCars: cityView.showCars, showConnections: cityView.showConnections,
             showLabels: cityView.showLabels,
             hasViewState: typeof root.viewState === "function"
                           || typeof root.applyViewState === "function" };
})())"""

MOVE = """(function () {
    cityView.cameraPosition = Qt.vector3d(312.5, 41.25, -87.75);
    cityView.cameraRotation = Qt.vector3d(-23.5, 141.25, 0);
    cityView.overview = !cityView.overview;
    cityView.showLanes = !cityView.showLanes;
    cityView.showCars = !cityView.showCars;
    cityView.showConnections = !cityView.showConnections;
    cityView.showLabels = !cityView.showLabels;
    return 1;
})()"""


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def probe(ld):
    out = ld.ev(PROBE)
    return None if out is None else json.loads(out)


def euler_turn_deg(a, b):
    """The angle between two Qt Quick 3D euler rotations in degrees, each made
    a quaternion as QQuaternion::fromEulerAngles does: y * x * z."""
    def quat(e):
        def axis(i, deg):
            h = math.radians(deg) / 2
            q = [math.cos(h), 0.0, 0.0, 0.0]
            q[i] = math.sin(h)
            return q

        def mul(x, y):
            aw, ax, ay, az = x
            bw, bx, by, bz = y
            return [aw * bw - ax * bx - ay * by - az * bz,
                    aw * bx + ax * bw + ay * bz - az * by,
                    aw * by - ax * bz + ay * bw + az * bx,
                    aw * bz + ax * by - ay * bx + az * bw]
        return mul(mul(axis(2, e[1]), axis(1, e[0])), axis(3, e[2]))
    qa, qb = quat(a), quat(b)
    dot = abs(sum(x * y for x, y in zip(qa, qb)))
    return math.degrees(2 * math.acos(min(1.0, dot)))


def same_view(tag, want, got, what="where it was"):
    if not check(f"{tag}: the scene answers", got is not None):
        return
    dp = max(abs(x - y) for x, y in zip(want["p"], got["p"]))
    dr = euler_turn_deg(want["e"], got["e"])
    check(f"{tag}: the camera is {what}, within 1 cm and 1 degree",
          dp <= CM and dr <= DEGREE, f"{dp * 100:.4f} cm, {dr:.4f} deg")
    wrong = [t for t in TOGGLES if got[t] != want[t]]
    check(f"{tag}: every toggle is {what}", not wrong,
          f"differs: {wrong}" if wrong else ", ".join(f"{t} {got[t]}" for t in TOGGLES))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--example", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..",
        "examples", "neoncity"))
    ap.add_argument("--timeout", type=float, default=60.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-neoncity-")
    loaders = []
    try:
        sbx_dir = os.path.join(work, "neoncity")
        shutil.copytree(args.example, sbx_dir,
                        ignore=shutil.ignore_patterns(".clay", "deckgl-twin"))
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
    if not check("the example loaded", gen is not None):
        return
    start = probe(ld)
    if not check("the root has neither viewState() nor applyViewState()",
                 start is not None and not start["hasViewState"]):
        return
    parts = ld.ev("JSON.stringify(Object.keys(Clayground.captureState()).sort())")
    check("the example's parts are the camera and the toggles",
          parts is not None and json.loads(parts) == ["camera", "toggles"], f"{parts}")
    check("the camera was flown somewhere and every toggle switched", ld.ev(MOVE) == 1)
    before = probe(ld)
    check("the camera and the toggles differ from the code's",
          before is not None and before["p"] != start["p"]
          and all(before[t] != start[t] for t in TOGGLES))

    # 1. a reload asked for through the inspector
    if ld.request({"action": "reload"}) is None:
        check("reload: requested", False)
        return
    gen1 = ld.wait_for_generation(gen)
    if not check("reload: the new scene is up", gen1 is not None):
        return
    same_view("reload", before, probe(ld))

    # 2. a reload caused by an edit of the sandbox file
    with open(sandbox, "a") as f:
        f.write("// edited by run_neoncity_reload_test.py\n")
    gen2 = ld.wait_for_generation(gen1)
    if not check("file saved: the new scene is up", gen2 is not None):
        return
    same_view("file saved", before, probe(ld))

    # 3. a restart: the state saved to view-state.json comes back
    saved = os.path.join(os.path.dirname(sandbox), ".clay", "inspect", "view-state.json")
    end = time.time() + 6.0
    held = None
    while time.time() < end:
        try:
            with open(saved) as f:
                held = json.load(f).get("viewState")
            if held and "camera" in held and "toggles" in held:
                break
        except (OSError, ValueError):
            pass
        time.sleep(0.1)
    check("the camera and the toggles are saved to view-state.json",
          bool(held) and "camera" in held and "toggles" in held, f"{held and sorted(held)}")
    ld.stop(kill=True)
    ld = Loader(args, sandbox, work, ["--restore-view"], "restart")
    loaders.append(ld)
    gen3 = ld.wait_for_generation(0)
    if not check("restart with --restore-view: the scene is up", gen3 is not None):
        return
    same_view("restart", before, probe(ld))

    # 4. fresh: the camera and toggles of the code
    resp = ld.request({"action": "reload", "fresh": True})
    check("fresh reload: requested, echoes fresh", bool(resp) and resp.get("fresh") is True)
    gen4 = ld.wait_for_generation(gen3)
    if not check("fresh reload: the new scene is up", gen4 is not None):
        return
    same_view("fresh reload", start, probe(ld), "where the code puts it")
    ld.stop()


if __name__ == "__main__":
    sys.exit(main())
