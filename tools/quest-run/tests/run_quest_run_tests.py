#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""quest-run's own checks (#699), without a headset, Qt or the Android tools.

The command runs as a person runs it, in a home folder of its own, against
stand-ins: an adb with a made-up headset that answers what the scene of the
check says and writes down every call, and a cmake, an apksigner and a keytool
that only leave the files behind the real ones would. How a real headset words
its answers is not covered here.

    python3 tools/quest-run/tests/run_quest_run_tests.py
"""

import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(os.path.dirname(HERE), "quest_run.py")
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(HERE))
import quest_run as Q  # noqa: E402

FAILED = []


def check(name, ok, detail=""):
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail and not ok else ""))
    if not ok:
        FAILED.append(name)


# The headset: scene.json says what it is and does, state.json what happened
FAKE_ADB = r'''#!%(python)s
import json, os, sys, time
ROOT = %(root)r
scene = json.load(open(ROOT + "/scene.json"))
args = sys.argv[1:]
with open(ROOT + "/calls", "a") as f:
    f.write(" ".join(args) + "\n")
def has(name): return os.path.exists(ROOT + "/" + name)
def put(name): open(ROOT + "/" + name, "w").close()
if args[0] == "devices":
    print("* daemon not running; starting now at tcp:5037\nList of devices attached")
    for d in scene["devices"]: print(d)
    if has("wifi-on"): print(scene["wifi"] + " device product:eureka model:Quest_3 device:eureka")
    sys.exit()
if args[0] == "connect":
    if has("listening") or scene.get("listening"): put("wifi-on"); print("connected to " + args[1])
    else: print("failed to connect to " + args[1])
    sys.exit()
serial, args = args[1], args[2:]
if args[0] == "tcpip": put("listening"); print("restarting in TCP mode port: 5555"); sys.exit()
if args[0] == "install":
    print(scene.get("install", "Performing Streamed Install\nSuccess"))
    sys.exit(0 if "install" not in scene else 1)
if args[0] == "logcat":
    print("--------- beginning of main\n12-22 10:00:00.000   900   900 I Old: a line from before", flush=True)
    while not has("started"): time.sleep(0.02)
    for line in scene["log"]:
        print("12-22 10:00:01.000 " + line, flush=True)
    put("logged")
    if scene.get("lost"): put("gone"); sys.exit()
    while True: time.sleep(1)
if has("gone"): print("error: device not found"); sys.exit(1)
line = args[1]
if line.startswith("getprop"): print(scene["ids"].get(serial, "ID1") + "\n14")
elif line.startswith("ip "): print(scene.get("ip", ""))
elif line.startswith("am start"):
    print(scene.get("start", "Starting: Intent { cmp=x }"))
    if "start" not in scene: put("started")
elif line.startswith("am force-stop"):
    if has("started"): put("stopped")
elif line.startswith("pidof"):
    ended = scene.get("exit") is not None and has("logged")
    if has("started") and not has("stopped") and not ended and not scene.get("no_process"): print("4242")
    print("answered")
elif line.startswith("dumpsys"): print(scene["exit"])
else: sys.exit("stand-in adb: " + line)
'''

FAKE_CMAKE = r'''#!%(python)s
import json, os, sys
ROOT = %(root)r
args = sys.argv[1:]
with open(ROOT + "/calls", "a") as f:
    f.write("cmake " + " ".join(args) + " JAVA_HOME=" + os.environ["JAVA_HOME"] + "\n")
if args[0] != "--build":     # a configure: -S <source> -B <build> ..., or <build>
    build = args[3] if args[0] == "-S" else args[0]
    os.makedirs(build + "/quest-apps", exist_ok=True)
    open(build + "/build.ninja", "w").close()
    open(build + "/CMakeCache.txt", "w").write("Qt6_DIR:PATH=" + ROOT + "/Qt/6.11.1/android_arm64_v8a/lib/cmake/Qt6\n")
    for app in open(ROOT + "/project/CMakeLists.txt").read().split():
        json.dump({"name": app, "id": "org.clayground." + app, "version": "1.2",
                   "target": app + "_make_apk", "apk": build + "/" + app + ".apk"},
                  open(build + "/quest-apps/" + app + ".json", "w"))
elif os.path.exists(ROOT + "/broken"):
    print("Room.qml:7: error: expected token"); sys.exit(1)
else:
    apk = args[1] + "/" + args[3].replace("_make_apk", ".apk")
    if not os.path.exists(apk): open(apk, "w").write("apk")
'''

FAKE_SIGNER = r'''#!%(python)s
import sys
with open(%(root)r + "/calls", "a") as f:
    f.write("sign " + " ".join(sys.argv[1:]) + "\n")
open(sys.argv[sys.argv.index("--out") + 1], "w").write("signed apk")
'''

FAKE_KEYTOOL = r'''#!%(python)s
import sys
open(sys.argv[sys.argv.index("-keystore") + 1], "w").write("key")
'''

CABLE = "2G0YC1 device usb:1-1 product:eureka model:Quest_3 device:eureka transport_id:1"
APP = ["  800   810 I ActivityManager: Start proc 4242:org.clayground.my_room/u0a99 for activity",
       " 4242  4250 I my_room : room is up",
       "  900   900 W OtherApp: not ours",
       " 4242  4250 W my_room : Room.qml:3: a warning"]
CRASH = ["  777   777 F DEBUG   : Build fingerprint: 'oculus/eureka'",
         "  778   778 F DEBUG   : pid: 1111, tid: 1111, name: other  >>> com.other <<<",
         "  777   777 F DEBUG   : pid: 4242, tid: 4250, name: my_room  >>> org.clayground.my_room <<<",
         "  777   777 F DEBUG   :       #00 pc 0001  libmy_room.so"]


def exit_info(reason, status=0):
    return ("  package: org.clayground.my_room\n    Historical Process Exit for uid=10099\n"
            "        ApplicationExitInfo #0:\n"
            "          timestamp=2026-12-22 10:00:05.000 pid=4242 realUid=10099 user=0\n"
            f"          process=org.clayground.my_room reason={reason} (X) subreason=0 (UNKNOWN) "
            f"status={status}\n"
            "        ApplicationExitInfo #1:\n"
            "          timestamp=2026-12-21 10:00:05.000 pid=17 realUid=10099 user=0\n"
            "          process=org.clayground.my_room reason=5 (CRASH(NATIVE)) status=11\n")


class Desk:
    """A computer with the stand-ins, thrown away after the check."""

    def __init__(self, **scene):
        self.root = os.path.realpath(tempfile.mkdtemp(prefix="quest-run-"))
        scene = dict({"devices": [CABLE], "log": APP, "ids": {}, "wifi": "10.0.0.7:5555"}, **scene)
        with open(self.path("scene.json"), "w") as f:
            json.dump(scene, f)
        self.tool("sdk/platform-tools/adb", FAKE_ADB)
        self.tool("bin/cmake", FAKE_CMAKE)
        self.tool("Qt/6.11.1/android_arm64_v8a/bin/qt-cmake", FAKE_CMAKE)
        self.tool("sdk/build-tools/36.0.0/apksigner", FAKE_SIGNER)
        self.tool("jdk/bin/keytool", FAKE_KEYTOOL)
        self.file("jdk/release", 'JAVA_VERSION="21.0.2"\n')
        self.file("Qt/6.11.1/macos/lib/cmake/Qt6/x")
        self.file(f"sdk/ndk/{Q.NDK_VERSION}/build/cmake/android.toolchain.cmake")
        self.file("project/CMakeLists.txt", "my_room\n")     # the names of its apps
        self.env = {"HOME": self.root, "PATH": self.path("bin") + ":/usr/bin:/bin",
                    "ANDROID_SDK_ROOT": self.path("sdk"), "JAVA_HOME": self.path("jdk")}

    def __enter__(self):
        return self

    def __exit__(self, *_):
        shutil.rmtree(self.root)

    def path(self, name):
        return os.path.join(self.root, name)

    def file(self, name, text=""):
        os.makedirs(os.path.dirname(self.path(name)), exist_ok=True)
        with open(self.path(name), "w") as f:
            f.write(text)

    def tool(self, name, text):
        self.file(name, text % {"python": sys.executable, "root": self.root})
        os.chmod(self.path(name), 0o755)

    def start(self, *args):
        cut = args.index("--") if "--" in args else len(args)
        return subprocess.Popen(
            [sys.executable, TOOL, *args[:cut], "--source", self.path("project"), *args[cut:]],
            env=self.env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

    def run(self, *args):
        p = self.start(*args)
        out, err = p.communicate(timeout=60)
        return p.returncode, out, err

    def result(self, *args):
        code, out, err = self.run("--json", *args)
        return code, json.loads(out), err

    def calls(self):
        with open(self.path("calls")) as f:
            return f.read()


# -- a run that goes well ----------------------------------------------------
with Desk(exit=exit_info(10)) as desk:
    code, out, err = desk.run("my_room")
    calls = desk.calls()
    log = desk.path("project/build-quest/quest-run/my_room.log")
    check("built, installed, started, closed in the headset: exit 0", code == 0, out + err)
    order = [calls.find(c) for c in ("devices", "cmake -S", "--target my_room_make_apk", "install -r",
                                     "logcat", "am start -n org.clayground.my_room/")]
    check("headset first, then build, install, log, start", order == sorted(order) and -1 not in order, calls)
    check("the app's lines show", "room is up" in out and "a warning" in out, out)
    check("no other line shows", "OtherApp" not in out and "ActivityManager" not in out
          and "from before" not in out, out)
    with open(log) as f:
        check("the log file has every line", "OtherApp" in f.read())
    for part in ("quest-run: ok", "Quest 3, USB, 2G0YC1, Android 14", "my_room 1.2 (org.clayground.my_room)",
                 "sha256", log, "closed in the headset"):
        check(f"the result says: {os.path.basename(part)}", part in out[out.find("quest-run:"):], out)
    check("an app that ended is not stopped again", calls.count("force-stop") == 1, calls)
    check("the key is made outside the project", os.path.exists(desk.path("dev-keys/quest-dev.keystore")))

with Desk() as desk:
    code, result, err = desk.result("my-room", "--seconds", "1", "--", "--file", "/data/x.dxf")
    check("--seconds stops the app: exit 0", code == 0 and "still running" in result["ended"], str(result))
    check("and the headset is told so", desk.calls().count("force-stop") == 2, desk.calls())
    check("--json: stdout is the document, the log on stderr", result["ok"] and "room is up" in err)
    check("what follows -- goes to the app",
          "--es applicationArguments '--file /data/x.dxf'" in desk.calls(), desk.calls())
    os.remove(desk.path("started")), os.remove(desk.path("stopped"))
    code, result, _ = desk.result("my_room", "--seconds", "1")
    check("a second run configures nothing", desk.calls().count("cmake -S") == 1)
    check("and says nothing was rebuilt", result["build"]["rebuilt"] is False)

with Desk() as desk:
    p = desk.start("my_room")
    for _ in range(300):
        if os.path.exists(desk.path("logged")):
            break
        time.sleep(0.1)
    time.sleep(0.5)
    p.send_signal(signal.SIGINT)
    out, err = p.communicate(timeout=30)
    check("Ctrl+C stops the app and ends well", p.returncode == 0 and "stopped by you" in out
          and os.path.exists(desk.path("stopped")), out + err)

# -- the same build folder, later ---------------------------------------------
with Desk() as desk:
    desk.run("my_room", "--build-only")
    desk.file("project/CMakeLists.txt", "my_room my_garden\n")
    code, result, _ = desk.result("my_garden", "--build-only")
    check("an app added after the first build is found",
          code == 0 and result["app"]["name"] == "my_garden", str(result))
    code, result, _ = desk.result("nothing", "--build-only")
    check("one that does not exist is still refused, with the list",
          code == 2 and "my_garden, my_room" in result["error"], str(result))

with Desk() as desk:
    desk.run("my_room", "--build-only")
    desk.file("other.keystore", "other key")
    os.utime(desk.path("other.keystore"), (1, 1))
    desk.env["QUEST_KEYSTORE"] = desk.path("other.keystore")
    desk.run("my_room", "--build-only")
    signed = [line for line in desk.calls().splitlines() if line.startswith("sign ")]
    check("another key signs again, however old its file is",
          len(signed) == 2 and "quest-dev.keystore" in signed[0] and "other.keystore" in signed[1], str(signed))
    desk.run("my_room", "--build-only")
    check("the same key does not", desk.calls().count("\nsign ") == 2, desk.calls())
    del desk.env["QUEST_KEYSTORE"]
    desk.run("my_room", "--build-only")
    check("back to the first key signs again", desk.calls().count("\nsign ") == 3, desk.calls())

# -- the app fails -----------------------------------------------------------
with Desk(log=APP + CRASH, exit=exit_info(5, 11)) as desk:
    code, out, _ = desk.run("my_room")
    check("a crash: exit 1", code == 1 and "FAILED" in out and "it crashed (native)" in out, out)
    check("its report shows from the top", "Build fingerprint" in out and "libmy_room.so" in out, out)
    check("another app's report does not", "com.other" not in out, out)

with Desk(exit=exit_info(1, 255)) as desk:
    code, out, _ = desk.run("my_room")
    check("the app's own exit code counts", code == 1 and "exit code 255" in out, out)

with Desk(start="Error: Activity class {x} does not exist.") as desk:
    code, out, _ = desk.run("my_room")
    check("am start's error counts, though it exits 0", code == 5 and "does not exist" in out, out)

with Desk(install="adb: failed to install x.apk: Failure [INSTALL_FAILED_UPDATE_INCOMPATIBLE: x]") as desk:
    code, out, _ = desk.run("my_room")
    check("signed with another key: exit 5 and the way out",
          code == 5 and "-s 2G0YC1 uninstall org.clayground.my_room" in out, out)

with Desk(lost=True) as desk:
    code, out, _ = desk.run("my_room")
    check("the connection is lost: exit 3", code == 3 and "connection to the headset was lost" in out, out)

with Desk() as desk:
    desk.file("broken")
    code, out, err = desk.run("my_room")
    check("a build error shows: exit 4", code == 4 and "expected token" in err and "build.log" in out, out + err)
    check("and nothing is installed", "install" not in desk.calls(), desk.calls())

# -- no headset, or which ----------------------------------------------------
for name, devices, words in (
        ("no headset", [], "no headset connected"),
        ("a phone only", ["R5 device usb:1 product:a model:Pixel_9 device:a"], "Pixel 9, not a Quest"),
        ("not allowed yet", ["2G0YC1 unauthorized usb:1-1 transport_id:1"], "Allow USB debugging"),
        ("asleep", ["2G0YC1 offline usb:1-1 transport_id:1"], "does not answer")):
    with Desk(devices=devices) as desk:
        code, result, _ = desk.result("my_room")
        check(f"{name}: exit 3, said so, nothing built",
              code == 3 and words in result["error"] and "cmake" not in desk.calls(), str(result))

with Desk(devices=[]) as desk:
    code, out, _ = desk.run("my_room", "--build-only")
    check("--build-only needs no headset", code == 0 and not os.path.exists(desk.path("started"))
          and "devices" not in desk.calls(), out)

SECOND = CABLE.replace("2G0YC1", "2G0YC2")
with Desk(devices=[CABLE, SECOND], ids={"2G0YC2": "ID2"}) as desk:
    code, result, _ = desk.result("my_room")
    check("two headsets: asks which", code == 3 and "2G0YC1, 2G0YC2" in result["error"], str(result))
    code, result, _ = desk.result("my_room", "--device", "2G0YC2", "--seconds", "1")
    check("--device takes that one", code == 0 and result["headset"]["serial"] == "2G0YC2"
          and "-s 2G0YC1 install" not in desk.calls(), str(result))

# -- Wi-Fi -------------------------------------------------------------------
IP = "    inet 10.0.0.7/24 brd 10.0.0.255 scope global wlan0"
with Desk(ip=IP) as desk:
    code, result, _ = desk.result("my_room", "--wifi", "--seconds", "1")
    check("--wifi switches the headset on the cable", code == 0 and "-s 2G0YC1 tcpip 5555" in desk.calls()
          and "-s 10.0.0.7:5555 install" in desk.calls()
          and result["headset"]["connection"] == "Wi-Fi", str(result))

with Desk(devices=[], listening=True) as desk:
    remembered = "Library/Caches" if sys.platform == "darwin" else ".cache"
    desk.file(remembered + "/clayground/quest-wifi", "10.0.0.7:5555\n")
    code, result, _ = desk.result("my_room", "--wifi", "--seconds", "1")
    check("later --wifi needs no cable", code == 0 and "tcpip" not in desk.calls(), str(result))

with Desk(devices=[]) as desk:
    code, result, _ = desk.result("my_room", "--wifi")
    check("--wifi without cable or address: exit 3", code == 3 and "Connect the cable" in result["error"],
          str(result))

with Desk(devices=[CABLE, "10.0.0.7:5555 device product:eureka model:Quest_3 device:eureka"]) as desk:
    code, result, _ = desk.result("my_room", "--seconds", "1")
    check("one headset on both: the cable", code == 0 and result["headset"]["connection"] == "USB", str(result))

# -- a wrong call ------------------------------------------------------------
with Desk() as desk:
    code, result, _ = desk.result("nothing", "--build-only")
    check("an unknown app: exit 2 and which there are", code == 2 and "my_room" in result["error"], str(result))
    check("an argument with a space is refused", desk.run("my_room", "--", "a b")[0] == 2)

print(f"\n{len(FAILED)} failed")
sys.exit(1 if FAILED else 0)
