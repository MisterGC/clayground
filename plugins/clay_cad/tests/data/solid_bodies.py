# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Solid bodies for the tests, written the way a CAD program stores them (#855):
# the exact faces of a body, its edges and corners, as the records of a SAB
# file. Every body here is made up, with a volume and an area that can be
# calculated. make_solids.py and make_plant.py put them into DXF files.
#
# A face lies to the left of its outlines, seen from outside. Body.sab()
# refuses a body in which an edge is not used once each way.
import math
import struct


def add(a, b): return tuple(x + y for x, y in zip(a, b))
def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def mul(a, k): return tuple(x * k for x in a)
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a): return mul(a, 1 / math.sqrt(dot(a, a)))


# ---------------------------------------------------------------- tokens
def t_int(v): return struct.pack("<Bi", 4, v)
def t_real(v): return struct.pack("<Bd", 6, v)
def t_text(s): return struct.pack("<BB", 7, len(s)) + s.encode()
def t_long_text(s): return struct.pack("<BI", 18, len(s)) + s.encode()
def t_flag(v): return bytes([10 if v else 11])
def t_ref(v): return struct.pack("<Bi", 12, v)
def t_place(p): return struct.pack("<B3d", 19, *p)
def t_dir(p): return struct.pack("<B3d", 20, *p)
def t_enum(v): return struct.pack("<Bi", 21, v)
def t_name(s):
    parts = s.split("-")
    out = b"".join(struct.pack("<BB", 14, len(p)) + p.encode() for p in parts[:-1])
    return out + struct.pack("<BB", 13, len(parts[-1])) + parts[-1].encode()
OPEN, CLOSE, END = b"\x0f", b"\x10", b"\x11"
INFINITE = t_flag(False)


# ---------------------------------------------------------------- curves
class Line:
    def __init__(self, a, b): self.a, self.d = a, norm(sub(b, a))
    def record(self):
        return "straight-curve", t_place(self.a) + t_dir(self.d) + INFINITE * 2


class Circle:
    """Anticlockwise around `axis`, from the end of `major`."""
    def __init__(self, centre, axis, major, ratio=1.0):
        self.c, self.n, self.m, self.ratio = centre, norm(axis), major, ratio
    def at(self, t):
        return add(self.c, add(mul(self.m, math.cos(t)),
                               mul(cross(self.n, self.m), self.ratio * math.sin(t))))
    def record(self):
        return "ellipse-curve", (t_place(self.c) + t_dir(self.n) + t_dir(self.m)
                                 + t_real(self.ratio) + INFINITE * 2)


class Spline:
    """A curve where two surfaces meet: cubic pieces through f(t), t0..t1,
    with its slope df(t). `ref` writes it as the number of an earlier one."""
    def __init__(self, f, df, t0, t1, pieces, backwards=False, ref=None, rational=False,
                 inner=False):
        self.knots = [t0 + (t1 - t0) * k / pieces for k in range(pieces + 1)]
        h = (t1 - t0) / pieces
        self.points = [f(t0)]
        for a, b in zip(self.knots, self.knots[1:]):
            self.points.append(add(f(a), mul(df(a), h / 3)))
            self.points.append(sub(f(b), mul(df(b), h / 3)))
        self.points.append(f(t1))
        self.backwards, self.ref, self.rational, self.inner = backwards, ref, rational, inner
    def record(self):
        out = t_flag(self.backwards) + OPEN
        if self.ref is not None:
            return "intcurve-curve", out + t_name("ref") + t_int(self.ref) + CLOSE + INFINITE * 2
        out += t_name("surfintcur") + t_enum(0)
        out += t_text("nurbs" if self.rational else "nubs") + t_int(3) + t_enum(0)
        out += t_int(len(self.knots))
        for i, k in enumerate(self.knots):
            out += t_real(k) + t_int(3 if i in (0, len(self.knots) - 1) else 2)
        for p in self.points:
            out += b"".join(t_real(x) for x in p)
            if self.rational:
                out += t_real(1.0)
        out += t_real(0.0)
        # What the curve was made from follows; a part within the part
        # counts for the numbers that "ref" uses
        if self.inner:
            out += OPEN + t_name("exactcur") + t_enum(0) + CLOSE
        return "intcurve-curve", out + CLOSE + INFINITE * 2


# -------------------------------------------------------------- surfaces
def plane(p, n):
    n = norm(n)
    u = norm(cross((1, 0, 0) if abs(n[0]) < 0.9 else (0, 1, 0), n))
    return "plane-surface", t_place(p) + t_dir(n) + t_dir(u) + t_flag(False) + INFINITE * 4


