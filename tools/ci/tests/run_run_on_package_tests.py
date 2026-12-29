#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Suite for tools/ci/run_on_package.py (#786): made-up tests on a made-up
package. Each test is one script that writes down that it ran, and ends as it is
told to."""

import json
import os
import subprocess
import sys
import tempfile
import time

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "run_on_package.py")

# made_up.py <how> <file to count in> <program> [more]: how it ends is its exit
# code, "again:<n>" fails n times before it passes, and "hangs" does not end, nor
# does a program it has started, which keeps the output open.
MADE_UP = """\
import os, subprocess, sys, time
how, count, program = sys.argv[1:4]
with open(count, "a") as f:
    f.write("x")
ran = os.path.getsize(count)
print("program:", program)
print("more:", sys.argv[4:])
print("QT_MADE_UP:", os.environ.get("QT_MADE_UP"), "GIVEN:", os.environ.get("GIVEN"), flush=True)
if how == "hangs":
    subprocess.Popen([sys.executable, "-c", "import time; time.sleep(25)"])
    time.sleep(25)
sys.exit(int(ran <= int(how[6:])) if how.startswith("again:") else int(how))
"""

FAILED = []


def check(name, ok, detail=""):
    print(("PASS  " if ok else "FAIL  ") + name + ("" if ok else f"\n{detail}"))
    if not ok:
        FAILED.append(name)


class Run:
    """run_on_package.py on tests of (name, how it ends, properties)."""

    def __init__(self, tests, regex=".", more=(), program="prog", extra=()):
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as work:
            package = os.path.join(work, "package")
            os.makedirs(package)
            open(os.path.join(package, "prog"), "w").close()
            made_up = os.path.join(work, "made_up.py")
            with open(made_up, "w") as f:
                f.write(MADE_UP)
            entries = [{"name": name, "command": ["python-of-the-build", made_up, how, os.path.join(work, name),
                                                  "/the/build/bin/" + program],
                        "properties": [{"name": k, "value": v} for k, v in props.items()]}
                       for name, how, props in tests]
            listed = os.path.join(work, "tests.json")
            with open(listed, "w") as f:
                json.dump({"tests": entries + list(extra)}, f)
            began = time.time()
            done = subprocess.run([sys.executable, SCRIPT, "--tests", listed, "--package", package, "-R", regex, *more],
                                  capture_output=True, text=True, env=dict(os.environ, QT_MADE_UP="of this computer"))
            self.took = time.time() - began
            self.code, self.said = done.returncode, done.stdout + done.stderr
            self.ran = {name: os.path.getsize(os.path.join(work, name))
                        if os.path.exists(os.path.join(work, name)) else 0 for name, _, _ in tests}
            self.program = os.path.join(package, "prog")

    def ends(self, name, code, *lines):
        check(name, self.code == code and all(line in self.said for line in lines),
              f"exit {self.code}, want {code} and {lines}:\n{self.said}")


NETWORK = {"LABELS": ["integration", "network"]}

Run([("good", "0", {}), ("other", "0", {})]).ends("tests that pass: exit 0", 0, "2 of 2 passed")

r = Run([("good", "0", {}), ("bad", "3", {"ENVIRONMENT": ["GIVEN=by the test"]})])
r.ends("a test that fails: exit 1, by its name and code", 1, "FAILED (3) bad", "1 of 2 passed, FAILED: bad")
check("it was given the package's program", f"program: {r.program}" in r.said, r.said)
check("and the test's environment, without this computer's Qt",
      "QT_MADE_UP: None GIVEN: by the test" in r.said, r.said)
check("a test that is not of the network has one try", r.ran["bad"] == 1, r.ran)

r = Run([("slow", "hangs", {"TIMEOUT": 1.0})])
r.ends("a test over its time limit: exit 1", 1, "FAILED (time limit) slow", "FAILED: slow")
check("and nobody waits for the program it started", r.took < 15, f"{r.took:.1f} s")
check("what it said until then is shown", "program: " in r.said, r.said)

Run([("good", "0", {}), ("left_out", "77", {"SKIP_RETURN_CODE": 77})]).ends(
    "a skipped test: exit 0, and it does not count as passed", 0, "1 of 2 passed, skipped: left_out")
Run([("left_out", "77", {})]).ends("the same code without the property is a failure", 1, "FAILED (77) left_out")

r = Run([("net", "again:2", NETWORK)])
r.ends("a network test that passes the third time: exit 0, and it says so", 0, "passed   net", "try 3")
check("after three tries", r.ran["net"] == 3, r.ran)
r = Run([("net", "again:3", NETWORK)])
r.ends("one that would need a fourth: exit 1", 1, "FAILED: net")
check("after three tries, too", r.ran["net"] == 3, r.ran)
r = Run([("plugin", "again:1", {"LABELS": ["plugins/clay_network"]})])
r.ends("a plugin's label with the word in it is no network test", 1, "FAILED: plugin")
check("so it has one try", r.ran["plugin"] == 1, r.ran)

r = Run([("elsewhere", "0", {})], program="not-in-the-package")
r.ends("a test that uses no program of the package: exit 2", 2, "elsewhere runs no program of the package")
check("and it does not run", r.ran["elsewhere"] == 0, r.ran)
Run([("good", "0", {})], regex="^nothing$").ends("a regex that matches nothing: exit 2", 2, "^nothing$")

BINARY = [{"name": "binary", "command": ["/the/build/bin/tst_binary"]}, {"name": "not_built"}]
Run([("good", "0", {})], extra=BINARY).ends(
    "programs of the build are named, not run", 0, "1 of 1 passed", "not run, programs of the build: binary, not_built")
Run([], extra=BINARY).ends("and alone they are nothing to run: exit 2", 2)

Run([("good", "0", {}), ("bad", "1", {})], more=["--also", "bad=--packaged"]).ends(
    "--also hands an argument to its test", 1, "more: ['--packaged']")
Run([("good", "0", {})], more=["--also", "gone=--packaged"]).ends(
    "--also for a test that does not run: exit 2", 2, "gone")

print(f"\n{len(FAILED)} failed")
sys.exit(1 if FAILED else 0)
