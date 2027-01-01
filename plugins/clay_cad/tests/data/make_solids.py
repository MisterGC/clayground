# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes solids.dxf, every kind of solid body the reader knows, each on a
# layer named after it (#855):
#   python3 make_solids.py <this directory>
import math
import os
import sys

from dxf_writer import Dxf
from solid_bodies import *

MOVED = turned((1, 2, 3), 1.1, (100, -50, 20), 2.0)

BODIES = {
    # Flat faces
    "box": box(2, 3, 4),
    "profile": prism([(0, 0), (5, 0), (5, 1), (1, 1), (1, 4), (0, 4)], 7, transform=MOVED),
    "plate": prism([(0, 0), (10, 0), (10, 6), (0, 6)], 1,
                   [[(1, 1), (4, 1), (4, 5), (1, 5)], [(6, 1), (9, 1), (7.5, 4)]]),
    "wedge with loose planes": loose_wedge(3, 2, 1),
    # Cylinders and cones
    "drilled plate": prism([(0, 0), (10, 0), (10, 6), (0, 6)], 1,
                           [(3, 3, 1), (7, 3, 1), [(4.5, 1), (5.5, 1), (5.5, 2), (4.5, 2)]]),
    "rod": rod(1, 5),
    "rod with a seam": rod(1, 5, seam=True),
    "flat rod": rod(2, 3, ratio=0.5),
    "cut cone": rod(2, 3, 1),
    "cone": pointed(1, 3),
    "cone without a tip outline": pointed(1, 3, False),
    "half cone": half_cone(1, 3),
    "half cone with a tip edge": half_cone(1, 3, tip_edge=True),
    "slit cone": slit_cone(1, 3, 2),
    "pipe": tube(1, 0.8, 6),
    "thin pipe": tube(1, 0.995, 6, start=0.1),
    "half pipe": half_tube(1, 0.7, 4),
    "flange": flange(5, 2, 1, 8, 4.2, 0.4, 3, 1.5),
    # Spheres and rings
    "ball": ball(2),
    "hollow ball": ball(2, hollow=1.5),
    "tank": dome(2, 3),
    "bead": bead(2, 1),
    "ring": ring(5, 1),
    "apple": spindle(1, 2),
    "lemon": spindle(-1, 2),
    "cut apple": spindle(1, 2, cut=1.2),
    "fillet": fillet(3, 1, 1.2),
    "elbow": elbow(5, 1, 0.8),
    "long bend": elbow(5, 1, 0.8, 1.5 * math.pi),
    "small bend": elbow(5, 1, 0, math.pi / 4, MOVED),
    "knob": knob(2, 0.5, 3),
    "rounded box": rounded_box(4, 3, 2, 0.5),
    # One running into another
    "branch": tee(2, 1.8, 1, 0.8, 10, 5),
    "solid branch": tee(2, 0, 1, 0, 10, 5, rational=True, backwards=False),
    "leaning branch": tee(2, 1.8, 1, 0.8, 12, 6, math.pi / 4, MOVED),
    "wide branch": tee(2, 1.8, 1.9, 1.7, 10, 5),
    "equal branch": equal_tee(1, 6, 3),
    "drilled rod": drilled(2, 1, 6),
    "rod drilled beside its middle": drilled(2, 0.5, 6, offset=1.3),
}

if __name__ == "__main__":
    dxf = Dxf()
    for i, (name, body) in enumerate(BODIES.items()):
        dxf.layer(name, 1 + i % 6)
        dxf.model.solid(name, body)
    dxf.save(os.path.join(sys.argv[1], "solids.dxf"))