def cone(p, axis, major, ratio=1.0, angle=0.0, limits=None):
    """A cylinder, or with an angle a cone that widens along the axis.
    `limits` says from where to where its ellipse goes round."""
    around = (b"".join(t_flag(True) + t_real(x) for x in limits) if limits else INFINITE * 2)
    return "cone-surface", (t_place(p) + t_dir(norm(axis)) + t_dir(major) + t_real(ratio)
                            + around + t_real(math.sin(angle)) + t_real(math.cos(angle))
                            + t_real(math.sqrt(dot(major, major))) + t_flag(False) + INFINITE * 4)


def sphere(c, r, u=(1, 0, 0), pole=(0, 0, 1)):
    return "sphere-surface", (t_place(c) + t_real(r) + t_dir(u) + t_dir(pole) + t_flag(False)
                              + INFINITE * 4)


def torus(c, axis, ring, tube, u=None):
    axis = norm(axis)
    u = u or norm(cross((1, 0, 0) if abs(axis[0]) < 0.9 else (0, 1, 0), axis))
    return "torus-surface", (t_place(c) + t_dir(axis) + t_real(ring) + t_real(tube) + t_dir(u)
                             + t_flag(False) + INFINITE * 4)


def freeform():
    return "spline-surface", (t_flag(False) + OPEN + t_name("exactsur") + t_enum(0)
                              + t_text("nubs") + t_int(1) + t_int(1) + t_enum(0) + t_enum(0)
                              + CLOSE + INFINITE * 4)


# ------------------------------------------------------------------ body
class Body:
    def __init__(self, transform=None):
        self.corners, self.edges, self.faces = [], [], []
        self.transform = transform

    def corner(self, p):
        for i, q in enumerate(self.corners):
            if math.dist(p, q) < 1e-9:
                return i
        self.corners.append(tuple(float(x) for x in p))
        return len(self.corners) - 1

    def edge(self, curve, a, b, backwards=False):
        """From a to b; `backwards` when the curve runs the other way."""
        self.edges.append((curve, self.corner(a), self.corner(b), backwards))
        return len(self.edges) - 1

    def line(self, a, b): return self.edge(Line(a, b), a, b)
    def circle(self, centre, axis, major, ratio=1.0):
        c = Circle(centre, axis, major, ratio)
        return self.edge(c, c.at(0), c.at(0))

    def face(self, surface, outlines, against=False):
        """`against`: outside is the side the surface turns its back to.
        An outline is a list of edges, ~e for one that runs backwards."""
        self.faces.append((surface, outlines, against))

    def polygon(self, points, normal, edges):
        """A flat face through corner points, its edges shared by `edges`."""
        outline = []
        for a, b in zip(points, points[1:] + points[:1]):
            key, turned = (self.corner(a), self.corner(b)), (self.corner(b), self.corner(a))
            if turned in edges:
                outline.append(~edges[turned])
            else:
                if key not in edges:
                    edges[key] = self.line(a, b)
                outline.append(edges[key])
        return outline

    def sab(self, check=True, version=21800, signature=b"ACIS BinaryFile"):
        used = {}
        for _, outlines, _ in self.faces:
            for o in outlines:
                for e in o:
                    used[e] = used.get(e, 0) + 1
        if check:
            for e in range(len(self.edges)):
                curve, a, b, _ = self.edges[e]
                if curve is None:
                    continue
                if used.get(e, 0) != 1 or used.get(~e, 0) != 1:
                    raise ValueError(f"edge {e} is used {used.get(e, 0)} and {used.get(~e, 0)} times")
        # Records are numbered in the order they are written, so the numbers
        # are given first and the contents filled in after
        records = [("asmheader", None)]
        def new(kind):
            records.append((kind, None))
            return len(records) - 1
        body, lump, shell = new("body"), new("lump"), new("shell")
        transform = new("transform") if self.transform else -1
        faces = [new("face") for _ in self.faces]
        surfaces = [new(s[0]) for s, _, _ in self.faces]
        loops = [[new("loop") for _ in o] for _, o, _ in self.faces]
        coedges = [[[new("coedge") for _ in l] for l in o] for _, o, _ in self.faces]
        edges = [new("edge") for _ in self.edges]
        curves = [new(c.record()[0]) if c else -1 for c, _, _, _ in self.edges]
        corners = [new("vertex") for _ in self.corners]
        points = [new("point") for _ in self.corners]
        partner = {}
        for f, (_, outlines, _) in enumerate(self.faces):
            for l, o in enumerate(outlines):
                for k, e in enumerate(o):
                    partner[e] = coedges[f][l][k]
        common = t_ref(-1) + t_int(-1) + t_ref(-1)
        def put(i, data): records[i] = (records[i][0], common + data)
        records[0] = ("asmheader", t_ref(-1) + t_int(-1) + t_text("208.0.4.7009"))
        put(body, t_ref(lump) + t_ref(-1) + t_ref(transform))
        put(lump, t_ref(-1) + t_ref(shell) + t_ref(body))
        put(shell, t_ref(-1) + t_ref(-1) + t_ref(faces[0]) + t_ref(-1) + t_ref(lump))
        if self.transform:
            m, move, scale = self.transform
            numbers = [x for row in m for x in row] + list(move) + [scale]
            text = " ".join(repr(float(x)) for x in numbers) + " rotate no_reflect no_shear "
            records[transform] = ("transform", t_ref(-1) + t_int(-1) + t_long_text(text))
        for f, (surface, outlines, against) in enumerate(self.faces):
            put(faces[f], t_ref(faces[f + 1] if f + 1 < len(faces) else -1)
                + t_ref(loops[f][0] if outlines else -1) + t_ref(shell) + t_ref(-1)
                + t_ref(surfaces[f]) + t_flag(against) + t_flag(False))
            put(surfaces[f], surface[1])
            for l, o in enumerate(outlines):
                put(loops[f][l], t_ref(loops[f][l + 1] if l + 1 < len(outlines) else -1)
                    + t_ref(coedges[f][l][0]) + t_ref(faces[f]))
                for k, e in enumerate(o):
                    put(coedges[f][l][k], t_ref(coedges[f][l][(k + 1) % len(o)])
                        + t_ref(coedges[f][l][k - 1]) + t_ref(partner.get(~e, -1))
                        + t_ref(edges[e if e >= 0 else ~e]) + t_flag(e < 0) + t_ref(loops[f][l])
                        + t_int(0) + t_ref(-1))
        for i, (curve, a, b, backwards) in enumerate(self.edges):
            owner = partner.get(i, partner.get(~i, -1))
            put(edges[i], t_ref(corners[a]) + t_real(0.0) + t_ref(corners[b]) + t_real(1.0)
                + t_ref(owner) + t_ref(curves[i]) + t_flag(backwards) + t_text("unknown"))
            if curve:
                put(curves[i], curve.record()[1])
        for i, p in enumerate(self.corners):
            owner = next((edges[e] for e, (_, a, b, _) in enumerate(self.edges) if i in (a, b)), -1)
            put(corners[i], t_ref(owner) + t_int(2) + t_ref(points[i]))
            put(points[i], t_place(p))
        out = [signature, struct.pack("<4i", version, 0, 2, 12), t_text("Clayground test bodies"),
               t_text("ACIS 218.00 NT"), t_text("Fri Jan  1 12:00:00 2027"), t_real(1.0),
               t_real(1e-6), t_real(1e-10)]
        for kind, data in records:
            out.append(t_name(kind) + data + END)
        out.append(b"\x0e\x03End\x0e\x02of\x0e\x03ASM\x0d\x04data")
        return b"".join(out)


