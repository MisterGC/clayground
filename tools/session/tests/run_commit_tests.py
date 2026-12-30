#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""tools/session/commit.cmake, which writes down what the Dojo and the
headset's app are built from (#788), on repositories made for it.

    python3 tools/session/tests/run_commit_tests.py <cmake> <git>
"""

import os
import subprocess
import sys
import tempfile

# Under a rebase or a hook git names its own repository to all that runs, and the
# "git init" of a test would write into that one (#799)
for name in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"):
    os.environ.pop(name, None)

CMAKE, GIT = sys.argv[1:]
SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "commit.cmake")
failed = []


def check(name, ok, detail=""):
    print(("PASS  " if ok else "FAIL  ") + name + ("" if ok else f"  ({detail})"))
    if not ok:
        failed.append(name)


def git(folder, *args):
    return subprocess.run([GIT, "-c", "user.name=t", "-c", "user.email=t@example.com",
                           "-c", "commit.gpgsign=false", *args],
                          cwd=folder, check=True, capture_output=True, text=True).stdout.strip()


def put(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


with tempfile.TemporaryDirectory() as work:
    work = os.path.realpath(work)
    # Without this a repository around the temporary folder would be found
    os.environ["GIT_CEILING_DIRECTORIES"] = work
    source, out = os.path.join(work, "source"), os.path.join(work, "out")

    def stamp(folder=source, tool=GIT):
        subprocess.run([CMAKE, f"-DSOURCE={folder}", f"-DOUT={out}", f"-DGIT={tool}", "-P", SCRIPT], check=True)
        # No newline is translated: a script compares it as it is
        with open(os.path.join(out, "commit.txt"), newline="") as f, open(os.path.join(out, "claycommit.h")) as h:
            return f.read(), h.read()

    put(os.path.join(source, "VERSION"), "2026.16\n")
    put(os.path.join(source, "examples", "box", "Sandbox.qml"), "Item {}\n")
    check("source without git: unknown", stamp() == ("unknown\n", '#define CLAY_COMMIT "unknown"\n'), stamp())
    git(source, "init", "-q")
    git(source, "add", ".")
    git(source, "commit", "-q", "-m", "one")
    commit = git(source, "rev-parse", "HEAD")
    check("a commit: its hash, and eight characters for people",
          stamp() == (commit + "\n", f'#define CLAY_COMMIT "{commit[:8]}"\n'), stamp())
    before = os.stat(os.path.join(out, "claycommit.h")).st_mtime_ns
    stamp()
    check("the same again touches nothing", os.stat(os.path.join(out, "claycommit.h")).st_mtime_ns == before)
    check("no git on the computer: unknown", stamp(tool="")[0] == "unknown\n")

    put(os.path.join(source, "examples", "box", "Sandbox.qml"), "Item { x: 1 }\n")
    put(os.path.join(source, "new.txt"), "x")
    check("a changed sandbox is no change of the Dojo", stamp()[0] == commit + "\n", stamp())
    put(os.path.join(source, "VERSION"), "2026.17\n")
    check("a changed source is", stamp() == (commit + " with changes\n",
          f'#define CLAY_COMMIT "{commit[:8]} with changes"\n'), stamp())
    git(source, "commit", "-q", "-a", "-m", "two")
    check("a new commit is told", stamp()[0] == git(source, "rev-parse", "HEAD") + "\n", stamp())

    # git status fails there, which must not pass for "no changes"
    library = os.path.join(work, "library")
    put(os.path.join(library, "a.txt"), "a\n")
    git(library, "init", "-q")
    git(library, "add", ".")
    git(library, "commit", "-q", "-m", "a")
    git(source, "-c", "protocol.file.allow=always", "submodule", "--quiet", "add", library, "thirdparty/library")
    git(source, "commit", "-q", "-m", "three")
    check("with a submodule", stamp()[0] == git(source, "rev-parse", "HEAD") + "\n", stamp())
    put(os.path.join(source, "VERSION"), "2026.18\n")
    os.rename(os.path.join(source, ".git", "modules"), os.path.join(work, "modules"))
    check("git cannot tell whether there are changes: unknown, not a bare hash",
          stamp() == ("unknown\n", '#define CLAY_COMMIT "unknown"\n'), stamp())
    os.rename(os.path.join(work, "modules"), os.path.join(source, ".git", "modules"))
    check("once it can, they are told", stamp()[0].endswith(" with changes\n"), stamp())

    inner = os.path.join(source, "thirdparty", "clayground")
    put(os.path.join(inner, "VERSION"), "2026.17\n")
    check("in a folder of another repository: unknown, not that one's", stamp(inner)[0] == "unknown\n", stamp(inner))

print(f"\n{len(failed)} failed")
sys.exit(1 if failed else 0)
