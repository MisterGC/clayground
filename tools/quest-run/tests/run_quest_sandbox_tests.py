#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""quest-run --sbx (#676), against the same stand-ins as quest-run's own checks:
what the app on the headset is started with, what reaches it, when it is
installed and what happens when the cable comes out. What the server gives out
is in run_live_server_tests.py.

    python3 tools/quest-run/tests/run_quest_sandbox_tests.py
"""

import json
import os
import re
import signal
import subprocess
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from desk import APP, FAILED, Desk, ask_live, check  # noqa: E402


class SandboxDesk(Desk):
    """With the app --sbx shows a sandbox in, and a sandbox in a checkout."""

    def __init__(self, **scene):
        super().__init__(**dict({"log": [line.replace("my_room", "xr_live") for line in APP]}, **scene))
        self.file("project/CMakeLists.txt", "my_room xr_live:development\n")
        self.file("project/plugins/clay_x/X.qml", "Item {}\n")
        self.file("project/games/room/Sandbox.qml", "import QtQuick\nItem {}\n")
        self.sandbox = self.path("project/games/room/Sandbox.qml")
        subprocess.run(["git", "init", "-q", self.path("project")], check=True)

    def app(self):
        """What the app was started with: the address and the word."""
        wait(lambda: os.path.exists(self.path("logged")))
        with open(self.path("app-args")) as f:
            return re.fullmatch(r"--live (http://127\.0\.0\.1:\d+) --word ([0-9a-f]{32})", f.read()).groups()

    def ask(self, known=""):
        url, word = self.app()
        return json.loads(ask_live(url, f"/state?known={known}", word)[1])

    def stop(self, p):
        p.send_signal(signal.SIGINT)
        out, err = p.communicate(timeout=30)
        return out, err


def wait(condition, seconds=30):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.05)
    return False


with SandboxDesk() as desk:
    p = desk.start("--sbx", desk.sandbox)
    first = desk.ask()
    check("the app gets the sandbox", first["entry"] == "Sandbox.qml" and len(first["files"]) == 1, str(first))
    port = desk.app()[0].rpartition(":")[2]
    calls = desk.calls()
    check("installed first, the port passed on, then started",
          -1 < calls.find("install -r") < calls.find(f"reverse tcp:{port} tcp:{port}") < calls.find("am start"), calls)
    desk.file("project/games/room/Sandbox.qml", "import QtQuick\nItem { width: 1 }\n")
    check("a save reaches it", desk.ask(first["stamp"])["version"] != first["version"])
    desk.file("project/plugins/clay_x/X.qml", "Item { width: 1 }\n")
    check("a change in Clayground is told", wait(lambda: desk.ask()["install"], 10))

    # The cable comes out and goes in again
    turn = json.loads(ask_live(desk.app()[0], "/turn", desk.app()[1], turn="")[1])["turn"]
    starts = desk.calls().count("am start")
    desk.file("unplugged")
    time.sleep(2.5)
    check("without the cable it waits", p.poll() is None)
    os.remove(desk.path("unplugged"))
    check("and passes the port on again", wait(lambda: desk.calls().count(f"reverse tcp:{port} tcp:{port}") == 2, 15),
          desk.calls())
    time.sleep(1.5)
    check("with a new turn, so nothing asked before counts",
          ask_live(desk.app()[0], "/state?known=", desk.app()[1], turn=turn)[0] == 403)
    check("to the same running app", p.poll() is None and desk.calls().count("am start") == starts)
    word = desk.app()[1]
    out, err = desk.stop(p)
    check("Ctrl+C ends it well", p.returncode == 0 and "stopped by you" in out, out + err)
    check("what goes over was said before", "1 files, 0.0 MB, go to the headset" in err
          and err.find("go to the headset") < err.find("started;"), err)
    check("the new install is said, with the file", "plugins/clay_x/X.qml changed" in err, err)
    check("the lost connection is said, and its end", "is lost" in err and "is back" in err, err)
    check("the result names the sandbox", f"{desk.sandbox}, 2 versions, the app was installed" in out, out)
    check("the port is taken back", f"reverse --remove tcp:{port}" in desk.calls(), desk.calls())
    with open(desk.path("project/build-quest/quest-run/xr_live.log")) as f:
        log = f.read()
    # The stand-in's app writes its arguments to the log, as a careless one would
    check("the word is not in the log file", word not in log and "--word ***" in log, log)
    check("nor in the terminal", word not in out + err and "--word ***" in out, out + err)
    check("nor in a command line", word not in desk.calls(), desk.calls())

    for name in ("started", "stopped", "logged", "app-args"):
        os.remove(desk.path(name))
    desk.file("project/games/garden/Sandbox.qml", "import QtQuick\nItem {}\n")
    code, result, _ = desk.result("--sbx", desk.path("project/games/garden/Sandbox.qml"), "--seconds", "1")
    check("another sandbox needs no new install", code == 0 and result["sandbox"]["installed"] is False
          and desk.calls().count(" install ") == 1, str(result))
    desk.file("project/build-quest/xr_live.apk", "another apk")
    os.utime(desk.path("project/build-quest/xr_live.apk"), (time.time() + 5,) * 2)
    desk.file("apk", "the checksum of another app")
    for name in ("started", "stopped", "logged", "app-args"):
        os.remove(desk.path(name))
    code, result, _ = desk.result("--sbx", desk.sandbox, "--seconds", "1")
    check("another app than the headset's does", code == 0 and result["sandbox"]["installed"] is True, str(result))

with SandboxDesk() as desk:
    p = desk.start("--sbx", desk.sandbox, "--seconds", "60")
    desk.app()
    desk.file("unplugged")
    out, err = p.communicate(timeout=30)
    check("with --seconds a lost connection ends the run: exit 3", p.returncode == 3, out + err)

with SandboxDesk(start="Error: cannot start") as desk:
    code, out, err = desk.run("--sbx", desk.sandbox)
    with open(desk.path("app-args")) as f:
        word = f.read().rpartition(" ")[2]
    check("a failed start: exit 5, without the word", code == 5 and "--word ***" in out
          and len(word) == 32 and word not in out + err, out + err)

with SandboxDesk(reverse="adb: error: closed") as desk:
    code, result, _ = desk.result("--sbx", desk.sandbox)
    check("no port, no start: exit 3", code == 3 and "does not pass a port on" in result["error"]
          and "am start" not in desk.calls(), str(result))

with SandboxDesk() as desk:
    desk.file("Downloads/Sandbox.qml", "import QtQuick\nItem {}\n")
    code, result, _ = desk.result("--sbx", desk.path("Downloads/Sandbox.qml"))
    check("a sandbox in no checkout is refused before anything is built",
          code == 2 and "Downloads is in no git checkout" in result["error"]
          and not os.path.exists(desk.path("calls")), str(result))
    code, result, _ = desk.result("--sbx", desk.path("Downloads/Sandbox.qml"), "--send-anyway", "--seconds", "1")
    check("--send-anyway sends it", code == 0, str(result))
    for name, args in (("an app and a sandbox", ["my_room", "--sbx", desk.sandbox]), ("neither", []),
                       ("--send-anyway without a sandbox", ["my_room", "--send-anyway"]),
                       ("arguments for a sandbox", ["--sbx", desk.sandbox, "--", "x"])):
        check(f"refused: {name}", desk.run(*args)[0] == 2)

print(f"\n{len(FAILED)} failed")
sys.exit(1 if FAILED else 0)
