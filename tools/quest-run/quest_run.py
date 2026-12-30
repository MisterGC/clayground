#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Builds a clayground app for the Quest, installs it on the headset, starts it
and shows its log while it runs (#699).

    quest-run xr_room                   on the headset that is connected
    quest-run xr_room --wifi            over Wi-Fi; the first time with the cable in
    quest-run xr_room --seconds 20      stop after 20 seconds
    quest-run xr_room -- --file x.dxf   what follows "--" goes to the app
    quest-run xr_room --build-only      build and sign, no headset needed
    quest-run --sbx path/Sandbox.qml    show a sandbox and change it on every save
    quest-run xr_room --notes           fetch the notes left in its scenes
    quest-run --for ClaygroundDojo.zip  the headset app that fits this Dojo

An app is any clay_app() with QUEST. Ctrl+C stops the app and ends the run.

--sbx installs one app, xr_live, and only when the headset has another one than
this checkout builds. While the command runs, that app fetches the sandbox from
this computer, through adb: the files in its folder and those they import. A
save changes the scene around you; you stay where you stand.

--notes builds and starts nothing: it copies the files with the notes from the
headset to this computer and says where they are, with --sbx those of that
sandbox. The headset keeps its own.

--for builds and signs xr_live from the commit that a package of the Dojo names,
its zip or the unpacked folder, or from a commit you name. It does that in a
checkout of its own, so yours stays as it is, and touches no headset. Each app
made this way has a higher version code than the one before, so it installs
over it.
The last lines say how it went; --json prints them as one JSON document.

Exit code: 0 the app ran and ended without an error, 1 it crashed or ended
with one, 2 a wrong call or a missing tool, 3 no headset or the connection to
it was lost, 4 the build or the signing failed, 5 the headset did not install
or start the app, or did not hand out its notes.
"""

import argparse
import glob
import hashlib
import io
import json
import os
import queue
import re
import secrets
import shlex
import shutil
import signal
import subprocess
import sys
import threading
import time
import urllib.parse
import zipfile

import live_server

OK, APP_FAILED, SETUP, NO_HEADSET, BUILD_FAILED, NOT_STARTED = range(6)

COMMAND = "quest-run"           # what the progress lines and the output folder are named after

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ACTIVITY = "org.qtproject.qt.android.bindings.QtActivity"
NDK_VERSION = "27.2.12479018"   # what Qt 6.11 is built with
JAVA_MIN = 21                   # what Qt 6.11's Android build needs
WIFI_PORT = 5555
LIVE_APP = "xr_live"            # what --sbx shows a sandbox in


class Stop(Exception):
    """The run ends here, with an exit code and what to say."""

    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


def say(text):
    # stderr, so --json leaves stdout to the one document
    print(text, file=sys.stderr, flush=True)


def note(text):
    say(f"{COMMAND}: {text}")


# -- the tools on this computer ----------------------------------------------

def first_dir(candidates, holds):
    for path in candidates:
        if path and os.path.exists(os.path.join(path, holds)):
            return path
    return None


def find_sdk():
    env = os.environ
    sdk = first_dir([env.get("ANDROID_SDK_ROOT"), env.get("ANDROID_HOME"),
                     "/opt/homebrew/share/android-commandlinetools",
                     "/usr/local/share/android-commandlinetools",
                     os.path.expanduser("~/Library/Android/sdk"),
                     os.path.expanduser("~/Android/Sdk")], "platform-tools/adb")
    if not sdk:
        raise Stop(SETUP, "no Android SDK with adb found. Set ANDROID_SDK_ROOT, or install it "
                          "as the manual's page \"VR Setup on a Mac\" says.")
    return sdk


def find_ndk(sdk):
    ndk = first_dir([os.environ.get("ANDROID_NDK_ROOT"), os.path.join(sdk, "ndk", NDK_VERSION)],
                    "build/cmake/android.toolchain.cmake")
    if not ndk:
        raise Stop(SETUP, f"the Android NDK {NDK_VERSION} is not in {sdk}. Install it with:\n"
                          f"  sdkmanager --sdk_root={sdk} \"ndk;{NDK_VERSION}\"")
    return ndk


def numbers(text):
    return [int(n) for n in re.findall(r"\d+", text)]


def find_build_tool(sdk, name):
    """apksigner or aapt2, from the newest build-tools."""
    found = glob.glob(os.path.join(sdk, "build-tools", "*", name))
    if not found:
        raise Stop(SETUP, f"no {name} in {sdk}. Install it with:\n"
                          f"  sdkmanager --sdk_root={sdk} \"build-tools;36.0.0\"")
    return max(found, key=lambda p: numbers(os.path.basename(os.path.dirname(p))))


def java_version(home):
    """The major version of the JDK in a folder, from its `release` file."""
    try:
        with open(os.path.join(home, "release"), encoding="utf-8") as f:
            m = re.search(r'JAVA_VERSION="(\d+)', f.read())
    except OSError:
        return 0
    return int(m.group(1)) if m and os.path.exists(os.path.join(home, "bin", "keytool")) else 0


def find_java():
    """JAVA_HOME when it is new enough - a shell often keeps an older Java for
    other work - else the oldest installed one that is."""
    own = os.environ.get("JAVA_HOME", "")
    if own and java_version(own) >= JAVA_MIN:
        return own
    homes = []
    for pattern in ("/opt/homebrew/opt/openjdk*/libexec/openjdk.jdk/Contents/Home",
                    "/usr/local/opt/openjdk*/libexec/openjdk.jdk/Contents/Home",
                    "/Library/Java/JavaVirtualMachines/*/Contents/Home",
                    os.path.expanduser("~/Library/Java/JavaVirtualMachines/*/Contents/Home"),
                    "/usr/lib/jvm/*"):
        homes += [h for h in sorted(glob.glob(pattern)) if java_version(h) >= JAVA_MIN]
    if homes:
        return min(homes, key=java_version)
    has = f"JAVA_HOME is Java {java_version(own)}" if own and java_version(own) else "none was found"
    raise Stop(SETUP, f"the Android build needs Java {JAVA_MIN} or newer; {has}. "
                      f"Install one (brew install openjdk@{JAVA_MIN}) or set JAVA_HOME.")


def host_kit(kit):
    """The desktop Qt beside an Android kit, whose tools the build runs."""
    return first_dir([os.path.join(os.path.dirname(kit), name)
                      for name in ("macos", "gcc_64", "gcc_arm64")], "lib/cmake/Qt6")


def find_qt(wanted):
    if wanted:
        kit = os.path.abspath(os.path.expanduser(wanted))
        if not os.path.exists(os.path.join(kit, "bin", "qt-cmake")):
            raise Stop(SETUP, f"no Qt for Android in {kit}")
        kits = [kit]
    else:
        kits = glob.glob(os.path.expanduser("~/Qt/6.*/android_arm64_v8a"))
        kits.sort(key=lambda k: numbers(os.path.basename(os.path.dirname(k))), reverse=True)
    for kit in kits:
        if os.path.exists(os.path.join(kit, "bin", "qt-cmake")) and host_kit(kit):
            return kit
    if kits:
        raise Stop(SETUP, f"{kits[0]} has no desktop Qt of the same version beside it")
    raise Stop(SETUP, "no Qt for Android (arm64-v8a) under ~/Qt. Install it with Qt's maintenance "
                      "tool, or name its folder with --qt.")


# -- adb and the headset -----------------------------------------------------

class Adb:
    def __init__(self, path):
        self.path = path

    def run(self, *args, serial=None, timeout=20, say_in=None):
        """(exit code, output). A call that hangs - a Wi-Fi headset that is
        gone - counts as failed. say_in is what the command reads."""
        cmd = [self.path] + (["-s", serial] if serial else []) + list(args)
        given = {"stdin": subprocess.DEVNULL} if say_in is None else {"input": say_in.encode()}
        try:
            p = subprocess.run(cmd, **given, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, timeout=timeout)
        except subprocess.TimeoutExpired:
            return 1, "adb did not answer"
        return p.returncode, p.stdout.decode("utf-8", "replace").replace("\r", "")

    def devices(self):
        code, out = self.run("devices", "-l")
        if code != 0:
            raise Stop(SETUP, f"adb does not work: {out.strip()}")
        return parse_devices(out)


def parse_devices(text):
    found = []
    for line in text.partition("List of devices attached")[2].splitlines():
        words = line.split()
        if len(words) < 2:
            continue
        model = next((w[6:] for w in words[2:] if w.startswith("model:")), "")
        found.append({"serial": words[0], "state": words[1], "model": model.replace("_", " ")})
    return found


def over_wifi(serial):
    return ":" in serial or "._adb-tls-" in serial


def is_quest(device):
    return device["state"] == "device" and device["model"].startswith("Quest")


def no_headset(devices):
    states = {d["state"]: d for d in devices}
    if "unauthorized" in states:
        return "a device is connected but does not allow this computer yet: put the headset on " \
               "and accept \"Allow USB debugging\"."
    if "offline" in states:
        return f"{states['offline']['serial']} is connected but does not answer: " \
               "wake the headset, or unplug the cable and plug it in again."
    others = ", ".join(d["model"] or d["serial"] for d in devices)
    return "no headset connected" + (f" (found {others}, not a Quest)" if others else "") + \
           ". Connect the Quest with its cable and developer mode on, or use --wifi " \
           "if it was used over Wi-Fi before."


def wifi_file():
    if sys.platform == "darwin":
        cache = os.path.expanduser("~/Library/Caches")
    else:
        cache = os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache")
    return os.path.join(cache, "clayground", "quest-wifi")


def connect(adb, address, tries=1):
    """Connects to a headset that listens on Wi-Fi; its entry, or None."""
    for attempt in range(tries):
        if attempt:
            time.sleep(1)
        # adb exits 0 on some failures, so what counts is the list
        adb.run("connect", address, timeout=6)
        for d in adb.devices():
            if d["serial"] == address and d["state"] == "device":
                return d
    return None


def pick_wifi(adb, devices):
    quests = [d for d in devices if is_quest(d)]
    listed = [d for d in quests if over_wifi(d["serial"])]
    if listed:
        return listed
    try:
        with open(wifi_file(), encoding="utf-8") as f:
            address = f.read().strip()
    except OSError:
        address = ""
    if address:
        note(f"connecting to {address}")
        found = connect(adb, address)
        if found and is_quest(found):
            return [found]
    if not quests:
        raise Stop(NO_HEADSET, "no headset on Wi-Fi" + (f": {address} does not answer" if address else "")
                   + ". Connect the cable and run this again with --wifi; the headset forgets the "
                     "setting whenever it restarts.")
    if len(quests) > 1:
        return quests       # which one is the caller's question
    serial = quests[0]["serial"]
    _, out = adb.run("shell", "ip -f inet addr show wlan0", serial=serial)
    ip = re.search(r"inet (\d+\.\d+\.\d+\.\d+)", out)
    if not ip:
        raise Stop(NO_HEADSET, "the headset on the cable is in no Wi-Fi network.")
    address = f"{ip.group(1)}:{WIFI_PORT}"
    note(f"switching the headset to Wi-Fi, {address}")
    code, out = adb.run("tcpip", str(WIFI_PORT), serial=serial)
    if code != 0:
        raise Stop(NO_HEADSET, f"the headset did not switch to Wi-Fi: {out.strip()}")
    found = connect(adb, address, tries=10)
    if not found:
        raise Stop(NO_HEADSET, f"the headset does not answer at {address}. "
                               "Are it and this computer in the same network?")
    os.makedirs(os.path.dirname(wifi_file()), exist_ok=True)
    with open(wifi_file(), "w", encoding="utf-8") as f:
        f.write(address + "\n")
    note("connected; the cable can go")
    return [found]


def pick_headset(adb, device, wifi):
    """The one headset to use, with what the result says about it."""
    devices = adb.devices()
    if device:
        chosen = [d for d in devices if d["serial"] in (device, f"{device}:{WIFI_PORT}")]
        if not chosen and re.fullmatch(r"\d+\.\d+\.\d+\.\d+(:\d+)?", device):
            address = device if ":" in device else f"{device}:{WIFI_PORT}"
            found = connect(adb, address)
            chosen = [found] if found else []
        if not chosen or chosen[0]["state"] != "device":
            raise Stop(NO_HEADSET, f"{device} is not connected"
                       + (f" ({chosen[0]['state']})" if chosen else "") + ".")
    elif wifi:
        chosen = pick_wifi(adb, devices)
    else:
        chosen = [d for d in devices if is_quest(d)]
        if not chosen:
            raise Stop(NO_HEADSET, no_headset(devices))

    for d in chosen:
        _, out = adb.run("shell", "getprop ro.serialno; getprop ro.build.version.release",
                         serial=d["serial"])
        d["id"], d["android"] = (out.split("\n") + ["", ""])[:2]
        d["connection"] = "Wi-Fi" if over_wifi(d["serial"]) else "USB"
    if len({d["id"] for d in chosen}) > 1:
        raise Stop(NO_HEADSET, "several headsets are connected; name one with --device: "
                   + ", ".join(d["serial"] for d in chosen))
    # One headset on both: the cable installs faster
    return min(chosen, key=lambda d: d["connection"] == "Wi-Fi")


# -- the build ---------------------------------------------------------------

def logged(cmd, log, env=None, cwd=None):
    """Runs a command into a log file; its exit code."""
    with open(log, "ab") as f:
        f.write(("$ " + " ".join(shlex.quote(c) for c in cmd) + "\n").encode())
        f.flush()
        return subprocess.run(cmd, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT,
                              env=env, cwd=cwd).returncode


def must(what, cmd, log, **kwargs):
    if logged(cmd, log, **kwargs) != 0:
        with open(log, encoding="utf-8", errors="replace") as f:
            for line in f.read().splitlines()[-30:]:
                say("  " + line)
        raise Stop(BUILD_FAILED, f"{what} failed, the whole output is in {log}")


def cached_kit(build):
    """The Android kit a build folder was configured with."""
    try:
        with open(os.path.join(build, "CMakeCache.txt"), encoding="utf-8") as f:
            m = re.search(r"^Qt6_DIR:PATH=(.+)/lib/cmake/Qt6$", f.read(), re.M)
    except OSError:
        return None
    return m.group(1) if m else None


def quest_apps(build):
    """The apps with QUEST, as clay_app() wrote them down in the configure."""
    apps = {}
    for path in sorted(glob.glob(os.path.join(build, "quest-apps", "*.json"))):
        with open(path, encoding="utf-8") as f:
            app = json.load(f)
        apps[app["name"]] = app
    return apps


def find_app(build, wanted):
    apps = quest_apps(build)
    name = os.path.basename(os.path.normpath(wanted)).replace("-", "_")
    for app in apps.values():
        if app["name"].replace("-", "_") == name:
            return app
    raise Stop(SETUP, f"no Quest app {wanted}. "
               + ("There is: " + ", ".join(apps) if apps else "No clay_app() here has QUEST")
               + ".")


def configure(source, build, qt, sdk, env, log):
    kit = cached_kit(build)
    if kit and qt and os.path.realpath(kit) != os.path.realpath(find_qt(qt)):
        raise Stop(SETUP, f"{build} was set up with {kit}; name another folder with --build.")
    # Ninja reruns CMake itself when a CMakeLists.txt changed
    if os.path.exists(os.path.join(build, "build.ninja")) and quest_apps(build):
        return kit
    kit = kit if kit and host_kit(kit) else find_qt(qt)
    ndk = find_ndk(sdk)
    if os.path.exists(os.path.join(source, ".gitmodules")):
        p = subprocess.run(["git", "submodule", "status", "--recursive"], cwd=source,
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        if any(line.startswith(b"-") for line in p.stdout.splitlines()):
            must("fetching the submodules", ["git", "submodule", "update", "--init", "--recursive"],
                 log, cwd=source)
    note(f"setting up {build}; the first build takes some minutes")
    must("the CMake configure",
         [os.path.join(kit, "bin", "qt-cmake"), "-S", source, "-B", build, "-G", "Ninja",
          f"-DQT_HOST_PATH={host_kit(kit)}", f"-DANDROID_SDK_ROOT={sdk}",
          f"-DANDROID_NDK_ROOT={ndk}", "-DCMAKE_BUILD_TYPE=Release"], log, env=env)
    return kit


def mtime(path):
    return os.stat(path).st_mtime_ns if os.path.exists(path) else 0


def sign_with(key, alias, password, apk, signed, sdk, env, log, extra=()):
    """Signs an apk, unless this key has signed it already."""
    # Which key signed the last one is written beside it: a key file's time does
    # not tell, as another key is mostly older than the apk
    with open(key, "rb") as f:
        digest = f"{hashlib.sha256(f.read()).hexdigest()} {alias}"
    mark = signed + ".key"
    if mtime(signed) > mtime(apk) and os.path.exists(mark):
        with open(mark, encoding="utf-8") as f:
            if f.read() == digest:
                return
    part = signed + ".part"
    # The password goes over in the environment, where the process list does
    # not show it
    must("signing", [find_build_tool(sdk, "apksigner"), "sign", "--ks", key, "--ks-key-alias", alias,
                     "--ks-pass", "env:QUEST_KEYSTORE_PASS", *extra, "--out", part, apk],
         log, env=dict(env, QUEST_KEYSTORE_PASS=password))
    if os.path.exists(mark):
        os.remove(mark)
    os.replace(part, signed)
    with open(mark, "w", encoding="utf-8") as f:
        f.write(digest)


def sign_for_development(apk, signed, sdk, java, env, log):
    """Signs with a development key kept outside the repository. A Release apk
    is unsigned, and the headset takes only signed ones."""
    key = os.path.expanduser(os.environ.get("QUEST_KEYSTORE") or "~/dev-keys/quest-dev.keystore")
    # Without a setting it is the password Android's own debug keys have
    password = os.environ.get("QUEST_KEYSTORE_PASS") or "android"
    if not os.path.exists(key):
        note(f"making a development key, {key}")
        os.makedirs(os.path.dirname(key), mode=0o700, exist_ok=True)
        must("making the key",
             [os.path.join(java, "bin", "keytool"), "-genkeypair", "-keystore", key,
              "-alias", "dev", "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
              "-storepass:env", "QUEST_KEYSTORE_PASS", "-keypass:env", "QUEST_KEYSTORE_PASS",
              "-dname", "CN=Android Debug,O=Android,C=US"], log,
             env=dict(env, QUEST_KEYSTORE_PASS=password))
    sign_with(key, "dev", password, apk, signed, sdk, env, log)


def source_state(source):
    def git(*args):
        p = subprocess.run(["git", *args], cwd=source, stdout=subprocess.PIPE,
                           stderr=subprocess.DEVNULL)
        return p.stdout.decode().strip() if p.returncode == 0 else None
    commit = git("rev-parse", "--short=8", "HEAD")
    return commit, bool(commit and git("status", "--porcelain"))


def version_code_now():
    """Year, day of the year, time in UTC: higher with every build and never
    above the 2100000000 Android allows."""
    return int(time.strftime("%y%j%H%M", time.gmtime()))


def next_version_code(build):
    """The same, and higher than the last one of this build folder, also within
    a minute."""
    try:
        with open(os.path.join(build, "CMakeCache.txt"), encoding="utf-8") as f:
            last = re.search(r"^CLAY_QUEST_VERSION_CODE:\w+=(\d+)$", f.read(), re.M)
    except OSError:
        last = None
    return max(version_code_now(), int(last.group(1)) + 1 if last else 0)


def build_app(args, sdk, result, sign=sign_for_development, version_code=None, allowed=None,
              version_name=None):
    """Builds and signs the app: its entry, the signed apk, the folder it is in.
    allowed(entry) raises Stop for an app that must not be built for this."""
    source = os.path.abspath(args.source)
    build = os.path.abspath(args.build or os.path.join(source, "build-quest"))
    if not os.path.exists(os.path.join(source, "CMakeLists.txt")):
        raise Stop(SETUP, f"no CMakeLists.txt in {source}")
    cmake = shutil.which("cmake") or os.path.expanduser("~/Qt/Tools/CMake/CMake.app/Contents/bin/cmake")
    if not os.path.exists(cmake):
        raise Stop(SETUP, "cmake is not on the PATH")
    java = find_java()
    env = dict(os.environ, JAVA_HOME=java, ANDROID_SDK_ROOT=sdk, ANDROID_HOME=sdk)
    out = os.path.join(build, COMMAND)
    os.makedirs(out, exist_ok=True)
    log = os.path.join(out, "build.log")
    open(log, "w").close()

    kit = configure(source, build, args.qt, sdk, env, log)
    if version_code:
        named = [f"-DCLAY_QUEST_VERSION_NAME={version_name}"] if version_name else []
        must("the CMake configure", [cmake, f"-DCLAY_QUEST_VERSION_CODE={version_code}", *named, build],
             log, env=env)
    try:
        app = find_app(build, args.app)
    except Stop:
        # Added since the last configure, or QUEST was: Ninja would run CMake
        # again, but it needs a target to build first
        note("running CMake again to look for it")
        must("the CMake configure", [cmake, build], log, env=env)
        app = find_app(build, args.app)
    if allowed:
        allowed(app)
    before = mtime(app["apk"])
    note(f"building {app['name']}")
    started = time.monotonic()
    # Read before the build: what is edited while it runs may not be in it
    commit, changed = source_state(source)
    must("the build", [cmake, "--build", build, "--target", app["target"]], log, env=env)
    app = find_app(build, args.app)     # CMake may have run again
    signed = os.path.join(out, app["name"] + ".apk")
    sign(app["apk"], signed, sdk, java, env, log)
    rebuilt = mtime(app["apk"]) != before
    note(f"{'built' if rebuilt else 'nothing to rebuild'}, "
        f"{time.monotonic() - started:.0f} s")
    with open(signed, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    result["app"] = {"name": app["name"], "id": app["id"], "version": app["version"]}
    result["build"] = {"commit": commit, "uncommitted_changes": changed, "rebuilt": rebuilt,
                       "qt": os.path.basename(os.path.dirname(kit)) if kit else None,
                       "sha256": digest, "apk": signed}
    return app, signed, out


# -- the app that fits a packaged Dojo (#788) --------------------------------

COMMIT = re.compile(r"([0-9a-f]{40})( with changes)?\s*")


def named_commit(what):
    """The commit that a package of the Dojo names, or that is named itself."""
    path = os.path.expanduser(what)
    said = None
    if os.path.isdir(path):
        for name in ("commit.txt", os.path.join("ClaygroundDojo", "commit.txt")):
            if os.path.isfile(os.path.join(path, name)):
                with open(os.path.join(path, name), encoding="utf-8", errors="replace") as f:
                    said = f.read(200)
                break
    elif os.path.isfile(path):
        try:
            said = commit_in(path)
        except (zipfile.BadZipFile, OSError) as why:
            raise Stop(SETUP, f"{what} cannot be read: {why}")
    elif re.fullmatch(r"[0-9a-f]{7,40}", what):
        return what
    else:
        raise Stop(SETUP, f"{what} is no package of the Dojo that is there, and no commit")
    if said is None:
        raise Stop(SETUP, f"{what} has no commit.txt, so it is no package of the Dojo or one from before "
                          "they said what they were built from")
    m = COMMIT.fullmatch(said)
    if not m:
        raise Stop(SETUP, f"{what} does not say which commit it was built from, but: {said.strip()[:60]}")
    if m.group(2):
        raise Stop(SETUP, f"{what} was built from {m.group(1)[:8]} with changes that are in no commit, so "
                          "no app can be built that fits it. Commit them and make the package again.")
    return m.group(1)


def commit_in(package, inside=False):
    """What commit.txt in a zip says, None without one. GitHub packs the zip of
    a workflow into another one."""
    with zipfile.ZipFile(package) as z:
        names = z.namelist()
        for name in names:
            if re.fullmatch(r"([^/]+/)?commit\.txt", name):
                with z.open(name) as f:
                    return f.read(200).decode("utf-8", "replace")
        zips = [n for n in names if re.fullmatch(r"[^/]+\.zip", n)]
        if len(zips) == 1 and not inside:
            return commit_in(io.BytesIO(z.read(zips[0])), True)
    return None


def checkout_of(commit, repo, source, log):
    """Brings a commit, with its submodules, into a checkout of its own; its
    whole hash. Only what is on a branch or a tag of repo, or of the origin of
    repo, is built; anything else is refused before a file of it is there."""
    def git(*args, cwd=repo):
        p = subprocess.run(["git", *args], cwd=cwd, stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        return p.stdout.decode().strip() if p.returncode == 0 else None

    def fetch(place, name, *more):
        """The branches and tags of a place, below refs/<name>."""
        return logged(["git", "fetch", "--quiet", "--no-tags", "--prune", place,
                       f"+refs/heads/*:refs/{name}/heads/*", f"+refs/tags/*:refs/{name}/tags/*", *more],
                      log, cwd=source) == 0

    def on(name):
        return git("for-each-ref", "--count=1", "--contains", commit, f"refs/{name}/", cwd=source)

    here = git("rev-parse", "--verify", "--quiet", commit + "^{commit}")
    if not here and len(commit) < 40:
        raise Stop(SETUP, f"{commit} is no commit in {repo}. Run git fetch there, or give the whole hash.")
    commit = here or commit
    origin = git("remote", "get-url", "origin")
    os.makedirs(source, exist_ok=True)
    if not os.path.exists(os.path.join(source, ".git")):
        must("making the checkout", ["git", "init", "--quiet"], log, cwd=source)
    note(f"looking for the commit {commit[:8]}")
    # What repo knows of its origin comes along, so that asking the origin itself
    # brings little. It counts for nothing: such a ref can be made from anything.
    fetch(repo, "here", "+refs/remotes/origin/*:refs/known/*")
    if not on("here"):
        if origin:
            note(f"it is on no branch or tag here, asking {origin}")
            if not fetch(origin, "origin"):
                raise Stop(SETUP, f"{origin} does not answer, the whole output is in {log}")
        if not origin or not on("origin"):
            raise Stop(SETUP, f"the commit {commit} is on no branch and no tag of {repo}"
                       + (f" or {origin}" if origin else ", and that has no origin to ask")
                       + ", so nothing is built from it. A package that a pull request built names such "
                         "a commit: take one that was built from a branch.")
    must("the checkout", ["git", "checkout", "--quiet", "--force", "--detach", commit], log, cwd=source)
    must("fetching the submodules",
         ["git", "submodule", "update", "--init", "--recursive", "--force"], log, cwd=source)
    return commit


def build_for(args, sdk, result):
    """The signed app of the commit that args.package names."""
    named = named_commit(args.package)
    repo = os.path.abspath(args.source)
    root = os.path.join(os.path.abspath(args.build or os.path.join(repo, "build-quest")), "for-dojo")
    os.makedirs(root, exist_ok=True)
    log = os.path.join(root, "checkout.log")
    open(log, "w").close()
    args.source, args.build = os.path.join(root, "source"), os.path.join(root, "build")
    commit = checkout_of(named, repo, args.source, log)
    if not os.path.isfile(os.path.join(args.source, "tools", "session", "commit.cmake")):
        raise Stop(SETUP, f"the commit {commit[:8]} is from before the headset app said what it was built from")
    with open(os.path.join(args.source, "VERSION"), encoding="utf-8") as f:
        version = f"{f.read().strip()}-{commit[:8]}"
    code = next_version_code(args.build)
    app, signed, _ = build_app(args, sdk, result, version_code=code, version_name=version)
    # What the app shows is what the build wrote down here
    try:
        with open(os.path.join(args.build, "clay_commit", "commit.txt"), encoding="utf-8") as f:
            says = f.read().strip()
    except OSError:
        says = "nothing"
    if says != commit:
        raise Stop(BUILD_FAILED, f"the app was to be built from {commit}, and says: {says}")
    must("the check of the licence texts",
         [sys.executable, os.path.join(args.source, "cmake", "clay_app", "licenses.py"),
          "--check", signed, "--app", app["name"]], os.path.join(args.build, COMMAND, "build.log"))
    apk = os.path.join(root, f"{app['name']}-{version}.apk")
    shutil.copyfile(signed, apk)
    result["app"].update(version=version, version_code=code)
    result["build"].update(commit=commit, apk=apk)
    result["ended"] = f"built, not installed. On a headset: adb install -r {os.path.basename(apk)}"


# -- a sandbox from this computer --------------------------------------------

class Live:
    """Serves a sandbox to xr_live on the headset, for one run."""

    def __init__(self, args):
        try:
            self.sandbox = live_server.Sandbox(args.sbx, args.send_anyway)
            self.sources = live_server.AppSources(os.path.abspath(args.source), self.sandbox)
        except live_server.Refused as why:
            raise Stop(SETUP, str(why))
        # Only the app started by this run gets an answer. It goes to the
        # headset where no process list, no log and no line of ours shows it.
        self.word = secrets.token_hex(16)
        self.server = None

    def serve(self):
        try:
            self.server = live_server.LiveServer(self.sandbox, self.word, self.sources, tell=note)
        except live_server.Refused as why:
            raise Stop(SETUP, str(why))
        files, size = self.server.size()
        base = os.path.relpath(self.server.base)
        note(f"{files} files, {size / 1e6:.1f} MB, go to the headset: {self.sandbox.entry} "
             f"and what it needs from {base if not base.startswith('..') else self.server.base}")

    def connect(self, adb, headset):
        """Makes the headset's own port lead to the server here."""
        port = f"tcp:{self.server.port}"
        code, out = adb.run("reverse", port, port, serial=headset["serial"])
        if code != 0:
            raise Stop(NO_HEADSET, f"adb does not pass a port on to the headset: {out.strip()}"
                       + (". Over Wi-Fi not every headset takes one; use the cable."
                          if headset["connection"] == "Wi-Fi" else ""))

    def app_args(self):
        return ["--live", f"http://127.0.0.1:{self.server.port}"]

    def await_headset(self, adb, headset):
        """Waits until the headset is back and connected again."""
        note("the connection to the headset is lost. The last scene stays there; "
             "waiting for it, Ctrl+C ends")
        serial = headset["serial"]
        while True:
            if headset["connection"] == "Wi-Fi":
                adb.run("connect", serial, timeout=6)
            if any(d["serial"] == serial and d["state"] == "device" for d in adb.devices()):
                try:
                    self.server.renew()
                    self.connect(adb, headset)
                    note("the headset is back")
                    return
                except Stop:
                    pass        # it answers, but is not ready yet
            time.sleep(1)

    def close(self, adb, headset):
        if self.server:
            adb.run("reverse", "--remove", f"tcp:{self.server.port}", serial=headset["serial"], timeout=5)
            self.server.close()


def is_installed(adb, serial, app, digest):
    """Whether the headset has this very apk."""
    _, out = adb.run("shell", f"pm path {app['id']}", serial=serial)
    path = re.search(r"^package:(\S+/base\.apk)$", out, re.M)
    if not path:
        return False
    _, out = adb.run("shell", f"sha256sum {shlex.quote(path.group(1))}", serial=serial, timeout=60)
    return out.split(" ")[0] == digest


# -- the notes a person left in a scene (#735) -------------------------------

def app_to_ask(args):
    """(name, id) of an app that need not be built here."""
    if args.app.count(".") > 1:
        return args.app, args.app       # an id itself
    build = os.path.abspath(args.build or os.path.join(args.source, "build-quest"))
    try:
        app = find_app(build, args.app)
        return app["name"], app["id"]
    except Stop:
        # What clay_app() calls an app without an APP_ID
        name = os.path.basename(os.path.normpath(args.app)).replace("-", "_")
        note(f"{name} was not built here, taking its id to be org.clayground.{name}")
        return name, f"org.clayground.{name}"


def note_file(scene):
    """The name of the file with a scene's notes: what NoteFile::path() in
    plugins/clay_xr makes of it. Both test suites compare with one literal."""
    name = urllib.parse.quote(scene, safe="")
    if len(name) > 120:
        name = f"{name[:100]}-{hashlib.sha256(scene.encode('utf-8', 'surrogateescape')).hexdigest()[:8]}"
    return name + ".json"


def fetch_notes(adb, headset, args, result):
    """Copies the files SceneNotes wrote to the build folder."""
    name, app_id = app_to_ask(args)
    result["app"] = {"name": name, "id": app_id, "version": None}
    serial = headset["serial"]
    if not re.fullmatch(r"[A-Za-z0-9_.]+", app_id):
        raise Stop(SETUP, f"{app_id} is no app's id")
    # The app's folder on the shared storage, which adb reads from any build
    there = f"/sdcard/Android/data/{app_id}/files/notes"
    code, out = adb.run("shell", f"ls -1 {there} 2>&1; echo answered $?", serial=serial)
    listed, answered, ended = out.rpartition("answered ")
    if code != 0 or not answered:
        raise Stop(NO_HEADSET, f"the headset does not answer: {out.strip()}")
    # Only a folder that is not there means that there are no notes
    if ended.strip() != "0":
        if "No such file or directory" not in listed:
            raise Stop(NOT_STARTED, f"the headset does not hand out the notes: {listed.strip()}")
        listed = ""
    # A name becomes a path here, so it has to be one SceneNotes makes. What it
    # set aside as unreadable comes along.
    names = [n for n in listed.splitlines() if re.fullmatch(r"[\w.~%-]+\.json(\.unreadable\d*)?", n)]
    if args.sbx:
        if not os.path.isfile(args.sbx):
            raise Stop(SETUP, f"there is no {args.sbx}")
        scene = live_server.scene_name(args.sbx)
        own = note_file(scene)
        names = [n for n in names if n.partition(".unreadable")[0] == own]
    build = os.path.abspath(args.build or os.path.join(args.source, "build-quest"))
    here = os.path.join(build, COMMAND, "notes", name)
    result["notes"] = []
    for n in names:
        os.makedirs(here, exist_ok=True)
        # Beside the last copy first: one that breaks off leaves that alone
        part = os.path.join(here, n + ".part")
        code, out = adb.run("pull", f"{there}/{n}", part, serial=serial, timeout=60)
        if code != 0 or not os.path.exists(part):
            raise Stop(NO_HEADSET, f"{n} did not come over: {out.strip()}")
        os.replace(part, os.path.join(here, n))
        result["notes"].append({"file": os.path.join(here, n), "notes": count_notes(os.path.join(here, n))})
    if not names:
        what = f"of {args.sbx} " if args.sbx else ""
        result["ended"] = f"there are no notes {what}on the headset"


def count_notes(path):
    """How many are in a file, None for one that cannot be read."""
    try:
        with open(path, encoding="utf-8") as f:
            return len(json.load(f)["notes"])
    except (ValueError, KeyError, TypeError):
        return None


# -- the run -----------------------------------------------------------------

LOG_LINE = re.compile(r"^\d\d-\d\d (\d\d:\d\d:\d\d\.\d+)\s+(\d+)\s+\d+ ([VDIWEFA]) (.*?)\s*: ?(.*)$")


class AppLog:
    """Picks the app's lines out of the headset's whole log: those its process
    wrote, and the report Android writes about it when it crashes."""

    def __init__(self, app_id):
        self.app_id = app_id
        self.pid = None
        self.started = re.compile(r"Start proc (\d+):" + re.escape(app_id) + "/")
        self.early = []         # lines from before the process is known
        self.reports = {}       # crash reports not yet known to be the app's
        self.own_reports = set()

    def set_pid(self, pid):
        """The lines held back until now that are the app's."""
        if self.pid is not None:
            return []
        self.pid = pid
        early, self.early = self.early, []
        return [text for line in early for text in self.feed(line)]

    def feed(self, line):
        m = LOG_LINE.match(line)
        if not m:
            return []
        clock, pid, level, tag, text = m.groups()
        shown = f"{clock} {level} {tag}: {text}"
        if self.pid is None:
            start = self.started.search(text)
            self.early.append(line)
            return self.set_pid(int(start.group(1))) if start else []
        if int(pid) == self.pid:
            return [shown]
        if tag == "DEBUG":
            if pid in self.own_reports:
                return [shown]
            held = self.reports.setdefault(pid, [])
            held.append(shown)
            if re.search(rf"\bpid: {self.pid},", text) or f">>> {self.app_id} <<<" in text:
                self.own_reports.add(pid)
                return self.reports.pop(pid)
        return []


# Android's ApplicationExitInfo: why a process ended
EXIT_REASONS = {1: "it ended itself", 2: "it was killed by a signal",
                3: "the headset ran out of memory", 4: "it crashed (Java)", 5: "it crashed (native)",
                6: "it stopped answering", 7: "it failed to start", 9: "it used too much of the headset",
                10: "it was closed in the headset", 11: "it was closed in the headset"}


def how_it_ended(text, pid, crash_seen):
    """(error, sentence) from `dumpsys activity exit-info`, which keeps one
    entry per ended process."""
    m = re.search(rf"\bpid={pid}\b.*?\breason=(\d+)(?:.*?\bstatus=(-?\d+))?", text, re.S)
    if not m:
        return crash_seen, "it crashed" if crash_seen else "it ended, the headset does not say why"
    reason, status = int(m.group(1)), int(m.group(2) or 0)
    sentence = EXIT_REASONS.get(reason, f"Android ended it (reason {reason})")
    if reason == 1 and status:
        return True, f"it ended itself with exit code {status}"
    return crash_seen or reason in (2, 3, 4, 5, 6, 7, 9), sentence


class Reader(threading.Thread):
    """Everything the headset logs, line by line; None at its end."""

    def __init__(self, stream):
        super().__init__(daemon=True)
        self.stream = stream
        self.lines = queue.Queue()
        self.start()

    def run(self):
        for raw in self.stream:
            self.lines.put(raw.decode("utf-8", "replace").rstrip("\r\n"))
        self.lines.put(None)


def run_app(adb, headset, app, app_args, log_path, seconds, show, result, live=None):
    app_id, serial = app["id"], headset["serial"]
    adb.run("shell", f"am force-stop {app_id}", serial=serial)
    # One stream of everything, filtered here: the file then also holds what
    # other processes say about the app, and no line falls between the start
    # and the moment its process is known. -T 1: from the newest line on.
    # A session of its own, so Ctrl+C does not end it before the app is stopped.
    def listen():
        logcat = subprocess.Popen([adb.path, "-s", serial, "logcat", "-b", "main,system,crash",
                                   "-v", "threadtime", "-T", "1"],
                                  stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, start_new_session=True)
        return logcat, Reader(logcat.stdout)

    logcat, reader = listen()
    app_log = AppLog(app_id)
    asked = False       # the app was told to start and not to stop
    result["log"] = log_path
    with open(log_path, "w", encoding="utf-8") as log:

        def take(until):
            """Works through the log until a moment; False once it ended."""
            while True:
                try:
                    line = reader.lines.get(timeout=max(0.0, until - time.monotonic()))
                except queue.Empty:
                    return True
                if line is None:
                    return False
                if live:
                    # Neither Qt nor Android is known to log it; if one does,
                    # it ends here
                    line = line.replace(live.word, "***")
                log.write(line + "\n")
                for text in app_log.feed(line):
                    show(text)
                if time.monotonic() >= until:
                    return True

        def pids():
            """The app's processes, or None when the headset does not answer."""
            code, out = adb.run("shell", f"pidof {app_id}; echo answered", serial=serial, timeout=8)
            if code != 0 or "answered" not in out:
                return None
            return numbers(out.partition("answered")[0])

        lost = Stop(NO_HEADSET, "the connection to the headset was lost; the app may still run there.")
        try:
            # The app starts once the log is flowing, or its first lines are lost
            waited = time.monotonic() + 5
            while not app_log.early and time.monotonic() < waited:
                if not take(time.monotonic() + 0.1):
                    raise Stop(NO_HEADSET, "the headset's log cannot be read.")
            start = f"am start -n {app_id}/{ACTIVITY}"
            if app_args:
                # Qt splits this one string into the app's arguments
                start += " --es applicationArguments " + shlex.quote(" ".join(app_args))
            word = None
            if live:
                # Read by the headset's shell: as an argument of adb everybody
                # on this computer could see it in the process list
                start = f'read -r word; {start}" --word $word"'
                word = live.word + "\n"
            asked = True
            code, out = adb.run("shell", start, serial=serial, say_in=word)
            if live:
                out = out.replace(live.word, "***")
            if code != 0 or "Error" in out:
                raise Stop(NOT_STARTED, f"the app did not start: {out.strip()}")
            note(f"{app_id} started; Ctrl+C stops it")

            began = time.monotonic()
            silent = 0
            while True:
                alive = take(time.monotonic() + 1)
                running = pids()
                silent = silent + 1 if running is None else 0
                if not alive or silent > 1:
                    # A run with an end set, an agent's, does not wait for ever
                    if not live or seconds or app_log.pid is None:
                        raise lost
                    logcat.kill()
                    logcat.wait()
                    live.await_headset(adb, headset)
                    logcat, reader = listen()
                    silent = 0
                    continue
                if running and app_log.pid is None:
                    for text in app_log.set_pid(running[0]):
                        show(text)
                if app_log.pid is None and time.monotonic() - began > 15:
                    raise Stop(NOT_STARTED, "the app was started, but no process of it appeared.")
                if app_log.pid is not None and running is not None and app_log.pid not in running:
                    asked = False
                    take(time.monotonic() + 2)      # a crash report comes late
                    _, info = adb.run("shell", f"dumpsys activity exit-info {app_id}", serial=serial)
                    error, result["ended"] = how_it_ended(info, app_log.pid, bool(app_log.own_reports))
                    if error:
                        raise Stop(APP_FAILED, result["ended"])
                    return
                if seconds and time.monotonic() - began >= seconds:
                    result["ended"] = f"stopped after {seconds:g} s, still running"
                    return
        except KeyboardInterrupt:
            result["ended"] = "stopped by you"
        finally:
            if asked:
                adb.run("shell", f"am force-stop {app_id}", serial=serial, timeout=5)
            logcat.kill()
            logcat.wait()


# -- the command -------------------------------------------------------------

def summary(result):
    lines = [f"quest-run: {'ok' if result['ok'] else 'FAILED'}"]
    sandbox = result.get("sandbox")

    def add(name, text):
        if text:
            lines.append(f"  {name:<8} {text}")

    add("error", result["error"])
    app, headset, build = result["app"], result["headset"], result["build"]
    add("app", app and " ".join(filter(None, [app["name"], app["version"], f"({app['id']})"]))
        + (f", version code {app['version_code']}" if "version_code" in app else ""))
    add("headset", headset and f"{headset['model']}, {headset['connection']}, {headset['serial']}, "
                               f"Android {headset['android']}")
    if build:
        commit = (build["commit"] or "no commit") + (" + uncommitted changes"
                                                     if build["uncommitted_changes"] else "")
        add("build", f"{commit}, Qt {build['qt']}, sha256 {build['sha256'][:12]}, {build['apk']}")
    add("sandbox", sandbox and f"{sandbox['file']}, {sandbox['versions']} version"
                               f"{'' if sandbox['versions'] == 1 else 's'}, the app was "
                               f"{'installed' if sandbox['installed'] else 'there already'}")
    for found in result.get("notes") or []:
        many = found["notes"]
        add("notes", f"{'cannot be read' if many is None else many}, {found['file']}")
    add("ended", result["ended"])
    add("log", result["log"])
    return "\n".join(lines)


def parse(argv):
    app_args = []
    if "--" in argv:
        cut = argv.index("--")
        argv, app_args = argv[:cut], argv[cut + 1:]
    p = argparse.ArgumentParser(prog="quest-run", description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("app", nargs="?", help="the clay_app()'s name, or its folder")
    p.add_argument("--sbx", metavar="FILE", help="show this sandbox from this computer, no app to name")
    p.add_argument("--send-anyway", action="store_true",
                   help=f"with --sbx: also from outside a git checkout, or more than "
                        f"{live_server.MAX_FILES} files or {live_server.MAX_BYTES // 10**6} MB")
    p.add_argument("--notes", action="store_true",
                   help="fetch the notes left in the app's scenes, or in the sandbox; starts nothing")
    p.add_argument("--wifi", action="store_true",
                   help="use the headset over Wi-Fi, switching the one on the cable to it if needed")
    p.add_argument("--device", metavar="SERIAL|IP", help="which headset, when several are connected")
    p.add_argument("--seconds", type=float, metavar="N", help="stop the app after N seconds")
    p.add_argument("--for", dest="package", metavar="PACKAGE|COMMIT",
                   help="build and sign the headset app that fits a package of the Dojo: its zip, its folder, "
                        "or a commit")
    p.add_argument("--build-only", action="store_true", help="build and sign, touch no headset")
    p.add_argument("--json", action="store_true",
                   help="the result as one JSON document on stdout, everything else on stderr")
    p.add_argument("--source", default=REPO, metavar="DIR",
                   help="the CMake project the app is in (default: this clayground checkout)")
    p.add_argument("--build", metavar="DIR", help="the build folder (default: build-quest in it)")
    p.add_argument("--qt", metavar="DIR", help="the Qt for Android kit (default: the newest under ~/Qt)")
    args = p.parse_args(argv)
    if any(re.search(r"\s", a) or not a for a in app_args):
        p.error("Qt on Android splits the app's arguments at spaces; one of them has a space in it")
    if args.package:
        if args.app not in (None, LIVE_APP) or args.sbx or args.notes or args.wifi or args.device \
                or args.seconds or app_args:
            p.error("--for only builds the headset app, xr_live; nothing is installed or started")
        args.app = LIVE_APP
    if bool(args.app) == bool(args.sbx):
        p.error("name an app, or a sandbox with --sbx")
    if args.sbx and app_args:
        p.error("a sandbox takes no arguments")
    if args.send_anyway and not args.sbx:
        p.error("--send-anyway belongs to --sbx")
    if args.notes and (args.build_only or args.seconds or app_args or args.send_anyway):
        p.error("--notes only fetches the notes; nothing is built or started")
    if args.sbx:
        args.app = LIVE_APP
    if args.wifi and args.device:
        p.error("--wifi and --device both choose the headset; give one")
    return args, app_args


def main(argv):
    args, app_args = parse(argv)
    result = {"ok": False, "exit": OK, "error": None, "app": None, "headset": None, "build": None,
              "ended": None, "log": None}

    def show(text):
        print(text, file=sys.stderr if args.json else sys.stdout, flush=True)

    def interrupt(*_):
        raise KeyboardInterrupt

    # By hand: a shell starts a background job with SIGINT ignored, and an
    # agent ends one with SIGTERM
    signal.signal(signal.SIGINT, interrupt)
    signal.signal(signal.SIGTERM, interrupt)
    live = headset = None
    try:
        # Before the build: a refusal should not take minutes, and what is
        # edited while it runs is not in the app
        live = Live(args) if args.sbx and not args.notes else None
        sdk = find_sdk()
        adb = Adb(os.path.join(sdk, "platform-tools", "adb"))
        if not args.build_only and not args.package:
            # Before the build, which can take minutes
            headset = pick_headset(adb, args.device, args.wifi)
            result["headset"] = {k: headset[k] for k in ("model", "serial", "connection", "android")}
        if args.notes:
            fetch_notes(adb, headset, args, result)
        elif args.package:
            build_for(args, sdk, result)
        elif args.build_only:
            build_app(args, sdk, result)
            result["ended"] = "built, not installed"
        else:
            app, apk, out_dir = build_app(args, sdk, result)
            serial = headset["serial"]
            there = live and is_installed(adb, serial, app, result["build"]["sha256"])
            if there:
                note("the headset has this app already")
                code, out = 0, "Success"
            else:
                note(f"installing on {headset['model']} over {headset['connection']}")
                code, out = adb.run("install", "-r", apk, serial=serial, timeout=600)
                if "VERSION_DOWNGRADE" in out:
                    # One made with --for or by quest-upload is there, and those
                    # count up. From here on this build folder does, too.
                    note("the app there has a higher version code; giving this one a new code")
                    build = os.path.abspath(args.build or os.path.join(args.source, "build-quest"))
                    app, apk, out_dir = build_app(args, sdk, result, version_code=next_version_code(build))
                    code, out = adb.run("install", "-r", apk, serial=serial, timeout=600)
            if code != 0 or "Success" not in out:
                hint = ""
                if "UPDATE_INCOMPATIBLE" in out:
                    hint = "\nThe installed app was signed with another key. This removes it and " \
                           f"its data:\n  {adb.path} -s {serial} uninstall {app['id']}"
                raise Stop(NOT_STARTED, f"the headset did not take the app: {out.strip()}{hint}")
            log_path = os.path.join(out_dir, app["name"] + ".log")
            if live:
                live.serve()
                live.connect(adb, headset)
                app_args = live.app_args()
                result["sandbox"] = {"file": live.sandbox.entry, "versions": 1, "installed": not there}
            run_app(adb, headset, app, app_args, log_path, args.seconds, show, result, live)
        result["ok"] = True
    except Stop as stop:
        result["error"], result["exit"] = str(stop), stop.code
    except KeyboardInterrupt:
        result["error"], result["exit"] = "stopped by you before the app ran", 130
    finally:
        if live and live.server:
            if result.get("sandbox"):
                result["sandbox"]["versions"] = live.server.versions
            live.close(adb, headset)
    show(summary(result))
    if args.json:
        print(json.dumps(result, indent=2))
    return result["exit"]


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
