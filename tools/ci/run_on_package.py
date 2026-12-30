#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Runs tests of the suite on a packaged Dojo, on a computer without the build
(#786). dojo-package.yml does it on fresh runners with Windows and macOS.

  ctest --test-dir build --show-only=json-v1 > tests.json      where it was built
  run_on_package.py --tests tests.json --package <dir> -R <regex> [--jobs N]
                    [--also <test>=<argument>]...

It takes what CTest would run - the command, the environment, the time limit -
and puts the package's programs in the place of the build's, so there is no
second list of tests to keep up. Only tests that are Python scripts can run: the
C++ ones are programs of the build. Those a regex names are listed at the end.

The PATH has nothing but the system and git, and no variable of Qt is set, so
the programs have only what the package carries. The checkout has to lie where
it lay for the build, as on GitHub's runners. A failed test labeled network runs
up to twice more, as in the CI (ctest_retry.py), and is named.

Exit code: 0 = all passed or skipped, 1 = a test failed, 2 = nothing to run.
"""

import argparse
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

NETWORK_RETRIES = 2


def properties(test):
    return {p["name"]: p["value"] for p in test.get("properties", [])}


def command_on(package, command):
    """The command with this Python and the package's programs, and how many."""
    out, programs = [sys.executable], 0
    for arg in command[1:]:
        name = re.split(r"[/\\]", arg)[-1]
        if re.search(r"[/\\]bin[/\\][^/\\]+$", arg) and os.path.isfile(os.path.join(package, name)):
            arg = os.path.join(package, name)
            programs += 1
        out.append(arg)
    return out, programs


def environment(props, work):
    env = {k: v for k, v in os.environ.items() if not re.match(r"(QT|QML|CLAY)", k, re.I)}
    if os.name == "nt":
        root = os.environ["SystemRoot"]
        path = [os.path.join(root, "System32"), root]
    else:
        path = ["/usr/bin", "/bin", "/usr/sbin"]
    git = shutil.which("git")
    if git:
        path.append(os.path.dirname(git))
    env["PATH"] = os.pathsep.join(path)
    env.update(v.split("=", 1) for v in props.get("ENVIRONMENT", []))
    # The build's folders are not here
    env["CLAY_STORAGE_DIR"] = os.path.join(work, "store")
    env["CLAY_NET_GYM_LOG_ROOT"] = os.path.join(work, "net-gym-logs")
    env["PYTHONIOENCODING"] = "utf-8"
    return env


def run(test, package, more):
    props = properties(test)
    tries = 1 + (NETWORK_RETRIES if "network" in props.get("LABELS", []) else 0)
    said = ""
    for n in range(1, tries + 1):
        work = tempfile.mkdtemp(prefix="clay-package-")
        began = time.time()
        # Into a file: a program the test started keeps a pipe open when the test
        # is ended at its time limit, and on Windows that would be waited for
        output = os.path.join(work, "output.txt")
        with open(output, "wb") as out:
            try:
                code = subprocess.run(command_on(package, test["command"])[0] + more,
                                      env=environment(props, work), cwd=work, stdout=out,
                                      stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                      timeout=props.get("TIMEOUT", 300)).returncode
            except subprocess.TimeoutExpired:
                code = "time limit"
        with open(output, encoding="utf-8", errors="replace") as out:
            said = out.read()
        shutil.rmtree(work, ignore_errors=True)
        took = time.time() - began
        if code == 0:
            return "passed", n, took, said
        if code == props.get("SKIP_RETURN_CODE"):
            return "skipped", n, took, said
    return f"FAILED ({code})", tries, took, said


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tests", required=True)
    ap.add_argument("--package", required=True)
    ap.add_argument("-R", required=True, dest="regex")
    ap.add_argument("--jobs", type=int, default=1)
    ap.add_argument("--also", action="append", default=[], metavar="TEST=ARGUMENT",
                    help="one more argument for a test that has to know it runs on a package")
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    package = os.path.abspath(args.package)

    # PowerShell writes a file with a mark at its beginning
    with open(args.tests, encoding="utf-8-sig") as f:
        named = [t for t in json.load(f)["tests"] if re.search(args.regex, t["name"])]
    scripts = [t for t in named if len(t.get("command", [])) > 1 and t["command"][1].endswith(".py")]
    if not scripts:
        print(f"no test that can run here matches {args.regex}")
        return 2
    for t in scripts:
        if command_on(package, t["command"])[1] == 0:
            print(f"{t['name']} runs no program of the package {package}")
            return 2

    more = {}
    for name, arg in (a.split("=", 1) for a in args.also):
        more.setdefault(name, []).append(arg)
    if unknown := set(more) - {t["name"] for t in scripts}:
        print(f"--also names what does not run here: {', '.join(sorted(unknown))}")
        return 2

    results = {}
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        running = {pool.submit(run, t, package, more.get(t["name"], [])): t["name"] for t in scripts}
        for f in concurrent.futures.as_completed(running):
            name = running[f]
            result, tries, took, said = f.result()
            results[name] = result
            print(f"{result:8} {name} ({took:.1f} s{f', try {tries}' if tries > 1 else ''})", flush=True)
            if result != "passed":
                print("".join("    " + line + "\n" for line in said.splitlines()[-120:]), flush=True)

    count = {what: sorted(n for n, r in results.items() if r.startswith(what))
             for what in ("passed", "skipped", "FAILED")}
    print(f"\n{len(count['passed'])} of {len(results)} passed"
          + (f", skipped: {', '.join(count['skipped'])}" if count["skipped"] else "")
          + (f", FAILED: {', '.join(count['FAILED'])}" if count["FAILED"] else ""))
    others = [t["name"] for t in named if t not in scripts]
    if others:
        print("not run, programs of the build: " + ", ".join(others))
    return 1 if count["FAILED"] else 0


if __name__ == "__main__":
    sys.exit(main())
