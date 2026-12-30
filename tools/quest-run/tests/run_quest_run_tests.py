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

import os
import signal
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from desk import APP, CABLE, FAILED, Desk, check  # noqa: E402
import live_server  # noqa: E402
import quest_run as Q  # noqa: E402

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

with Desk() as desk:
    desk.file("later-app")
    code, out, err = desk.run("my_room", "--seconds", "1")
    calls = desk.calls()
    check("an app with a higher version code is there: built again with a new one, installed",
          code == 0 and calls.count(" install -r ") == 2 and "-DCLAY_QUEST_VERSION_CODE=" in calls, out + err)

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

# -- the notes left in a scene (#735) ----------------------------------------
NOTES = "headset/sdcard/Android/data/{}/files/notes/"
TWO = '{"format": 1, "scene": "hall", "notes": [{"id": 1, "text": "hidden words"}, {"id": 2, "text": "x"}]}'
with Desk() as desk:
    here = NOTES.format("org.clayground.my_room")
    desk.file(here + "hall.json", TWO)
    desk.file(here + "H%C3%B6he.json", '{"notes": []}')
    desk.file(here + "hall.json.unreadable", "{")
    desk.file(here + "$(touch x).json", "x")
    code, out, err = desk.run("my_room", "--notes")
    calls = desk.calls()
    check("--notes: exit 0", code == 0, out + err)
    check("nothing is built, installed or started",
          not any(c in calls for c in ("cmake", "install", "am start", "force-stop")), calls)
    copy = desk.path("project/build-quest/quest-run/notes/my_room/hall.json")
    with open(copy) as f:
        check("the file is here as it is there", f.read() == TWO)
    check("it says where, and how many", f"2, {copy}" in out and "cannot be read" in out, out)
    check("not what is in them", "hidden words" not in out + err)
    check("a name nobody's notes have is left alone", "touch" not in calls, calls)
    check("nothing half is left", not [n for n in os.listdir(os.path.dirname(copy)) if n.endswith(".part")])
    code, result, _ = desk.result("my-room", "--notes")
    check("--json lists them", code == 0 and len(result["notes"]) == 3
          and {"file": copy, "notes": 2} in result["notes"], str(result))
    desk.file("scene.json", open(desk.path("scene.json")).read().replace("{", '{"pull": "adb: error: failed to copy", ', 1))
    code, result, _ = desk.result("my_room", "--notes")
    with open(copy) as f:
        check("a copy that breaks off: exit 3, the last one stays", code == 3 and f.read() == TWO, str(result))

with Desk() as desk:
    desk.file(NOTES.format("com.example.hall") + "hall.json", TWO)
    code, result, _ = desk.result("com.example.hall", "--notes")
    check("an app is named by its id, too", code == 0 and len(result["notes"]) == 1, str(result))
    code, result, _ = desk.result("my_room", "--notes")
    check("no notes there: exit 0 and said so", code == 0 and "no notes" in result["ended"], str(result))
    check("it goes with nothing that starts an app", desk.run("my_room", "--notes", "--seconds", "1")[0] == 2)

with Desk() as desk:
    sandbox = desk.path("project/room/Sandbox.qml")
    desk.file("project/room/Sandbox.qml")
    here = NOTES.format("org.clayground.xr_live")
    desk.file(here + live_server.scene_name(sandbox) + ".json", TWO)
    desk.file(here + "room-Sandbox-00000000.json", TWO)
    code, result, _ = desk.result("--sbx", sandbox, "--notes")
    check("--sbx --notes: those of this sandbox only", code == 0 and [os.path.basename(n["file"]) for n in result["notes"]]
          == [live_server.scene_name(sandbox) + ".json"], str(result))
    check("a sandbox that is not there: exit 2", desk.run("--sbx", sandbox + "x", "--notes")[0] == 2)

# The literal is in tst_notefile.cpp, too: the app names the file, this finds it
LONG = "\u0443\u0440\u043e\u0432\u0435\u043d\u044c-\u043f\u0435\u0440\u0432\u044b\u0439-\u043b\u0430\u0431\u043e\u0440\u0430\u0442\u043e\u0440\u0438\u044f-Sandbox-1a2b3c4d"
check("a long name is shortened as the app does it", Q.note_file(LONG) ==
      "%D1%83%D1%80%D0%BE%D0%B2%D0%B5%D0%BD%D1%8C-%D0%BF%D0%B5%D1%8" + "0%D0%B2%D1%8B%D0%B9-%D0%BB%D0%B0%D0%B1%D-e01349aa.json",
      Q.note_file(LONG))
with Desk() as desk:
    folder = "project/" + LONG.partition("-Sandbox")[0]
    sandbox = desk.path(folder + "/Sandbox.qml")
    desk.file(folder + "/Sandbox.qml")
    name = Q.note_file(live_server.scene_name(sandbox))
    check("which this sandbox's is", len(name) == 100 + 1 + 8 + 5, name)
    desk.file(NOTES.format("org.clayground.xr_live") + name, TWO)
    code, result, _ = desk.result("--sbx", sandbox, "--notes")
    check("the notes of a sandbox with a long name are found", code == 0 and len(result["notes"]) == 1
          and os.path.basename(result["notes"][0]["file"]) == name, str(result))

with Desk() as desk:
    here = NOTES.format("org.clayground.my_room")
    desk.file(here + "hall.json", TWO)
    os.chmod(desk.path(here), 0)
    if os.access(desk.path(here), os.R_OK):
        print("skipped: permissions do not hold this user back")
    else:
        code, result, _ = desk.result("my_room", "--notes")
        check("a folder that cannot be read: exit 5, and why", code == 5 and "ermission denied" in result["error"]
              and not result["ok"], str(result))
    os.chmod(desk.path(here), 0o755)

# -- a wrong call ------------------------------------------------------------
with Desk() as desk:
    code, result, _ = desk.result("nothing", "--build-only")
    check("an unknown app: exit 2 and which there are", code == 2 and "my_room" in result["error"], str(result))
    check("an argument with a space is refused", desk.run("my_room", "--", "a b")[0] == 2)

print(f"\n{len(FAILED)} failed")
sys.exit(1 if FAILED else 0)
