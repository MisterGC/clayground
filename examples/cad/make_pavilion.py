# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes pavilion.dxf, the drawing the CAD example shows (#666):
#   python3 make_pavilion.py <this directory>
#
# A small garden pavilion, 8 by 5 m, in millimetres with Z up - what a CAD
# program writes. Its layers show what the reader does with a file: meshes
# and 3D faces, line work with arcs and circles, a layer the file switches
# off, and texts, which the reader counts but does not read.
import math, os, sys

out = sys.argv[1]
H = [0x100]


def handle():
    H[0] += 1
    return format(H[0], 'X')


lines = []


def g(code, value):
    # Floats are rounded to 6 places, a micrometre in millimetres: cos and
    # sin differ in their last digit between macOS, Linux and Windows, and
    # the committed drawing has to be what this script writes on each of
    # them. Adding 0.0 turns a -0.0 into 0.0.
    lines.append(f"{code:>3}")
    lines.append(repr(round(value, 6) + 0.0) if isinstance(value, float) else str(value))


def ent(kind, layer, aci=None):
    g(0, kind); g(5, handle()); g(100, "AcDbEntity"); g(8, layer)
    if aci is not None:
        g(62, aci)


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


BOX_FACES = [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]]


def box(layer, x0, y0, z0, x1, y1, z1):
    pts = [(x, y, z) for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)]
    mesh(layer, pts, BOX_FACES)


def face3d(layer, corners):
    ent("3DFACE", layer)
    g(100, "AcDbFace")
    for k, p in enumerate(corners):
        g(10 + k, float(p[0])); g(20 + k, float(p[1])); g(30 + k, float(p[2]))


def line(layer, a, b):
    ent("LINE", layer); g(100, "AcDbLine")
    g(10, float(a[0])); g(20, float(a[1])); g(30, float(a[2]))
    g(11, float(b[0])); g(21, float(b[1])); g(31, float(b[2]))


def lwpolyline(layer, points, closed, elevation=0.0):
    """points: (x, y, bulge) - a bulge of 1 is a half circle to the next point."""
    ent("LWPOLYLINE", layer); g(100, "AcDbPolyline"); g(90, len(points)); g(70, 1 if closed else 0)
    g(38, float(elevation))
    for x, y, b in points:
        g(10, float(x)); g(20, float(y))
        if b:
            g(42, float(b))


def circle(layer, c, r):
    ent("CIRCLE", layer); g(100, "AcDbCircle")
    g(10, float(c[0])); g(20, float(c[1])); g(30, float(c[2])); g(40, float(r))


def arc(layer, c, r, a0, a1):
    ent("ARC", layer); g(100, "AcDbCircle")
    g(10, float(c[0])); g(20, float(c[1])); g(30, float(c[2])); g(40, float(r))
    g(100, "AcDbArc"); g(50, float(a0)); g(51, float(a1))


def text(layer, p, height, s):
    ent("TEXT", layer); g(100, "AcDbText")
    g(10, float(p[0])); g(20, float(p[1])); g(30, float(p[2])); g(40, float(height)); g(1, s)


# The pavilion: floor slab 8000 x 5000, walls 200 thick and 2600 high on
# three sides, an open front with two columns, a gabled roof along x.
W, D = 8000.0, 5000.0
SLAB, WALL_T, WALL_H = 200.0, 200.0, 2600.0
TOP = SLAB + WALL_H
RIDGE = TOP + 1400.0
EAVE = 300.0

g(0, "SECTION"); g(2, "HEADER")
g(9, "$ACADVER"); g(1, "AC1027")
g(9, "$INSUNITS"); g(70, 4)
g(0, "ENDSEC")

