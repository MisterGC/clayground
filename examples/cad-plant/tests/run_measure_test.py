# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""measure.py with a stand-in for adb: what it asks the headset, what it makes of
the answers, and which runs it does not let count. No headset and no build."""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

ADB = r'''#!%(python)s
import json, os, sys, time
ROOT = %(root)r
case = open(ROOT + "/case").read()
args = sys.argv[1:]
with open(ROOT + "/calls", "a") as f: f.write(" ".join(args) + "\n")
if args[0] == "get-state": print("device")
elif args[:1] == ["logcat"] and "-c" not in args:
    while not os.path.exists(ROOT + "/started"): time.sleep(0.02)
    words = open(ROOT + "/started").read().split()
    os.remove(ROOT + "/started")
    arg = lambda name, otherwise: words[words.index(name) + 1] if name in words else otherwise
    def line(text, pid=42): print("01-01 10:00:00.000 %%5d    43 D x       : %%s" %% (pid, text), flush=True)
    say = lambda what: line("cad-plant-measure: " + json.dumps(what))
    api = lambda fps, missed, gpu, pid=42: line("FPS=%%d/72,Prd=35ms,Tear=0,Early=0,Stale=%%d,Stale2/5/10/max=0/0/0/1,"
                                                "VSnc=1,App=%%.2fms,GD=0.00ms,CPU&GPU=9.1ms VrApi" %% (fps, missed, gpu), pid)
    name, empty, file = arg("--measure", ""), "--empty" in words, arg("--file", "")
    # Another app's start is no business of this one
    blocked = "SystemUXController: Launch is blocked because: a %%s dialog is currently showing. Caching launch  for component %%s/x"
    line(blocked %% ("Store", "com.example.other"), 7)
    if case == "blocked":
        line(blocked %% ("Guardian", "org.clayground.cad_plant"), 7)
        time.sleep(20)
    line("Start proc 42:org.clayground.cad_plant/u0a193 for top-activity", 1506)
    # The headset's shell says it for itself as well
    line("Mounted state at BeginSession: False", 7)
    line("Mounted state at BeginSession: " + str(case != "not worn"))
    if case == "kept back":
        line("Not in debug mode! It is not allowed to use extra arguments in non-debug mode.")
        time.sleep(20)
    say({"name": "other" if case == "another name" else name, "event": "begins", "empty": empty, "file": file,
         "seconds": 1, "mostCells": int(arg("--cells", 64)), "copiesFrom": int(arg("--copies", 0))})
    api(5, 60, 40)
    if case == "does not show":
        say({"name": name, "event": "failed", "why": "it did not show"}); time.sleep(20)
    triangles = 0 if empty else 1503538 if file else 1258776
    shown = 0 if case == "nothing is there" else triangles
    meshes = 0 if empty else 1 if arg("--cells", "") == "1" else 54
    say({"name": name, "event": "ready", "ms": 900, "parts": 1, "triangles": triangles, "shownTriangles": shown,
         "meshes": meshes, "copied": 9 if "--copies" in words else 0})
    for i in range(6): api(30, 9, 20)
    for i in range(4):
        api(72 - i %% 2, {"misses": 2, "stutters": 8 * (i == 2)}.get(case, i == 1), 8 + i / 10)
        api(3, 69, 1, pid=7)        # the headset's own shell
    if case == "falls asleep":
        line("PostSessionStateChange:[pid: 42] XR_SESSION_STATE_FOCUSED -> XR_SESSION_STATE_VISIBLE")
        time.sleep(20)
    if case == "asleep": line("PostSessionStateChange:[pid: 42] XR_SESSION_STATE_FOCUSED -> XR_SESSION_STATE_VISIBLE")
    if case != "asleep": time.sleep(1.5)
    say({"name": name, "event": "result", "triangles": triangles, "perSecond": 71.9, "gaps": 0, "drawCallsMost": 40,
         "loadMs": 900})
    line("PostSessionStateChange:[pid: 42] XR_SESSION_STATE_FOCUSED -> XR_SESSION_STATE_VISIBLE")
    time.sleep(20)
elif args[0] == "shell" and args[1].startswith("am start"):
    with open(ROOT + "/next", "w") as f: f.write(args[1].split("applicationArguments ")[1].strip("'"))
    os.rename(ROOT + "/next", ROOT + "/started")
    print("Starting: Intent")
elif args[0] == "shell" and args[1].startswith("dumpsys meminfo"): print("  TOTAL PSS:   512000   TOTAL RSS: 9")
'''


def main():
    with tempfile.TemporaryDirectory() as root:
        adb, out = os.path.join(root, "adb"), os.path.join(root, "out.json")
        with open(adb, "w") as f:
            f.write(ADB % {"python": sys.executable, "root": root})
        os.chmod(adb, 0o755)

        def run(case, *only):
            for name, text in (("case", case), ("calls", "")):
                with open(os.path.join(root, name), "w") as f:
                    f.write(text)
            r = subprocess.run([sys.executable, os.path.join(HERE, "..", "measure.py"), "--no-install", "--adb", adb,
                                "--patience", "2", "--seconds", "1", "--out", out]
                               + [a for name in only for a in ("--only", name)],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            with open(out) as f:
                found = json.load(f)
            with open(os.path.join(root, "calls")) as f:
                return r.returncode, r.stdout, found, f.read()

        code, text, found, calls = run("good", "larger-copies", "empty")
        assert code == 0 and [r["name"] for r in found] == ["empty", "larger-copies"], text
        got = found[1]
        # Neither what was before the model was there, nor the coming to rest, nor
        # what the headset says of its own shell
        assert got["headsetFpsMean"] == 71.5 and got["headsetFpsLeast"] == 71 and got["headsetSeconds"] == 4, got
        assert got["headsetMissedMean"] == 0.25 and got["headsetMissedMost"] == 1, got
        assert got["headsetGpuMsMean"] == 8.15 and got["headsetGpuMsMost"] == 8.3, got
        assert got["counts"] and got["holds"] and got["memoryMB"] == 500 and got["fellAsleep"] == 0, got
        assert "| larger-copies | 1503538 | yes | 71.9 | 71.5 |" in text, text
        for wanted in ("--measure larger-copies --seconds 1 --file /data/local/tmp/clay-cad-plant-larger.dxf --copies 50",
                       "--measure empty --seconds 1 --empty", "push ", "rm -f /data/local/tmp/clay-cad-plant-larger.dxf"):
            assert wanted in calls, calls
        # No setting of the headset, and it is woken once for each run
        assert "settings" not in calls and "svc" not in calls and calls.count("KEYCODE_WAKEUP") == 2, calls

        # It counts, and does not hold
        for case in ("misses", "stutters"):
            code, text, found, _ = run(case, "full-cells")
            assert code == 0 and found[0]["counts"] and found[0]["holds"] is False, (case, text)
            assert "| full-cells | 1258776 | no |" in text, text
        # It does not count
        code, text, found, _ = run("asleep", "full-mesh")
        assert code == 1 and not found[0]["counts"] and found[0]["holds"] is None, text
        assert "not valid: the headset fell asleep 1 times" in text, text
        for case, why in (("blocked", "start: a Guardian dialog is currently showing. Put"),
                          ("kept back", "not debuggable"), ("another name", "it measures other"),
                          ("nothing is there", "0 of 1258776 triangles are shown"), ("does not show", "it did not show"),
                          ("not worn", "takes itself for not worn"), ("falls asleep", "fell asleep before the end")):
            code, text, found, calls = run(case, "full-cells", "full-mesh")
            # And the others are not tried
            assert code == 1 and len(found) == 1 and why in found[0]["error"], (case, text)
            assert calls.count("am start") == 1 and calls.splitlines()[-1].startswith("shell rm -f"), calls
            assert calls.splitlines()[-2].endswith("am force-stop org.clayground.cad_plant"), calls
        bad = subprocess.run([sys.executable, os.path.join(HERE, "..", "measure.py"), "--no-install", "--only", "nothing"],
                             stderr=subprocess.DEVNULL)
        assert bad.returncode == 2
    print("ok")


main()