X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)


def turned(axis, angle, move=(0, 0, 0), scale=1.0):
    """The placement of a body: turned around an axis, scaled, moved."""
    a = norm(axis)
    c, s = math.cos(angle), math.sin(angle)
    def turn(v):
        return add(mul(v, c), add(mul(cross(a, v), s), mul(a, dot(a, v) * (1 - c))))
    return [turn(X), turn(Y), turn(Z)], move, scale


# ---------------------------------------------------------- flat bodies
def prism(outline, height, holes=(), transform=None):
    """An outline (x, y), anticlockwise, pulled up; holes are polygons,
    anticlockwise too, or (x, y, radius) for a round one."""
    b = Body(transform)
    edges = {}
    top, bottom = [], []
    rings = [(list(outline), False)] + [(list(h), True) for h in holes if len(h) != 3
                                        or not isinstance(h[0], (int, float))]
    for points, hole in rings:
        low = [(x, y, 0.0) for x, y in points]
        high = [(x, y, float(height)) for x, y in points]
        if hole:
            low.reverse()
            high.reverse()
        bottom.append(b.polygon(low[::-1], (0, 0, -1), edges))
        top.append(b.polygon(high, Z, edges))
        for i in range(len(low)):
            j = (i + 1) % len(low)
            side = [low[i], low[j], high[j], high[i]]
            b.face(plane(low[i], cross(sub(low[j], low[i]), Z)), [b.polygon(side, None, edges)])
    for h in holes:
        if len(h) == 3 and isinstance(h[0], (int, float)):
            x, y, r = h
            c0 = b.circle((x, y, 0), Z, (r, 0, 0))
            c1 = b.circle((x, y, height), Z, (r, 0, 0))
            bottom.append([c0])
            top.append([~c1])
            b.face(cone((x, y, 0), Z, (r, 0, 0)), [[~c0], [c1]], against=True)
    # One of the two with its normal turned inwards, as CAD programs write it
    b.face(plane((0, 0, 0), Z), bottom, against=True)
    b.face(plane((0, 0, height), Z), top)
    return b


