# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""A reload opens no file outside the sandbox's folder and the store (#783).

Every reload wrote into a database at /tmp/claystats.db that nothing read, and
that could not be opened where there is no /tmp.

  run_reload_files_test.py --loader <clayliveloader>

The loader gets a folder for temporary files and a store of its own. After a
save has reloaded the sandbox:

  1. the folder for temporary files is empty;
  2. the loader holds no file open for writing but those in the sandbox's
     folder and in the store - from lsof on macOS and /proc on Linux; Windows
     has neither, so this is not checked there;
  3. the log speaks of no file that could not be opened.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_view_reload_test import CHECKS, Loader, check  # noqa: E402

SANDBOX = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick

Rectangle { width: 200; height: 120; color: "%s" }
"""


def open_for_writing(pid):
    """The files a process holds open for writing, or None where nothing says so."""
    if sys.platform == "darwin":
        # One field a line: a new file starts with f, then its access and type
        out = subprocess.run(["/usr/sbin/lsof", "-nP", "-p", str(pid), "-F", "fatn"],
                             capture_output=True, text=True).stdout
        files, entry = [], {}
        for line in out.splitlines() + ["f"]:
            if line[:1] == "f":
                if entry.get("a") in ("w", "u") and entry.get("t") == "REG":
                    files.append(entry["n"])
                entry = {}
            entry[line[:1]] = line[1:]
        return files
    if sys.platform.startswith("linux"):
        files = []
        for fd in os.listdir(f"/proc/{pid}/fd"):
            try:
                path = os.readlink(f"/proc/{pid}/fd/{fd}")
                with open(f"/proc/{pid}/fdinfo/{fd}") as f:
                    flags = next(int(li.split()[1], 8) for li in f if li.startswith("flags:"))
            except OSError:
                continue    # closed in the meantime
            # A memory file has a path too, and no place on the disk
            if flags & 3 and os.path.isfile(path):
                files.append(path)
        return files
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--timeout", type=float, default=30.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)

    # The real path, as lsof and /proc report it
    work = os.path.realpath(tempfile.mkdtemp(prefix="clay-files-"))
    loaders = []
    try:
        run(args, work, loaders)
    finally:
        for ld in loaders:
            ld.stop()
        if any(not ok for _, ok in CHECKS):
            for ld in loaders:
                for line in ld.tail():
                    print(line)
        shutil.rmtree(work, ignore_errors=True)
    failed = [n for n, ok in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return 1 if failed else 0


def run(args, work, loaders):
    sbx, store, temp = (os.path.join(work, d) for d in ("sbx", "store", "temp"))
    for d in (sbx, store, temp):
        os.makedirs(d)
    sandbox = os.path.join(sbx, "Sandbox.qml")

    def save(color):
        with open(sandbox, "w") as f:
            f.write(SANDBOX % color)

    save("#334455")
    ld = Loader(args, sandbox, work, [], "files",
                {"CLAY_STORAGE_DIR": store, "TMPDIR": temp, "TEMP": temp, "TMP": temp,
                 "QT_DISABLE_SHADER_DISK_CACHE": "1"})
    loaders.append(ld)
    gen = ld.wait_for_generation(0)
    if not check("the sandbox loaded", gen is not None):
        return
    time.sleep(0.5)     # the watcher settles after the first load
    save("#554433")
    if not check("a save reloads it", ld.wait_for_generation(gen) is not None):
        return

    left = os.listdir(temp)
    check("nothing is in the folder for temporary files", not left, f"{left}")
    files = open_for_writing(ld.proc.pid)
    if files is None:
        print("NOT CHECKED  what the loader holds open: nothing here says so")
    else:
        # The log is what this test gave it as its output
        ours = (sbx + os.sep, store + os.sep)
        check("the log is seen as open for writing", ld.log_path in files, f"{files}")
        other = [f for f in files if f != ld.log_path and not f.startswith(ours)]
        check("no other file outside the sandbox's folder and the store is", not other, f"{other}")
    with open(ld.log_path, encoding="utf-8", errors="replace") as f:
        log = f.read()
    bad = [li for li in log.splitlines() if "cannot open" in li.lower() or "unable to open" in li.lower()]
    check("the log speaks of no file that could not be opened", not bad, f"{bad}")


if __name__ == "__main__":
    sys.exit(main())
