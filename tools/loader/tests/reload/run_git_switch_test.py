# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Git changes the branch while the sandbox is watched (#785).

A branch may lack a folder of the sandbox, so git deletes it. The loader
watches that folder, and Windows deletes no folder that somebody holds open
without sharing it: git then says so on stderr, leaves the folder behind and
still ends with 0.

  run_git_switch_test.py --loader <clayliveloader>

In a temporary repository: a sandbox that shows parts/Wall.qml and
parts/deep/Door.qml, and a branch "bare" without parts/. With the loader on it:

  1. `git checkout bare` ends with 0 and without a word about the folder, the
     folder is gone and `git status` is clean;
  2. the loader, the same process, shows the sandbox of that branch once it is
     saved;
  3. `git checkout full` brings the folder back, and the first sandbox the same
     way;
  4. a save in the folder that came back reloads the sandbox;
  5. the same way there and back a second time.

The save is there because git replaces a file by removing it and writing a new
one. When the loader sees the two apart, the file is an added one to it, and that
reloads nothing, on any system.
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

FULL = """import QtQuick
import "parts"
import "parts/deep"

Item {
    property string branch: "full"
    property string told: wall.text + " " + door.text
    Wall { id: wall }
    Door { id: door }
}
"""

BARE = """import QtQuick

Item {
    property string branch: "bare"
    property string told: ""
}
"""

PART = """import QtQuick

Item { property string text: "%s" }
"""


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def git(repo, *args):
    """Git without the settings of this computer or of a git that runs this."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    env.update(GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1", LC_ALL="C")
    return subprocess.run(
        ["git", "-c", "user.name=Test", "-c", "user.email=test@example.org",
         "-c", "core.autocrlf=false", *args],
        cwd=repo, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace", timeout=60)


def must(repo, *args):
    done = git(repo, *args)
    if done.returncode:
        raise SystemExit(f"git {' '.join(args)}: exit {done.returncode}\n{done.stdout}")


def wait_until(ld, expr, wanted):
    """What `expr` is in the scene, once it is `wanted` or the time is up."""
    end = time.time() + ld.args.timeout
    while True:
        got = ld.ev(expr)
        if got == wanted or time.time() > end or ld.proc.poll() is not None:
            return got
        time.sleep(0.1)


def switch(ld, repo, branch):
    done = git(repo, "checkout", branch)
    said = done.stdout.strip()
    check(f"git checkout {branch} ends with 0", done.returncode == 0, f"exit {done.returncode}: {said}")
    check("... and does not complain",
          not any(word in said.lower() for word in ("warning", "error", "unable", "failed", "denied")), said)
    status = git(repo, "status", "--porcelain")
    check("... and the working copy is that branch", status.returncode == 0 and not status.stdout.strip(),
          status.stdout.strip())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--timeout", type=float, default=30.0)
    args = ap.parse_args()
    args.loader = os.path.abspath(args.loader)
    if not shutil.which("git"):
        print("SKIP  no git")
        return 77

    work = tempfile.mkdtemp(prefix="clay-gitswitch-")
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
    repo = os.path.join(work, "room")
    parts = os.path.join(repo, "parts")
    sandbox = os.path.join(repo, "Sandbox.qml")
    os.makedirs(repo)
    must(repo, "init", "-q")
    must(repo, "checkout", "-q", "-b", "bare")
    write(os.path.join(repo, ".gitignore"), ".clay/\n")
    write(sandbox, BARE)
    must(repo, "add", "-A")
    must(repo, "commit", "-q", "-m", "bare")
    must(repo, "checkout", "-q", "-b", "full")
    write(sandbox, FULL)
    write(os.path.join(parts, "Wall.qml"), PART % "wall")
    write(os.path.join(parts, "deep", "Door.qml"), PART % "door")
    must(repo, "add", "-A")
    must(repo, "commit", "-q", "-m", "full")

    ld = Loader(args, sandbox, work, [], "git")
    loaders.append(ld)
    if not check("the sandbox loaded", ld.wait_for_generation(0) is not None):
        return 1
    pid = ld.proc.pid
    check("... with what its folder has", wait_until(ld, "told", "wall door") == "wall door")

    for _ in range(2):
        # Not in the middle of the last reload
        time.sleep(1.0)
        switch(ld, repo, "bare")
        check("the folder is gone", not os.path.lexists(parts))
        time.sleep(1.0)
        write(sandbox, BARE)
        got = wait_until(ld, "branch", "bare")
        if not check("the loader shows the sandbox of the other branch", got == "bare", str(got)):
            return 1

        time.sleep(1.0)
        switch(ld, repo, "full")
        time.sleep(1.0)
        write(sandbox, FULL)
        got = wait_until(ld, "told", "wall door")
        if not check("the loader shows the first one again", got == "wall door", str(got)):
            return 1

        time.sleep(1.0)
        write(os.path.join(parts, "deep", "Door.qml"), PART % "gate")
        got = wait_until(ld, "told", "wall gate")
        check("a save in the folder that came back reloads it", got == "wall gate", str(got))
        write(os.path.join(parts, "deep", "Door.qml"), PART % "door")
        got = wait_until(ld, "told", "wall door")
        check("... and the next one too", got == "wall door", str(got))
    check("the loader is the one started first", ld.proc.poll() is None and ld.state() is not None
          and ld.state().get("pid") == pid)
    return 0


if __name__ == "__main__":
    sys.exit(main())
