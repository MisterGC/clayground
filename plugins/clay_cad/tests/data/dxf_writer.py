# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes DXF files with blocks and solid bodies for the tests (#855), with
# what a CAD program puts around them: the block records, the owner of every
# entity, and the section at the end that holds the bodies' shapes.
import math


class Dxf:
    def __init__(self, insunits=4, version="AC1032", bodies_as="binary"):
        """bodies_as: "binary" as from DXF 2013 on, "nothing" as a converter
        writes them that loses their shape, "text" as before DXF 2013."""
        self.version, self.insunits, self.bodies_as = version, insunits, bodies_as
        self.layers = [("0", 7, None, 0)]
        self.blocks = []            # name, base, flags, entities, record handle, copy of
        self.records = {}
        self.bodies = []
        self.next = 0x100
        self.out = None
        self.model = Space(self, self.handle())
        self.paper = self.handle()

    def handle(self):
        self.next += 1
        return format(self.next, "X")

    def layer(self, name, aci=7, true=None, frozen=False):
        self.layers = [l for l in self.layers if l[0] != name]
        self.layers.append((name, aci, true, 1 if frozen else 0))

    def block(self, name, base=(0, 0, 0), flags=0, copy_of=None):
        space = Space(self, self.handle())
        self.records[name] = space.owner
        self.blocks.append((name, base, flags, space, copy_of))
        return space

    def text(self):
        out = []
        def g(code, value):
            out.append(f"{code:>3}")
            out.append(repr(value) if isinstance(value, float) else str(value))
        def section(name):
            g(0, "SECTION")
            g(2, name)
        section("HEADER")
        g(9, "$ACADVER"); g(1, self.version)
        g(9, "$HANDSEED"); g(5, "FFFFFF")
        g(9, "$INSUNITS"); g(70, self.insunits)
        g(0, "ENDSEC")
        section("TABLES")
        g(0, "TABLE"); g(2, "LAYER"); g(5, "2"); g(330, "0"); g(100, "AcDbSymbolTable")
        g(70, len(self.layers))
        for i, (name, aci, true, flags) in enumerate(self.layers):
            g(0, "LAYER"); g(5, format(0x40 + i, "X")); g(330, "2")
            g(100, "AcDbSymbolTableRecord"); g(100, "AcDbLayerTableRecord")
            g(2, name); g(70, flags); g(62, aci)
            if true is not None:
                g(420, true)
            g(6, "Continuous")
        g(0, "ENDTAB")
        g(0, "TABLE"); g(2, "APPID"); g(5, "9"); g(330, "0"); g(100, "AcDbSymbolTable"); g(70, 2)
        for i, name in enumerate(("ACAD", "AcDbBlockRepBTag")):
            g(0, "APPID"); g(5, format(0x20 + i, "X")); g(330, "9")
            g(100, "AcDbSymbolTableRecord"); g(100, "AcDbRegAppTableRecord"); g(2, name); g(70, 0)
        g(0, "ENDTAB")
        g(0, "TABLE"); g(2, "BLOCK_RECORD"); g(5, "1"); g(330, "0"); g(100, "AcDbSymbolTable")
        spaces = [("*Model_Space", (0, 0, 0), 0, self.model, None),
                  ("*Paper_Space", (0, 0, 0), 0, Space(self, self.paper), None)] + self.blocks
        g(70, len(spaces))
        for name, _, _, space, copy_of in spaces:
            g(0, "BLOCK_RECORD"); g(5, space.owner); g(330, "1")
            g(100, "AcDbSymbolTableRecord"); g(100, "AcDbBlockTableRecord"); g(2, name)
            if copy_of:
                g(1001, "AcDbBlockRepBTag"); g(1070, 1); g(1005, self.records[copy_of])
        g(0, "ENDTAB")
        g(0, "ENDSEC")
        section("BLOCKS")
        for name, base, flags, space, _ in spaces:
            g(0, "BLOCK"); g(5, self.handle()); g(330, space.owner); g(100, "AcDbEntity")
            g(8, "0"); g(100, "AcDbBlockBegin"); g(2, name); g(70, flags)
            g(10, float(base[0])); g(20, float(base[1])); g(30, float(base[2]))
            g(3, name); g(1, "")
            if not name.startswith("*Model"):
                out.extend(space.lines)
            g(0, "ENDBLK"); g(5, self.handle()); g(330, space.owner); g(100, "AcDbEntity")
            g(8, "0"); g(100, "AcDbBlockEnd")
        g(0, "ENDSEC")
        section("ENTITIES")
        out.extend(self.model.lines)
        g(0, "ENDSEC")
        section("OBJECTS")
        g(0, "DICTIONARY"); g(5, "C"); g(330, "0"); g(100, "AcDbDictionary"); g(281, 1)
        g(0, "ENDSEC")
        if self.bodies:
            section("ACDSDATA")
            g(70, 2); g(71, 2)
            g(0, "ACDSSCHEMA"); g(90, 0); g(1, "AcDb3DSolid_ASM_Data")
            g(2, "AcDbDs::ID"); g(280, 10); g(91, 8)
            g(2, "ASM_Data"); g(280, 15); g(91, 0)
            g(101, "ACDSRECORD"); g(95, 0); g(90, 2); g(2, "AcDbDs::TreatedAsObjectData")
            g(280, 1); g(291, 1)
            for handle, data in self.bodies:
                g(0, "ACDSRECORD"); g(90, 1)
                g(2, "AcDbDs::ID"); g(280, 10); g(320, handle)
                g(2, "ASM_Data"); g(280, 15); g(94, len(data))
                for i in range(0, len(data), 127):
                    g(310, data[i:i + 127].hex().upper())
            g(0, "ENDSEC")
        g(0, "EOF")
        return "\n".join(out) + "\n"

    def save(self, path):
        with open(path, "w", newline="", encoding="utf-8") as f:
            f.write(self.text())


