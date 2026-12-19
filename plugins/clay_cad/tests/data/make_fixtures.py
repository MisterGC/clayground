# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes the DXF fixtures of this directory (#663):
#   python3 make_fixtures.py <this directory>
import sys, os
out = sys.argv[1]
H = [0x100]
def handle():
    H[0] += 1
    return format(H[0], 'X')

class W:
    def __init__(self): self.lines = []
    def g(self, code, value):
        self.lines.append(f"{code:>3}")
        if isinstance(value, float):
            v = repr(value)
        else:
            v = str(value)
        self.lines.append(v)
    def text(self, eol="\n"): return eol.join(self.lines) + eol

def header(w, insunits, extmin=None, extmax=None):
    w.g(0, "SECTION"); w.g(2, "HEADER")
    w.g(9, "$ACADVER"); w.g(1, "AC1027")
    if insunits is not None:
        w.g(9, "$INSUNITS"); w.g(70, insunits)
    if extmin:
        w.g(9, "$EXTMIN"); w.g(10, extmin[0]); w.g(20, extmin[1]); w.g(30, extmin[2])
        w.g(9, "$EXTMAX"); w.g(10, extmax[0]); w.g(20, extmax[1]); w.g(30, extmax[2])
    w.g(0, "ENDSEC")

def layers(w, specs):
    w.g(0, "SECTION"); w.g(2, "TABLES")
    w.g(0, "TABLE"); w.g(2, "LAYER"); w.g(5, handle()); w.g(70, len(specs))
    for name, aci, true in specs:
        w.g(0, "LAYER"); w.g(5, handle()); w.g(100, "AcDbSymbolTableRecord"); w.g(100, "AcDbLayerTableRecord")
        w.g(2, name); w.g(70, 0); w.g(62, aci)
        if true is not None: w.g(420, true)
        w.g(6, "Continuous")
    w.g(0, "ENDTAB")
    w.g(0, "ENDSEC")

def ent(w, kind, layer, aci=None, true=None, paper=False):
    w.g(0, kind); w.g(5, handle()); w.g(100, "AcDbEntity")
    if paper: w.g(67, 1)
    w.g(8, layer)
    if aci is not None: w.g(62, aci)
    if true is not None: w.g(420, true)

def mesh(w, layer, pts, faces, aci=None, level=0, edges=(), creases=None):
    ent(w, "MESH", layer, aci)
    w.g(100, "AcDbSubDMesh"); w.g(71, 2); w.g(72, 0); w.g(91, level)
    w.g(92, len(pts))
    for p in pts:
        w.g(10, float(p[0])); w.g(20, float(p[1])); w.g(30, float(p[2]))
    size = sum(len(f) + 1 for f in faces)
    w.g(93, size)
    for f in faces:
        w.g(90, len(f))
        for i in f: w.g(90, i)
    w.g(94, len(edges))
    for a, b in edges:
        w.g(90, a); w.g(90, b)
    cr = creases if creases is not None else [0.0] * len(edges)
    w.g(95, len(cr))
    for c in cr: w.g(140, float(c))
    w.g(90, 0)

def face3d(w, layer, corners, aci=None, true=None):
    ent(w, "3DFACE", layer, aci, true)
    w.g(100, "AcDbFace")
    for k, p in enumerate(corners):
        w.g(10 + k, float(p[0])); w.g(20 + k, float(p[1])); w.g(30 + k, float(p[2]))

VERTEX_SUBCLASS = {"AcDb2dPolyline": "AcDb2dVertex", "AcDb3dPolyline": "AcDb3dPolylineVertex",
                   "AcDbPolygonMesh": "AcDbPolygonMeshVertex"}

