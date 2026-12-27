#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""quest-upload's own checks (#701). Nothing leaves this computer: Meta's upload
tool is a stand-in that writes down how it was called, and so are the Keychain
and the Android tools. How Meta's tool words its answers is not covered; its
page says only that it prints the build's id.

    python3 tools/quest-run/tests/run_quest_upload_tests.py
"""

import json
import os
import shutil
import signal
import subprocess
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from desk import FAILED, TOOLS, Desk, check  # noqa: E402

# aapt2's print of the manifest a QUEST app gets, cut down to what is checked
A = "http://schemas.android.com/apk/res/android:"
MANIFEST = f"""N: android=http://schemas.android.com/apk/res/android (line=17)
  E: manifest (line=17)
    A: {A}versionCode(0x0101021b)=VERSION_CODE
    A: {A}installLocation(0x010102b7)=0
    A: {A}compileSdkVersion(0x01010572)=36
    A: package="org.clayground.my_room" (Raw: "org.clayground.my_room")
      E: uses-sdk (line=23)
        A: {A}minSdkVersion(0x0101020c)=32
        A: {A}targetSdkVersion(0x01010270)=34
      E: uses-permission (line=27)
        A: {A}name(0x01010003)="android.permission.INTERNET" (Raw: "android.permission.INTERNET")
      E: uses-feature (line=30)
        A: {A}name(0x01010003)="android.hardware.vr.headtracking" (Raw: "android.hardware.vr.headtracking")
        A: {A}required(0x0101028e)=true
        A: {A}version(0x01010519)=1
      E: application (line=42)
        A: {A}label(0x01010001)="My Room" (Raw: "My Room")
        A: {A}networkSecurityConfig(0x01010527)=@0x7f0c0000
          E: meta-data (line=55)
            A: {A}name(0x01010003)="com.oculus.supportedDevices" (Raw: "com.oculus.supportedDevices")
            A: {A}value(0x01010024)="quest3|quest3s" (Raw: "quest3|quest3s")
          E: activity (line=59)
            A: {A}name(0x01010003)="org.qtproject.qt.android.bindings.QtActivity" (Raw: "x")
            A: {A}excludeFromRecents(0x01010017)=true
              E: intent-filter (line=68)
                  E: action (line=69)
                    A: {A}name(0x01010003)="android.intent.action.MAIN" (Raw: "android.intent.action.MAIN")
                  E: category (line=71)
                    A: {A}name(0x01010003)="com.oculus.intent.category.VR" (Raw: "x")