def box(x, y, z, transform=None):
    return prism([(0, 0), (x, 0), (x, y), (0, y)], z, transform=transform)


# --------------------------------------------------------- round bodies
def rod(r, h, r2=None, ratio=1.0, seam=False, transform=None):
    """A cylinder, or with a second radius at the top a cut-off cone. With
    `seam` its side has a single outline that goes up and down one line."""
    r2 = r if r2 is None else r2
    b = Body(transform)
    low = b.circle((0, 0, 0), Z, (r, 0, 0), ratio)
    high = b.circle((0, 0, h), Z, (r2, 0, 0), ratio)
    side = cone((0, 0, 0), Z, (r, 0, 0), ratio, math.atan2(r2 - r, h))
    if seam:
        up = b.line((r, 0, 0), (r2, 0, h))
        b.face(side, [[low, up, ~high, ~up]])
    else:
        b.face(side, [[low], [~high]])
    b.face(plane((0, 0, 0), (0, 0, -1)), [[~low]])
    b.face(plane((0, 0, h), Z), [[high]])
    return b


def pointed(r, h, tip_outline=True, transform=None):
    """A cone up to its tip, with or without an outline of one point there."""
    b = Body(transform)
    low = b.circle((0, 0, 0), Z, (r, 0, 0))
    outlines = [[low]]
    if tip_outline:
        outlines.append([b.edge(None, (0, 0, h), (0, 0, h))])
    b.face(cone((0, 0, 0), Z, (r, 0, 0), 1.0, math.atan2(-r, h)), outlines)
    b.face(plane((0, 0, 0), Z), [[~low]], against=True)
    return b


def slit_cone(r, h, r2, transform=None):
    """A cut-off cone stored by a circle a fiftieth as wide, far below it,
    and with a slit there and back in its side."""
    b = Body(transform)
    low = b.circle((0, 0, 0), Z, (r, 0, 0))
    high = b.circle((0, 0, h), Z, (r2, 0, 0))
    grow = (r2 - r) / h
    small = r / 50
    at = (small - r) / grow
    slit = b.line((r + grow * h / 4, 0, h / 4), (r + grow * h / 2, 0, h / 2))
    b.face(cone((0, 0, at), Z, (small, 0, 0), 1.0, math.atan(grow)),
           [[low], [~high], [slit, ~slit]])
    b.face(plane((0, 0, 0), (0, 0, -1)), [[~low]])
    b.face(plane((0, 0, h), Z), [[high]])
    return b


def half_cone(r, h, transform=None, tip_edge=False):
    """A pointed cone cut through its axis: its side runs through the tip,
    with `tip_edge` along an edge of one point there."""
    b = Body(transform)
    tip = (0, 0, h)
    arc = b.edge(Circle((0, 0, 0), Z, (r, 0, 0)), (r, 0, 0), (-r, 0, 0))
    left, right = b.line((-r, 0, 0), tip), b.line(tip, (r, 0, 0))
    base = b.line((-r, 0, 0), (r, 0, 0))
    b.face(cone((0, 0, 0), Z, (r, 0, 0), 1.0, math.atan2(-r, h)), [[arc, left] + ([b.edge(None, tip, tip)] if tip_edge else []) + [right]])
    b.face(plane((0, 0, 0), Z), [[~arc, ~base]], against=True)
    b.face(plane((0, 0, 0), (0, -1, 0)), [[base, ~right, ~left]])
    return b


def tube(r, inner, h, transform=None, start=0.0):
    """A straight pipe; `start` turns where its inner circles begin."""
    b = Body(transform)
    m = (inner * math.cos(start), inner * math.sin(start), 0)
    c0, c1 = b.circle((0, 0, 0), Z, (r, 0, 0)), b.circle((0, 0, h), Z, (r, 0, 0))
    i0, i1 = b.circle((0, 0, 0), Z, m), b.circle((0, 0, h), Z, m)
    b.face(cone((0, 0, 0), Z, (r, 0, 0)), [[c0], [~c1]])
    b.face(cone((0, 0, 0), Z, (inner, 0, 0)), [[~i0], [i1]], against=True)
    b.face(plane((0, 0, 0), (0, 0, -1)), [[~c0], [i0]])
    b.face(plane((0, 0, h), Z), [[c1], [~i1]])
    return b


