# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes a made-up plant as a DXF file, for trying and measuring detailed CAD
# models without a real one (#855):
#   python3 make_plant.py small plant-small.dxf
#   python3 make_plant.py full plant.dxf
#   python3 make_plant.py 12 plant-12.dxf         any number of bays
#
# It stands in rows of bays of 9 by 7 m, in millimetres with Z up. In each
# bay a tank on legs feeds two pumps through pipes with flanges, bends, tees
# and valves, inside a steel frame. What is used again and again is a block:
# flanges, bends, valves, pumps, tanks, beams; valves, pumps and tanks hold
# further blocks, and each has a TAG. Every straight pipe is a solid body of
# its own, as long as it has to be. Every second row is a mirrored one.
#
# The small one, two bays, is committed beside this script: run it again after
# a change. The full one, 36 bays, has about 1.2 million triangles and is
# written where it is needed. The same call always writes the same file.
import math
import sys

from dxf_writer import Dxf
from solid_bodies import *

SIZES = {"small": 2, "full": 36}
BAY = (9000.0, 7000.0)
QUARTER = math.pi / 2

# Outer and inner radius, flange radius, its bolts and the bend's radius
PIPES = {"DN100": (57.0, 52.0, 110.0, 8, 152.0), "DN50": (30.0, 27.0, 82.0, 4, 76.0)}


def library(dxf):
    """The blocks. Pipes and what joins them run along z from their zero."""
    for size, (r, inner, rim, bolts, bend) in PIPES.items():
        b = dxf.block(f"Flange {size}")
        b.solid("0", flange(rim, inner, 20, bolts, rim - 20, 9, r + 12, 30))
        b = dxf.block(f"Bend {size}")
        # From the zero up, then towards x
        b.solid("0", elbow(bend, r, inner, transform=(
            [(-1, 0, 0), (0, 0, 1), (0, 1, 0)], (bend, 0, 0), 1.0)))
        b = dxf.block(f"Tee {size}")
        b.solid("0", tee(r, inner, r * 0.9, inner * 0.9, 4 * r, 2 * r, pieces=16,
                         transform=turned(Z, 0, (0, 0, 2 * r))))

    wheel = dxf.block("Handwheel")
    wheel.solid("0", ring(90, 9), aci=1)
    for k in range(2):
        wheel.solid("0", rod(6, 180, transform=turned(
            (0, 1, 0) if k else X, QUARTER, (-90, 0, 0) if k else (0, 90, 0))), aci=0)
    wheel.solid("0", rod(10, 160, transform=turned(Z, 0, (0, 0, -140))), aci=8)

    for size, (r, inner, rim, bolts, bend) in PIPES.items():
        b = dxf.block(f"Valve {size}")
        b.definition("0", "TAG")
        half = 2.2 * rim
        b.insert("0", f"Flange {size}", angle=180 / bolts)
        b.insert("0", f"Flange {size}", (0, 0, half), scale=(1, 1, -1), angle=180 / bolts)
        b.solid("0", ball(r * 1.5, turned(Z, 0, (0, 0, half / 2))), aci=0)
        b.solid("0", rod(r, half, transform=None), aci=0)
        b.insert("0", "Handwheel", (r * 1.5 + 120, 0, half / 2), normal=X, aci=3)

    leg = dxf.block("Beam")
    leg.solid("0", prism([(-50, -50), (50, -50), (50, -42), (4, -42), (4, 42), (50, 42), (50, 50),
                          (-50, 50), (-50, 42), (-4, 42), (-4, -42), (-50, -42)], 1000))

    pump = dxf.block("Pump")
    pump.definition("0", "TAG")
    pump.definition("0", "POWER")
    pump.solid("0", box(900, 400, 60, turned(Z, 0, (-300, -200, 0))), aci=8)
    pump.solid("0", knob(160, 30, 420, turned((0, 1, 0), QUARTER, (120, 0, 260))), aci=5)
    pump.solid("0", rounded_box(260, 300, 320, 40, turned(Z, 0, (-180, -150, 60))), aci=0)
    pump.solid("0", drilled(40, 15, 120, turned((0, 1, 0), QUARTER, (90, 0, 260))), aci=8)
    pump.insert("0", "Flange DN100", (-180, 0, 260), normal=(-1, 0, 0))
    pump.insert("0", "Flange DN50", (-50, 0, 380))

    tank = dxf.block("Tank", base=(0, 0, 0))
    tank.definition("0", "TAG")
    tank.definition("0", "CONTENT")
    tank.solid("0", dome(900, 2400, turned(Z, 0, (0, 0, 900))), aci=0)
    tank.solid("0", pointed(900, 500, transform=turned(X, math.pi, (0, 0, 900))), aci=0)
    tank.insert("0", "Flange DN100", (0, 0, 395), scale=(1, 1, -1))
    for k in range(4):
        a = QUARTER * k + QUARTER / 2
        tank.insert("Steel", "Beam", (980 * math.cos(a), 980 * math.sin(a), 0),
                    scale=(1, 1, 1.4), angle=math.degrees(a))


def pipe(space, size, start, axis, length):
    r, inner = PIPES[size][:2]
    turn = {"z": None, "x": ((0, 1, 0), QUARTER), "y": (X, -QUARTER)}[axis]
    place = turned(*(turn or (Z, 0)), move=start)
    space.solid(f"Pipes {size}", tube(r, inner, length, place))