def polyline(w, layer, flags, vertices, aci=None, elevation=0.0, m=0, n=0, sub="AcDb2dPolyline"):
    ent(w, "POLYLINE", layer, aci)
    w.g(100, sub); w.g(66, 1)
    w.g(10, 0.0); w.g(20, 0.0); w.g(30, float(elevation))
    w.g(70, flags)
    if m: w.g(71, m); w.g(72, n)
    for v in vertices:
        w.g(0, "VERTEX"); w.g(5, handle()); w.g(100, "AcDbEntity"); w.g(8, layer)
        if sub == "AcDbPolyFaceMesh":
            w.g(100, "AcDbFaceRecord" if v.get("idx") else "AcDbVertex")
            if not v.get("idx"):
                w.g(100, "AcDbPolyFaceMeshVertex")
        else:
            w.g(100, "AcDbVertex"); w.g(100, VERTEX_SUBCLASS[sub])
        p = v.get("p", (0, 0, 0))
        w.g(10, float(p[0])); w.g(20, float(p[1])); w.g(30, float(p[2]))
        if v.get("bulge"): w.g(42, float(v["bulge"]))
        w.g(70, v.get("flags", 0))
        for k, i in enumerate(v.get("idx", [])): w.g(71 + k, i)
    w.g(0, "SEQEND"); w.g(5, handle()); w.g(100, "AcDbEntity"); w.g(8, layer)

def eof(w):
    w.g(0, "EOF")

# ---------------------------------------------------------------- meshes.dxf
# Survey-sized coordinates: a 32-bit float spaced 0.5 apart at 4.5e6 would
# lose the 0.125 of the small triangle unless the reader shifts to the centre.
OX, OY = 4500000.0, 5300000.0
w = W()
header(w, 4)
layers(w, [("0", 7, None), ("Body", 1, None), ("Glass", 5, 0x3366CC), ("Hidden", -3, None)])
w.g(0, "SECTION"); w.g(2, "ENTITIES")
cube = [(x, y, z) for z in (0, 10) for y in (0, 10) for x in (0, 10)]
cube = [(OX + x, OY + y, z) for x, y, z in cube]
cube_faces = [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]]
cube_edges = [(0, 1), (1, 3), (3, 2), (2, 0), (4, 5), (5, 7), (7, 6), (6, 4), (0, 4), (1, 5), (2, 6), (3, 7)]
mesh(w, "Body", cube, cube_faces, edges=cube_edges)
# A concave pentagon (a notch at the top) and a triangle, entity colour 3
penta = [(20, 0, 0), (30, 0, 0), (30, 10, 0), (25, 4, 0), (20, 10, 0), (25, -5, 0)]
penta = [(OX + x, OY + y, z) for x, y, z in penta]
mesh(w, "Glass", penta, [[0, 1, 2, 3, 4], [0, 5, 1]], aci=3)
# Subdivision level 2, read at level 0
tri = [(OX + 40, OY, 0), (OX + 40.125, OY, 0), (OX + 40, OY + 0.125, 0)]
mesh(w, "Body", tri, [[0, 1, 2]], level=2)
face3d(w, "Hidden", [(OX + 50, OY, 0), (OX + 52, OY, 0), (OX + 50, OY + 2, 0), (OX + 50, OY + 2, 0)])
face3d(w, "0", [(OX + 60, OY, 0), (OX + 62, OY, 0), (OX + 62, OY + 2, 0), (OX + 60, OY + 2, 0)], true=0xFF8000)
# Polyface: six points, a triangle and a quad with one hidden edge
pf = [(70, 0, 0), (72, 0, 0), (72, 2, 0), (70, 2, 0), (74, 0, 0), (74, 2, 0)]
verts = [{"p": (OX + x, OY + y, z), "flags": 192} for x, y, z in pf]
verts += [{"flags": 128, "idx": [1, 2, 4]}, {"flags": 128, "idx": [2, 5, 6, -3]}]
polyline(w, "Body", 64, verts, aci=30, sub="AcDbPolyFaceMesh")
# Polygon mesh 3 by 2: two quads
pm = [(80, 0, 0), (80, 2, 0), (82, 0, 1), (82, 2, 1), (84, 0, 0), (84, 2, 0)]
polyline(w, "Glass", 16, [{"p": (OX + x, OY + y, z), "flags": 64} for x, y, z in pm], m=3, n=2,
         sub="AcDbPolygonMesh")
