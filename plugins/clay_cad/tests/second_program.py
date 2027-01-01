# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# What others say about the files Clayground writes (#857). Runs a test that
# leaves its files behind, and lets ezdxf and LibreDWG read them:
#   python3 second_program.py <tst_clay_cad_dxf_writer or tst_clay_cad3d_writer>
#
# ezdxf has a check for DXF files. It is looked for in this Python and in the one
# the environment variable CLAY_EZDXF_PYTHON names. Ends with 77, which ctest
# takes for skipped, when neither ezdxf nor LibreDWG is there.
import os
import shutil
import subprocess
import sys
import tempfile

CHECK = r"""
import sys
from pathlib import Path
import ezdxf

bad = 0
def expect(ok, what):
    global bad
    if not ok:
        bad += 1
        print("  wrong:", what)

folder = Path(sys.argv[1])
for path in sorted(folder.glob("*.dxf")):
    doc = ezdxf.readfile(path)
    found = doc.audit()
    print(f"  ezdxf {path.name}: {len(found.errors)} errors, {len(found.fixes)} repaired, "
          f"{len(doc.blocks) - 2} blocks")
    for e in found.errors + found.fixes:
        expect(False, f"{path.name}: {e.code} {e.message}")

def texts_in(insert):
    return [e for e in insert.virtual_entities() if e.dxftype() == "MTEXT"]

# The labels of plugins/clay_cad3d/tests/write/Scene.qml, where they are in it
if (folder / "scene.dxf").exists():
    doc = ezdxf.readfile(folder / "scene.dxf")
    labels = {t.plain_text(): t for i in doc.modelspace().query("INSERT") for t in texts_in(i)}
    for text, place, height in (("Pumpe {1}", (1, -3, 3), 0.7),
                                        ("K\u00fchlung\nAus", (4, -3, 3), 1.4),
                                        ("North", (-3, 4, 2), None)):
        expect(text in labels, f"{text!r} is not among {sorted(labels)}")
        found = labels.get(text)
        if found:
            expect(found.dxf.insert.isclose(place, abs_tol=1e-6), f"{text!r} is at {found.dxf.insert}")
            expect(height is None or abs(found.dxf.char_height - height) < 1e-6,
                   f"{text!r} is {found.dxf.char_height} high")
    # Along a line that comes towards whoever looks: at 2, 6 and 10 of its 10
    # metres, and turned so that it is read from the right
    road = [t for i in doc.modelspace().query("INSERT") for t in texts_in(i) if t.plain_text() == "Main Street"]
    expect(sorted(round(t.dxf.insert.y, 6) for t in road) == [-18, -14, -10], f"{[t.dxf.insert for t in road]}")
    expect(all(abs(t.dxf.text_direction.y) > 0.99 for t in road), "the road's name does not follow the road")
    print(f"  ezdxf found the labels {sorted(labels)}")
    sys.exit(1 if bad else 0)

doc = ezdxf.readfile(folder / "texts.dxf")
text, = doc.modelspace().query("MTEXT")
expect(text.plain_text() == "Pumpe {1} \\ x^2\nK\u00fchlung", f"the text is {text.plain_text()!r}")
expect(text.dxf.insert.isclose((1, 2, 3)), f"it stands at {text.dxf.insert}")
expect(text.dxf.char_height == 0.25 and text.dxf.color == 1, "its height or its colour")
sign, = doc.modelspace().query("INSERT")
inside, = texts_in(sign)
expect(inside.plain_text() == "a" * 600, "the long text")
expect(inside.dxf.insert.isclose((14, 5, 6)), f"it stands at {inside.dxf.insert}")
expect(inside.dxf.extrusion.isclose((1, 0, 0)), f"it faces {inside.dxf.extrusion}")

doc = ezdxf.readfile(folder / "scaled-plant-small.dxf")
names = [b.name for b in doc.blocks]
expect("Pump" in names and "Pipe DN100 x 340" in names, "the plant's blocks")
expect(doc.units == 6, "the plant is in metres")
tags = {a.dxf.text for b in doc.blocks for i in b.query("INSERT") for a in i.attribs}
expect({"P-101", "T-100", "V-101"} <= tags, f"the plant's tags: {sorted(tags)[:9]}")
sys.exit(1 if bad else 0)
"""


def has_ezdxf(python):
    return subprocess.run([python, "-c", "import ezdxf"], capture_output=True).returncode == 0


def main():
    pythons = [p for p in (os.environ.get("CLAY_EZDXF_PYTHON"), sys.executable) if p]
    python = next((p for p in pythons if has_ezdxf(p)), None)
    to_dwg, to_dxf = shutil.which("dxf2dwg"), shutil.which("dwg2dxf")
    if not python and not (to_dwg and to_dxf):
        print("neither ezdxf nor LibreDWG is here: nothing to ask")
        return 77
    bad = 0
    with tempfile.TemporaryDirectory() as folder:
        made = subprocess.run([sys.argv[1]], env=dict(os.environ, CLAY_CAD_KEEP=folder))
        if made.returncode:
            return made.returncode
        if python:
            bad += subprocess.run([python, "-c", CHECK, folder]).returncode != 0
        else:
            print("no ezdxf: not asked")
        if not (to_dwg and to_dxf):
            print("no LibreDWG: not asked")
            return 1 if bad else 0
        for name in sorted(os.listdir(folder)):
            dxf = os.path.join(folder, name)
            dwg, back = dxf[:-4] + ".dwg", dxf[:-4] + ".back"
            for command in ([to_dwg, "-y", "-o", dwg, dxf], [to_dxf, "-y", "-o", back, dwg]):
                run = subprocess.run(command, capture_output=True, text=True, errors="replace")
                said = [l for l in (run.stdout + run.stderr).splitlines() if "ERROR" in l]
                if run.returncode or said:
                    bad += 1
                    print(f"  wrong: {os.path.basename(command[0])} on {name}: "
                          f"exit {run.returncode}", *said[:5], sep="\n    ")
            with open(dxf, encoding="utf-8") as a, open(back, encoding="utf-8", errors="replace") as b:
                was, now = a.read().split("\n"), b.read().split("\n")
            kinds = ("INSERT", "MESH", "3DFACE", "LINE", "LWPOLYLINE", "POLYLINE", "MTEXT", "ATTRIB")
            counts = [{k: text.count(k) for k in kinds} for text in (was, now)]
            # One more of some in the list of classes
            lost = {k: (counts[0][k], counts[1][k]) for k in kinds if counts[1][k] < counts[0][k]}
            print(f"  LibreDWG {name}: {sum(counts[0].values())} entities")
            if lost:
                bad += 1
                print(f"  wrong: {name} lost on the way through DWG: {lost}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