def bay(space, n):
    """One bay, its corner at the zero point. Lengths differ from bay to bay."""
    r, inner, rim, bolts, bend = PIPES["DN100"]
    longer = 40.0 * (n % 7)
    space.insert("Tanks", "Tank", (1500, 3500, 0),
                 attributes=[("TAG", f"T-{100 + n}"), ("CONTENT", ("Water", "Oil")[n % 2])])
    low = 365.0
    for k, side in enumerate((-1, 1)):
        y = 3500 + side * 1100.0
        pump_x = 5200.0
        # Out of the tank's side, down, and along to the pump
        space.insert("Pipes DN100", "Flange DN100", (2390, 3500 + side * 300, 1600), normal=X)
        out = 300.0 + longer
        pipe(space, "DN100", (2420, 3500 + side * 300, 1600), "x", out)
        x = 2420 + out + bend
        space.insert("Pipes DN100", "Bend DN100", (x, 3500 + side * 300, 1600 - bend),
                     angle=180)
        pipe(space, "DN100", (x, 3500 + side * 300, low + bend), "z", 1600 - 2 * bend - low)
        # A bend at the floor, turned towards the pump
        space.insert("Pipes DN100", "Bend DN100", (x + bend, 3500 + side * 300, low),
                     normal=(-1, 0, 0), angle=90)
        reach = pump_x - 210 - (x + bend) - 900
        tag = 100 * (n + 1) + 10 * k
        space.insert("Valves", "Valve DN100", (x + bend + reach, 3500 + side * 300, low),
                     normal=X, attributes=[("TAG", f"V-{tag + 1}")],
                     aci=(2, 4)[k])
        pipe(space, "DN100", (x + bend, 3500 + side * 300, low), "x", reach)
        space.insert("Pipes DN100", "Tee DN100", (x + bend + reach + 242, 3500 + side * 300, low),
                     normal=X)
        space.insert("Pumps", "Pump", (pump_x, y, 0),
                     attributes=[("TAG", f"P-{tag + 1}"), ("POWER", f"{4 + 3 * (n % 3)} kW")])
        # Up from the pump to the rack, in the thinner size
        up = 2600.0 + side * 150.0
        pipe(space, "DN50", (pump_x - 50, y, 430), "z", 600)
        space.insert("Valves", "Valve DN50", (pump_x - 50, y, 1030),
                     attributes=[("TAG", f"V-{tag + 2}")])
        space.insert("Pipes DN50", "Tee DN50", (pump_x - 50, y, 1210.4))
        pipe(space, "DN50", (pump_x - 50, y, 1330.4), "z", up - 1330.4)
        space.insert("Pipes DN50", "Bend DN50", (pump_x - 50, y, up))
        pipe(space, "DN50", (pump_x - 50 + PIPES["DN50"][4], y, up + PIPES["DN50"][4]), "x",
             2400 + longer)
        space.insert("Pipes DN50", "Flange DN50",
                     (pump_x - 50 + PIPES["DN50"][4] + 2400 + longer, y, up + PIPES["DN50"][4]),
                     normal=(-1, 0, 0))
    # The frame: posts in rows, beams along and across
    space.insert("Steel", "Beam", (3800, 1500, 0), scale=(1, 1, 3.2), columns=2, rows=2,
                 steps=(3600, 4000))
    for y in (1500, 5500):
        space.insert("Steel", "Beam", (3800, y, 3250), scale=(1, 1, 3.6), normal=X)
    for x in (3800, 7400):
        space.insert("Steel", "Beam", (x, 5500, 3250), scale=(1, 1, 4.0), normal=(0, -1, 0))
    corner = [(0, 0, 0), (BAY[0] - 200, 0, 0), (BAY[0] - 200, BAY[1] - 200, 0),
              (0, BAY[1] - 200, 0)]
    for a, b in zip(corner, corner[1:] + corner[:1]):
        space.line("Ground", a, b)


def plant(bays):
    dxf = Dxf(insunits=4)
    for name, aci, true in (("Pipes DN100", 5, None), ("Pipes DN50", 4, None),
                            ("Valves", 1, None), ("Pumps", 3, None),
                            ("Tanks", 9, 0xC8CDD2), ("Steel", 30, None), ("Ground", 8, None)):
        dxf.layer(name, aci, true)
    library(dxf)
    across = max(1, math.ceil(math.sqrt(bays)))
    for n in range(bays):
        row, column = divmod(n, across)
        # A bay is a block too, so pipes of the same bay are kept together
        name = f"Bay {n + 1}"
        bay(dxf.block(name), n)
        dxf.layer("Bays", 7)
        mirrored = row % 2 == 1
        dxf.model.insert("Bays", name,
                         (column * BAY[0], row * BAY[1] + (BAY[1] - 200 if mirrored else 0), 0),
                         scale=(1, -1 if mirrored else 1, 1))
    return dxf


if __name__ == "__main__":
    size, path = sys.argv[1], sys.argv[2]
    bays = SIZES[size] if size in SIZES else int(size)
    plant(bays).save(path)
    print(f"{path}: {bays} bays")
