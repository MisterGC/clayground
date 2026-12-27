# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes pulley.dxf, the drawing the VR CAD example shows (#674):
#   python3 make_pulley.py <this directory>
#
# A pulley in its bracket, 30 cm long, in millimetres with Z up - small
# enough for a table at real size, and worth walking around at ten times it.
import math, os, sys

out = sys.argv[1]
H = [0x100]
lines = []


def handle():
    H[0] += 1
    return format(H[0], 'X')


def g(code, value):
    # Rounded to 6 places and without a -0.0: cos and sin differ in their last
    # digit between systems, and the file has to be the same on each of them.
    lines.append(f"{code:>3}")
    lines.append(repr(round(value, 6) + 0.0) if isinstance(value, float) else str(value))


def ent(kind, layer):
    g(0, kind); g(5, handle()); g(100, "AcDbEntity"); g(8, layer)


def mesh(layer, pts, faces):
    ent("MESH", layer)
    g(100, "AcDbSubDMesh"); g(71, 2); g(72, 0); g(91, 0)
    g(92, len(pts))
    for p in pts:
        g(10, float(p[0])); g(20, float(p[1])); g(30, float(p[2]))
    g(93, sum(len(f) + 1 for f in faces))
    for f in faces:
        g(90, len(f))
        for i in f:
            g(90, i)
    g(94, 0); g(95, 0); g(90, 0)


def rings(layer, loops):
    """A closed solid through loops of the same number of points."""
    n = len(loops[0])
    pts = [p for loop in loops for p in loop]
    faces = [[r * n + k, r * n + (k + 1) % n, (r + 1) * n + (k + 1) % n, (r + 1) * n + k]
             for r in range(len(loops) - 1) for k in range(n)]
    faces += [list(range(n - 1, -1, -1)), list(range((len(loops) - 1) * n, len(loops) * n))]
    mesh(layer, pts, faces)


def upright(layer, outline, z0, z1):
    rings(layer, [[(x, y, z) for x, y in outline] for z in (z0, z1)])


def across(layer, outline, y0, y1):
    rings(layer, [[(x, y, z) for x, z in outline] for y in (y0, y1)])


def turned(layer, profile, n):
    """A solid of revolution around the shaft; profile: (y, radius)."""
    rings(layer, [[(r * math.cos(2 * math.pi * k / n), y, SHAFT_Z + r * math.sin(2 * math.pi * k / n))
                   for k in range(n)] for y, r in profile])


def line(layer, a, b):
    ent("LINE", layer); g(100, "AcDbLine")
    for code, p in ((10, a), (11, b)):
        for axis in range(3):
            g(code + 10 * axis, float(p[axis]))


def lwpolyline(layer, points):
    """points: (x, y, bulge), closed; a bulge makes an arc to the next point."""
    ent("LWPOLYLINE", layer); g(100, "AcDbPolyline"); g(90, len(points)); g(70, 1); g(38, 0.0)
    for x, y, b in points:
        g(10, float(x)); g(20, float(y))
        if b:
            g(42, float(b))


SHAFT_Z = 150.0

g(0, "SECTION"); g(2, "HEADER")
g(9, "$ACADVER"); g(1, "AC1027")
g(9, "$INSUNITS"); g(70, 4)
g(0, "ENDSEC")

LAYERS = [
    ("0", 7, None),
    ("Bracket", 5, 0x4F7CAC),
    ("Bolts", 8, 0x8C9196),
    ("Shaft", 9, 0xC9CED3),
    ("Wheel", 30, 0xD9822B),
    ("Axes", 1, 0xC0392B),
]
g(0, "SECTION"); g(2, "TABLES")
g(0, "TABLE"); g(2, "LAYER"); g(5, handle()); g(70, len(LAYERS))
for name, aci, true in LAYERS:
    g(0, "LAYER"); g(5, handle()); g(100, "AcDbSymbolTableRecord"); g(100, "AcDbLayerTableRecord")
    g(2, name); g(70, 0); g(62, aci)
    if true is not None:
        g(420, true)
    g(6, "Continuous")
g(0, "ENDTAB")
g(0, "ENDSEC")

g(0, "SECTION"); g(2, "ENTITIES")

# Bracket: a base plate and two cheeks with a round top, the shaft's height
upright("Bracket", [(-150, -80), (150, -80), (150, 80), (-150, 80)], 0, 20)
cheek = [(-80, 20), (80, 20)] + [(45 * math.cos(math.pi * k / 16), SHAFT_Z + 45 * math.sin(math.pi * k / 16))
                                 for k in range(17)]
across("Bracket", cheek, -60, -40)
across("Bracket", cheek, 40, 60)

for x in (-125, 125):
    for y in (-55, 55):
        upright("Bolts", [(x + 14 * math.cos(math.pi * k / 3), y + 14 * math.sin(math.pi * k / 3))
                          for k in range(6)], 20, 32)

turned("Shaft", [(-80, 16), (80, 16)], 32)
turned("Shaft", [(-72, 24), (-62, 24)], 32)
turned("Shaft", [(62, 24), (72, 24)], 32)

# Wheel: a rim with a groove for the rope
turned("Wheel", [(-30, 90), (-26, 95), (-20, 95), (-6, 76), (6, 76), (20, 95), (26, 95), (30, 90)], 64)

# Axes: the centre lines, and a line around the foot
line("Axes", (0, -120, SHAFT_Z), (0, 120, SHAFT_Z))
for y in (-90, 90):
    line("Axes", (-110, y, SHAFT_Z), (110, y, SHAFT_Z))
    line("Axes", (0, y, SHAFT_Z - 110), (0, y, SHAFT_Z + 110))
B = math.tan(math.pi / 8)       # a quarter circle
lwpolyline("Axes", [(-150, -95, 0), (150, -95, B), (165, -80, 0), (165, 80, B),
                    (150, 95, 0), (-150, 95, B), (-165, 80, 0), (-165, -80, B)])

g(0, "ENDSEC")
g(0, "EOF")
open(os.path.join(out, "pulley.dxf"), "w", newline="").write("\n".join(lines) + "\n")
