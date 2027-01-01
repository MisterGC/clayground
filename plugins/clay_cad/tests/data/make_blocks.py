# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes blocks.dxf, the ways a block can be placed (#855), each on a layer of
# its own where it can be found again:
#   python3 make_blocks.py <this directory>
import os
import sys

from dxf_writer import Dxf
from solid_bodies import box, with_freeform_face

dxf = Dxf(insunits=6)
for name, aci in (("Red", 1), ("Green", 3), ("Blue", 5)):
    dxf.layer(name, aci)
for name in ("Plain", "Turned", "Mirrored", "From below", "Rows", "Nested", "By block", "Valves",
             "Broken", "Notes", "Bodies"):
    dxf.layer(name, 2)
dxf.layer("Frozen", 4, frozen=True)

# A flag: no two of its sides are alike, so a wrong turn shows. Its zero
# point is its second corner.
flag = dxf.block("Flag", base=(2, 0, 0))
flag.triangle("0", (0, 0, 0), (2, 0, 0), (0, 1, 0))
flag.line("Green", (2, 0, 0), (2, 0, 5))

# Takes its colour from where it is placed, one way or the other
marks = dxf.block("Marks")
marks.triangle("0", (0, 0, 0), (1, 0, 0), (0, 1, 0), aci=0)
marks.triangle("0", (0, 0, 1), (1, 0, 1), (0, 1, 1))
marks.triangle("Blue", (0, 0, 2), (1, 0, 2), (0, 1, 2))
marks.triangle("0", (0, 0, 3), (1, 0, 3), (0, 1, 3), true=0x102030)

model = dxf.model
model.insert("Plain", "flag", (10, 20, 30))
model.insert("Turned", "Flag", (0, 0, 0), scale=(2, 3, 4), angle=90)
model.insert("Mirrored", "Flag", (0, 0, 0), scale=(-1, 1, 1))
model.insert("From below", "Flag", (5, 0, 0), normal=(0, 0, -1))
model.insert("Rows", "Flag", (100, 0, 0), angle=90, columns=3, rows=2, steps=(10, 20))

pair = dxf.block("Pair")
pair.insert("0", "Flag", (0, 0, 0))
pair.insert("Red", "Flag", (0, 10, 0), scale=(1, 1, -1), angle=180)
model.insert("Nested", "Pair", (50, 0, 0), scale=(2, 2, 2))

inner = dxf.block("Inner")
inner.insert("0", "Marks", (0, 0, 0), aci=0)
model.insert("By block", "Marks", (0, 50, 0), aci=6)
model.insert("By block", "Inner", (0, 60, 0), true=0xABCDEF)
model.insert("Frozen", "Marks", (0, 70, 0))

valve = dxf.block("Valve")
valve.definition("0", "TAG")
valve.line("0", (0, 0, 0), (1, 0, 0))
# What a CAD program makes of a block whose size was changed in one place
copy = dxf.block("*U7", copy_of="Valve")
copy.line("0", (0, 0, 0), (3, 0, 0))
model.insert("Valves", "Valve", (0, 0, 0), attributes=[("TAG", "V-1"), ("SIZE", "DN 50")])
model.insert("Valves", "*U7", (0, 5, 0), attributes=[("TAG", "V-2 \\U+00D8 80")])

# What cannot be placed, next to something that can
chicken, egg = dxf.block("Chicken"), dxf.block("Egg")
chicken.line("0", (0, 0, 0), (0, 1, 0))
chicken.insert("0", "Egg")
egg.insert("0", "Chicken", (1, 0, 0))
dxf.block("Elsewhere", flags=4)
model.insert("Broken", "Chicken")
model.insert("Broken", "Elsewhere", (1, 0, 0))
model.insert("Broken", "Nobody", (2, 0, 0))
model.insert("Broken", "Flag", (3, 0, 0), scale=(1, 0, 1))

note = dxf.block("Note")
note.note("0", "Read me")
note.line("0", (0, 0, 0), (1, 0, 0))
model.insert("Notes", "Note")
model.insert("Notes", "Note", (0, 1, 0))
# A point has no shape one could miss
spot = dxf.block("Spot")
spot.point_at("0", (0, 0, 0))
spot.line("0", (0, 0, 0), (1, 0, 0))
model.insert("Notes", "Spot", (0, 2, 0))
unused = dxf.block("Unused")
unused.note("0", "Nobody sees this")

crate = dxf.block("Crate")
crate.solid("0", box(1, 2, 3))
crate.solid("0", with_freeform_face(1, 1, 1))
model.insert("Bodies", "Crate", (200, 0, 0), scale=(1, -1, 1))
model.solid("Bodies", box(2, 2, 2), true=0x445566)
model.solid("Bodies", box(1, 1, 1), data=b"ACIS BinaryFile and then nothing")

dxf.save(os.path.join(sys.argv[1], "blocks.dxf"))
