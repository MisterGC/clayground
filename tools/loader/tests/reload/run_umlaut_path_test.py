# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""A sandbox in a folder with an umlaut in its path (#783).

On Windows the loader handed the folder to Clayground.Svg as UTF-8 in a
variable that is read in the code page of the computer's language, so no SVG
was found, and it wrote its log in that code page while the dojo read it as
UTF-8.

  run_umlaut_path_test.py --loader <clayliveloader> --dojo <claydojo>

In a temporary directory a sandbox lies in "Müller łódź", the second word with
letters no Western code page has. It shows one element of an SVG, asks for an
SVG that is not there, and says where it is. Then, for the loader alone and for
the dojo that starts one:

  1. the sandbox loads, and the picture has the size the SVG gives it;
  2. the log has the folder in the line of the sandbox, in the one of the
     loader about the sandbox file, and in the error about the missing SVG.
"""
import argparse
import json
import os
import shutil
import signal
import sys
import tempfile
import time
import unicodedata

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_view_reload_test import CHECKS, Loader, check  # noqa: E402

FOLDER = "Müller łódź"

SVG = """<svg xmlns="http://www.w3.org/2000/svg" width="40mm" height="30mm" viewBox="0 0 40 30">
<rect id="hero" x="2" y="2" width="24" height="16" fill="#ff8800"/>
</svg>
"""

SANDBOX = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import Clayground.Svg

Rectangle {
    width: 200; height: 120
    SvgImageSource { id: sprites; svgPath: "sprites" }
    SvgImageSource { id: missing; svgPath: "missing" }
    Image { id: hero; source: sprites.source("hero") }
    Component.onCompleted: {
        missing.has("hero")
        console.log("The sandbox is in " + ClayLiveLoader.sandboxDir + ".")
    }
}
"""


def one_spelling(text):
    """macOS hands an argument on with the u and its dots as two characters."""
    return unicodedata.normalize("NFC", text)


def read_log(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return one_spelling(f.read())


def wait_for_log(path, text, seconds=10.0):
    """The dojo passes a line on a moment after the loader wrote it."""
    end = time.time() + seconds
    text = one_spelling(text)
    while text not in read_log(path) and time.time() < end:
        time.sleep(0.05)
    return text in read_log(path)


def check_log(who, ld, sandbox):
    # As the loader spells it: with slashes, and a temporary folder that macOS
    # reaches through a link stays as it was given
    folder = os.path.dirname(sandbox).replace("\\", "/")
    for name, text in (
            ("the sandbox's own line", f"The sandbox is in {folder}."),
            ("the line about the sandbox file", f"Add Sandbox:  {sandbox}"),
            ("the error about a missing SVG", f'Unable to open  "{folder}/missing.svg"')):
        check(f"{who}: the log has the folder in {name}", wait_for_log(ld.log_path, text))


class Dojo(Loader):
    """A claydojo; the state in .clay/inspect is that of the loader it started."""

    loader_pid = None

    def state(self):
        try:
            with open(os.path.join(self.inspect, "state.json"), encoding="utf-8") as f:
                s = json.load(f)
        except (OSError, ValueError):
            return None
        self.loader_pid = s.get("pid")
        return s

    def stop(self, kill=False):
        super().stop(kill)
        # Its loader outlives a dojo that is ended from outside
        if self.loader_pid:
            try:
                os.kill(self.loader_pid, signal.SIGTERM)
            except OSError:
                pass
            self.loader_pid = None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--dojo", required=True)
    ap.add_argument("--timeout", type=float, default=30.0)
    args = ap.parse_args()
    # What is printed names the folder, and a pipe on Windows takes code page letters
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    work = tempfile.mkdtemp(prefix="clay-umlaut-")
    started = []
    try:
        run(args, work, started)
    finally:
        for ld in started:
            ld.stop()
        if any(not ok for _, ok in CHECKS):
            for ld in started:
                print(f"--- last lines of {os.path.basename(ld.log_path)} ---")
                for line in ld.tail():
                    print(line)
        shutil.rmtree(work, ignore_errors=True)
    failed = [n for n, ok in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return 1 if failed else 0


def run(args, work, started):
    for who, kind, program in (("loader", Loader, args.loader), ("dojo", Dojo, args.dojo)):
        # A folder for each: they would answer each other's requests
        folder = os.path.join(work, who, FOLDER)
        os.makedirs(folder)
        sandbox = os.path.join(folder, "Sandbox.qml")
        for name, text in (("Sandbox.qml", SANDBOX), ("sprites.svg", SVG)):
            with open(os.path.join(folder, name), "w", encoding="utf-8") as f:
                f.write(text)

        ld = kind(argparse.Namespace(loader=os.path.abspath(program), timeout=args.timeout),
                  sandbox, work, [], who)
        started.append(ld)
        if not check(f"{who}: the sandbox loads", ld.wait_for_generation(0) is not None):
            continue
        size = ld.ev("hero.implicitWidth + 'x' + hero.implicitHeight")
        check(f"{who}: the picture is there", size == "24x16", f"{size}")
        check_log(who, ld, sandbox)
        ld.stop()


if __name__ == "__main__":
    sys.exit(main())