def half_tube(r, inner, h, transform=None):
    """A pipe cut lengthwise, so its round faces have straight edges too."""
    b = Body(transform)
    def p(rad, sign, z): return (sign * rad, 0, z)
    arcs = {}
    for z in (0, h):
        for rad in (r, inner):
            # The upper outer arc is stored against the way it is used
            back = z == h and rad == r
            c = Circle((0, 0, z), (0, 0, -1) if back else Z, (rad, 0, 0))
            arcs[z, rad] = b.edge(c, p(rad, 1, z), p(rad, -1, z), backwards=back)
    up = {(rad, s): b.line(p(rad, s, 0), p(rad, s, h)) for rad in (r, inner) for s in (1, -1)}
    ends = {(z, s): b.line(p(inner, s, z), p(r, s, z)) for z in (0, h) for s in (1, -1)}
    b.face(cone((0, 0, 0), Z, (r, 0, 0), limits=(0.0, math.pi)), [[arcs[0, r], up[r, -1], ~arcs[h, r], ~up[r, 1]]])
    b.face(cone((0, 0, 0), Z, (inner, 0, 0)),
           [[~arcs[0, inner], up[inner, 1], arcs[h, inner], ~up[inner, -1]]], against=True)
    b.face(plane((0, 0, 0), (0, 0, -1)), [[~arcs[0, r], ~ends[0, 1], arcs[0, inner], ends[0, -1]]])
    b.face(plane((0, 0, h), Z), [[arcs[h, r], ~ends[h, -1], ~arcs[h, inner], ends[h, 1]]])
    b.face(plane((0, 0, 0), (0, -1, 0)), [[ends[0, 1], up[r, 1], ~ends[h, 1], ~up[inner, 1]]])
    b.face(plane((0, 0, 0), (0, -1, 0)), [[~ends[0, -1], up[inner, -1], ends[h, -1], ~up[r, -1]]])
    return b


def flange(r, bore, h, bolts, circle, hole, hub=0.0, hub_h=0.0, transform=None):
    """A disc with a bore and a ring of bolt holes, and with a neck that
    narrows when `hub` is given."""
    b = Body(transform)
    c0, c1 = b.circle((0, 0, 0), Z, (r, 0, 0)), b.circle((0, 0, h), Z, (r, 0, 0))
    b.face(cone((0, 0, 0), Z, (r, 0, 0)), [[c0], [~c1]])
    low, high = [[~c0]], [[c1]]
    for k in range(bolts):
        a = 2 * math.pi * k / bolts
        x, y = circle * math.cos(a), circle * math.sin(a)
        h0, h1 = b.circle((x, y, 0), Z, (hole, 0, 0)), b.circle((x, y, h), Z, (hole, 0, 0))
        b.face(cone((x, y, 0), Z, (hole, 0, 0)), [[~h0], [h1]], against=True)
        low.append([h0])
        high.append([~h1])
    top = h + hub_h
    i0, i1 = b.circle((0, 0, 0), Z, (bore, 0, 0)), b.circle((0, 0, top), Z, (bore, 0, 0))
    b.face(cone((0, 0, 0), Z, (bore, 0, 0)), [[~i0], [i1]], against=True)
    low.append([i0])
    if hub:
        wall = (hub + bore) / 2
        n0, n1 = b.circle((0, 0, h), Z, (hub, 0, 0)), b.circle((0, 0, top), Z, (wall, 0, 0))
        b.face(cone((0, 0, h), Z, (hub, 0, 0), 1.0, math.atan2(wall - hub, hub_h)),
               [[n0], [~n1]])
        high.append([~n0])
        b.face(plane((0, 0, top), Z), [[n1], [~i1]])
    else:
        high.append([~i1])
    b.face(plane((0, 0, 0), (0, 0, -1)), low)
    b.face(plane((0, 0, h), Z), high)
    return b