"""
BADGING = "  uses-feature: name='android.hardware.vr.headtracking' version='1'\n"

FAKE_AAPT2 = r'''#!%(python)s
import sys
ROOT = %(root)r
if sys.argv[2] == "badging": print(open(ROOT + "/badging").read())
else: print(open(ROOT + "/manifest").read().replace("VERSION_CODE", open(ROOT + "/version-code").read()))
'''

FAKE_UPLOAD = r'''#!%(python)s
import json, os, signal, sys, time
ROOT = %(root)r
def end(*_):
    open(ROOT + "/asked-to-stop", "w").close()
    time.sleep(float(open(ROOT + "/slow").read()))
    sys.exit(1)
signal.signal(signal.SIGTERM, end)
json.dump({"args": sys.argv[1:], "env": dict(os.environ)}, open(ROOT + "/upload.part", "w"))
os.rename(ROOT + "/upload.part", ROOT + "/upload.json")
print("Using app secret " + sys.argv[sys.argv.index("--app-secret") + 1], flush=True)
if os.path.exists(ROOT + "/slow"): time.sleep(30)
print(open(ROOT + "/answer").read())
sys.exit(int(open(ROOT + "/answer-code").read()))
'''

FAKE_SECURITY = r'''#!%(python)s
import os, sys
args = sys.argv[1:]
path = %(root)r + "/keychain/" + args[args.index("-s") + 1] + "." + args[args.index("-a") + 1]
if not os.path.exists(path): sys.exit(44)
print(open(path).read())
'''

SECRET, PASSWORD = "app-secret-0815", "key-password-4711"
SETTINGS = ("[my_room]\nmeta-app-id = 1234567890\nage-group = TEENS_AND_ADULTS\n"
            "keystore = ~/keys/release.keystore\nkey-alias = clayground\n"
            "upload-tool = ~/meta/ovr-platform-util\n")


class UploadDesk(Desk):
    command = "quest_upload.py"

    def __init__(self, settings=SETTINGS, manifest=MANIFEST, badging=BADGING, certificate="CN=My Studio",
                 answer="Upload complete\nBuild ID: 9876543210", code=0):
        super().__init__()
        self.tool("sdk/build-tools/36.0.0/aapt2", FAKE_AAPT2)
        self.tool("meta/ovr-platform-util", FAKE_UPLOAD)
        self.tool("bin/security", FAKE_SECURITY)
        self.file("manifest", manifest)
        self.file("badging", badging)
        self.file("certificate", certificate)
        self.file("answer", answer)
        self.file("answer-code", str(code))
        self.file(".config/clayground/quest-upload.ini", settings)
        self.file("keys/release.keystore", "release key")
        self.env.update(QUEST_RELEASE_KEYSTORE_PASS=PASSWORD, QUEST_APP_SECRET=SECRET)

    def sent(self):
        """How Meta's tool was called, None if it was not."""
        if not os.path.exists(self.path("upload.json")):
            return None
        with open(self.path("upload.json")) as f:
            return json.load(f)

    def everything_written(self):
        """All text the command left in the project, logs above all."""
        found = ""
        for folder, _, names in os.walk(self.path("project")):
            for name in names:
                with open(os.path.join(folder, name), encoding="utf-8", errors="replace") as f:
                    found += f.read()
        return found


def option(sent, name):
    return sent["args"][sent["args"].index(name) + 1]


# -- an upload ---------------------------------------------------------------
with UploadDesk() as desk:
    code, out, err = desk.run("my-room", "--notes", "Less steep\nand a \"door\"")
    sent = desk.sent()
    check("an upload: exit 0 and the build id", code == 0 and "build id 9876543210" in out, out + err)
    check("the command Meta documents", sent["args"][0] == "upload-quest-build"
          and option(sent, "--app-id") == "1234567890" and option(sent, "--app-secret") == SECRET
          and option(sent, "--age-group") == "TEENS_AND_ADULTS", str(sent["args"]))
    check("to alpha unless told otherwise", option(sent, "--channel") == "alpha")
    check("line breaks in the notes as Meta wants them",
          option(sent, "--notes") == "Less steep\\nand a \"door\"", option(sent, "--notes"))
    check("the uploaded file is the signed one",
          option(sent, "--apk") == desk.path("project/build-quest/quest-upload/my_room.apk"))
    signed = [line for line in desk.calls().splitlines() if line.startswith("sign ")]
    check("signed with the release key and scheme v2", len(signed) == 1 and "keys/release.keystore" in signed[0]
          and "--ks-key-alias clayground" in signed[0] and "--v2-signing-enabled true" in signed[0], str(signed))
    with open(desk.path("sign-pass")) as f:
        check("with its password", f.read() == PASSWORD)
    check("no development key was made", not os.path.exists(desk.path("dev-keys")))
    check("the version code comes from the time", 263000000 < int(open(desk.path("version-code")).read())
          <= 2100000000, open(desk.path("version-code")).read())
    everywhere = out + err + desk.everything_written() + desk.calls()
    check("neither secret is shown or written, also when Meta's tool repeats one",
          SECRET not in everywhere and PASSWORD not in everywhere and "Using app secret ***" in err, err)
    check("nor in the environment of another program",
          SECRET not in str(sent["env"]) and PASSWORD not in str(sent["env"]))

