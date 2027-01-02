#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Measures how fast a Quest draws a large CAD model (#856).

    examples/cad-plant/measure.py --build-only    first, needs no headset
    examples/cad-plant/measure.py                 installs and measures

It starts the example on the headset that is connected, once for each way of
drawing and for two sizes of the made-up plant, and once for the empty hall, lets
it drive along a fixed way for 30 seconds, and writes what came out to a file:
pictures a second and those that were missed, the GPU's time as the headset says
it, draw calls, how long the model took to show, whether the picture stood still
meanwhile, and the memory.

A headset that nobody wears falls asleep. Wear it, or cover the sensor between its
lenses, and leave its cameras free. No setting of it is changed. A run in which it
fell asleep does not count, and neither does one in which the app did something
else than it was asked for.

Android gives an app its arguments only when it is debuggable. So the app that is
measured is a copy of the package with that one mark; its code is that of the
usual release build. At the end the usual one is installed in its place.

    --seconds N     the length of one drive (30)
    --only NAME     one of the ways alone, such as full-cells; more than once for several
    --out FILE      where the numbers go (build-quest/cad-plant-measure.json)
    --adb PATH      another adb than that of the Android SDK
    --device ID     which headset, when several are connected

"Holds 72" is said of a run when the headset missed at most 1 % of the pictures,
0.72 a second, and in no second more than 7.

Exit code: 0 all of it was measured, 1 something was not, 3 no headset.
"""

import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools", "quest-run"))
sys.dont_write_bytecode = True
import quest_run  # noqa: E402

APP = "org.clayground.cad_plant"
MARK = "cad-plant-measure: "
# Bays of the plant beside the full one: 1.5 million triangles
LARGER = 43
LARGER_ON_QUEST = "/data/local/tmp/clay-cad-plant-larger.dxf"
COPIES = 50
# The arguments of each, and the triangles it has to have
SIZES = {"full": ([], 1258776), "larger": (["--file", LARGER_ON_QUEST], 1503538)}
WAYS = {"cells": [], "mesh": ["--cells", "1"], "copies": ["--copies", str(COPIES)]}
RATE = 72
MOST_MISSED = 0.01 * RATE       # a second, on average
MOST_MISSED_AT_ONCE = 7         # in any one second


def runs(only=None):
    out = [(f"{size}-{way}", args + more, {"way": way, "file": args[1] if args else "", "triangles": triangles})
           for size, (args, triangles) in SIZES.items() for way, more in WAYS.items()]
    # Second: with the first one it says most, should the time run out
    out.insert(1, ("empty", ["--empty"], {"way": "empty", "file": "", "triangles": 0}))
    return [run for run in out if not only or run[0] in only]


def not_asked_for(name, wanted, events):
    """What the app says it does that is not what it was asked for, or None."""
    begins, ready = events.get("begins"), events.get("ready")
    if begins:
        if begins["name"] != name or begins["empty"] != (wanted["way"] == "empty") or begins["file"] != wanted["file"]:
            return f"it measures {begins['name']}, file \"{begins['file']}\""
        if (begins["mostCells"] == 1) != (wanted["way"] == "mesh"):
            return f"it draws at most {begins['mostCells']} cells"
        if begins["copiesFrom"] != (COPIES if wanted["way"] == "copies" else 0):
            return f"it draws copies from {begins['copiesFrom']} places on"
    if ready:
        if ready["triangles"] != wanted["triangles"] or ready["shownTriangles"] != wanted["triangles"]:
            return (f"{ready['shownTriangles']} of {ready['triangles']} triangles are shown, "
                    f"and it should be {wanted['triangles']}")
        if wanted["way"] == "mesh" and ready["meshes"] != 1 or wanted["way"] == "cells" and ready["meshes"] < 2 \
                or (ready["copied"] > 0) != (wanted["way"] == "copies"):
            return f"it is drawn as {ready['meshes']} meshes, {ready['copied']} of them copied"
    return None


def blocked(log):
    """What keeps the headset from starting the app at all, or None. It says so in its
    own log, keeps the start for later, and the app says nothing."""
    for line in log.splitlines():
        found = re.search(r"Launch is blocked because: (.+?)\.?(?: Caching launch\b|$)", line)
        if found and APP in line:
            return (f"the headset did not let the app start: {found.group(1)}. "
                    "Put the headset on, answer what it asks, and start again")
    return None


def not_worn(log):
    """That the headset takes itself for not worn, or sleeps already, or None. It
    would be asleep some 15 seconds after it was woken."""
    started = re.search(rf"Start proc (\d+):{re.escape(APP)}/", log)
    if not started:
        return None
    of_app = [line for line in log.splitlines() if re.match(rf"\S+ \S+\s+{started.group(1)}\s", line)]
    if any("Mounted state at BeginSession: False" in line for line in of_app):
        return "the headset takes itself for not worn: cover the sensor between its lenses, or wear it"
    if MARK in log and any("XR_SESSION_STATE_FOCUSED ->" in line for line in of_app):
        return "the headset fell asleep before the end"
    return None


def said(log):
    """What the app has said in this log: {event: what}, the last of each."""
    out = {}
    for line in log.splitlines():
        at = line.find(MARK)
        if at >= 0:
            try:
                what = json.loads(line[at + len(MARK):])
                out[what["event"]] = what
            except (ValueError, KeyError):
                pass        # a line that the log cut off
    return out


def headset_says(log):
    """The headset's own count while the app drove, from its VrApi lines. It writes
    them for its own shell as well, so only those of the app's process."""
    lines = log.splitlines()
    pid = next((m.group(1) for m in (re.search(r"cad-plant-measure", line) and re.match(r"\S+ \S+\s+(\d+)\s", line)
                                     for line in lines) if m), None)
    of_app = [line for line in lines if re.match(rf"\S+ \S+\s+{pid}\s", line)] if pid else []
    start = next((i for i, line in enumerate(of_app) if MARK in line and '"ready"' in line), len(of_app))
    end = next((i for i, line in enumerate(of_app) if MARK in line and '"result"' in line), len(of_app))
    fps, gpu, missed, asleep = [], [], [], 0
    for line in of_app[start:end]:
        if "XR_SESSION_STATE_FOCUSED ->" in line:
            asleep += 1
        if "VrApi" not in line or "FPS=" not in line:
            continue
        values = dict(re.findall(r"([A-Za-z0-9%&]+)=([0-9.]+)", line))
        fps.append(float(values["FPS"]))
        gpu.append(float(values.get("App", 0)))
        missed.append(float(values.get("Stale", 0)))
    # A line a second, and the first five seconds are the coming to rest
    fps, gpu, missed = fps[6:], gpu[6:], missed[6:]
    mean = lambda v: round(sum(v) / len(v), 2) if v else None
    return {"headsetFpsMean": mean(fps), "headsetFpsLeast": min(fps, default=None),
            "headsetMissedMean": mean(missed), "headsetMissedMost": max(missed, default=None),
            "headsetGpuMsMean": mean(gpu), "headsetGpuMsMost": max(gpu, default=None),
            "headsetSeconds": len(fps), "fellAsleep": asleep}


