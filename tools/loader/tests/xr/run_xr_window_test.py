# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""The loader with --xr and no VR runtime, and without --xr (#700).

  no runtime   the sandbox shows in the window and reloads like any other: an
               edit, a save that does not load, a repaired one. The reason is
               said once, and the log stays short: a VR view left without a
               runtime logs a failure on every frame, megabytes in seconds.
  no switch    state.json has no "xr" and the log no word of it.
  wrong file   a sandbox that is a headset view itself is named as the reason,
               and no second VR view is made.

The runtime named here does not exist, so nothing is opened in a simulator or
a headset that happens to be on.

  run_xr_window_test.py --loader <clayliveloader>
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

SANDBOX = """import QtQuick
import QtQuick3D
Item {
    property int version: %d
    View3D { anchors.fill: parent; %s }
}
"""
HEADSET = """import Clayground.Xr
XrScene {}
"""


class Loader:
    def __init__(self, program, work, name, text, *args):
        self.dir = os.path.join(work, name)
        os.makedirs(self.dir)
        self.file = os.path.join(self.dir, "Sandbox.qml")
        self.write(text)
        self.log_path = os.path.join(work, name + ".log")
        env = dict(os.environ)
        env["XR_RUNTIME_JSON"] = os.path.join(work, "no-runtime.json")
        env["CLAY_STORAGE_DIR"] = os.path.join(work, name + "-store")
        self.log_file = open(self.log_path, "wb")
        self.process = subprocess.Popen([program, "--sbx", self.file, *args], env=env,
                                        stdout=self.log_file, stderr=self.log_file)

    def write(self, text):
        with open(self.file, "w") as f:
            f.write(text)

    def state(self):
        try:
            with open(os.path.join(self.dir, ".clay", "inspect", "state.json")) as f:
                return json.load(f)
        except (OSError, ValueError):
            return {}

    def wait(self, what, reached, seconds=20):
        end = time.time() + seconds
        while time.time() < end:
            state = self.state()
            if reached(state):
                return state
            if self.process.poll() is not None:
                break
            time.sleep(0.02)
        sys.exit(f"FAIL {what}: exit {self.process.poll()}, state {self.state()}\n{self.log()[-3000:]}")

    def log(self):
        with open(self.log_path, errors="replace") as f:
            return f.read()

    def stop(self):
        self.process.kill()
        self.process.wait()
        self.log_file.close()


def check(ok, what, loader):
    if not ok:
        sys.exit(f"FAIL {what}\n{loader.log()[-3000:]}")
    print("ok  ", what)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    args = ap.parse_args()
    program = os.path.abspath(args.loader)
    work = os.path.realpath(tempfile.mkdtemp(prefix="clay-xr-"))
    loaders = []
    try:
        # At once: each waits mostly for its own process
        none = Loader(program, work, "none", SANDBOX % (1, ""), "--xr")
        loaders.append(none)
        plain = Loader(program, work, "plain", SANDBOX % (1, ""))
        loaders.append(plain)
        wrong = Loader(program, work, "wrong", HEADSET, "--xr")
        loaders.append(wrong)

        state = none.wait("the first load", lambda s: s.get("phase") == "ready")
        check(state.get("xr") == "window", "without a runtime the state says window", none)
        # Written once the loader watches the file; it then sees a new content
        time.sleep(1.0)
        none.write(SANDBOX % (2, ""))
        none.wait("an edit", lambda s: s.get("generation", 0) >= 2 and s.get("phase") == "ready")
        none.write(SANDBOX % (3, "nonsense: 1"))
        none.wait("a save that does not load", lambda s: s.get("phase") == "load_error")
        none.write(SANDBOX % (4, ""))
        state = none.wait("the repaired save",
                          lambda s: s.get("generation", 0) >= 3 and s.get("phase") == "ready")
        check(state.get("xr") == "window", "it reloads in the window", none)
        time.sleep(1.0)
        log = none.log()
        check(log.count("XR: the sandbox shows in the window") == 1, "the reason is said once", none)
        check(len(log) < 100000, f"the log stays short: {len(log)} characters", none)

        state = plain.wait("the load without --xr", lambda s: s.get("phase") == "ready")
        check("xr" not in state and "XR:" not in plain.log(), "without --xr nothing is said of it", plain)

        wrong.wait("the headset file", lambda s: s.get("phase") == "load_error")
        check("Sandbox.qml is a headset view itself" in wrong.log(), "a headset file is refused by name", wrong)
        check("XR:" not in wrong.log(), "and no view was made for it", wrong)
    finally:
        for loader in loaders:
            loader.stop()
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
