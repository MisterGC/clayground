# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Writes plant.dxf into the folder it is given, the made-up plant of the CAD
# reader's tests in its full size:
#   python3 make_plant.py examples/cad-plant
# What is in it says plugins/clay_cad/tests/data/make_plant.py.
import os
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
script = os.path.join(here, "..", "..", "plugins", "clay_cad", "tests", "data", "make_plant.py")
sys.exit(subprocess.call([sys.executable, script, "full", os.path.join(sys.argv[1], "plant.dxf")]))