class Space:
    """Model space or a block: what its entities are written into."""
    def __init__(self, dxf, owner):
        self.dxf, self.owner, self.lines = dxf, owner, []

    def g(self, code, value):
        self.lines.append(f"{code:>3}")
        self.lines.append(repr(value) if isinstance(value, float) else str(value))

    def entity(self, kind, layer, aci=None, true=None, paper=False, owner=None):
        handle = self.dxf.handle()
        self.g(0, kind); self.g(5, handle); self.g(330, owner or self.owner)
        self.g(100, "AcDbEntity")
        if paper:
            self.g(67, 1)
        self.g(8, layer)
        if aci is not None:
            self.g(62, aci)
        if true is not None:
            self.g(420, true)
        return handle

    def point(self, code, p):
        for k, x in enumerate(p):
            self.g(code + 10 * k, float(x))

    def line(self, layer, a, b, **how):
        handle = self.entity("LINE", layer, **how)
        self.g(100, "AcDbLine")
        self.point(10, a)
        self.point(11, b)
        return handle

    def circle(self, layer, centre, radius, **how):
        handle = self.entity("CIRCLE", layer, **how)
        self.g(100, "AcDbCircle")
        self.point(10, centre)
        self.g(40, float(radius))
        return handle

    def triangle(self, layer, a, b, c, **how):
        handle = self.entity("3DFACE", layer, **how)
        self.g(100, "AcDbFace")
        for k, p in enumerate((a, b, c, c)):
            self.point(10 + k, p)
        return handle

    def point_at(self, layer, p, **how):
        handle = self.entity("POINT", layer, **how)
        self.g(100, "AcDbPoint")
        self.point(10, p)
        return handle

    def note(self, layer, text, **how):
        handle = self.entity("TEXT", layer, **how)
        self.g(100, "AcDbText")
        self.point(10, (0, 0, 0))
        self.g(40, 1.0)
        self.g(1, text)
        self.g(100, "AcDbText")
        return handle

    def definition(self, layer, tag, default=""):
        handle = self.entity("ATTDEF", layer)
        self.g(100, "AcDbText")
        self.point(10, (0, 0, 0))
        self.g(40, 1.0); self.g(1, default)
        self.g(100, "AcDbAttributeDefinition")
        self.g(3, tag); self.g(2, tag); self.g(70, 0)
        return handle

    def insert(self, layer, name, at=(0, 0, 0), scale=(1, 1, 1), angle=0.0, normal=None,
               columns=1, rows=1, steps=(0, 0), attributes=(), **how):
        """`at` is where the block's zero point comes to stand. With a
        `normal` that is its z axis; the file then wants the place, the angle
        and the rows in the axes that belong to it."""
        if normal:
            ax, ay, az = axes_of(normal)
            at = tuple(sum(a * b for a, b in zip(at, axis)) for axis in (ax, ay, az))
        handle = self.entity("INSERT", layer, **how)
        self.g(100, "AcDbMInsertBlock" if columns * rows > 1 else "AcDbBlockReference")
        if attributes:
            self.g(66, 1)
        self.g(2, name)
        self.point(10, at)
        for k, s in enumerate(scale):
            if s != 1:
                self.g(41 + k, float(s))
        if angle:
            self.g(50, float(angle))
        if columns * rows > 1:
            self.g(70, columns); self.g(71, rows)
            self.g(44, float(steps[0])); self.g(45, float(steps[1]))
        if normal:
            self.point(210, normal)
        for tag, value in attributes:
            self.entity("ATTRIB", layer, owner=handle)
            self.g(100, "AcDbText")
            self.point(10, at)
            self.g(40, 1.0); self.g(1, value)
            self.g(100, "AcDbAttribute")
            self.g(2, tag); self.g(70, 0)
        if attributes:
            self.entity("SEQEND", layer, owner=handle)
        return handle

    def solid(self, layer, body, kind="3DSOLID", data=None, **how):
        """`data` in place of the body's own, for a damaged one."""
        handle = self.entity(kind, layer, **how)
        self.g(100, "AcDbModelerGeometry")
        if self.dxf.bodies_as == "text":
            self.g(70, 1); self.g(1, "400 0 1 0")
        else:
            self.g(290, 1)
            self.g(2, "{00000000-0000-0000-0000-" + handle.rjust(12, "0") + "}")
            if self.dxf.bodies_as == "binary":
                self.dxf.bodies.append((handle, body.sab() if data is None else data))
        if kind == "3DSOLID":
            self.g(100, "AcDb3dSolid"); self.g(350, 0)
        return handle


def axes_of(normal):
    """The axes the DXF reference gives an entity with this extrusion."""
    def unit(v):
        l = math.sqrt(sum(x * x for x in v))
        return tuple(x / l for x in v)
    def cross(a, b):
        return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
    az = unit(normal)
    near = abs(az[0]) < 1 / 64 and abs(az[1]) < 1 / 64
    ax = unit(cross((0, 1, 0) if near else (0, 0, 1), az))
    return ax, cross(az, ax), az