w.g(0, "ENDSEC")
eof(w)
open(os.path.join(out, "meshes.dxf"), "w", newline="").write(w.text())

# -------------------------------------------------------------- linework.dxf
w = W()
header(w, 6, (-100.0, -100.0, 0.0), (100.0, 100.0, 0.0))
layers(w, [("0", 7, None), ("Walls", 2, None), ("Doors", 4, 0x00A0FF), ("Off", -1, None)])
w.g(0, "SECTION"); w.g(2, "ENTITIES")
ent(w, "LINE", "Walls"); w.g(100, "AcDbLine")
w.g(10, 0.0); w.g(20, 0.0); w.g(30, 0.0); w.g(11, 10.0); w.g(21, 0.0); w.g(31, 0.0)
# A closed square whose right side is a half circle bulging out to x = 6
ent(w, "LWPOLYLINE", "Doors"); w.g(100, "AcDbPolyline"); w.g(90, 4); w.g(70, 1)
for x, y, b in [(0, 0, 0), (4, 0, 1), (4, 4, 0), (0, 4, 0)]:
    w.g(10, float(x)); w.g(20, float(y))
    if b: w.g(42, float(b))
ent(w, "ARC", "Walls", aci=1); w.g(100, "AcDbCircle")
w.g(10, 20.0); w.g(20, 0.0); w.g(30, 0.0); w.g(40, 5.0); w.g(100, "AcDbArc"); w.g(50, 0.0); w.g(51, 90.0)
ent(w, "CIRCLE", "Off"); w.g(100, "AcDbCircle")
w.g(10, 30.0); w.g(20, 10.0); w.g(30, 0.0); w.g(40, 2.0)
# Seen from below: its object coordinate system mirrors x
ent(w, "CIRCLE", "Walls", true=0x123456); w.g(100, "AcDbCircle")
w.g(10, 5.0); w.g(20, 5.0); w.g(30, 0.0); w.g(40, 1.0)
w.g(210, 0.0); w.g(220, 0.0); w.g(230, -1.0)
# A 2D polyline at elevation 3: a clockwise half circle, then a straight piece
polyline(w, "Walls", 0, [{"p": (0, 10, 0), "bulge": -1}, {"p": (2, 10, 0)}, {"p": (2, 12, 0)}], elevation=3.0)
# A closed 3D polyline
polyline(w, "Doors", 9, [{"p": p, "flags": 32} for p in [(0, 0, 0), (1, 0, 1), (1, 1, 2)]], sub="AcDb3dPolyline")
# Colour BYBLOCK outside a block
ent(w, "LINE", "Walls", aci=0); w.g(100, "AcDbLine")
w.g(10, 0.0); w.g(20, -1.0); w.g(30, 0.0); w.g(11, 1.0); w.g(21, -1.0); w.g(31, 0.0)
# What the reader does not read
for t in ("Hello", "World"):
    ent(w, "TEXT", "0"); w.g(100, "AcDbText"); w.g(10, 0.0); w.g(20, 0.0); w.g(30, 0.0); w.g(40, 1.0); w.g(1, t)
ent(w, "INSERT", "0"); w.g(100, "AcDbBlockReference"); w.g(2, "Door"); w.g(10, 0.0); w.g(20, 0.0); w.g(30, 0.0)
ent(w, "LINE", "Walls", paper=True); w.g(100, "AcDbLine")
w.g(10, 0.0); w.g(20, 0.0); w.g(30, 0.0); w.g(11, 500.0); w.g(21, 0.0); w.g(31, 0.0)
w.g(0, "ENDSEC")
eof(w)
open(os.path.join(out, "linework.dxf"), "w", newline="").write(w.text())

