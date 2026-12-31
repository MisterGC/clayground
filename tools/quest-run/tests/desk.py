# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""The computer the checks of quest-run and quest-upload run on: a home folder
of its own with stand-ins for adb, cmake and the Android tools."""

import json
import os
import secrets
import shutil
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
sys.path.insert(0, TOOLS)
import live_server  # noqa: E402
import quest_run as Q  # noqa: E402

# Under a rebase or a hook git names its own repository to all that runs, and the
# "git init" of a test would write into that one (#799)
for name in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"):
    os.environ.pop(name, None)

FAILED = []


def ask_live(address, path, word, turn=None, nonce=None):
    """Asks the server behind --sbx as the app does: (status, content), and
    whether the answer shows that it knows the word."""
    def get(target, nonce, headers):
        request = urllib.request.Request(address + target, headers=dict(headers, **{"Clay-Nonce": nonce}))
        try:
            with urllib.request.urlopen(request, timeout=20) as r:
                code, body, said = r.status, r.read(), r.headers.get("Clay-Proof")
        except urllib.error.HTTPError as e:
            code, body, said = e.code, e.read(), e.headers.get("Clay-Proof")
        return code, body, said == live_server.proof(word or "", "answer", nonce, target, body)
    if turn is None:
        turn = json.loads(get("/turn", "first", {})[1])["turn"]
    nonce = nonce or secrets.token_hex(8)
    headers = {} if word is None else {"Clay-Proof": live_server.proof(word, "question", nonce, turn, path)}
    return get(path, nonce, headers)


def check(name, ok, detail=""):
    print(("PASS  " if ok else "FAIL  ") + name + (f"  ({detail})" if detail and not ok else ""))
    if not ok:
        FAILED.append(name)


# The headset: scene.json says what it is and does, state.json what happened
FAKE_ADB = r'''#!%(python)s
import hashlib, json, os, subprocess, sys, time
ROOT = %(root)r
scene = json.load(open(ROOT + "/scene.json"))
args = sys.argv[1:]
with open(ROOT + "/calls", "a") as f:
    f.write(" ".join(args) + "\n")
def has(name): return os.path.exists(ROOT + "/" + name)
def put(name): open(ROOT + "/" + name, "w").close()
if has("unplugged"):         # the cable is out
    print("List of devices attached" if args[0] == "devices" else "error: device not found")
    sys.exit(args[0] != "devices")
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
    if has("later-app") and int(open(ROOT + "/version-code").read() if has("version-code") else 1) == 1:
        print("adb: failed to install x.apk: Failure [INSTALL_FAILED_VERSION_DOWNGRADE: Downgrade detected]"); sys.exit(1)
    if "install" not in scene: open(ROOT + "/apk", "w").write(hashlib.sha256(open(args[-1], "rb").read()).hexdigest())
    print(scene.get("install", "Performing Streamed Install\nSuccess"))
    sys.exit(0 if "install" not in scene else 1)
if args[0] == "reverse":
    print(scene.get("reverse", args[1])); sys.exit(1 if "reverse" in scene else 0)
if args[0] == "logcat":
    print("--------- beginning of main\n12-22 10:00:00.000   900   900 I Old: a line from before", flush=True)
    while not has("started"): time.sleep(0.02)
    if has("app-args"): print("12-22 10:00:01.000  4242  4250 I app : " + open(ROOT + "/app-args").read(), flush=True)
    for line in scene["log"]:
        print("12-22 10:00:01.000 " + line, flush=True)
    put("logged")
    if scene.get("lost"): put("gone"); sys.exit()
    while not has("unplugged"): time.sleep(0.05)
    print("read: unexpected EOF!"); sys.exit(1)
if has("gone"): print("error: device not found"); sys.exit(1)
if args[0] == "pull":       # headset/ is the headset's storage
    if scene.get("pull"): open(args[2], "w").write("half"); print(scene["pull"]); sys.exit(1)
    open(args[2], "wb").write(open(ROOT + "/headset" + args[1], "rb").read())
    print("1 file pulled"); sys.exit()
line = args[1]
if line.startswith("getprop"): print(scene["ids"].get(serial, "ID1") + "\n14")
elif line.startswith("ip "): print(scene.get("ip", ""))
elif line.startswith("ls -1 /"):
    # By a real shell and a real ls, which say themselves why they cannot
    subprocess.run(["/bin/sh", "-c", line.replace("/sdcard", ROOT + "/headset/sdcard")], stderr=subprocess.STDOUT)
elif line.startswith("pm path"):
    if has("apk"): print("package:/data/app/x/base.apk")
elif line.startswith("sha256sum"): print(open(ROOT + "/apk").read() + "  /data/app/x/base.apk")
elif line.startswith("read -r word; am start"):
    # A shell takes the line apart, as the headset's does
    out = subprocess.run(["/bin/sh", "-c", "am() { shift 5; printf '%%s' \"$*\"; }; " + line],
                         input=sys.stdin.read(), stdout=subprocess.PIPE, text=True).stdout
    open(ROOT + "/app-args", "w").write(out)
    if "start" in scene: print(scene["start"] + " " + out); sys.exit()
    print("Starting: Intent { cmp=x (has extras) }"); put("started")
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
import json, os, subprocess, sys
ROOT = %(root)r
scene = json.load(open(ROOT + "/scene.json"))
args = sys.argv[1:]
with open(ROOT + "/calls", "a") as f:
    f.write("cmake " + " ".join(args) + " JAVA_HOME=" + os.environ["JAVA_HOME"] + "\n")
if args[0] != "--build":     # a configure: -S <source> -B <build> ..., or <build>
    code = ""
    if args[0].startswith("-DCLAY_QUEST_VERSION_CODE="):
        code = args.pop(0).partition("=")[2]
        open(ROOT + "/version-code", "w").write(code)
    if args[0].startswith("-DCLAY_QUEST_VERSION_NAME="): args.pop(0)
    build = args[3] if args[0] == "-S" else args[0]
    os.makedirs(build + "/quest-apps", exist_ok=True)
    open(build + "/build.ninja", "w").close()
    open(build + "/CMakeCache.txt", "w").write("Qt6_DIR:PATH=" + ROOT + "/Qt/6.11.3/android_arm64_v8a/lib/cmake/Qt6\n"
        + ("CLAY_QUEST_VERSION_CODE:UNINITIALIZED=" + code + "\n" if code else ""))
    if args[0] == "-S": open(build + "/source", "w").write(args[1])
    for app in open(ROOT + "/project/CMakeLists.txt").read().split():
        app, _, mark = app.partition(":")
        json.dump({"name": app, "development": mark == "development", "id": "org.clayground." + app, "version": "1.2",
                   "target": app + "_make_apk", "apk": build + "/" + app + ".apk"},
                  open(build + "/quest-apps/" + app + ".json", "w"))
elif os.path.exists(ROOT + "/broken"):
    print("Room.qml:7: error: expected token"); sys.exit(1)
else:
    apk = args[1] + "/" + args[3].replace("_make_apk", ".apk")
    if not os.path.exists(apk): open(apk, "w").write("apk")
    source = open(args[1] + "/source").read()
    if os.path.exists(source + "/.git"):       # as tools/session/commit.cmake
        os.makedirs(args[1] + "/clay_commit", exist_ok=True)
        commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=source, stdout=subprocess.PIPE, text=True).stdout
        open(args[1] + "/clay_commit/commit.txt", "w").write(scene.get("says", commit))
'''

FAKE_SIGNER = r'''#!%(python)s
import os, sys, zipfile
ROOT = %(root)r
if sys.argv[1] == "verify":
    print("Verifies\nVerified using v2 scheme (APK Signature Scheme v2): "
          + ("true" if "--min-sdk-version" in sys.argv else "false"))
    print("Signer #1 certificate DN: " + open(ROOT + "/certificate").read())
    sys.exit()
with open(ROOT + "/calls", "a") as f:
    f.write("sign " + " ".join(sys.argv[1:]) + "\n")
with open(ROOT + "/sign-pass", "w") as f:
    f.write(os.environ["QUEST_KEYSTORE_PASS"])
with zipfile.ZipFile(sys.argv[sys.argv.index("--out") + 1], "w") as z:
    z.writestr("lib/arm64-v8a/libmy_room.so", "x")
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


class Desk:
    """A computer with the stand-ins, thrown away after the check."""

    command = "quest_run.py"

    def __init__(self, **scene):
        self.root = os.path.realpath(tempfile.mkdtemp(prefix="quest-run-"))
        scene = dict({"devices": [CABLE], "log": APP, "ids": {}, "wifi": "10.0.0.7:5555"}, **scene)
        with open(self.path("scene.json"), "w") as f:
            json.dump(scene, f)
        self.tool("sdk/platform-tools/adb", FAKE_ADB)
        self.tool("bin/cmake", FAKE_CMAKE)
        self.tool("Qt/6.11.3/android_arm64_v8a/bin/qt-cmake", FAKE_CMAKE)
        self.tool("sdk/build-tools/36.0.0/apksigner", FAKE_SIGNER)
        self.tool("jdk/bin/keytool", FAKE_KEYTOOL)
        self.file("jdk/release", 'JAVA_VERSION="21.0.2"\n')
        self.file("Qt/6.11.3/macos/lib/cmake/Qt6/x")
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
            [sys.executable, os.path.join(TOOLS, self.command), *args[:cut], "--source", self.path("project"), *args[cut:]],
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
