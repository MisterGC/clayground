#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Measures how fast a Quest draws a large CAD model (#856).

    examples/cad-plant/measure.py --build-only    first, needs no headset
    examples/cad-plant/measure.py                 installs and measures

It starts the example on the headset that is connected, once for each way of
drawing and for two sizes of the made-up plant, lets it drive along a fixed way
for 30 seconds, and writes what came out to a file: pictures a second, the GPU's
time as the headset says it, draw calls, how long the model took to show, whether
the picture stood still meanwhile, and the memory. Nobody has to wear the headset:
it is kept awake and lies on a table with its cameras free. It can be run again
at any time, and ends with the app stopped.

    --seconds N     the length of one drive (30)
    --only NAME     one of the ways alone, such as full-cells
    --out FILE      where the numbers go (build-quest/cad-plant-measure.json)
    --adb PATH      another adb than that of the Android SDK
    --device ID     which headset, when several are connected

Exit code: 0 all of it was measured, 1 something was not, 3 no headset.
"""

import argparse
import json
import os
import re
import shlex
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
WAYS = {"mesh": ["--cells", "1"], "cells": [], "copies": ["--copies", "50"]}


def runs(only=None):
    out = []
    for size, file in (("full", []), ("larger", ["--file", LARGER_ON_QUEST])):
        for way, args in WAYS.items():
            if only in (None, f"{size}-{way}"):
                out.append((f"{size}-{way}", file + args))
    return out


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
    """The headset's own count, from its VrApi lines after the model was there."""
    lines = log.splitlines()
    start = next((i for i, line in enumerate(lines) if MARK in line and '"ready"' in line), 0)
    fps, gpu, stale = [], [], []
    for line in lines[start:]:
        if "VrApi" not in line or "FPS=" not in line:
            continue
        values = dict(re.findall(r"([A-Za-z0-9%&]+)=([0-9.]+)", line))
        fps.append(float(values["FPS"]))
        if "App" in values:
            gpu.append(float(values["App"]))
        if "Stale" in values:
            stale.append(float(values["Stale"]))
    # The first seconds are the coming to rest
    fps, gpu, stale = fps[3:], gpu[3:], stale[3:]
    mean = lambda v: round(sum(v) / len(v), 2) if v else None
    return {"headsetFpsMean": mean(fps), "headsetFpsLeast": min(fps) if fps else None,
            "headsetGpuMsMean": mean(gpu), "headsetGpuMsMost": max(gpu) if gpu else None,
            "headsetStaleMean": mean(stale)}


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

    def measure(self, name, args, seconds, log_path):
        self.run("shell", f"am force-stop {APP}")
        self.run("logcat", "-c")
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
                until, memory = time.monotonic() + seconds + 90, []
                while time.monotonic() < until:
                    # Else it falls asleep with nobody in it
                    self.run("shell", "input keyevent KEYCODE_WAKEUP")
                    with open(log_path, encoding="utf-8", errors="replace") as so_far:
                        events = said(so_far.read())
                    if "result" in events or "failed" in events:
                        break
                    if "ready" in events:
                        memory.append(self.memory())
                    time.sleep(2)
            finally:
                self.run("shell", f"am force-stop {APP}")
                logcat.terminate()
                logcat.wait()
        with open(log_path, encoding="utf-8", errors="replace") as whole:
            text = whole.read()
        events = said(text)
        if "result" not in events:
            return {"name": name, "error": events.get("failed", {}).get("why") or
                    "the app said nothing at its end; is the headset awake, and did it ask something?"}
        out = {k: v for k, v in events["result"].items() if k != "event"}
        out.update(headset_says(text))
        out["memoryMB"] = max([m for m in memory if m], default=None)
        return out


COLUMNS = [("", "name"), ("triangles", "triangles"), ("pictures/s", "perSecond"), ("headset's count", "headsetFpsMean"),
           ("its least", "headsetFpsLeast"), ("GPU ms", "headsetGpuMsMean"), ("most", "headsetGpuMsMost"),
           ("draw calls, most", "drawCallsMost"), ("shows after ms", "loadMs"),
           ("longest picture meanwhile, ms", "longestPictureWhileLoadingMs"), ("MB", "memoryMB")]


def table(results):
    lines = ["| " + " | ".join(title for title, _ in COLUMNS) + " |", "|" + "---|" * len(COLUMNS)]
    for r in results:
        lines.append(f"| {r['name']} | {r['error']} |" if "error" in r else
                     "| " + " | ".join("-" if r.get(key) is None else str(r.get(key)) for _, key in COLUMNS) + " |")
    return "\n".join(lines)


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--build-only", action="store_true")
    p.add_argument("--no-install", action="store_true", help="the app is there already, as it is to be")
    p.add_argument("--seconds", type=int, default=30)
    p.add_argument("--only")
    p.add_argument("--out", default=os.path.join(REPO, "build-quest", "cad-plant-measure.json"))
    p.add_argument("--adb")
    p.add_argument("--device")
    args = p.parse_args(argv)
    todo = runs(args.only)
    if not todo:
        p.error("no such way: " + args.only)

    if not args.no_install:
        built = subprocess.run([sys.executable, os.path.join(REPO, "tools", "quest-run", "quest_run.py"),
                                "cad_plant", "--build-only", "--json"], stdout=subprocess.PIPE, text=True)
        if built.returncode != 0:
            return 1
        apk = json.loads(built.stdout)["build"]["apk"]
        print("built: " + apk, flush=True)
        if args.build_only:
            return 0
    adb = args.adb or os.path.join(quest_run.find_sdk(), "platform-tools", "adb")
    headset = Headset(adb, args.device)
    if headset.run("get-state")[1].strip() != "device":
        print("no headset is connected", file=sys.stderr)
        return 3
    if not args.no_install:
        code, out = headset.run("install", "-r", apk, timeout=300)
        if code != 0:
            print("not installed: " + out.strip(), file=sys.stderr)
            return 1
    folder = os.path.dirname(os.path.abspath(args.out))
    os.makedirs(folder, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        larger = os.path.join(temp, "larger.dxf")
        subprocess.run([sys.executable, os.path.join(REPO, "plugins/clay_cad/tests/data/make_plant.py"),
                        str(LARGER), larger], check=True, stdout=subprocess.DEVNULL)
        headset.run("push", larger, LARGER_ON_QUEST)
        headset.run("shell", f"chmod 644 {LARGER_ON_QUEST}")
    results = []
    try:
        for name, more in todo:
            print(f"{name} ...", flush=True)
            results.append(headset.measure(name, more, args.seconds, os.path.join(folder, f"cad-plant-{name}.log")))
            # After each: what is there is kept when somebody pulls the cable
            with open(args.out, "w", encoding="utf-8") as out:
                json.dump(results, out, indent=1)
    finally:
        headset.run("shell", f"rm -f {LARGER_ON_QUEST}")
    print("\n" + table(results) + "\n\n" + args.out)
    return 0 if len(results) == len(todo) and not any("error" in r for r in results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
