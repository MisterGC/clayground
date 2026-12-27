#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Builds a clayground app for the Quest, signs it with your release key, checks
it against what Meta asks of every upload and uploads it to a private release
channel, where the people you invited get it (#701).

    quest-upload xr_room --dry-run            everything but the upload; sends nothing
    quest-upload xr_room                      to the channel alpha
    quest-upload xr_room --channel beta --notes "The ramp is less steep"

What belongs to an app is in ~/.config/clayground/quest-upload.ini, outside
every repository:

    [xr_room]
    meta-app-id = 1234567890
    age-group = TEENS_AND_ADULTS
    keystore = ~/quest-keys/clayground-release.keystore
    key-alias = clayground
    upload-tool = ~/bin/ovr-platform-util

The two secrets are never in that file. They come from the environment,
QUEST_RELEASE_KEYSTORE_PASS and QUEST_APP_SECRET, or on a Mac from the Keychain:

    security add-generic-password -U -a release-key -s clayground-quest-keystore -w
    security add-generic-password -U -a xr_room -s clayground-quest-app-secret -w

Exit code: 0 uploaded, or a dry run in which every check passed, 1 the upload
failed, 2 a wrong call, or a setting or a tool is missing, 4 the build or the
signing failed, 6 the app does not meet Meta's packaging requirements.
"""

import argparse
import configparser
import json
import os
import re
import shlex
import shutil
import signal
import subprocess
import sys
import time
import zipfile

import quest_run as Q
from quest_run import OK, SETUP, Stop, note, say

UPLOAD_FAILED, NOT_CONFORMING = 1, 6

CONFIG = os.path.join("~", ".config", "clayground", "quest-upload.ini")
TOOL_PAGE = "https://developers.meta.com/horizon/resources/publish-reference-platform-command-line-utility/"
AGE_GROUPS = ("TEENS_AND_ADULTS", "MIXED_AGES", "CHILDREN")


# -- the settings and the secrets --------------------------------------------

def read_config(app):
    """The app's section of the settings file; empty without one."""
    path = os.path.expanduser(CONFIG)
    ini = configparser.ConfigParser(interpolation=None)
    try:
        ini.read(path, encoding="utf-8")
    except configparser.Error as e:
        raise Stop(SETUP, f"{path} cannot be read: {e}")
    name = app_name(app)
    section = next((ini[s] for s in ini.sections() if app_name(s) == name), ini["DEFAULT"])
    for key in section:
        if re.search(r"pass|secret|token", key):
            raise Stop(SETUP, f"{path} has \"{key}\". A secret does not belong in it: take it out and "
                              "put it into the Keychain or the environment, see --help.")
    return section


def app_name(wanted):
    return os.path.basename(os.path.normpath(wanted)).replace("-", "_")


def take_secret(variable, service, account):
    """From the environment, taken out of it so that no other program gets it,
    or from the Keychain; None when it is in neither."""
    value = os.environ.pop(variable, None)
    if value:
        return value
    if sys.platform == "darwin" and shutil.which("security"):
        p = subprocess.run(["security", "find-generic-password", "-a", account, "-s", service, "-w"],
                           stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        if p.returncode == 0:
            return p.stdout.decode("utf-8", "replace").rstrip("\n") or None
    return None


def find_upload_tool(named):
    path = os.path.expanduser(named) if named else shutil.which("ovr-platform-util")
    return path if path and os.access(path, os.X_OK) and os.path.isfile(path) else None


def release_key(config, source):
    """The key file and its alias. It is never made here: a lost or a second
    one ends the updates of an app for good."""
    path = config.get("keystore")
    if not path:
        raise Stop(SETUP, f"no release key: {CONFIG} names no \"keystore\" for this app. "
                          "The manual's page \"Quest Apps for Testers\" says how to make one.")
    key = os.path.realpath(os.path.expanduser(path))
    if not os.path.isfile(key):
        raise Stop(SETUP, f"the release key {key} is not there.")
    for folder in (Q.REPO, source):
        p = subprocess.run(["git", "rev-parse", "--show-toplevel"], cwd=folder,
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        top = os.path.realpath(p.stdout.decode().strip() if p.returncode == 0 else folder)
        if os.path.commonpath([top, key]) == top:
            raise Stop(SETUP, f"the release key {key} is inside the repository {top}. Move it out, "
                              "or one \"git add\" publishes it.")
    return key, config.get("key-alias", "clayground")


# -- what Meta asks of every upload ------------------------------------------
#
# https://developers.meta.com/horizon/resources/publish-mobile-manifest/ (30 Nov 2026)
# https://developers.meta.com/horizon/resources/publish-quest-req/, Packaging.1 to .6

DEVICES = {"quest2", "questpro", "quest3", "quest3s", "vrglasses"}
UNSUPPORTED = re.compile(r"android\.hardware\.(camera|bluetooth|telephony|touchscreen|nfc)\b")
# https://developers.meta.com/horizon/resources/permissions-prohibited/ (30 Apr 2025)
PROHIBITED = set("""
ACCEPT_HANDOVER ACCESS_BACKGROUND_LOCATION ACCESS_CHECKIN_PROPERTIES ACCESS_LOCATION_EXTRA_COMMANDS
ACCESS_NOTIFICATION_POLICY ACCOUNT_MANAGER ACTIVITY_RECOGNITION ADD_VOICEMAIL ANSWER_PHONE_CALLS
BIND_ACCESSIBILITY_SERVICE BIND_APPWIDGET BIND_AUTOFILL_SERVICE BIND_CALL_REDIRECTION_SERVICE
BIND_CARRIER_MESSAGING_CLIENT_SERVICE BIND_CARRIER_MESSAGING_SERVICE BIND_CARRIER_SERVICES
BIND_CHOOSER_TARGET_SERVICE BIND_CONDITION_PROVIDER_SERVICE BIND_CONTROLS BIND_DEVICE_ADMIN
BIND_DREAM_SERVICE BIND_INCALL_SERVICE BIND_INPUT_METHOD BIND_MIDI_DEVICE_SERVICE BIND_NFC_SERVICE
BIND_NOTIFICATION_LISTENER_SERVICE BIND_PRINT_SERVICE BIND_QUICK_ACCESS_WALLET_SERVICE
BIND_QUICK_SETTINGS_TILE BIND_REMOTEVIEWS BIND_SCREENING_SERVICE BIND_TELECOM_CONNECTION_SERVICE
BIND_TEXT_SERVICE BIND_TV_INPUT BIND_VISUAL_VOICEMAIL_SERVICE BIND_VOICE_INTERACTION
BIND_VR_LISTENER_SERVICE BIND_WALLPAPER BLUETOOTH_PRIVILEGED BODY_SENSORS BROADCAST_PACKAGE_REMOVED
BROADCAST_SMS BROADCAST_WAP_PUSH CALL_PHONE CALL_PRIVILEGED CAPTURE_AUDIO_OUTPUT
CHANGE_COMPONENT_ENABLED_STATE CHANGE_CONFIGURATION CLEAR_APP_CACHE CONTROL_LOCATION_UPDATES
DELETE_CACHE_FILES DELETE_PACKAGES DIAGNOSTIC DUMP FACTORY_TEST GET_ACCOUNTS GET_ACCOUNTS_PRIVILEGED
INSTALL_LOCATION_PROVIDER INSTALL_PACKAGES INSTANT_APP_FOREGROUND_SERVICE LOADER_USAGE_STATS
LOCATION_HARDWARE MANAGE_DOCUMENTS MANAGE_MEDIA MANAGE_ONGOING_CALLS MASTER_CLEAR
MEDIA_CONTENT_CONTROL MODIFY_PHONE_STATE MOUNT_FORMAT_FILESYSTEMS MOUNT_UNMOUNT_FILESYSTEMS
PACKAGE_USAGE_STATS PROCESS_OUTGOING_CALLS QUERY_ALL_PACKAGES READ_CALENDAR READ_CALL_LOG
READ_CONTACTS READ_INPUT_STATE READ_LOGS READ_PHONE_NUMBERS READ_PHONE_STATE READ_PRECISE_PHONE_STATE
READ_SMS READ_VOICEMAIL REBOOT RECEIVE_MMS RECEIVE_SMS RECEIVE_WAP_PUSH REQUEST_DELETE_PACKAGES
REQUEST_INSTALL_PACKAGES SEND_RESPOND_VIA_MESSAGE SEND_SMS SET_ALWAYS_FINISH SET_ANIMATION_SCALE
SET_DEBUG_APP SET_PROCESS_LIMIT SET_TIME SET_TIME_ZONE SIGNAL_PERSISTENT_PROCESSES
SMS_FINANCIAL_TRANSACTIONS START_FOREGROUND_SERVICES_FROM_BACKGROUND START_VIEW_PERMISSION_USAGE
STATUS_BAR SYSTEM_ALERT_WINDOW UNINSTALL_SHORTCUT UPDATE_DEVICE_STATS USB_CAMERA
USE_ICC_AUTH_WITH_DEVICE_IDENTIFIER USE_SIP UWB_RANGING WRITE_APN_SETTINGS WRITE_CALENDAR
WRITE_CALL_LOG WRITE_CONTACTS WRITE_GSERVICES WRITE_SECURE_SETTINGS WRITE_SETTINGS WRITE_VOICEMAIL
""".split())


class Element:
    def __init__(self, tag):
        self.tag, self.attributes, self.children = tag, {}, []

    def all(self, tag):
        return [c for c in self.children if c.tag == tag]

    def get(self, name, default=""):
        return self.attributes.get(name, default)


def parse_manifest(text):
    """`aapt2 dump xmltree` as elements, nested by its indentation."""
    root = Element("")
    open_elements = [(-1, root)]
    for line in text.splitlines():
        depth = len(line) - len(line.lstrip())
        m = re.match(r"\s*E: (\S+)", line)
        if m:
            while open_elements[-1][0] >= depth:
                open_elements.pop()
            element = Element(m.group(1))
            open_elements[-1][1].children.append(element)
            open_elements.append((depth, element))
            continue
        m = re.match(r"\s*A: (?:http[^=(]*:)?(\w+)(?:\(0x[0-9a-f]+\))?=(.*)$", line)
        if m:
            value = re.sub(r' \(Raw: ".*"\)$', "", m.group(2))
            open_elements[-1][1].attributes[m.group(1)] = \
                value[1:-1] if value.startswith('"') else value
    return next(iter(root.all("manifest")), Element("manifest"))


def output_of(cmd, env):
    p = subprocess.run(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, env=env)
    return p.returncode, p.stdout.decode("utf-8", "replace")


def check_package(apk, version_code, sdk):
    """What Meta checks on an upload and can be told from the file: a list of
    {requirement, ok, found}."""
    env = dict(os.environ, JAVA_HOME=Q.find_java())
    aapt2 = Q.find_build_tool(sdk, "aapt2")
    code, tree = output_of([aapt2, "dump", "xmltree", "--file", "AndroidManifest.xml", apk], env)
    badging_code, badging = output_of([aapt2, "dump", "badging", apk], env)
    if code != 0 or badging_code != 0:
        raise Stop(Q.BUILD_FAILED, f"aapt2 cannot read {apk}: {(tree + badging).strip()}")
    # Without the level, apksigner only looks at the newest scheme and prints
    # "false" for a v2 signature that is there
    signed_code, signature = output_of([Q.find_build_tool(sdk, "apksigner"), "verify", "--verbose",
                                        "--print-certs", "--min-sdk-version", "24", apk], env)
    manifest = parse_manifest(tree)
    sdks = next(iter(manifest.all("uses-sdk")), Element("uses-sdk"))
    app = next(iter(manifest.all("application")), Element("application"))
    found = []

    def requires(requirement, ok, value):
        found.append({"requirement": requirement, "ok": bool(ok), "found": str(value)})

    def number(element, name):
        value = element.get(name)
        return int(value, 0) if re.fullmatch(r"0x[0-9a-f]+|\d+", value) else 0

    v2 = "(APK Signature Scheme v2): true" in signature
    requires("signed with APK Signature Scheme v2", signed_code == 0 and v2,
             "yes" if v2 else signature.strip()[:200])
    subject = re.search(r"certificate DN: (.*)", signature)
    subject = subject.group(1) if subject else "none"
    requires("signed with a release key, not Android's debug key",
             subject != "none" and "Android Debug" not in subject, subject)
    with zipfile.ZipFile(apk) as z:
        machines = sorted({n.split("/")[1] for n in z.namelist() if re.match(r"lib/[^/]+/", n)})
    requires("64-bit libraries only", machines == ["arm64-v8a"], ", ".join(machines) or "none")
    size = os.path.getsize(apk)
    requires("the apk is smaller than 1 GB", size < 10**9, f"{size / 1e6:.0f} MB")
    lowest, target, compiled = (number(sdks, "minSdkVersion"), number(sdks, "targetSdkVersion"),
                                number(manifest, "compileSdkVersion"))
    requires("minSdkVersion 29 to 34", 29 <= lowest <= 34, lowest)
    requires("targetSdkVersion 34", target == 34, target)
    requires("compileSdkVersion not below the target", not compiled or compiled >= target,
             compiled or "not set")
    requires("the version code of this upload", number(manifest, "versionCode") == version_code,
             manifest.get("versionCode", "none"))
    requires("installLocation auto", manifest.get("installLocation") == "0",
             {"0": "auto", "": "not set"}.get(manifest.get("installLocation"), "another"))
    tracking = [f for f in manifest.all("uses-feature")
                if f.get("name") == "android.hardware.vr.headtracking"]
    requires("head tracking required, version 1",
             any(f.get("required", "true") == "true" and f.get("version") == "1" for f in tracking),
             "yes" if tracking else "not declared")
    requires("a name for people", app.get("label"), app.get("label", "none"))
    requires("not debuggable", app.get("debuggable", "false") == "false", app.get("debuggable", "not set"))
    launchers = [a for a in app.all("activity") for f in a.all("intent-filter")
                 if "android.intent.action.MAIN" in [x.get("name") for x in f.all("action")]
                 and "com.oculus.intent.category.VR" in [x.get("name") for x in f.all("category")]]
    requires("a start activity with MAIN and the VR category", launchers,
             launchers[0].get("name") if launchers else "none")
    requires("the start activity is excluded from recents",
             launchers and all(a.get("excludeFromRecents") == "true" for a in launchers),
             launchers[0].get("excludeFromRecents", "not set") if launchers else "no start activity")
    devices = next((m.get("value") for m in app.all("meta-data")
                    if m.get("name") == "com.oculus.supportedDevices"), "")
    requires("supported headsets named", devices and set(devices.split("|")) <= DEVICES, devices or "none")
    requires("a network security configuration", app.get("networkSecurityConfig"),
             "yes" if app.get("networkSecurityConfig") else "not set")
    asked = [p.get("name") for tag in ("uses-permission", "uses-permission-sdk-23")
             for p in manifest.all(tag)]
    banned = [p for p in asked if re.match(r"(com\.)?android\.", p) and p.split(".")[-1] in PROHIBITED]
    requires("no prohibited permission", not banned,
             ", ".join(banned) or ", ".join(p.split(".")[-1] for p in asked) or "asks for none")
    # aapt2 also lists what Android concludes, a camera from the permission
    unsupported = [f for f in re.findall(r"^\s*uses-feature: name='([^']+)'", badging, re.M)
                   if UNSUPPORTED.match(f)]
    requires("no feature a headset does not have", not unsupported, ", ".join(unsupported) or "none")
    return found


# -- the upload --------------------------------------------------------------

def upload(cmd, secret, log):
    """Runs Meta's tool and shows what it says, without the secret; its output."""
    def clean(text):
        return text.replace(secret, "***")

    # From here on Meta may have the build, so an interrupt no longer ends the
    # run by an exception, which would be reported as "before the upload": it
    # stops Meta's tool, a second one at once
    interrupts, running = [], []

    def interrupt(*_):
        interrupts.append(True)
        for p in running:
            p.kill() if len(interrupts) > 1 else p.terminate()

    signal.signal(signal.SIGINT, interrupt)
    signal.signal(signal.SIGTERM, interrupt)
    lines = []
    with open(log, "w", encoding="utf-8") as f:
        f.write("$ " + " ".join(shlex.quote(clean(c)) for c in cmd) + "\n")
        p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT)
        running.append(p)
        if interrupts:      # while the tool was being started
            p.terminate()
        for raw in p.stdout:
            line = clean(raw.decode("utf-8", "replace").rstrip())
            f.write(line + "\n")
            say("  " + line)
            lines.append(line)
        code = p.wait()
    if interrupts:
        raise Stop(UPLOAD_FAILED, "stopped by you during the upload. Whether Meta has the build "
                                  "is on the dashboard, under Distribution > Builds.")
    text = "\n".join(lines)
    if code != 0:
        raise Stop(UPLOAD_FAILED, f"the upload failed, ovr-platform-util ended with {code}; "
                                  f"what it said is in {log}")
    # Meta documents that the build's id is printed, not in which words
    build_id = re.search(r"build\s*id\D{0,10}(\d{6,})", text, re.I)
    return build_id.group(1) if build_id else None


def run(args, result):
    source = os.path.abspath(args.source)
    if not os.path.isfile(os.path.join(source, "CMakeLists.txt")):
        raise Stop(SETUP, f"no CMakeLists.txt in {source}")
    name = app_name(args.app)
    config = read_config(args.app)
    # All that is missing, before a build that can take minutes
    password = take_secret("QUEST_RELEASE_KEYSTORE_PASS", "clayground-quest-keystore", "release-key")
    secret = take_secret("QUEST_APP_SECRET", "clayground-quest-app-secret", name)
    meta_id, age_group, tool = config.get("meta-app-id"), config.get("age-group"), find_upload_tool(config.get("upload-tool"))
    missing = []
    if not meta_id:
        missing.append(f"the app's id at Meta: \"meta-app-id\" for [{name}] in {CONFIG}")
    if not age_group:
        missing.append(f"the age group you declare to Meta: \"age-group\" for [{name}] in {CONFIG}, "
                       "one of " + ", ".join(AGE_GROUPS))
    if not secret:
        missing.append("the app secret: QUEST_APP_SECRET, or in the Keychain")
    if not tool:
        missing.append("Meta's upload tool, ovr-platform-util: its path as \"upload-tool\" in "
                       f"{CONFIG}, or on the PATH. It is on {TOOL_PAGE}")
    result["missing"] = missing
    if missing and not args.dry_run:
        raise Stop(SETUP, "not everything for an upload is there:\n    " + "\n    ".join(missing))
    if age_group and age_group not in AGE_GROUPS:
        raise Stop(SETUP, f"age-group is {age_group}, not one of " + ", ".join(AGE_GROUPS))
    if meta_id and not meta_id.isdigit():
        raise Stop(SETUP, "meta-app-id is not a number")
    key, alias = release_key(config, source)
    if not password:
        raise Stop(SETUP, "no password for the release key: QUEST_RELEASE_KEYSTORE_PASS, "
                          "or in the Keychain, see --help")

    def sign(apk, signed, sdk, java, env, log):
        Q.sign_with(key, alias, password, apk, signed, sdk, env, log,
                    ["--v1-signing-enabled", "true", "--v2-signing-enabled", "true"])

    def allowed(app):
        if app.get("development"):
            raise Stop(SETUP, f"{app['name']} is a tool for whoever develops with it, not an app for "
                              "testers: it is marked DEVELOPMENT in its clay_app().")

    sdk = Q.find_sdk()
    # Year, day of the year, time in UTC: higher with every build and never
    # above the 2100000000 Android allows
    version_code = args.version_code or int(time.strftime("%y%j%H%M", time.gmtime()))
    app, apk, out = Q.build_app(args, sdk, result, sign, version_code, allowed)
    result["app"]["version_code"] = version_code

    result["packaging"] = check_package(apk, version_code, sdk)
    note("Meta's packaging requirements")
    for r in result["packaging"]:
        say(f"  {'ok  ' if r['ok'] else 'FAIL'} {r['requirement']}: {r['found']}")
    failed = [r["requirement"] for r in result["packaging"] if not r["ok"]]
    if failed:
        raise Stop(NOT_CONFORMING, "Meta would refuse this build: " + "; ".join(failed))

    cmd = [tool or "ovr-platform-util", "upload-quest-build", "--app-id", meta_id or "<meta-app-id>",
           "--app-secret", secret or "<app secret>", "--apk", apk, "--channel", args.channel,
           "--age-group", age_group or "<age-group>", "--disable-progress-bar"]
    if args.notes:
        cmd += ["--notes", args.notes.replace("\n", "\\n")]
    if args.dry_run:
        shown = ["***" if secret and c == secret else c for c in cmd]
        note("would run: " + " ".join(shlex.quote(c) for c in shown))
        result["upload"] = "nothing was sent, this was a dry run"
        return
    note(f"uploading {os.path.getsize(apk) / 1e6:.0f} MB to the channel {args.channel}")
    result["log"] = os.path.join(out, app["name"] + ".log")
    result["build_id"] = upload(cmd, secret, result["log"])
    result["upload"] = f"in the channel {args.channel}, " + (
        f"build id {result['build_id']}" if result["build_id"] else
        "but Meta's tool named no build id: look under Distribution > Builds on the dashboard")


# -- the command -------------------------------------------------------------

def summary(result):
    lines = [f"quest-upload: {'ok' if result['ok'] else 'FAILED'}"]

    def add(name, text):
        if text:
            lines.append(f"  {name:<9} {text}")

    add("error", result["error"])
    app, build, packaging = result["app"], result["build"], result["packaging"]
    if app:
        add("app", f"{app['name']} {app['version']} ({app['id']}), "
                   f"version code {app.get('version_code', 'unknown')}")
    if build:
        add("build", (build["commit"] or "no commit")
            + (" + uncommitted changes" if build["uncommitted_changes"] else "")
            + f", Qt {build['qt']}, sha256 {build['sha256'][:12]}, {build['apk']}")
    if packaging:
        add("packaging", f"{sum(r['ok'] for r in packaging)} of {len(packaging)} requirements met")
    add("upload", result["upload"])
    if result["ok"]:
        for text in result["missing"]:
            add("missing", text)
    add("log", result["log"])
    return "\n".join(lines)


def parse(argv):
    p = argparse.ArgumentParser(prog="quest-upload", description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("app", help="the clay_app()'s name, or its folder")
    p.add_argument("--channel", default="alpha", help="the release channel (default: alpha)")
    p.add_argument("--notes", metavar="TEXT", help="what is new, shown to the testers")
    p.add_argument("--dry-run", action="store_true",
                   help="build, sign and check, show the upload command, send nothing")
    p.add_argument("--version-code", type=int, metavar="N",
                   help="Android's version code (default: from the time); Meta refuses one it has had")
    p.add_argument("--json", action="store_true",
                   help="the result as one JSON document on stdout, everything else on stderr")
    p.add_argument("--source", default=Q.REPO, metavar="DIR",
                   help="the CMake project the app is in (default: this clayground checkout)")
    p.add_argument("--build", metavar="DIR", help="the build folder (default: build-quest in it)")
    p.add_argument("--qt", metavar="DIR", help="the Qt for Android kit (default: the newest under ~/Qt)")
    args = p.parse_args(argv)
    if args.channel.lower() in ("store", "production", "live"):
        p.error("that is the channel Meta reviews for the public store; this command is for testers")
    if args.version_code is not None and not 0 < args.version_code <= 2100000000:
        p.error("Android's version code is from 1 to 2100000000")
    return args


def main(argv):
    args = parse(argv)
    Q.COMMAND = "quest-upload"
    result = {"ok": False, "exit": OK, "error": None, "app": None, "build": None, "packaging": None,
              "channel": args.channel, "dry_run": args.dry_run, "upload": None, "build_id": None,
              "missing": [], "log": None}

    def interrupt(*_):
        raise KeyboardInterrupt

    signal.signal(signal.SIGINT, interrupt)
    signal.signal(signal.SIGTERM, interrupt)
    try:
        run(args, result)
        result["ok"] = True
    except Stop as stop:
        result["error"], result["exit"] = str(stop), stop.code
    except KeyboardInterrupt:
        result["error"], result["exit"] = "stopped by you before the upload", 130
    print(summary(result), file=sys.stderr if args.json else sys.stdout, flush=True)
    if args.json:
        print(json.dumps(result, indent=2))
    return result["exit"]


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
