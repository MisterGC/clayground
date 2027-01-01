# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""The dojo saves the 3D scene of a sandbox as a CAD file (#857).

  run_cad_save_test.py --loader <clayliveloader> [--real]

A loader shows a sandbox that does not import Clayground.Cad3d, and the
inspector's saveCad writes it:

  1. all of it, and what is left out is listed by name;
  2. one thing of it by its name, on a layer and in a unit that were chosen;
  3. a file that is there is kept, and replaced with "replace": true;
  4. an option there is none of, a name that is there twice or not at all,
     and no file are refused, each with a reason;
  5. a .dwg through the program CLAY_DWG_WRITER names - a stand-in script
     here - and a converter that fails leaves the old one;
  6. a .dwg without that setting says which one is missing;
  7. the sandbox itself gets no .dwg, whatever the setting says.

A CadFile in the sandbox reads each file back. With --real, LibreDWG's
dxf2dwg makes the .dwg and dwg2dxf a DXF of it again. Exit code 77 - skipped -
where either program is not on the PATH.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from run_view_reload_test import Loader  # noqa: E402

SKIP = 77
CHECKS = []

SANDBOX = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Canvas3D

Item {
    id: root
    width: 320; height: 240
    // {part: how many} of a DXF, its unit and its layers
    function look(path) {
        cad.source = "file://" + (path[0] === "/" ? "" : "/") + path
        const names = {}
        for (const p of cad.parts())
            names[p.name] = (names[p.name] || 0) + 1
        const out = { error: cad.errorString, unit: cad.unit, parts: names,
                      layers: cad.layers.map(l => l.name).sort(), size: [cad.size.x, cad.size.y, cad.size.z] }
        cad.source = ""
        return JSON.stringify(out)
    }
    // What a sandbox can do by itself
    function own(path) {
        const w = Qt.createQmlObject("import QtQml; import Clayground.Cad3d; QtObject {"
            + " function save(v, p) { return CadWriter.save(v, p) } }", root)
        return JSON.stringify(w.save(view, path))
    }
    CadFile { id: cad }
    View3D {
        id: view
        anchors.fill: parent
        PerspectiveCamera { z: 20 }
        Node {
            objectName: "House"
            Box3D { objectName: "Roof"; y: 2; width: 4; height: 1; depth: 3 }
        }
        Repeater3D {
            model: 3
            Box3D { objectName: "Post"; x: index; width: 0.1; height: 1 }
        }
        Model { objectName: "Lost"; source: "nowhere.mesh"; materials: PrincipledMaterial {} }
    }
}
"""


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def read(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError:
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--real", action="store_true", help="make the DWG with LibreDWG")
    ap.add_argument("--timeout", type=float, default=30.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)
    if args.real and not (shutil.which("dxf2dwg") and shutil.which("dwg2dxf")):
        print("SKIP: dxf2dwg and dwg2dxf of LibreDWG are not both on the PATH")
        return SKIP

    work = tempfile.mkdtemp(prefix="clay-cadsave-")
    loaders = []
    try:
        sbx = os.path.join(work, "sbx")
        os.makedirs(sbx)
        sandbox = os.path.join(sbx, "Sandbox.qml")
        with open(sandbox, "w") as f:
            f.write(SANDBOX)
        code = (run_real if args.real else run)(args, sandbox, work, loaders)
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
    return code if code else (1 if failed else 0)


def start(args, sandbox, work, loaders, tag, env):
    ld = Loader(args, sandbox, work, [], tag, env)
    loaders.append(ld)
    return ld if check(f"{tag}: the sandbox loaded", ld.wait_for_generation(0) is not None) else None


def save(ld, path, **more):
    return ld.request(dict(more, action="saveCad", file=path)) or {}


def look(ld, path):
    out = ld.ev(f"look({json.dumps(path.replace(os.sep, '/'))})")
    return json.loads(out) if out else {}


def refused(name, answer, *words):
    error = str(answer.get("error"))
    check(name, answer.get("ok") is False and all(w in error for w in words), error)


def run(args, sandbox, work, loaders):
    stand_in = " ".join(f'"{p}"' for p in (sys.executable, os.path.join(HERE, "stand_in_dwg2dxf.py")))
    log = os.path.join(work, "stand-in.log")
    ld = start(args, sandbox, work, loaders, "converter",
               {"CLAY_DWG_WRITER": stand_in + " -o {out} {in}", "STAND_IN_LOG": log})
    if not ld:
        return 1
    out = lambda name: os.path.join(work, name)  # noqa: E731

    # 1. all of it
    answer = save(ld, out("all.dxf"))
    seen = look(ld, out("all.dxf"))
    check("1. the scene is saved with its parts",
          answer.get("ok") is True and answer.get("parts") == 5
          and seen.get("parts") == {"House": 1, "Roof": 1, "Post": 3}, f"{answer} {seen}")
    check("1. ... in metres", seen.get("unit") == "metres", str(seen.get("unit")))
    left = answer.get("notWritten") or []
    check("1. ... and what is not in it is named",
          [(l["name"], "mesh" in l["why"]) for l in left] == [("Lost", True)], str(left))

    # 2. one thing of it
    answer = save(ld, out("roof.dxf"), part="Roof", layer="Roofs", unit="millimetres")
    seen = look(ld, out("roof.dxf"))
    check("2. one thing is saved by its name, on a layer and in a unit",
          answer.get("ok") is True and seen.get("parts") == {"Roof": 1}
          and "Roofs" in seen.get("layers", []) and seen.get("unit") == "millimetres"
          and [round(x) for x in seen.get("size", [])] == [4000, 3000, 1000], str(seen))

    # 3. a file that is there
    with open(out("mine.dxf"), "w") as f:
        f.write("mine")
    refused("3. a file that is there is not replaced", save(ld, out("mine.dxf")), "there already")
    check("3. ... and is as it was", read(out("mine.dxf")) == b"mine")
    answer = save(ld, out("mine.dxf"), replace=True)
    check("3. ... but is when told to", answer.get("ok") is True and len(read(out("mine.dxf"))) > 1000)

    # 4. what cannot be
    refused("4. an option there is none of", save(ld, out("no.dxf"), layr="a"), "layr")
    refused("4. a name that is there three times", save(ld, out("no.dxf"), part="Post"), "3 things", "Post")
    refused("4. a name that is not there", save(ld, out("no.dxf"), part="Cellar"), "Cellar")
    refused("4. a file of another kind", save(ld, out("Sandbox.qml")), ".dxf")
    refused("4. no file", ld.request({"action": "saveCad"}) or {}, "file")
    check("4. ... and nothing was written", not os.path.exists(out("no.dxf")))

    # 5. a DWG: the stand-in copies, so it is a DXF by another name
    answer = save(ld, out("all.dwg"))
    with open(log) as f:
        runs = f.read().splitlines()
    check("5. the converter made the .dwg of a DXF with the scene",
          answer.get("ok") is True and answer.get("file", "").endswith("all.dwg") and len(runs) == 1
          and read(out("all.dwg")) == read(out("all.dxf")), f"{answer} {runs}")
    check("5. ... and the DXF between is gone", len(runs) == 1 and not os.path.exists(runs[0]))
    refused("5. a .dwg that is there is not replaced either", save(ld, out("all.dwg")), "there already")
    refused("7. the sandbox itself gets no .dwg", json.loads(ld.ev(f"own({json.dumps(out('own.dwg'))})")), "Dojo")
    check("7. ... but a .dxf", json.loads(ld.ev(f"own({json.dumps(out('own.dxf'))})")).get("ok") is True)
    ld.stop()

    fails = os.path.join(work, "fails.py")
    with open(fails, "w") as f:
        f.write("import sys\nprint('no licence for this', file=sys.stderr)\nsys.exit(4)\n")
    ld = start(args, sandbox, work, loaders, "failing",
               {"CLAY_DWG_WRITER": f'"{sys.executable}" "{fails}"'})
    if not ld:
        return 1
    before = read(out("all.dwg"))
    refused("5. a converter that fails says why", save(ld, out("all.dwg"), replace=True),
            "exit code 4", "no licence")
    check("5. ... and leaves the old file", read(out("all.dwg")) == before)
    ld.stop()

    # 6. no setting
    ld = start(args, sandbox, work, loaders, "without", {"CLAY_DWG_WRITER": None})
    if not ld:
        return 1
    refused("6. without a converter the setting is named", save(ld, out("other.dwg")), "CLAY_DWG_WRITER")
    check("6. ... and nothing is written", not os.path.exists(out("other.dwg")))
    return 0


def run_real(args, sandbox, work, loaders):
    ld = start(args, sandbox, work, loaders, "LibreDWG", {"CLAY_DWG_WRITER": "dxf2dwg"})
    if not ld:
        return 1
    dwg, back = os.path.join(work, "all.dwg"), os.path.join(work, "back.dxf")
    answer = save(ld, dwg)
    check("dxf2dwg makes a .dwg", answer.get("ok") is True and (read(dwg) or b"")[:2] == b"AC", str(answer))
    subprocess.run(["dwg2dxf", "-y", "-o", back, dwg], capture_output=True)
    seen = look(ld, back)
    check("... that holds the parts of the scene",
          seen.get("parts") == {"House": 1, "Roof": 1, "Post": 3}, str(seen))
    return 0


if __name__ == "__main__":
    sys.exit(main())
