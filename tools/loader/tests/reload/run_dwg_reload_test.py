# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""The loader converts a .dwg with the user's converter and reloads when it
changes (#665).

A CadFile whose source is a .dwg asks the loader's converter for a DXF. The
converter runs the program named in CLAY_DWG_CONVERTER, read when the loader
starts, writes the result into the sandbox's .clay/cad/ and watches the .dwg,
also outside the sandbox's folder; saving it again reloads the sandbox, which
converts it again.

  run_dwg_reload_test.py --loader <clayliveloader> --data <plugins/clay_cad/tests/data>
                         [--real]

Without --real the converter is stand_in_dwg2dxf.py, and the test's .dwg
files are DXF text. In a temporary directory a sandbox in sbx/ reads
../drawings/part.dwg, and beside it the same files as DXF to compare with:

  1. the .dwg shows what its DXF holds, converted once into sbx/.clay/cad/;
  2. a reload without a change converts nothing;
  3. saving the .dwg again - written in place - converts it and reloads, in
     the same loader process, and the scene shows the new content;
  4. saving it as CAD programs do - a new file moved over the old one - does
     the same;
  5. a converter that fails: its exit code and its message are in the
     CadFile's errorString and in the loader's diagnostics, where QML errors
     show, and the last good conversion stays;
  6. a loader started without CLAY_DWG_CONVERTER says which setting is
     missing, in the same places;
  7. a program the sandbox brings - an executable in its own folder, named
     like the setting - is never run: the setting names a program on the
     PATH or by its full path, and only the user's environment holds it;
  8. a setting that places {in} and {out} itself gets them there;
  9. {in} inside a longer argument - a shell's -c string - is refused and
     nothing runs;
 10. with "." on the PATH and the loader started in the sandbox's folder,
     the program the sandbox brings is not run;
 11. a .dwg that is not there when the sandbox loads reloads it when it
     arrives, and again when it is saved;
 12. the same when the folders on the way to it are made first, which
     reload nothing by themselves.

With --real, LibreDWG's dxf2dwg makes a .dwg of dwg-source.dxf and the loader
converts it with dwg2dxf: the scene shows the meshes of the DXF, counted by
a CadFile and drawn by a CadView3D. Exit code 77 - skipped - where either
program is not on the PATH.
"""
import argparse
import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_view_reload_test import Loader  # noqa: E402

SKIP = 77
# What the reader takes from the two drawings (tst_cadfile.qml)
MESHES_TRIANGLES = 27
SOURCE_TRIANGLES = 14
CHECKS = []
HERE = os.path.dirname(os.path.abspath(__file__))

SANDBOX = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import Clayground.Cad

Item {
    width: 200; height: 120
    readonly property var drawing: cad
    readonly property var reference: ref
    CadFile { id: cad; source: "../drawings/part.dwg" }
    CadFile { id: ref; source: "../drawings/reference.dxf" }
}
"""

SANDBOX_3D = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import Clayground.Cad
import Clayground.Cad3d

View3D {
    id: view
    width: 320; height: 240
    property int readyCount: 0
    readonly property var drawing: cad
    readonly property var reference: ref
    readonly property var shown: shape
    DirectionalLight { eulerRotation: Qt.vector3d(-50, 30, 0) }
    PerspectiveCamera { id: cam; position: Qt.vector3d(0, 0, 3) }
    camera: cam
    CadFile { id: ref; source: "../drawings/reference.dxf" }
    CadView3D {
        id: shape
        file: CadFile { id: cad; source: "../drawings/model.dwg" }
        viewportSize: Qt.vector2d(view.width, view.height)
        onReady: { view.readyCount += 1; frame(cam) }
    }
}
"""


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def copy(src, dst):
    shutil.copyfile(src, dst)


def move_over(src, dst, seconds=5.0):
    """Moves src over dst. Windows refuses that while anybody has dst open,
    if only for the moment of a look at it, so it is tried again."""
    end = time.monotonic() + seconds
    while True:
        try:
            os.replace(src, dst)
            return
        except PermissionError:
            if time.monotonic() > end:
                raise
            time.sleep(0.05)


def report(ld):
    """What the sandbox's two CadFiles say, or None."""
    out = ld.ev("JSON.stringify({ status: drawing.status, error: drawing.errorString,"
                " meshes: drawing.meshCount, triangles: drawing.triangleCount,"
                " layers: drawing.layers.map(l => l.name),"
                " refMeshes: reference.meshCount, refTriangles: reference.triangleCount,"
                " refLayers: reference.layers.map(l => l.name) })")
    try:
        return None if out is None else json.loads(out)
    except ValueError:
        return None


def diagnostics(ld):
    """Every error and warning of the loader's current load, as one text."""
    resp = ld.request({"action": "errors"})
    if resp is None:
        return ""
    lines = [d.get("text", "") for d in resp.get("errors", []) + resp.get("warnings", [])]
    return "\n".join(lines)


def converted(sbx):
    d = os.path.join(sbx, ".clay", "cad")
    try:
        return sorted(f for f in os.listdir(d) if f.endswith(".dxf"))
    except OSError:
        return []


def runs(log):
    try:
        with open(log) as f:
            return len(f.read().splitlines())
    except OSError:
        return 0


def shows(r):
    """The drawing is read and holds what its DXF holds."""
    return (r is not None and r["status"] == 1 and r["meshes"] == r["refMeshes"] > 0
            and r["triangles"] == r["refTriangles"] and r["layers"] == r["refLayers"])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--data", required=True, help="plugins/clay_cad/tests/data")
    ap.add_argument("--real", action="store_true",
                    help="convert a DWG made by dxf2dwg with dwg2dxf")
    ap.add_argument("--timeout", type=float, default=30.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)
    args.data = os.path.abspath(args.data)

    if args.real:
        tools = {t: shutil.which(t) for t in ("dwg2dxf", "dxf2dwg")}
        missing = [t for t, p in tools.items() if not p]
        if missing:
            print("SKIP: not on the PATH: " + ", ".join(missing))
            return SKIP
        args.tools = tools

    work = tempfile.mkdtemp(prefix="clay-dwg-")
    loaders = []
    try:
        code = run_real(args, work, loaders) if args.real else run(args, work, loaders)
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


def wait_report(ld, ok, seconds=10.0):
    """The report once `ok` holds for it, else the last one seen."""
    end = time.time() + seconds
    r = None
    while time.time() < end:
        r = report(ld)
        if r is not None and ok(r):
            return r
        if ld.proc.poll() is not None:
            break
        time.sleep(0.05)
    return r


def run(args, work, loaders):
    sbx = os.path.join(work, "sbx")
    drawings = os.path.join(work, "drawings")
    os.makedirs(sbx)
    os.makedirs(drawings)
    with open(os.path.join(sbx, "Sandbox.qml"), "w") as f:
        f.write(SANDBOX)
    sandbox = os.path.join(sbx, "Sandbox.qml")
    dwg = os.path.join(drawings, "part.dwg")
    reference = os.path.join(drawings, "reference.dxf")
    meshes = os.path.join(args.data, "meshes.dxf")
    other = os.path.join(args.data, "dwg-source.dxf")
    copy(meshes, dwg)
    copy(meshes, reference)

    log = os.path.join(work, "stand-in.log")
    # Split by QProcess::splitCommand, which takes double quotes only
    converter = " ".join(f'"{p}"' for p in (sys.executable,
                                            os.path.join(HERE, "stand_in_dwg2dxf.py")))
    env = {"CLAY_DWG_CONVERTER": converter, "STAND_IN_LOG": log}

    ld = Loader(args, sandbox, work, [], "converter", env)
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check("the sandbox loaded", gen is not None):
        return 1
    pid = ld.proc.pid

    # 1. converted once, into .clay/cad
    r = report(ld)
    check("1. the .dwg shows what its DXF holds",
          shows(r) and r["triangles"] == MESHES_TRIANGLES, json.dumps(r))
    files = converted(sbx)
    check("1. ... converted into the sandbox's .clay/cad/",
          len(files) == 1 and files[0].startswith("part-"), str(files))
    check("1. ... by one run of the converter", runs(log) == 1, f"{runs(log)} runs")

    # 2. a reload without a change converts nothing
    ld.request({"action": "reload"})
    nxt = ld.wait_for_generation(gen)
    check("2. a reload without a change converts nothing",
          nxt is not None and runs(log) == 1 and shows(report(ld)),
          f"generation {gen} -> {nxt}, {runs(log)} runs")
    gen = nxt or gen
    time.sleep(0.3)

    # 3. saved again in place: another drawing in the same file
    copy(other, reference)
    with open(other, "rb") as src, open(dwg, "wb") as dst:
        dst.write(src.read())
    nxt = ld.wait_for_generation(gen)
    r = wait_report(ld, lambda r: shows(r) and r["triangles"] == SOURCE_TRIANGLES)
    check("3. saving the .dwg again reloads the sandbox", nxt is not None,
          f"generation {gen} -> {nxt}")
    check("3. ... converts it again and shows the new content",
          shows(r) and r["triangles"] == SOURCE_TRIANGLES and runs(log) == 2,
          f"{json.dumps(r)}, {runs(log)} runs")
    check("3. ... in the same loader process", ld.proc.poll() is None and ld.proc.pid == pid
          and (ld.state() or {}).get("pid") == pid)
    gen = nxt or gen
    time.sleep(0.3)

    # 4. saved as CAD programs save: a new file moved over the old one
    copy(meshes, reference)
    tmp = os.path.join(drawings, "part.dwg.saving")
    copy(meshes, tmp)
    move_over(tmp, dwg)
    nxt = ld.wait_for_generation(gen)
    r = wait_report(ld, lambda r: shows(r) and r["triangles"] == MESHES_TRIANGLES)
    check("4. saving by moving a new file over the .dwg reloads and converts it",
          nxt is not None and shows(r) and r["triangles"] == MESHES_TRIANGLES
          and runs(log) == 3,
          f"generation {gen} -> {nxt}, {json.dumps(r)}, {runs(log)} runs")
    gen = nxt or gen
    time.sleep(0.3)

    # ... and again, the watch outlives the move
    copy(other, reference)
    copy(other, tmp)
    move_over(tmp, dwg)
    nxt = ld.wait_for_generation(gen)
    r = wait_report(ld, lambda r: shows(r) and r["triangles"] == SOURCE_TRIANGLES)
    check("4. ... and a second time: the watch outlives the move",
          nxt is not None and shows(r) and r["triangles"] == SOURCE_TRIANGLES
          and runs(log) == 4,
          f"generation {gen} -> {nxt}, {runs(log)} runs")
    gen = nxt or gen
    time.sleep(0.3)

    # 5. the converter fails
    with open(dwg, "w") as f:
        f.write("FAIL - a drawing the stand-in cannot read\n")
    nxt = ld.wait_for_generation(gen)
    r = wait_report(ld, lambda r: r["status"] == 2)
    err = (r or {}).get("error", "")
    check("5. a failing converter: the CadFile says its exit code and its message",
          nxt is not None and r is not None and r["status"] == 2
          and "exit code 3" in err and "not a drawing the stand-in reads" in err, err)
    diag = diagnostics(ld)
    check("5. ... and so do the loader's diagnostics, where QML errors show",
          "part.dwg" in diag and "exit code 3" in diag, diag[-300:])
    check("5. ... and the last good conversion stays", len(converted(sbx)) == 1,
          str(converted(sbx)))
    ld.stop()

    # 6. no converter set
    copy(meshes, dwg)
    ld = Loader(args, sandbox, work, [], "unset", {"CLAY_DWG_CONVERTER": None})
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    r = report(ld) if gen is not None else None
    err = (r or {}).get("error", "")
    check("6. without a converter the CadFile names the missing setting",
          r is not None and r["status"] == 2 and "CLAY_DWG_CONVERTER" in err, err)
    diag = diagnostics(ld)
    check("6. ... and so do the loader's diagnostics",
          "part.dwg" in diag and "CLAY_DWG_CONVERTER" in diag, diag[-300:])
    ld.stop()

    # 7. a program the sandbox brings is not run
    if os.name != "nt":
        marker = os.path.join(work, "planted-ran")
        planted = os.path.join(sbx, "clay-planted-converter")
        with open(planted, "w") as f:
            f.write(f"#!/bin/sh\ntouch '{marker}'\n")
        os.chmod(planted, os.stat(planted).st_mode | stat.S_IXUSR)
        # The cache would answer without running anything
        shutil.rmtree(os.path.join(sbx, ".clay", "cad"), ignore_errors=True)
        ld = Loader(args, sandbox, work, [], "planted",
                    {"CLAY_DWG_CONVERTER": "clay-planted-converter"})
        loaders.append(ld)
        gen = ld.wait_for_generation(0)
        r = report(ld) if gen is not None else None
        err = (r or {}).get("error", "")
        check("7. a converter in the sandbox's folder is not run",
              r is not None and r["status"] == 2 and not os.path.exists(marker)
              and "is not on the PATH" in err, err)
        ld.stop()

    # 8. a setting that names the input and the output itself
    copy(meshes, reference)
    shutil.rmtree(os.path.join(sbx, ".clay", "cad"), ignore_errors=True)
    before = runs(log)
    ld = Loader(args, sandbox, work, [], "template",
                {"CLAY_DWG_CONVERTER": converter + " -o {out} {in}", "STAND_IN_LOG": log})
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    r = report(ld) if gen is not None else None
    check("8. a setting with {in} and {out} gets the .dwg and the DXF there",
          shows(r) and r["triangles"] == MESHES_TRIANGLES and runs(log) == before + 1,
          f"{json.dumps(r)}, {runs(log) - before} runs")
    ld.stop()

    if os.name != "nt":
        # 9. {in} inside a longer argument - a shell's -c string - is refused
        # before anything runs: the file name is the sandbox's choice
        shutil.rmtree(os.path.join(sbx, ".clay", "cad"), ignore_errors=True)
        marker = os.path.join(work, "shell-ran")
        ld = Loader(args, sandbox, work, [], "inside",
                    {"CLAY_DWG_CONVERTER": f'sh -c "touch \'{marker}\' && cp {{in}} {{out}}"'})
        loaders.append(ld)
        gen = ld.wait_for_generation(0)
        r = report(ld) if gen is not None else None
        err = (r or {}).get("error", "")
        check("9. {in} inside a longer argument is refused and nothing runs",
              r is not None and r["status"] == 2 and not os.path.exists(marker)
              and "argument of its own" in err, err)
        ld.stop()

        # 10. "." on the PATH and the loader started in the sandbox's folder:
        # the program the sandbox brings under the setting's name is not run
        shutil.rmtree(os.path.join(sbx, ".clay", "cad"), ignore_errors=True)
        marker = os.path.join(work, "planted-ran")
        ld = Loader(args, sandbox, work, [], "dotpath",
                    {"CLAY_DWG_CONVERTER": "clay-planted-converter",
                     "PATH": "." + os.pathsep + os.environ.get("PATH", "")}, cwd=sbx)
        loaders.append(ld)
        gen = ld.wait_for_generation(0)
        r = report(ld) if gen is not None else None
        err = (r or {}).get("error", "")
        check("10. with \".\" on the PATH, started in the sandbox's folder, its program is not run",
              r is not None and r["status"] == 2 and not os.path.exists(marker)
              and "is not on the PATH" in err, err)
        ld.stop()

    # 11. a .dwg that is not there when the sandbox loads reloads it when it
    # arrives; 12. also when the folders on the way to it are made first
    for n, rel, tag in ((11, "late.dwg", "late"), (12, "later/deep/late.dwg", "deeper")):
        late_sbx = os.path.join(work, "sbx-" + tag)
        os.makedirs(late_sbx)
        with open(os.path.join(late_sbx, "Sandbox.qml"), "w") as f:
            f.write(SANDBOX.replace("../drawings/part.dwg", "../drawings/" + rel))
        copy(meshes, reference)
        target = os.path.join(drawings, rel)
        ld = Loader(args, os.path.join(late_sbx, "Sandbox.qml"), work, [], tag, env)
        loaders.append(ld)
        gen = ld.wait_for_generation(0)
        r = report(ld) if gen is not None else None
        err = (r or {}).get("error", "")
        check(f"{n}. a .dwg not there yet: the CadFile says so", r is not None
              and r["status"] == 2 and "no such file" in err, err)
        if gen is None:
            continue
        time.sleep(0.5)
        if os.path.dirname(rel):
            os.makedirs(os.path.join(drawings, "later"))
            time.sleep(0.3)
            os.makedirs(os.path.dirname(target))
            check(f"{n}. ... the folders on the way to it reload nothing",
                  quiet_for(ld, gen, 1.5))
        copy(meshes, target)
        nxt = ld.wait_for_generation(gen)
        r = wait_report(ld, lambda r: shows(r) and r["triangles"] == MESHES_TRIANGLES)
        check(f"{n}. ... and when it arrives the sandbox reloads and shows it",
              nxt is not None and shows(r) and r["triangles"] == MESHES_TRIANGLES,
              f"generation {gen} -> {nxt}, {json.dumps(r)}")
        gen = nxt or gen
        time.sleep(0.3)
        copy(other, reference)
        copy(other, target)
        nxt = ld.wait_for_generation(gen)
        r = wait_report(ld, lambda r: shows(r) and r["triangles"] == SOURCE_TRIANGLES)
        check(f"{n}. ... and saving it again reloads it again",
              nxt is not None and shows(r) and r["triangles"] == SOURCE_TRIANGLES,
              f"generation {gen} -> {nxt}")
        ld.stop()
    return 0


def quiet_for(ld, generation, seconds):
    """True when the loader stays at `generation` for `seconds`."""
    end = time.time() + seconds
    while time.time() < end:
        s = ld.state()
        if s and s.get("generation", 0) > generation:
            return False
        if ld.proc.poll() is not None:
            return False
        time.sleep(0.02)
    return True


def run_real(args, work, loaders):
    sbx = os.path.join(work, "sbx")
    drawings = os.path.join(work, "drawings")
    os.makedirs(sbx)
    os.makedirs(drawings)
    with open(os.path.join(sbx, "Sandbox.qml"), "w") as f:
        f.write(SANDBOX_3D)
    sandbox = os.path.join(sbx, "Sandbox.qml")
    source = os.path.join(args.data, "dwg-source.dxf")
    copy(source, os.path.join(drawings, "reference.dxf"))
    dwg = os.path.join(drawings, "model.dwg")
    made = subprocess.run([args.tools["dxf2dwg"], "-y", "-o", dwg, source],
                          capture_output=True, text=True)
    said = (made.stdout + made.stderr).strip().splitlines()
    print("dxf2dwg exit %d: %s" % (made.returncode, " | ".join(said[-3:])))
    if not check("dxf2dwg made a .dwg of dwg-source.dxf",
                 made.returncode == 0 and os.path.isfile(dwg)):
        return 1

    ld = Loader(args, sandbox, work, [], "real",
                {"CLAY_DWG_CONVERTER": args.tools["dwg2dxf"]})
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check("the sandbox loaded", gen is not None):
        return 1
    r = report(ld)
    check("dwg2dxf converted it and the CadFile holds the meshes of the DXF",
          shows(r) and r["meshes"] == 2 and r["triangles"] == SOURCE_TRIANGLES,
          json.dumps(r))
    out = ld.ev("JSON.stringify({ ready: readyCount,"
                " layers: shown.layers.map(l => [l.name, l.triangles, l.visible]) })")
    try:
        v = json.loads(out) if out else None
    except ValueError:
        v = None
    check("the CadView3D shows them: built once, its layers hold the triangles",
          v is not None and v["ready"] >= 1
          and ["Body", 12, True] in v["layers"] and ["Glass", 2, True] in v["layers"],
          json.dumps(v))
    check("the converted file is in the sandbox's .clay/cad/",
          [f for f in converted(sbx) if f.startswith("model-")] != [], str(converted(sbx)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
