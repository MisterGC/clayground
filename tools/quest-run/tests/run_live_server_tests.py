#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""What the server behind quest-run --sbx gives out, to whom and when (#676).

    python3 tools/quest-run/tests/run_live_server_tests.py
"""

import hashlib
import io
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from desk import FAILED, ask_live, check  # noqa: E402
import live_server as L  # noqa: E402

L.HOLD = 1
ROOT = os.path.realpath(tempfile.mkdtemp(prefix="live-server-"))
REPO = os.path.join(ROOT, "repo")
WORD = "the-word"


def put(name, text="x", base=REPO):
    path = os.path.join(base, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)
    return path


def ask(server, path, word=WORD):
    """(status, content)"""
    return ask_live(f"http://127.0.0.1:{server.port}", path, word)[:2]


def state(server, known=""):
    return json.loads(ask(server, f"/state?known={known}")[1])


def paths(server):
    return [f["path"] for f in state(server)["files"]]


def refusal(*args, **kwargs):
    try:
        L.Sandbox(*args, **kwargs).signature()
    except L.Refused as why:
        return str(why)
    return ""


def wait(condition, seconds=10):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.05)
    return False


subprocess.run(["git", "init", "-q", REPO], check=True)
entry = put("games/room/Sandbox.qml", 'import QtQuick\nimport "../kits/walls"\nimport "../shared/calc.js" as Calc\n'
            'import "../.secret"\nimport "../../../outside"\nItem { Block {} }\n')
put("games/room/Block.qml", "import QtQuick\nItem {}\n")
put("games/room/assets/map.svg", "a map")
put("games/room/.env", "password")
put("games/room/.hidden/key", "password")
put("games/kits/walls/Wall.qml", 'import "../doors"\nItem {}\n')
put("games/kits/walls/shaders/wall.frag")
put("games/kits/doors/Door.qml", "Item {}\n")
put("games/kits/unused/Unused.qml")
put("games/shared/calc.js", '.import "more.js" as More\n')
put("games/shared/more.js")
put("games/shared/private.txt", "password")
put("games/.secret/Key.qml", "password")
put("outside/Key.qml", "password", ROOT)
os.symlink(os.path.join(ROOT, "outside", "Key.qml"), os.path.join(REPO, "games/room/Linked.qml"))
os.symlink(os.path.join(ROOT, "outside"), os.path.join(REPO, "games/room/linked"))
os.symlink("Block.qml", os.path.join(REPO, "games/room/Same.qml"))

told = []
server = L.LiveServer(L.Sandbox(entry), WORD, tell=told.append)

# -- what is listed ----------------------------------------------------------
listed = paths(server)
check("listed: the folder and what it imports, by folder and by file", listed == [
    "kits/doors/Door.qml", "kits/walls/Wall.qml", "kits/walls/shaders/wall.frag", "room/Block.qml",
    "room/Same.qml", "room/Sandbox.qml", "room/assets/map.svg", "shared/calc.js", "shared/more.js"], str(listed))
check("the entry is told", state(server)["entry"] == "room/Sandbox.qml")
check("the sandbox has a name to be read", state(server)["scene"].startswith("room-Sandbox-"))
# The literal is in tst_scene_eval, too: the dojo and the app name a sandbox alike
check("the name is the dojo's", L.scene_name("/no/such/r\u00f6om/Sandbox.v2.qml") == "r\u00f6om-Sandbox.v2-1cffe38e",
      L.scene_name("/no/such/r\u00f6om/Sandbox.v2.qml"))
everything = b"".join(ask(server, "/file/" + f["sha256"])[1] for f in state(server)["files"])
check("no hidden file, no link out, nothing from outside the checkout", b"password" not in everything)

# -- who gets an answer ------------------------------------------------------
digest = next(f["sha256"] for f in state(server)["files"] if f["path"] == "room/Block.qml")
check("a file by its checksum", ask(server, "/file/" + digest) == (200, b"import QtQuick\nItem {}\n"))
for name, word in (("without the word", None), ("with another word", "a-word"), ("with a strange word", "\xe4")):
    check(f"{name}: nothing", ask(server, "/state?known=", word) == (403, b"")
          and ask(server, "/file/" + digest, word) == (403, b""))
address = f"http://127.0.0.1:{server.port}"
code, body, shown = ask_live(address, "/file/" + digest, WORD)
check("an answer shows that it knows the word", code == 200 and shown)
check("so does the turn", ask_live(address, "/turn", WORD, turn="")[2])
check("and tells nobody anything else", list(json.loads(ask_live(address, "/turn", "x", turn="")[1])) == ["turn"])
check("a question with another turn: nothing", ask_live(address, "/state?known=", WORD, turn="0" * 32)[:2] == (403, b""))
known = L.proof(WORD, "question", "n", server.turn, "/state?known=")
request = urllib.request.Request(address + "/file/" + digest, headers={"Clay-Nonce": "n", "Clay-Proof": known})
try:
    code = urllib.request.urlopen(request, timeout=20).status
except urllib.error.HTTPError as e:
    code = e.code
check("a proof for one question does not answer another", code == 403)
# The same example is in tools/xr-live/tests/tst_xrlive.cpp
check("the app makes the same proof", L.proof("the-word", "question", "nonce", "turn", "/state?known=")
      == "a2d741a99ddd14964c7a2ca92c52a8c04aff3fa23fe08e74c4ca7c3871f94a67")
check("the parts of a proof cannot be shifted", L.proof(WORD, "ab", "c") != L.proof(WORD, "a", "bc"))
hidden = hashlib.sha256(b"password").hexdigest()
for path in ("/file/" + hidden, "/file/../room/.env", "/file/%2e%2e/%2e%2e/outside/Key.qml",
             "/room/Block.qml", "/", "/file/"):
    check(f"not to be had: {path[:40]}", ask(server, path)[0] == 404)
check("it listens on 127.0.0.1", server.http.server_address[0] == "127.0.0.1")
try:
    # The computer's own address in the network, without sending anything
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.connect(("192.0.2.1", 9))
        own = s.getsockname()[0]
except OSError:
    own = "127.0.0.1"
if own != "127.0.0.1":
    try:
        socket.create_connection((own, server.port), timeout=2).close()
        reached = True
    except OSError:
        reached = False
    check("and is not reached at the computer's address in the network", not reached)

# -- news --------------------------------------------------------------------
first = state(server)
started = time.monotonic()
same = state(server, first["stamp"])
check("no news: the answer waits", time.monotonic() - started > 0.8 and same["stamp"] == first["stamp"])

put("games/room/Block.qml", "import QtQuick\nItem { width: 1 }\n")
check("a save is a new version", wait(lambda: state(server)["version"] != first["version"]))
check("a file of the old one is no longer given", ask(server, "/file/" + digest)[0] == 404)
check("and it is said", any("changed" in t for t in told), str(told))
second = state(server)
put("games/kits/walls/Wall.qml", 'import "../doors"\nItem { height: 2 }\n')
check("so is a save in an imported folder", wait(lambda: state(server)["version"] != second["version"]))
third = state(server)
time.sleep(0.05)
os.utime(entry)
time.sleep(1)
check("a save without a change is not", state(server)["version"] == third["version"])
put("games/room/New.qml", "Item {}\n")
check("a new file comes along", wait(lambda: "room/New.qml" in paths(server)))
os.remove(os.path.join(REPO, "games/room/New.qml"))
check("a removed one goes", wait(lambda: "room/New.qml" not in paths(server)))

# A file that changed after it was listed is not given under the old checksum
target = next(f for f in state(server)["files"] if f["path"] == "room/assets/map.svg")
scan, L.SCAN = L.SCAN, 5
time.sleep(0.5)
put("games/room/assets/map.svg", "another")
check("changed since it was listed: 409", ask(server, "/file/" + target["sha256"])[0] == 409)
L.SCAN = scan

# The cable comes out: the connection is cut and not closed
stderr, sys.stderr = sys.stderr, io.StringIO()
for sent in (b"", b"GET /turn HTTP/1.1\r\nHost: x\r\nClay-Nonce: n\r\n\r\n"):
    cut = socket.create_connection(("127.0.0.1", server.port))
    cut.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    cut.sendall(sent)
    time.sleep(0.2)
    cut.close()
time.sleep(0.5)
said, sys.stderr = sys.stderr.getvalue(), stderr
check("a connection that is cut is not worth a word", said == "", said)
check("and the next one is answered", ask(server, "/state?known=")[0] == 200)

with socket.create_connection(("127.0.0.1", server.port)) as open_one:
    target = f"/state?known={state(server)['stamp']}"
    question = (f"GET {target} HTTP/1.1\r\nHost: x\r\nClay-Nonce: n\r\n"
                f"Clay-Proof: {L.proof(WORD, 'question', 'n', server.turn, target)}\r\n\r\n")
    open_one.settimeout(5)
    open_one.sendall(question.encode())
    time.sleep(0.2)
    server.close()
    answer = open_one.recv(1000)
    check("the end lets go of who is waiting", answer.startswith(b"HTTP/1.1 503") and open_one.recv(10) == b"",
          str(answer))

# -- what is refused ---------------------------------------------------------
loose = put("Downloads/Sandbox.qml", "import QtQuick\nItem {}\n", ROOT)
put("Downloads/taxes.pdf", "password", ROOT)
why = refusal(loose)
check("a sandbox in no git checkout is refused, with its folder", os.path.dirname(loose) in why
      and "--send-anyway" in why, why)
check("the switch lifts it", refusal(loose, anything=True) == "")
check("and then only its own folder counts", all(
    p.startswith(os.path.dirname(loose)) for p in L.Sandbox(loose, anything=True).files()))

big = put("games/big/Sandbox.qml", "import QtQuick\nItem {}\n")
for i in range(12):
    put(f"games/big/data/{i}.bin", "0123456789")
L.MAX_FILES = 10
why = refusal(big)
check("too many files are refused, with the number and the folder",
      "more than 10 files" in why and "games/big" in why, why)
check("the switch lifts it too", refusal(big, anything=True) == "")
L.MAX_FILES, L.MAX_BYTES = 500, 100
why = refusal(big)
check("too large is refused, with the size, the count and the folder",
      "MB in 13 files" in why and "games/big" in why, why)
L.MAX_BYTES = 50_000_000

headset = put("games/room/Headset.qml", "// Item {\nimport Clayground.Xr\nXrScene { }\n")
check("a file that is a headset view is refused", "View3D" in refusal(headset), refusal(headset))
check("a missing file is refused", "there is no" in refusal(os.path.join(REPO, "Nothing.qml")))

# -- a change that needs a new install ---------------------------------------
put("plugins/clay_x/X.qml")
put("plugins/clay_x/tests/tst_x.qml")
put("plugins/clay_x/x.cpp")
put("plugins/clay_x/x.js")
put("games/room/native.cpp")
sandbox = L.Sandbox(entry)
for name, counts in (("plugins/clay_x/tests/tst_x.qml", False), ("plugins/clay_x/X.qml", True),
                     ("plugins/clay_x/x.cpp", True), ("plugins/clay_x/x.js", True),
                     ("games/room/native.cpp", False),
                     ("games/room/Block.qml", False)):
    sources = L.AppSources(REPO, sandbox)
    os.utime(os.path.join(REPO, name), (1, 1))
    check(f"{'needs' if counts else 'needs no'} new install: {name}",
          (sources.changed() == os.path.join(REPO, name)) == counts and bool(sources.changed()) == counts,
          str(sources.changed()))

told = []
server = L.LiveServer(sandbox, WORD, L.AppSources(REPO, sandbox), tell=told.append)
check("a plugin of the sandbox's own that has to be built is named at the start, with the reason",
      any("native.cpp" in t and "cannot get into the app" in t for t in told), str(told))
before = state(server)
put("plugins/clay_x/x.cpp", "other")
check("it is told to the headset", wait(lambda: state(server, before["stamp"])["install"]))
after = state(server)
check("with another stamp and the same version", after["stamp"] != before["stamp"]
      and after["version"] == before["version"])
check("and said here, with the file and why", any("plugins/clay_x/x.cpp" in t and "Clayground's own code" in t
                                                  for t in told), str(told))
check("the word is in nothing that is said", not any(WORD in t for t in told))
server.close()

shutil.rmtree(ROOT)
print(f"\n{len(FAILED)} failed")
sys.exit(1 if FAILED else 0)