def elbow(ring, r, inner, angle=math.pi / 2, transform=None):
    """A bent pipe: from (ring, 0, 0) around the z axis by `angle`."""
    b = Body(transform)
    def end(a, rad):
        return b.circle((ring * math.cos(a), ring * math.sin(a), 0),
                        (-math.sin(a), math.cos(a), 0), (rad * math.cos(a), rad * math.sin(a), 0))
    o0, o1 = end(0, r), end(angle, r)
    first, last = [[~o0]], [[o1]]
    b.face(torus((0, 0, 0), Z, ring, r), [[o0], [~o1]])
    if inner:
        i0, i1 = end(0, inner), end(angle, inner)
        b.face(torus((0, 0, 0), Z, ring, inner), [[~i0], [i1]], against=True)
        first.append([i0])
        last.append([~i1])
    b.face(plane((ring, 0, 0), (0, -1, 0)), first)
    b.face(plane((ring * math.cos(angle), ring * math.sin(angle), 0),
                 (-math.sin(angle), math.cos(angle), 0)), last)
    return b


def ring(big, r, transform=None):
    b = Body(transform)
    b.face(torus((0, 0, 0), Z, big, r), [])
    return b


def ball(r, transform=None, hollow=0.0):
    b = Body(transform)
    b.face(sphere((0, 0, 0), r), [])
    if hollow:
        # A negative radius turns the outside of a sphere inwards
        b.face(sphere((0, 0, 0), -hollow), [])
    return b


def spindle(ring, tube, transform=None, cut=None):
    """A ring whose tube is wider than its middle: an apple, with `ring`
    below 0 a lemon. `cut` takes off what is above that height."""
    b = Body(transform)
    side = torus((0, 0, 0), Z, ring, tube)
    if cut is None:
        b.face(side, [])
    else:
        r = ring + math.sqrt(tube * tube - cut * cut)
        c = b.circle((0, 0, cut), Z, (r, 0, 0))
        b.face(side, [[~c]])
        b.face(plane((0, 0, cut), Z), [[c]])
    return b


def fillet(ring, tube, angle, transform=None):
    """A wedge of a quarter ring, as where a rounded edge turns a corner: its
    round face is a patch between four arcs that begins at the angle 0."""
    b = Body(transform)
    def at(a, rad, z): return (rad * math.cos(a), rad * math.sin(a), z)
    ends = []
    for a in (0.0, angle):
        m = at(a, ring, 0)
        out, up = at(a, ring + tube, 0), at(a, ring, tube)
        arc = b.edge(Circle(m, cross(sub(out, m), Z), sub(out, m)), out, up)
        ends.append((m, out, up, arc))
    (m0, o0, u0, a0), (m1, o1, u1, a1) = ends
    def round_(rad, z, p, q): return b.edge(Circle((0, 0, z), Z, (rad, 0, 0)), p, q)
    outer, top = round_(ring + tube, 0, o0, o1), round_(ring, tube, u0, u1)
    inner = round_(ring, 0, m0, m1)
    up0, up1 = b.line(m0, u0), b.line(m1, u1)
    in0, in1 = b.line(m0, o0), b.line(m1, o1)
    b.face(torus((0, 0, 0), Z, ring, tube), [[outer, a1, ~top, ~a0]])
    b.face(plane((0, 0, 0), (0, 0, -1)), [[inner, in1, ~outer, ~in0]])
    b.face(cone((0, 0, 0), Z, (ring, 0, 0)), [[up0, top, ~up1, ~inner]], against=True)
    b.face(plane(m0, (0, -1, 0)), [[in0, a0, ~up0]])
    b.face(plane(m1, (-math.sin(angle), math.cos(angle), 0)), [[up1, ~a1, ~in1]])
    return b


def loose_wedge(x, y, z, transform=None):
    """Half a box, its flat faces stored with planes that lean and lie a
    little beside their corners."""
    b = prism([(0, 0), (x, 0), (0, y)], z, transform=transform)
    for i, (surface, outlines, against) in enumerate(b.faces):
        e = outlines[0][0]
        p = b.corners[b.edges[e if e >= 0 else ~e][1]]
        n = [(0, -1, 0), norm((y, x, 0)), (-1, 0, 0), Z, Z][i]
        b.faces[i] = (plane(add(p, mul(n, 0.02)), add(n, (0.01, -0.012, 0.011))), outlines, against)
    return b


def dome(r, h, transform=None):
    """A tank: a cylinder with half a ball on it."""
    b = Body(transform)
    c0, c1 = b.circle((0, 0, 0), Z, (r, 0, 0)), b.circle((0, 0, h), Z, (r, 0, 0))
    b.face(cone((0, 0, 0), Z, (r, 0, 0)), [[c0], [~c1]])
    b.face(sphere((0, 0, h), r, pole=X), [[c1]])
    b.face(plane((0, 0, 0), (0, 0, -1)), [[~c0]])
    return b