def judged(result):
    """Adds whether the run counts and whether it holds 72 pictures a second. The
    rule was set before there were any numbers."""
    why = None
    if result["fellAsleep"] or result.get("gaps"):
        why = f"the headset fell asleep {max(result['fellAsleep'], result.get('gaps') or 0)} times"
    elif not result["headsetSeconds"]:
        why = "the headset has counted nothing"
    elif abs(result["headsetFpsMean"] - result["perSecond"]) > 2:
        why = "the app and the headset count differently"
    result["counts"] = why is None
    if why:
        result["countsNotBecause"] = why
        result["holds"] = None
    else:
        result["holds"] = (result["headsetMissedMean"] <= MOST_MISSED
                           and result["headsetMissedMost"] <= MOST_MISSED_AT_ONCE)
    return result


class Headset:
    def __init__(self, adb, serial):
        self.base = [adb] + (["-s", serial] if serial else [])

    def run(self, *args, timeout=60):
        r = subprocess.run(self.base + list(args), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, errors="replace", timeout=timeout)
        return r.returncode, r.stdout

    def memory(self):
        _, out = self.run("shell", f"dumpsys meminfo {APP}", timeout=20)
        found = re.search(r"TOTAL(?: PSS)?:?\s+(\d+)", out)
        return int(found.group(1)) // 1024 if found else None

    def install(self, apk):
        """True when this very package is on the headset then."""
        code, out = self.run("install", "-r", apk, timeout=300)
        if code != 0:
            print("not installed: " + out.strip(), file=sys.stderr)
            return False
        with open(apk, "rb") as f:
            digest = hashlib.sha256(f.read()).hexdigest()
        _, there = self.run("shell", f"sha256sum $(pm path {APP} | cut -d: -f2)")
        return digest in there

    def measure(self, name, args, wanted, seconds, log_path, patience):
        self.run("shell", f"am force-stop {APP}")
        self.run("logcat", "-c")
        # Once: what is asked of the headset while it drives costs it time
        self.run("shell", "input keyevent KEYCODE_WAKEUP")
        error = memory = None
        with open(log_path, "w", encoding="utf-8") as log:
            logcat = subprocess.Popen(self.base + ["logcat", "-v", "threadtime"], stdout=log,
                                      stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
            try:
                # Qt splits this one string into the app's arguments
                words = " ".join(["--measure", name, "--seconds", str(seconds)] + args)
                code, out = self.run("shell", f"am start -n {APP}/{quest_run.ACTIVITY} "
                                              f"--es applicationArguments {shlex.quote(words)}")
                if code != 0 or "Error" in out:
                    return {"name": name, "error": "the app did not start: " + out.strip()}
                began = time.monotonic()
                while time.monotonic() < began + seconds + 90:
                    with open(log_path, encoding="utf-8", errors="replace") as so_far:
                        text = so_far.read()
                    events = said(text)
                    error = None if "begins" in events else blocked(text)
                    if error:
                        break
                    if "begins" not in events and time.monotonic() > began + patience:
                        error = "the app does not say that it measures"
                        if "not allowed to use extra arguments" in text:
                            error += ": it is not debuggable, and Android kept its arguments back"
                        break
                    other = not_asked_for(name, wanted, events)
                    if other:
                        error = "the app does something else than it was asked for: " + other
                        break
                    if "result" in events or "failed" in events:
                        break
                    error = not_worn(text)
                    if error:
                        break
                    if "ready" in events and memory is None:
                        memory = self.memory() or 0
                    time.sleep(1)
            finally:
                self.run("shell", f"am force-stop {APP}")
                logcat.terminate()
                logcat.wait()
        if error:
            return {"name": name, "error": error}
        with open(log_path, encoding="utf-8", errors="replace") as whole:
            text = whole.read()
        events = said(text)
        if "result" not in events:
            return {"name": name, "error": events.get("failed", {}).get("why") or
                    "the app said nothing at its end; is the headset awake, and did it ask something?"}
        out = {k: v for k, v in events["result"].items() if k != "event"}
        out.update(headset_says(text))
        out["memoryMB"] = memory or None
        return judged(out)


COLUMNS = [("", "name"), ("triangles", "triangles"), ("holds 72", "holds"), ("pictures/s", "perSecond"),
           ("headset's count", "headsetFpsMean"), ("its least", "headsetFpsLeast"),
           ("missed/s", "headsetMissedMean"), ("most", "headsetMissedMost"), ("GPU ms", "headsetGpuMsMean"),
           ("most", "headsetGpuMsMost"), ("draw calls, most", "drawCallsMost"), ("shows after ms", "loadMs"),
           ("longest picture meanwhile, ms", "longestPictureWhileLoadingMs"), ("MB", "memoryMB")]


def table(results):
    lines = ["| " + " | ".join(title for title, _ in COLUMNS) + " |", "|" + "---|" * len(COLUMNS)]
    shown = {None: "-", True: "yes", False: "no"}
    for r in results:
        if "error" in r or not r["counts"]:
            lines.append(f"| {r['name']} | not valid: {r.get('error') or r['countsNotBecause']} |")
            continue
        lines.append("| " + " | ".join(shown[r.get(key)] if r.get(key) is None or isinstance(r.get(key), bool)
                                       else str(r.get(key)) for _, key in COLUMNS) + " |")
    return "\n".join(lines)


def is_debuggable(apk, aapt2):
    out = subprocess.run([aapt2, "dump", "badging", apk], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         text=True, errors="replace")
    if out.returncode != 0:
        raise SystemExit("aapt2 cannot read " + apk)
    return "application-debuggable" in out.stdout


def build():
    """The usual package and the one to be measured, made of the same build. The
    latter is packed in a folder of its own, so nothing else ever finds it."""
    built = subprocess.run([sys.executable, os.path.join(REPO, "tools", "quest-run", "quest_run.py"),
                            "cad_plant", "--build-only", "--json"], stdout=subprocess.PIPE, text=True)
    if built.returncode != 0:
        raise SystemExit(1)
    usual = json.loads(built.stdout)["build"]["apk"]
    sdk, java = quest_run.find_sdk(), quest_run.find_java()
    aapt2 = quest_run.find_build_tool(sdk, "aapt2")
    if is_debuggable(usual, aapt2):
        raise SystemExit("the usual package is debuggable, and must never be")
    out = os.path.join(REPO, "build-quest", "cad-plant-measure")
    log = os.path.join(out, "build.log")
    project = os.path.join(out, "android-build")
    os.makedirs(out, exist_ok=True)
    shutil.rmtree(project, ignore_errors=True)
    shutil.copytree(os.path.join(REPO, "build-quest", "examples", "cad-plant", "android-build"), project,
                    ignore=shutil.ignore_patterns("build", ".gradle", "*.apk"))
    env = dict(os.environ, JAVA_HOME=java, ANDROID_SDK_ROOT=sdk, ANDROID_HOME=sdk)
    quest_run.must("packing the app to be measured", [os.path.join(project, "gradlew"), "--no-daemon", "-p", project,
                                                      "assembleDebug"], log, env=env, cwd=project)
    packed = os.path.join(project, "build", "outputs", "apk", "debug", "android-build-debug.apk")
    measured = os.path.join(out, "cad_plant-measured.apk")
    quest_run.sign_for_development(packed, measured, sdk, java, env, log)
    if not is_debuggable(measured, aapt2):
        raise SystemExit("the package to be measured is not debuggable, so it would get no arguments")
    if libraries(usual) != libraries(measured):
        raise SystemExit("the two packages do not have the same code")
    print(f"built: {usual}\n       {measured}", flush=True)
    return usual, measured


def libraries(apk):
    """The checksums of the native code in a package."""
    import zipfile
    with zipfile.ZipFile(apk) as z:
        return {i.filename: i.CRC for i in z.infolist() if i.filename.endswith(".so")}


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--build-only", action="store_true")
    p.add_argument("--no-install", action="store_true", help="for the tests: the app is there already, as it is to be")
    p.add_argument("--seconds", type=int, default=30)
    p.add_argument("--patience", type=int, default=20, help="for the tests: seconds until the app has to say something")
    p.add_argument("--only", action="append")
    p.add_argument("--out", default=os.path.join(REPO, "build-quest", "cad-plant-measure.json"))
    p.add_argument("--adb")
    p.add_argument("--device")
    args = p.parse_args(argv)
    todo = runs(args.only)
    unknown = set(args.only or []) - {name for name, _, _ in todo}
    if unknown:
        p.error("no such way: " + ", ".join(sorted(unknown)))

    if not args.no_install:
        usual, measured = build()
        if args.build_only:
            return 0
    adb = args.adb or os.path.join(quest_run.find_sdk(), "platform-tools", "adb")
    headset = Headset(adb, args.device)
    if headset.run("get-state")[1].strip() != "device":
        print("no headset is connected", file=sys.stderr)
        return 3
    folder = os.path.dirname(os.path.abspath(args.out))
    os.makedirs(folder, exist_ok=True)
    results, back = [], True
    try:
        if not args.no_install and not headset.install(measured):
            return 1
        if any(wanted["file"] for _, _, wanted in todo):
            with tempfile.TemporaryDirectory() as temp:
                larger = os.path.join(temp, "larger.dxf")
                subprocess.run([sys.executable, os.path.join(REPO, "plugins/clay_cad/tests/data/make_plant.py"),
                                str(LARGER), larger], check=True, stdout=subprocess.DEVNULL)
                headset.run("push", larger, LARGER_ON_QUEST)
                headset.run("shell", f"chmod 644 {LARGER_ON_QUEST}")
        for name, more, wanted in todo:
            print(f"{name} ...", flush=True)
            results.append(headset.measure(name, more, wanted, args.seconds,
                                           os.path.join(folder, f"cad-plant-{name}.log"), args.patience))
            # After each: what is there is kept when somebody pulls the cable
            with open(args.out, "w", encoding="utf-8") as out:
                json.dump(results, out, indent=1)
            if "error" in results[-1]:
                # It would be the same for the others
                print("stopped: " + results[-1]["error"], file=sys.stderr)
                break
    finally:
        headset.run("shell", f"rm -f {LARGER_ON_QUEST}")
        if not args.no_install:
            back = headset.install(usual)
            print("the usual app is installed again" if back else "THE USUAL APP IS NOT INSTALLED AGAIN", flush=True)
    print("\n" + table(results) + "\n\n" + args.out)
    return 0 if back and len(results) == len(todo) and all(r.get("counts") for r in results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
