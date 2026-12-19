# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""A stand-in for LibreDWG's dwg2dxf, for run_dwg_reload_test.py (#665).

Takes dwg2dxf's arguments, "-o <out.dxf> <in.dwg>", and copies the input to
the output: the test's .dwg files are DXF text. An input that starts with
FAIL makes it fail the way a converter does, with a message on stderr and
exit code 3. Every run appends one line to the file $STAND_IN_LOG names, so
the test can count the conversions.
"""
import os
import shutil
import sys


def main():
    args = sys.argv[1:]
    if len(args) != 3 or args[0] != "-o":
        print("usage: stand_in_dwg2dxf.py -o <out.dxf> <in.dwg>", file=sys.stderr)
        return 2
    out, src = args[1], args[2]
    log = os.environ.get("STAND_IN_LOG")
    if log:
        with open(log, "a") as f:
            f.write(src + "\n")
    with open(src, "rb") as f:
        head = f.read(4)
    if head == b"FAIL":
        print("ERROR: not a drawing the stand-in reads", file=sys.stderr)
        return 3
    shutil.copyfile(src, out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