with UploadDesk() as desk:
    code, result, _ = desk.result("my_room", "--channel", "beta", "--version-code", "7")
    check("--channel and --version-code, --json", code == 0 and result["ok"] and result["build_id"] == "9876543210"
          and option(desk.sent(), "--channel") == "beta" and result["app"]["version_code"] == 7, str(result))
    for channel in ("store", "Production", "LIVE"):
        check(f"never to {channel}", desk.run("my_room", "--channel", channel)[0] == 2)

with UploadDesk() as desk:
    del desk.env["QUEST_APP_SECRET"], desk.env["QUEST_RELEASE_KEYSTORE_PASS"]
    desk.file("keychain/clayground-quest-app-secret.my_room", SECRET)
    desk.file("keychain/clayground-quest-keystore.release-key", PASSWORD)
    code, out, _ = desk.run("my_room")
    if sys.platform == "darwin":
        check("the secrets from the Keychain", code == 0 and option(desk.sent(), "--app-secret") == SECRET, out)
    else:
        check("no Keychain here: says so, sends nothing", code == 2 and desk.sent() is None, out)

# -- a dry run ---------------------------------------------------------------
with UploadDesk() as desk:
    code, out, err = desk.run("my_room", "--dry-run")
    check("a dry run: exit 0, nothing sent", code == 0 and desk.sent() is None
          and "nothing was sent" in out, out + err)
    check("it shows the command without the secret", "upload-quest-build" in err
          and "--app-secret '***'" in err and SECRET not in out + err, err)

with UploadDesk(settings="[DEFAULT]\nkeystore = ~/keys/release.keystore\n") as desk:
    del desk.env["QUEST_APP_SECRET"]
    code, result, _ = desk.result("my_room", "--dry-run")
    check("before the app is registered it lists what is missing",
          code == 0 and len(result["missing"]) == 4, str(result))
    code, result, _ = desk.result("my_room")
    check("a real upload stops there, before the build", code == 2 and "meta-app-id" in result["error"]
          and "ovr-platform-util" in result["error"] and result["build"] is None, str(result))

# -- an app Meta would refuse ------------------------------------------------
for name, old, new, words in (
        ("in the recents list", f"            A: {A}excludeFromRecents(0x01010017)=true\n", "", "recents"),
        ("no network security configuration", f"        A: {A}networkSecurityConfig(0x01010527)=@0x7f0c0000\n", "",
         "network security"),
        ("debuggable", f"        A: {A}label", f"        A: {A}debuggable(0x0101000f)=true\n        A: {A}label",
         "not debuggable"),
        ("a target level Meta does not take", "targetSdkVersion(0x01010270)=34",
         "targetSdkVersion(0x01010270)=36", "targetSdkVersion"),
        ("a prohibited permission", "android.permission.INTERNET", "android.permission.READ_CONTACTS",
         "prohibited permission"),
        ("no VR category", "com.oculus.intent.category.VR", "android.intent.category.INFO", "VR category"),
        ("a headset that does not exist", "quest3|quest3s", "quest9", "supported headsets"),
        ("the version code did not reach the apk", "VERSION_CODE", "1", "version code")):
    assert old in MANIFEST
    with UploadDesk(manifest=MANIFEST.replace(old, new)) as desk:
        code, result, _ = desk.result("my_room")
        failed = [r["requirement"] for r in result["packaging"] if not r["ok"]]
        check(f"{name}: exit 6, nothing sent", code == 6 and desk.sent() is None
              and words in failed[0], str(failed))

with UploadDesk(badging=BADGING + "  uses-feature: name='android.hardware.camera'\n") as desk:
    code, result, _ = desk.result("my_room")
    check("needs a camera: exit 6", code == 6 and "does not have" in result["error"], str(result["error"]))

with UploadDesk(certificate="CN=Android Debug, O=Android, C=US") as desk:
    code, result, _ = desk.result("my_room")
    check("a debug key: exit 6, nothing sent", code == 6 and desk.sent() is None
          and "release key" in result["error"], str(result["error"]))