# -------------------------------------------------------------- unitless.dxf
# No header, no tables, CRLF line ends: what a minimal writer produces
w = W()
w.g(0, "SECTION"); w.g(2, "ENTITIES")
ent(w, "LINE", "Sketch", aci=5); w.g(10, 1.0); w.g(20, 2.0); w.g(30, 0.0); w.g(11, 3.0); w.g(21, 4.0); w.g(31, 0.0)
w.g(0, "ENDSEC")
eof(w)
open(os.path.join(out, "unitless.dxf"), "w", newline="").write(w.text("\r\n"))

# --------------------------------------------------------- closed-meshes.dxf
# Polygon meshes closed in one and in both directions: the faces that wrap
# from the last row or column back to the first exist only through the flags
import math
w = W()
header(w, 6)
layers(w, [("0", 7, None), ("Tube", 3, None), ("Ring", 4, None)])
w.g(0, "SECTION"); w.g(2, "ENTITIES")
# A square tube, 2 by 2 and 3 high: two rows of four corners, closed in N
# (flag 32) only, so the fourth side exists only through the wrap
square = [(0, 0), (2, 0), (2, 2), (0, 2)]
tube = [{"p": (x, y, z), "flags": 64} for z in (0, 3) for x, y in square]
polyline(w, "Tube", 16 | 32, tube, m=2, n=4, sub="AcDbPolygonMesh")
# A torus of three rings of three points, closed in M (flag 1) and N
ring = []
for i in range(3):
    t = 2 * math.pi * i / 3
    for j in range(3):
        p = 2 * math.pi * j / 3
        rr = 10 + 3 * math.cos(p)
        ring.append({"p": (round(rr * math.cos(t), 6), round(rr * math.sin(t), 6),
                           round(3 * math.sin(p), 6)), "flags": 64})
polyline(w, "Ring", 16 | 1 | 32, ring, m=3, n=3, sub="AcDbPolygonMesh")
w.g(0, "ENDSEC")
eof(w)
open(os.path.join(out, "closed-meshes.dxf"), "w", newline="").write(w.text())

# ------------------------------------------------------------ dwg-source.dxf
# The DXF a DWG is made from with LibreDWG's dxf2dwg, for the dojo's
# conversion test (#665). dxf2dwg drops the meshes of the files above: it
# needs what a CAD program writes around them - a CLASSES entry for MESH,
# the block records of model and paper space, their blocks, an owner on
# every entity and a root dictionary. With those a MESH and a 3DFACE come
# back from dwg2dxf whole (LibreDWG 0.15).
H[0] = 0x20
MODEL, PAPER = "1F", "1E"
w = W()
w.g(0, "SECTION"); w.g(2, "HEADER")
w.g(9, "$ACADVER"); w.g(1, "AC1027"); w.g(9, "$HANDSEED"); w.g(5, "FFFF")
w.g(9, "$INSUNITS"); w.g(70, 4)
w.g(0, "ENDSEC")
w.g(0, "SECTION"); w.g(2, "CLASSES")
w.g(0, "CLASS"); w.g(1, "MESH"); w.g(2, "AcDbSubDMesh"); w.g(3, "ObjectDBX Classes")
w.g(90, 4095); w.g(91, 0); w.g(280, 0); w.g(281, 1)
w.g(0, "ENDSEC")
w.g(0, "SECTION"); w.g(2, "TABLES")
w.g(0, "TABLE"); w.g(2, "LTYPE"); w.g(5, "5"); w.g(330, 0); w.g(100, "AcDbSymbolTable"); w.g(70, 1)
w.g(0, "LTYPE"); w.g(5, "14"); w.g(330, "5"); w.g(100, "AcDbSymbolTableRecord")
w.g(100, "AcDbLinetypeTableRecord"); w.g(2, "Continuous"); w.g(70, 0); w.g(3, "Solid line")
w.g(72, 65); w.g(73, 0); w.g(40, 0.0)
w.g(0, "ENDTAB")
w.g(0, "TABLE"); w.g(2, "LAYER"); w.g(5, "2"); w.g(330, 0); w.g(100, "AcDbSymbolTable"); w.g(70, 3)
for hd, name, aci in [("10", "0", 7), ("11", "Body", 1), ("12", "Glass", 5)]:
    w.g(0, "LAYER"); w.g(5, hd); w.g(330, "2"); w.g(100, "AcDbSymbolTableRecord")
    w.g(100, "AcDbLayerTableRecord"); w.g(2, name); w.g(70, 0); w.g(62, aci); w.g(6, "Continuous")