def bead(r, bore, transform=None):
    """A ball with a hole drilled through it."""
    b = Body(transform)
    z = math.sqrt(r * r - bore * bore)
    c0, c1 = b.circle((0, 0, -z), Z, (bore, 0, 0)), b.circle((0, 0, z), Z, (bore, 0, 0))
    b.face(sphere((0, 0, 0), r), [[c0], [~c1]])
    b.face(cone((0, 0, 0), Z, (bore, 0, 0)), [[~c0], [c1]], against=True)
    return b


def knob(r, round_, h, transform=None):
    """A cylinder whose upper rim is rounded: a quarter of a ring's tube."""
    b = Body(transform)
    c0 = b.circle((0, 0, 0), Z, (r, 0, 0))
    c1 = b.circle((0, 0, h - round_), Z, (r, 0, 0))
    c2 = b.circle((0, 0, h), Z, (r - round_, 0, 0))
    b.face(plane((0, 0, 0), (0, 0, -1)), [[~c0]])
    b.face(cone((0, 0, 0), Z, (r, 0, 0)), [[c0], [~c1]])
    b.face(torus((0, 0, h - round_), Z, r - round_, round_), [[c1], [~c2]])
    b.face(plane((0, 0, h), Z), [[c2]])
    return b


def rounded_box(x, y, z, r, transform=None):
    """A box with every edge and corner rounded: flat faces, quarters of a
    cylinder and eighths of a sphere."""
    b = Body(transform)
    size = (x, y, z)
    axes = (X, Y, Z)
    def corner(signs, axis):
        # Where the flat face across `axis` ends, next to the box's corner
        return tuple((1 if s > 0 else 0) * n - s * (0 if k == axis else r)
                     for k, (s, n) in enumerate(zip(signs, size)))
    def middle(signs):
        return tuple((1 if s > 0 else 0) * n - s * r for s, n in zip(signs, size))
    lines, arcs = {}, {}
    def line(axis, along, signs):
        # On the face across `axis`, the edge that runs in `along`
        low, high = list(signs), list(signs)
        low[along], high[along] = -1, 1
        key = (axis, tuple(low), along)
        if key not in lines:
            lines[key] = b.line(corner(low, axis), corner(high, axis))
        return lines[key]
    def arc(signs, a, c):
        # Around the box's corner, from the face across a to the one across c
        if (signs, c, a) in arcs:
            return ~arcs[signs, c, a]
        if (signs, a, c) not in arcs:
            m = middle(signs)
            pa, pc = corner(signs, a), corner(signs, c)
            arcs[signs, a, c] = b.edge(Circle(m, cross(sub(pa, m), sub(pc, m)), sub(pa, m)),
                                       pa, pc)
        return arcs[signs, a, c]
    def outline(steps, normal_at):
        return steps
    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        for side in (-1, 1):
            def at(su, sv):
                s = [0, 0, 0]
                s[axis], s[u], s[v] = side, su, sv
                return tuple(s)
            path = [line(axis, u, at(0, -1)), line(axis, v, at(1, 0)),
                    ~line(axis, u, at(0, 1)), ~line(axis, v, at(-1, 0))]
            if side < 0:
                path = [~e for e in reversed(path)]
            b.face(plane(corner(at(1, 1), axis), mul(axes[axis], side)), [path])
    for along in range(3):
        u, v = (along + 1) % 3, (along + 2) % 3
        for su in (-1, 1):
            for sv in (-1, 1):
                def at(s):
                    k = [0, 0, 0]
                    k[along], k[u], k[v] = s, su, sv
                    return tuple(k)
                # Up along the face across u, over to the one across v, down
                path = [line(u, along, at(0)), arc(at(1), u, v), ~line(v, along, at(0)),
                        arc(at(-1), v, u)]
                if su * sv < 0:
                    path = [~e for e in reversed(path)]
                path = [~e for e in reversed(path)]
                b.face(cone(middle(at(-1)), axes[along], mul(axes[u], r)), [path])
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                s = (sx, sy, sz)
                path = [arc(s, 0, 1), arc(s, 1, 2), arc(s, 2, 0)]
                if sx * sy * sz < 0:
                    path = [~e for e in reversed(path)]
                b.face(sphere(middle(s), r), [path])
    return b


# ------------------------------------------- where one pipe meets another
def saddle(big, small, lean=0.0, pieces=24, sign=1, offset=0.0, **how):
    """Where a cylinder of radius `small` meets one of radius `big` around
    the z axis. Its own axis leaves the origin towards x, leaning up."""
    cl, sl = math.cos(lean), math.sin(lean)
    def f(t):
        y, w = small * math.cos(t) + offset, small * math.sin(t)
        x = sign * math.sqrt(big * big - y * y)
        # On the leaning axis s with its upright w: x = s cos - w sin
        s = (x + w * sl) / cl
        return (x, y, s * sl + w * cl)
    def df(t):
        y, w = small * math.cos(t) + offset, small * math.sin(t)
        dy, dw = -small * math.sin(t), small * math.cos(t)
        x = sign * math.sqrt(big * big - y * y)
        dx = -y * dy / x
        ds = (dx + dw * sl) / cl
        return (dx, dy, ds * sl + dw * cl)
    return Spline(f, df, 0.0, 2 * math.pi, pieces, **how), f(0.0)