# name, colour number (negative: the file switches the layer off), true colour
LAYERS = [
    ("0", 7, None),
    ("Floor", 8, 0x9A9488),
    ("Walls", 9, 0xE8E2D4),
    ("Glass", 5, 0x7FB4D8),
    ("Roof", 1, 0xB5523B),
    ("Plan", 3, 0x3C8C5A),
    ("Garden", 3, 0x5DAA3C),
    ("Grid", -8, 0x8888AA),
    ("Notes", 2, None),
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

# Floor: the slab and two steps in front of it
box("Floor", 0, 0, 0, W, D, SLAB)
box("Floor", 2800, -600, 0, 5200, 0, 130)
box("Floor", 2800, -300, 130, 5200, 0, SLAB)

# Walls: back wall with a window, two side walls, short returns at the front
box("Walls", 0, D - WALL_T, SLAB, 2500, D, TOP)
box("Walls", 5500, D - WALL_T, SLAB, W, D, TOP)
box("Walls", 2500, D - WALL_T, SLAB, 5500, D, SLAB + 900)
box("Walls", 2500, D - WALL_T, SLAB + 2100, 5500, D, TOP)
box("Walls", 0, 0, SLAB, WALL_T, D - WALL_T, TOP)
box("Walls", W - WALL_T, 0, SLAB, W, D - WALL_T, TOP)
box("Walls", WALL_T, 0, SLAB, 1200, WALL_T, TOP)
box("Walls", W - 1200, 0, SLAB, W - WALL_T, WALL_T, TOP)
# Two round columns at the open front, as 12-sided prisms
for cx in (2800.0, 5200.0):
    n, r = 12, 150.0
    ring = [(cx + r * math.cos(2 * math.pi * k / n), 100 + r * math.sin(2 * math.pi * k / n)) for k in range(n)]
    pts = [(x, y, SLAB) for x, y in ring] + [(x, y, TOP) for x, y in ring]
    faces = [[k, (k + 1) % n, n + (k + 1) % n, n + k] for k in range(n)]
    faces += [list(range(n - 1, -1, -1)), list(range(n, 2 * n))]
    mesh("Walls", pts, faces)

# Glass: the pane in the back window, as one 3D face
y = D - WALL_T / 2
face3d("Glass", [(2500, y, SLAB + 900), (5500, y, SLAB + 900), (5500, y, SLAB + 2100), (2500, y, SLAB + 2100)])

# Roof: two slopes and the two gable ends, overhanging the walls
x0, x1 = -EAVE, W + EAVE
y0, y1, ym = -EAVE, D + EAVE, D / 2
mesh("Roof", [(x0, y0, TOP), (x1, y0, TOP), (x1, ym, RIDGE), (x0, ym, RIDGE),
              (x1, y1, TOP), (x0, y1, TOP)],
     [[0, 1, 2, 3], [3, 2, 4, 5]])
face3d("Roof", [(0, 0, TOP), (0, D, TOP), (0, ym, RIDGE), (0, ym, RIDGE)])
face3d("Roof", [(W, 0, TOP), (W, ym, RIDGE), (W, D, TOP), (W, D, TOP)])

# Plan: the inside outline of the walls and the swing of a cupboard door
# in the back corner, drawn on the slab
z = SLAB + 1
lwpolyline("Plan", [(WALL_T, WALL_T, 0), (W - WALL_T, WALL_T, 0), (W - WALL_T, D - WALL_T, 0),
                    (WALL_T, D - WALL_T, 0)], True, z)
line("Plan", (WALL_T, 3800, z), (1700, 3800, z))
arc("Plan", (1700, 3800, z), 1000, 90, 180)
line("Plan", (1700, 3800, z), (1700, 4800, z))

# Garden: a path with rounded ends to the steps, and trees as circles
lwpolyline("Garden", [(3400, -600, 0), (3400, -4000, 1), (4600, -4000, 0), (4600, -600, 0)], False)
for c, r in [((-2500, -1500), 1800), ((-1800, 3500), 1300), ((10500, -2500), 2200), ((10200, 4200), 1500)]:
    circle("Garden", (c[0], c[1], 0), r)
    circle("Garden", (c[0], c[1], 0), r * 0.15)

# Grid: the construction axes, which the file switches off
for x in (0, W / 2, W):
    line("Grid", (x, -5000, 0), (x, D + 2000, 0))
for y in (0, D):
    line("Grid", (-4000, y, 0), (W + 4000, y, 0))

# Notes: texts, which the reader counts and does not read
text("Notes", (0, -1200, 0), 300, "Garden pavilion")
text("Notes", (0, -1700, 0), 200, "Floor slab 200, walls 200, ridge +4200")

g(0, "ENDSEC")
g(0, "EOF")
open(os.path.join(out, "pavilion.dxf"), "w", newline="").write("\n".join(lines) + "\n")
