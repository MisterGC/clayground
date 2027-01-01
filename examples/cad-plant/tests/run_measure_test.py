# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""measure.py with a stand-in for adb: what it asks the headset, and what it
makes of the answers. No headset and no build."""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

ADB = r'''#!%(python)s
import json, os, sys, time
ROOT = %(root)r
args = sys.argv[1:]
with open(ROOT + "/calls", "a") as f: f.write(" ".join(args) + "\n")
if args[0] == "get-state": print("device")
elif args[:1] == ["logcat"] and "-c" not in args:
    while not os.path.exists(ROOT + "/started"): time.sleep(0.02)
    words = open(ROOT + "/started").read().split()
    os.remove(ROOT + "/started")
    name = words[words.index("--measure") + 1]
    say = lambda what: print("01-01 10:00:00.000  42  43 D qml     : cad-plant-measure: " + json.dumps(what), flush=True)
    api = "01-01 10:00:0%%d.000  42  99 I VrApi   : FPS=%%d/72,Prd=35ms,Tear=0,Early=0,Stale=%%d,VSnc=1,App=%%sms,GD=0.00ms,CPU&GPU=9.1ms"
    print(api %% (0, 5, 60, "40.0"), flush=True)
    if name == "larger-mesh":
        say({"name": name, "event": "failed", "why": "it did not show"}); time.sleep(20)
    say({"name": name, "event": "ready", "ms": 900})
    for i in range(3): print(api %% (1, 30, 9, "20.00"), flush=True)
    for i in range(4): print(api %% (2, 72 - i, i, "8.%%d0" %% i), flush=True)
    time.sleep(2.5)
    say({"name": name, "event": "result", "triangles": 5, "perSecond": 71.9, "drawCallsMost": 40, "loadMs": 900})
    time.sleep(20)
elif args[0] == "shell" and args[1].startswith("am start"):
    with open(ROOT + "/next", "w") as f: f.write(args[1].split("applicationArguments ")[1].strip("'"))
    os.rename(ROOT + "/next", ROOT + "/started")
    print("Starting: Intent")
elif args[0] == "shell" and args[1].startswith("dumpsys meminfo"): print("  TOTAL PSS:   512000   TOTAL RSS: 9")
'''


def main():
    with tempfile.TemporaryDirectory() as root:
        adb = os.path.join(root, "adb")
        with open(adb, "w") as f:
            f.write(ADB % {"python": sys.executable, "root": root})
        os.chmod(adb, 0o755)
        out = os.path.join(root, "out.json")

        def run(*more):
            return subprocess.run([sys.executable, os.path.join(HERE, "..", "measure.py"), "--no-install", "--adb", adb,
                                   "--seconds", "1", "--out", out] + list(more), stdout=subprocess.PIPE, text=True)
        r = run("--only", "larger-copies")
        assert r.returncode == 0, r.stdout
        found = json.load(open(out))
        assert len(found) == 1 and found[0]["name"] == "larger-copies", found
        got = found[0]
        # Neither what was before the model was there nor the first seconds of it
        assert got["headsetFpsMean"] == 70.5 and got["headsetFpsLeast"] == 69, got
        assert got["headsetGpuMsMean"] == 8.15 and got["headsetGpuMsMost"] == 8.3, got
        assert got["memoryMB"] == 500 and got["perSecond"] == 71.9, got
        assert "| larger-copies | 5 | 71.9 | 70.5 |" in r.stdout, r.stdout
        calls = open(os.path.join(root, "calls")).read()
        for wanted in ("--measure larger-copies --seconds 1 --file /data/local/tmp/clay-cad-plant-larger.dxf --copies 50",
                       "KEYCODE_WAKEUP", "push ", "rm -f /data/local/tmp/clay-cad-plant-larger.dxf"):
            assert wanted in calls, calls
        assert calls.splitlines()[-2].endswith("am force-stop org.clayground.cad_plant"), calls

        r = run("--only", "larger-mesh")
        assert r.returncode == 1 and "it did not show" in r.stdout, r.stdout
        assert json.load(open(out))[0]["error"] == "it did not show"
        assert run("--only", "no-such-way").returncode == 2
    print("ok")


main()
