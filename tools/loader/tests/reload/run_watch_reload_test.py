# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""A folder outside the sandbox's own is watched with --watch (#461).

The loader watched only the sandbox file's folder. A game whose sandbox is
src/Game.qml did not reload when a new sound landed in ../sound/, and the way
round it, --import sound, is meant for QML imports. --watch <dir> watches a
folder and does nothing else with it.

  run_watch_reload_test.py --loader <clayliveloader>

In a temporary directory: a sandbox in sbx/, a folder sound/ beside it given
to --watch, and a folder other/ that is not. Then:

  1. a file written into sound/ reloads the sandbox: the generation goes up,
     in the same loader process;
  2. a file changed in sound/ again reloads it again;
  3. a .DS_Store written into sound/ - noise from the Finder - does not;
  4. a file written into other/ does not;
  5. a file added in the sandbox's own folder does not - a capture written
     there is no delivery - also when the loader has a second sandbox, in
     whose folder a new file does not reload either;
  6. --watch with a folder that does not exist says so and the sandbox loads.
"""
import argparse
import os
import shutil
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_view_reload_test import Loader  # noqa: E402

CHECKS = []

SANDBOX = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick

Rectangle {
    width: 200; height: 120
    color: "#334455"
}
"""


def check(name, ok, detail=""):
    CHECKS.append((name, ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail else ""))
    return ok


def write(path, text):
    with open(path, "w") as f:
        f.write(text)


def quiet_for(ld, generation, seconds):
    """True when the loader stays at `generation` for `seconds`."""
    end = time.time() + seconds
    while time.time() < end:
        s = ld.state()
        if s and s.get("generation", 0) > generation:
            return False
        if ld.proc.poll() is not None:
            return False
        time.sleep(0.02)
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--timeout", type=float, default=30.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    work = tempfile.mkdtemp(prefix="clay-watch-")
    loaders = []
    try:
        code = run(args, work, loaders)
    finally:
        for ld in loaders:
            ld.stop()
        if any(not ok for _, ok in CHECKS):
            for ld in loaders:
                print(f"--- last lines of {os.path.basename(ld.log_path)} ---")
                for line in ld.tail():
                    print(line)
        shutil.rmtree(work, ignore_errors=True)
    failed = [n for n, ok in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return code if code else (1 if failed else 0)


def run(args, work, loaders):
    sbx = os.path.join(work, "sbx")
    sound = os.path.join(work, "sound")
    other = os.path.join(work, "other")
    for d in (sbx, sound, other):
        os.makedirs(d)
    write(os.path.join(sound, "jump.txt"), "one")
    sandbox = os.path.join(sbx, "Sandbox.qml")
    write(sandbox, SANDBOX)

    ld = Loader(args, sandbox, work, ["--watch", sound], "watch")
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check("the sandbox loaded", gen is not None):
        return 1
    pid = ld.proc.pid
    # The watcher settles after the first load; a write before it may be
    # taken for the initial scan
    time.sleep(0.5)

    write(os.path.join(sound, "coin.txt"), "new")
    nxt = ld.wait_for_generation(gen)
    check("a file written into the watched folder reloads the sandbox",
          nxt is not None, f"generation {gen} -> {nxt}")
    check("... in the same loader process", ld.proc.poll() is None and ld.state() is not None
          and ld.state().get("pid") == pid)
    if nxt is None:
        return 1
    gen = nxt

    time.sleep(0.3)
    write(os.path.join(sound, "jump.txt"), "two")
    nxt = ld.wait_for_generation(gen)
    check("a file changed in the watched folder reloads it again",
          nxt is not None, f"generation {gen} -> {nxt}")
    if nxt is None:
        return 1
    gen = nxt

    time.sleep(0.3)
    write(os.path.join(sound, ".DS_Store"), "finder")
    check("a .DS_Store written into the watched folder does not reload it",
          quiet_for(ld, gen, 2.0))

    write(os.path.join(other, "coin.txt"), "elsewhere")
    check("a file written into a folder not watched does not reload it",
          quiet_for(ld, gen, 2.0))
    write(os.path.join(sbx, "shot.png"), "a capture")
    check("a file added in the sandbox's own folder does not reload it",
          quiet_for(ld, gen, 2.0))
    check("the loader is the one started first", ld.proc.poll() is None
          and ld.proc.pid == pid)
    ld.stop()

    # Two sandboxes: the one shown is the first, and a new file in its
    # folder - or in the other one's - is no delivery either
    sbx2 = os.path.join(work, "sbx2")
    os.makedirs(sbx2)
    write(os.path.join(sbx2, "Sandbox.qml"), SANDBOX)
    ld = Loader(args, sandbox, work,
                ["--sbx", os.path.join(sbx2, "Sandbox.qml"), "--watch", sound], "two")
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check("with two sandboxes the first one loaded", gen is not None):
        return 1
    time.sleep(0.5)
    write(os.path.join(sbx, "shot2.png"), "a capture")
    check("with two sandboxes a file added in the shown one's folder does not reload it",
          quiet_for(ld, gen, 2.0))
    write(os.path.join(sbx2, "shot.png"), "a capture")
    check("... nor one added in the other sandbox's folder",
          quiet_for(ld, gen, 2.0))
    write(os.path.join(sound, "bell.txt"), "new")
    nxt = ld.wait_for_generation(gen)
    check("... while a file written into the watched folder still reloads it",
          nxt is not None, f"generation {gen} -> {nxt}")
    ld.stop()

    missing = os.path.join(work, "missing")
    ld = Loader(args, sandbox, work, ["--watch", missing], "missing")
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    check("with --watch naming no folder the sandbox still loads", gen is not None)
    ld.stop()
    with open(ld.log_path, errors="replace") as f:
        log = f.read()
    check("... and the loader says the folder is missing",
          "--watch: no such directory:" in log and missing in log)
    return 0


if __name__ == "__main__":
    sys.exit(main())