# -- the key and the secrets -------------------------------------------------
with UploadDesk(settings=SETTINGS.replace("~/keys/release.keystore", "~/project/release.keystore")) as desk:
    desk.file("project/release.keystore", "release key")
    subprocess.run(["git", "init", "-q", desk.path("project")], check=True)
    code, result, _ = desk.result("my_room")
    check("a key inside the repository is refused", code == 2 and "inside the repository" in result["error"]
          and result["build"] is None, str(result))

with UploadDesk() as desk:
    shutil.rmtree(desk.path("keys"))
    code, result, _ = desk.result("my_room")
    check("a missing release key is not made anew", code == 2 and "is not there" in result["error"]
          and not os.path.exists(desk.path("keys")), str(result))

with UploadDesk(settings=SETTINGS.replace("[my_room]", "[xr_live]")) as desk:
    desk.file("project/CMakeLists.txt", "my_room xr_live:development\n")
    for how in ([], ["--dry-run"]):
        code, out, err = desk.run("xr_live", *how)
        check(f"a DEVELOPMENT app is refused, unbuilt and unsent {how}", code == 2 and "not an app for testers" in out
              and desk.sent() is None and "--build " not in desk.calls(), out + err)

with UploadDesk(settings=SETTINGS + f"app-secret = {SECRET}\n") as desk:
    code, out, err = desk.run("my_room")
    check("a secret in the settings file is refused, and not repeated",
          code == 2 and "does not belong" in out and SECRET not in out + err, out)

with UploadDesk(settings=SETTINGS.replace("upload-tool = ~/meta/ovr-platform-util\n", "")) as desk:
    os.rename(desk.path("meta/ovr-platform-util"), desk.path("bin/ovr-platform-util"))
    code, result, _ = desk.result("my_room")
    check("Meta's tool is also found on the PATH", code == 0 and desk.sent() is not None, str(result))

with UploadDesk(settings=SETTINGS.replace("TEENS_AND_ADULTS", "ADULTS")) as desk:
    code, result, _ = desk.result("my_room")
    check("an age group Meta does not know is refused", code == 2 and "MIXED_AGES" in result["error"], str(result))

# -- the upload fails --------------------------------------------------------
with UploadDesk(answer="error: version code already used", code=1) as desk:
    code, out, err = desk.run("my_room")
    check("Meta refuses: exit 1, its words shown and kept", code == 1 and "FAILED" in out
          and "already used" in err and "my_room.log" in out, out + err)

with UploadDesk(answer="done") as desk:
    code, result, _ = desk.result("my_room")
    check("no build id in the answer: said so", code == 0 and result["build_id"] is None
          and "named no build id" in result["upload"], str(result))



def wait_for(path):
    for _ in range(300):
        if os.path.exists(path):
            return
        time.sleep(0.1)


for interrupts in (1, 2, 4):
    with UploadDesk() as desk:
        desk.file("slow", "2")      # seconds Meta's tool takes to end
        p = desk.start("my_room")
        wait_for(desk.path("upload.json"))
        p.send_signal(signal.SIGINT)
        wait_for(desk.path("asked-to-stop"))
        for _ in range(interrupts - 1):
            p.send_signal(signal.SIGINT)
            time.sleep(0.05)
        out, err = p.communicate(timeout=20)
        check(f"interrupted {interrupts}x during the upload: exit 1, says to look at the dashboard",
              p.returncode == 1 and "during the upload" in out and "dashboard" in out, out + err)

# -- a wrong call ------------------------------------------------------------
with UploadDesk() as desk:
    missing = desk.path("nowhere")
    p = subprocess.run([sys.executable, os.path.join(TOOLS, desk.command), "my_room", "--dry-run", "--json",
                        "--source", missing], env=desk.env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, text=True)
    result = json.loads(p.stdout or "{}")
    check("a --source that is not there: exit 2 and which", p.returncode == 2 and result.get("exit") == 2
          and missing in result["error"], p.stdout + p.stderr)

print(f"\n{len(FAILED)} failed")
sys.exit(1 if FAILED else 0)
