# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Whether plant.dxf is what make_plant.py writes (#856):
  python3 check_plant.py <same_drawing>

By what Clayground's reader finds in both and not byte for byte: the sine of an
angle can differ in its last digit from one computer to the next.
same_drawing is built from plugins/clay_cad/tests/same_drawing.cpp."""
import os
import subprocess
import sys
import tempfile

EXAMPLE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCRIPT = os.path.join(EXAMPLE, "make_plant.py")
DRAWING = os.path.join(EXAMPLE, "plant.dxf")
SAME = sys.argv[1]


def same(one, other):
    return subprocess.run([SAME, one, other], stderr=subprocess.STDOUT).returncode == 0


with tempfile.TemporaryDirectory() as folder:
    # It has to see a change before it is believed
    with open(DRAWING, encoding="utf-8", newline="") as f:
        text = f.read()
    for what, by in (("Handwheel", "Handwhee1"), ("\n9000.0\n", "\n9000.1\n")):
        changed = os.path.join(folder, "changed.dxf")
        with open(changed, "w", encoding="utf-8", newline="") as f:
            f.write(text.replace(what, by))
        if what not in text or same(DRAWING, changed):
            sys.exit(f"a change of {what.strip()} was not seen")
    subprocess.run([sys.executable, SCRIPT, folder], check=True)
    if not same(DRAWING, os.path.join(folder, "plant.dxf")):
        sys.exit(f"plant.dxf is not what make_plant.py writes\nrun: python3 {SCRIPT} {EXAMPLE}")
print("plant.dxf is what make_plant.py writes")