w.g(0, "ENDTAB")
w.g(0, "TABLE"); w.g(2, "BLOCK_RECORD"); w.g(5, "1"); w.g(330, 0); w.g(100, "AcDbSymbolTable"); w.g(70, 2)
for hd, name in [(MODEL, "*Model_Space"), (PAPER, "*Paper_Space")]:
    w.g(0, "BLOCK_RECORD"); w.g(5, hd); w.g(330, "1"); w.g(100, "AcDbSymbolTableRecord")
    w.g(100, "AcDbBlockTableRecord"); w.g(2, name)
w.g(0, "ENDTAB")
w.g(0, "ENDSEC")
w.g(0, "SECTION"); w.g(2, "BLOCKS")
for record, name in [(MODEL, "*Model_Space"), (PAPER, "*Paper_Space")]:
    w.g(0, "BLOCK"); w.g(5, handle()); w.g(330, record); w.g(100, "AcDbEntity"); w.g(8, "0")
    w.g(100, "AcDbBlockBegin"); w.g(2, name); w.g(70, 0)
    w.g(10, 0.0); w.g(20, 0.0); w.g(30, 0.0); w.g(3, name); w.g(1, "")
    w.g(0, "ENDBLK"); w.g(5, handle()); w.g(330, record); w.g(100, "AcDbEntity"); w.g(8, "0")
    w.g(100, "AcDbBlockEnd")
w.g(0, "ENDSEC")
w.g(0, "SECTION"); w.g(2, "ENTITIES")
# A 100 mm cube as a MESH: 8 corners, 6 four-sided faces, 12 triangles
box = [(x, y, z) for z in (0, 100) for y in (0, 100) for x in (0, 100)]
w.g(0, "MESH"); w.g(5, handle()); w.g(330, MODEL); w.g(100, "AcDbEntity"); w.g(8, "Body")
w.g(100, "AcDbSubDMesh"); w.g(71, 2); w.g(72, 0); w.g(91, 0); w.g(92, len(box))
for p in box:
    w.g(10, float(p[0])); w.g(20, float(p[1])); w.g(30, float(p[2]))
w.g(93, sum(len(f) + 1 for f in cube_faces))
for f in cube_faces:
    w.g(90, len(f))
    for i in f: w.g(90, i)
w.g(94, 0); w.g(95, 0); w.g(90, 0)
# A pane beside it as a 3DFACE: two triangles
w.g(0, "3DFACE"); w.g(5, handle()); w.g(330, MODEL); w.g(100, "AcDbEntity"); w.g(8, "Glass")
w.g(100, "AcDbFace")
for k, p in enumerate([(150, 0, 0), (250, 0, 0), (250, 0, 100), (150, 0, 100)]):
    w.g(10 + k, float(p[0])); w.g(20 + k, float(p[1])); w.g(30 + k, float(p[2]))
w.g(0, "ENDSEC")
w.g(0, "SECTION"); w.g(2, "OBJECTS")
w.g(0, "DICTIONARY"); w.g(5, "C"); w.g(330, 0); w.g(100, "AcDbDictionary"); w.g(281, 1)
w.g(0, "ENDSEC")
eof(w)
open(os.path.join(out, "dwg-source.dxf"), "w", newline="").write(w.text())
