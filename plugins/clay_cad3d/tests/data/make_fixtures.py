# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes the DXF fixtures of this directory (#664):
#   python3 make_fixtures.py <this directory>
#
# scene.dxf - millimetres, Z up, five layers:
#   Housing  red      a box MESH, 400 x 300 x 200, its corners shared: the
#                     crease angle keeps its edges sharp
#   Tower    green    a 16-sided column MESH beside it: smooth sides, sharp rims
#   Roof     yellow   a pyramid of 3DFACEs on the box, in blue by entity colour
#   Outline  cyan     a circle and a rectangle on the ground
#   Cover    magenta  a box around everything, on a layer the file switches off
#
# scene-cover-on.dxf - the same, with Cover switched on.
#
# grey.dxf - millimetres, Z up: a square on GreyMesh and a line beside it on
# GreyLines, both in the true colour 128, 128, 128.
import math
import os
import sys

out = sys.argv[1]
H = [0x100]


def handle():
    H[0] += 1
    return format(H[0], 'X')


class W:
    def __init__(self):
        self.lines = []

    def g(self, code, value):
        self.lines.append(f"{code:>3}")
        self.lines.append(repr(value) if isinstance(value, float) else str(value))

    def text(self):
        return "\n".join(self.lines) + "\n"


def header(w, insunits):
    w.g(0, "SECTION"); w.g(2, "HEADER")
    w.g(9, "$ACADVER"); w.g(1, "AC1027")
    w.g(9, "$INSUNITS"); w.g(70, insunits)
    w.g(0, "ENDSEC")


def layers(w, specs):
    w.g(0, "SECTION"); w.g(2, "TABLES")
    w.g(0, "TABLE"); w.g(2, "LAYER"); w.g(5, handle()); w.g(70, len(specs))
    for name, aci in specs:
        w.g(0, "LAYER"); w.g(5, handle()); w.g(100, "AcDbSymbolTableRecord")
        w.g(100, "AcDbLayerTableRecord")
        w.g(2, name); w.g(70, 0); w.g(62, aci); w.g(6, "Continuous")
    w.g(0, "ENDTAB")
    w.g(0, "ENDSEC")


def ent(w, kind, layer, aci=None, true=None):
    w.g(0, kind); w.g(5, handle()); w.g(100, "AcDbEntity"); w.g(8, layer)
    if aci is not None:
        w.g(62, aci)
    if true is not None:
        w.g(420, true)


def mesh(w, layer, pts, faces):
    ent(w, "MESH", layer)
    w.g(100, "AcDbSubDMesh"); w.g(71, 2); w.g(72, 0); w.g(91, 0)
    w.g(92, len(pts))
    for p in pts:
        w.g(10, float(p[0])); w.g(20, float(p[1])); w.g(30, float(p[2]))
    w.g(93, sum(len(f) + 1 for f in faces))
    for f in faces:
        w.g(90, len(f))
        for i in f:
            w.g(90, i)
    w.g(94, 0); w.g(95, 0); w.g(90, 0)


def box(w, layer, x0, y0, z0, x1, y1, z1):
    pts = [(x, y, z) for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)]
    faces = [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]]
    mesh(w, layer, pts, faces)


def column(w, layer, cx, cy, r, h, sides):
    ring = [(cx + r * math.cos(2 * math.pi * k / sides), cy + r * math.sin(2 * math.pi * k / sides))
            for k in range(sides)]
    pts = [(x, y, 0.0) for x, y in ring] + [(x, y, float(h)) for x, y in ring]
    faces = [[k, (k + 1) % sides, sides + (k + 1) % sides, sides + k] for k in range(sides)]
    faces.append(list(range(sides - 1, -1, -1)))
    faces.append([sides + k for k in range(sides)])
    mesh(w, layer, pts, faces)


def face3d(w, layer, corners, aci=None, true=None):
    ent(w, "3DFACE", layer, aci, true)
    w.g(100, "AcDbFace")
    for k, p in enumerate(corners):
        w.g(10 + k, float(p[0])); w.g(20 + k, float(p[1])); w.g(30 + k, float(p[2]))


def scene(name, cover):
    H[0] = 0x100  # the same handles in both, so only Cover's colour differs
    w = W()
    header(w, 4)
    layers(w, [("0", 7), ("Housing", 1), ("Tower", 3), ("Roof", 2), ("Outline", 4), ("Cover", cover)])
    entities(w)
    open(os.path.join(out, name), "w", newline="").write(w.text())


def entities(w):
    w.g(0, "SECTION"); w.g(2, "ENTITIES")
    box(w, "Housing", -200, -150, 0, 200, 150, 200)
    column(w, "Tower", 330, 0, 90, 320, 16)
    apex = (0, 0, 330)
    base = [(-200, -150, 200), (200, -150, 200), (200, 150, 200), (-200, 150, 200)]
    for k in range(4):
        a, b = base[k], base[(k + 1) % 4]
        face3d(w, "Roof", [a, b, apex, apex], aci=5)
    ent(w, "CIRCLE", "Outline"); w.g(100, "AcDbCircle")
    w.g(10, 60.0); w.g(20, 0.0); w.g(30, 0.0); w.g(40, 480.0)
    ent(w, "LWPOLYLINE", "Outline"); w.g(100, "AcDbPolyline"); w.g(90, 4); w.g(70, 1)
    for x, y in [(-240, -190), (240, -190), (240, 190), (-240, 190)]:
        w.g(10, float(x)); w.g(20, float(y))
    box(w, "Cover", -430, -490, -5, 550, 490, 340)
    w.g(0, "ENDSEC")
    w.g(0, "EOF")


scene("scene.dxf", -6)
scene("scene-cover-on.dxf", 6)

w = W()
header(w, 4)
layers(w, [("0", 7), ("GreyMesh", 8), ("GreyLines", 8)])
w.g(0, "SECTION"); w.g(2, "ENTITIES")
face3d(w, "GreyMesh", [(-100, 0, 0), (100, 0, 0), (100, 0, 200), (-100, 0, 200)], true=0x808080)
ent(w, "LINE", "GreyLines", true=0x808080); w.g(100, "AcDbLine")
w.g(10, -100.0); w.g(20, 0.0); w.g(30, 260.0); w.g(11, 100.0); w.g(21, 0.0); w.g(31, 260.0)
w.g(0, "ENDSEC")
w.g(0, "EOF")
open(os.path.join(out, "grey.dxf"), "w", newline="").write(w.text())