def tee(big, big_in, small, small_in, length, reach, lean=0.0, transform=None, pieces=24, **how):
    """A pipe of outer radius `big` with a thinner one running into it; with
    inner radii of 0 both are solid."""
    b = Body(transform)
    axis = (math.cos(lean), 0, math.sin(lean))
    up = (-math.sin(lean), 0, math.cos(lean))
    end = mul(axis, reach)
    ends = {}
    for outer, r, s in ((True, big, small), (False, big_in, small_in)):
        if not r:
            continue
        low = b.circle((0, 0, -length / 2), Z, (r, 0, 0))
        high = b.circle((0, 0, length / 2), Z, (r, 0, 0))
        curve, p = saddle(r, s, lean, pieces, **how)
        cut = b.edge(curve, p, p)
        # Around the branch, from its y side to its upper side
        last = b.circle(end, cross(Y, up), (0, s, 0))
        side, branch = [[low], [~high], [~cut]], [[cut], [~last]]
        if not outer:
            side = [[~e for e in reversed(o)] for o in side]
            branch = [[~e for e in reversed(o)] for o in branch]
        b.face(cone((0, 0, 0), Z, (r, 0, 0)), side, against=not outer)
        b.face(cone((0, 0, 0), axis, (0, s, 0)), branch, against=not outer)
        sign = 1 if outer else -1
        for name, e in (("low", ~low), ("high", high), ("last", last)):
            ends.setdefault(name, []).append([e if outer else ~e])
    b.face(plane((0, 0, -length / 2), (0, 0, -1)), ends["low"])
    b.face(plane((0, 0, length / 2), Z), ends["high"])
    b.face(plane(end, axis), ends["last"])
    return b


def equal_tee(r, length, reach, transform=None):
    """Two rods of the same radius: they meet in two half ellipses, and the
    cut-out of the first reaches to where its side turns away."""
    b = Body(transform)
    low = b.circle((0, 0, -length / 2), Z, (r, 0, 0))
    high = b.circle((0, 0, length / 2), Z, (r, 0, 0))
    last = b.circle((reach, 0, 0), X, (0, r, 0))
    right, left = (0, r, 0), (0, -r, 0)
    # From right to left over the top (x = z) and back below (x = -z)
    k = math.sqrt(2)
    over = b.edge(Circle((0, 0, 0), cross(Y, (1, 0, 1)), (0, r, 0), k), right, left)
    under = b.edge(Circle((0, 0, 0), cross((0, -1, 0), (1, 0, -1)), (0, -r, 0), k), left, right)
    b.face(cone((0, 0, 0), Z, (r, 0, 0)), [[low], [~high], [~under, ~over]])
    b.face(cone((0, 0, 0), X, (0, r, 0)), [[over, under], [~last]])
    b.face(plane((0, 0, -length / 2), (0, 0, -1)), [[~low]])
    b.face(plane((0, 0, length / 2), Z), [[high]])
    b.face(plane((reach, 0, 0), X), [[last]])
    return b


def drilled(big, small, length, transform=None, offset=0.0, **how):
    """A rod with a hole drilled across it."""
    b = Body(transform)
    low = b.circle((0, 0, -length / 2), Z, (big, 0, 0))
    high = b.circle((0, 0, length / 2), Z, (big, 0, 0))
    front, p = saddle(big, small, offset=offset, **how)
    back, q = saddle(big, small, sign=-1, offset=offset, **how)
    c, d = b.edge(front, p, p), b.edge(back, q, q)
    b.face(cone((0, 0, 0), Z, (big, 0, 0)), [[low], [~high], [~c], [d]])
    b.face(cone((0, offset, 0), X, (0, small, 0)), [[c], [~d]], against=True)
    b.face(plane((0, 0, -length / 2), (0, 0, -1)), [[~low]])
    b.face(plane((0, 0, length / 2), Z), [[high]])
    return b


def with_freeform_face(x, y, z, transform=None):
    """A box of which one face is a freeform surface."""
    b = box(x, y, z, transform)
    b.faces[1] = (freeform(), b.faces[1][1], b.faces[1][2])
    return b
