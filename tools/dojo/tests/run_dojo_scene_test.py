# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""The Dojo shows a scene, translates a shader that changes, and connects to an
agent (#786).

  run_dojo_scene_test.py --dojo <claydojo> [--modules SceneModules.qml]

In a real window, as a shader is drawn by the graphics card or what stands in
for it. In a temporary folder:

  1. a scene with a ShaderEffect loads, and the picture has the colour of the
     scene and the one its shader (.frag, no .qsb beside it) paints;
  2. the .frag is saved with another colour: it is translated, the scene loads
     again, and a Dojo started after that shows the new colour. The one that
     runs keeps the old one, as Qt keeps a shader by its file's name.
  3. started with --agent, the Dojo went to the service with the token of the
     settings file, took its greeting and began a conversation about the
     scene's folder. The service is a stand-in, in here.
  4. A scene that reads a 3D model when it runs (RuntimeLoader) shows it. Qt has
     a plugin for that, which no import names and a package can lack (#808).
  5. With --modules: that file loads as a sandbox, without an error.
"""

import argparse
import base64
import hashlib
import json
import os
import shutil
import socket
import struct
import sys
import tempfile
import threading
import time
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "loader", "tests", "reload"))
from run_umlaut_path_test import Dojo, read_log, wait_for_log  # noqa: E402
from run_view_reload_test import CHECKS, check  # noqa: E402

TOKEN = "a-token-for-the-test"
BLUE, ORANGE, GREEN = (32, 64, 128), (255, 128, 0), (0, 200, 60)

SANDBOX = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick

Rectangle {
    width: 400; height: 300
    color: "#204080"
    ShaderEffect {
        anchors.centerIn: parent
        width: parent.width / 2; height: parent.height / 2
        fragmentShader: "paint.frag.qsb"
    }
}
"""

MODEL_SANDBOX = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import QtQuick3D.AssetUtils

Rectangle {
    width: 400; height: 300
    color: "#204080"
    View3D {
        anchors.fill: parent
        environment: SceneEnvironment { backgroundMode: SceneEnvironment.Transparent }
        PerspectiveCamera { z: 300 }
        DirectionalLight {}
        RuntimeLoader {
            source: Qt.resolvedUrl("plate.obj")
            onStatusChanged: {
                if (status === RuntimeLoader.Success) console.log("The model was read.")
                else if (status === RuntimeLoader.Error) console.log("The model was not read: " + errorString)
            }
        }
    }
}
"""

# A square that faces the camera
MODEL = """v -60 -60 0
v 60 -60 0
v 60 60 0
v -60 60 0
vn 0 0 1
f 1//1 2//1 3//1
f 1//1 3//1 4//1
"""

SHADER = """#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {{ mat4 qt_Matrix; float qt_Opacity; }};
void main() {{ fragColor = vec4({}, {}, {}, 1.0) * qt_Opacity; }}
"""


def write_shader(folder, rgb):
    with open(os.path.join(folder, "paint.frag"), "w") as f:
        f.write(SHADER.format(*(f"{c / 255:.4f}" for c in rgb)))


def read_png(path):
    """Width, height and a function that gives the colour at a point. As Qt
    writes it: 8 bits a channel, not interlaced."""
    with open(path, "rb") as f:
        data = f.read()
    at, packed = 8, b""
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            width, height, depth, colour, _, _, interlaced = struct.unpack(">IIBBBBB", body)
            if depth != 8 or colour not in (2, 6) or interlaced:
                raise ValueError(f"not a picture this reads: {depth} bits, type {colour}")
        elif kind == b"IDAT":
            packed += body
        at += 12 + size
    step = 4 if colour == 6 else 3
    raw, stride = zlib.decompress(packed), width * step
    rows, above = [], bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        how, row = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for x in range(stride):
            left = row[x - step] if x >= step else 0
            up, corner = above[x], above[x - step] if x >= step else 0
            if how == 1:
                row[x] = (row[x] + left) & 255
            elif how == 2:
                row[x] = (row[x] + up) & 255
            elif how == 3:
                row[x] = (row[x] + (left + up) // 2) & 255
            elif how == 4:
                p = left + up - corner
                near = min((abs(p - left), 0, left), (abs(p - up), 1, up), (abs(p - corner), 2, corner))
                row[x] = (row[x] + near[2]) & 255
        rows.append(row)
        above = row
    return width, height, lambda x, y: tuple(rows[y][x * step:x * step + 3])


def colours(dojo):
    """What the picture has near its corner and in its middle."""
    said = dojo.request({"action": "snapshot", "screenshot": {"path": "scene.png", "width": 200}}) or {}
    if not said.get("screenshot"):
        return None, said.get("screenshotError") or "no answer"
    width, height, at = read_png(said["screenshot"])
    return at(width // 10, height // 10), at(width // 2, height // 2)


def alike(a, b):
    return a is not None and len(a) == 3 and all(abs(x - y) <= 6 for x, y in zip(a, b))


def wait_for_colours(dojo, corner, middle, seconds=20.0):
    """A shader is loaded on the side, a moment after the scene is there."""
    end = time.time() + seconds
    while True:
        seen = colours(dojo)
        if alike(seen[0], corner) and alike(seen[1], middle):
            return True, seen
        if time.time() > end:
            return False, seen
        time.sleep(0.2)


class ScriptedAgent(threading.Thread):
    """An agent's service as far as a Dojo that nobody talks to needs it.
    `can` goes into its greeting."""

    def __init__(self, **can):
        super().__init__(daemon=True)
        self.can = can
        self.peer = None
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.port = self.listener.getsockname()[1]
        self.token = None
        self.heard = []     # the messages, in their order

    def run(self):
        while True:
            try:
                peer, _ = self.listener.accept()
            except OSError:
                return
            try:
                with peer:
                    self.serve(peer.makefile("rb"), peer)
            except (OSError, ValueError, struct.error):
                pass        # it went away

    def send(self, message):
        body = json.dumps(message).encode()
        size = bytes([len(body)]) if len(body) < 126 else b"\x7e" + struct.pack(">H", len(body))
        self.peer.sendall(b"\x81" + size + body)

    def ask(self, what, seconds=20.0, **more):
        """Asks the Dojo for something and waits for its reply."""
        name = f"r{sum(m.get('type') == 'reply' for m in self.heard) + 1}"
        self.send({"type": "request", "request": name, "what": what, **more})
        end = time.time() + seconds
        while time.time() < end:
            for message in list(self.heard):
                if message.get("type") == "reply" and message.get("request") == name:
                    return message
            time.sleep(0.01)
        return {}

    def serve(self, reader, peer):
        headers = {}
        reader.readline()
        while line := reader.readline().decode("latin-1").strip():
            key, value = line.split(":", 1)
            headers[key.lower()] = value.strip()
        self.token = headers.get("authorization")
        accept = base64.b64encode(hashlib.sha1((
            headers["sec-websocket-key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest())
        peer.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                     b"Sec-WebSocket-Accept: " + accept + b"\r\n\r\n")
        self.peer = peer
        self.send({"type": "hello", "protocol": 1, "agent": {"name": "Stand-in", "model": "none", **self.can}})
        while True:
            first, size = struct.unpack("BB", reader.read(2))
            size &= 0x7f
            if size == 126:
                size, = struct.unpack(">H", reader.read(2))
            elif size == 127:
                size, = struct.unpack(">Q", reader.read(8))
            mask, body = reader.read(4), reader.read(size)
            if first & 0x0f == 1:
                self.heard.append(json.loads(bytes(b ^ mask[i % 4] for i, b in enumerate(body))))


def scene(args, work, started):
    folder = os.path.join(work, "scene")
    os.makedirs(folder)
    sandbox = os.path.join(folder, "Sandbox.qml")
    with open(sandbox, "w") as f:
        f.write(SANDBOX)
    write_shader(folder, ORANGE)

    agent = ScriptedAgent()
    agent.start()
    with open(os.path.join(work, "token"), "w") as f:
        f.write(TOKEN)
    settings = os.path.join(work, "agent.json")
    with open(settings, "w") as f:
        json.dump({"agent": {"address": f"ws://127.0.0.1:{agent.port}/v1/agent", "tokenFile": "token"},
                   "speech": {"address": "http://127.0.0.1:9", "voices": {"en": "ben"}}}, f)

    dojo = start(args, sandbox, work, ["--agent", settings], "scene", started)
    generation = dojo.wait_for_generation(0)
    if not check("the scene loads", generation is not None):
        return
    ok, seen = wait_for_colours(dojo, BLUE, ORANGE)
    check("the picture has the scene and what its shader paints", ok, f"{seen}")

    write_shader(folder, GREEN)
    check("a changed shader is translated", wait_for_log(dojo.log_path, "Baked shader:", 20))
    check("and the scene loaded again", dojo.wait_for_generation(generation) is not None)

    check("it is connected to the agent", wait_for_log(dojo.log_path, "agent: connected to Stand-in none", 20))
    check("with the token of the settings", agent.token == f"Bearer {TOKEN}", f"{agent.token}")
    end = time.time() + 20
    while not agent.heard and time.time() < end:
        time.sleep(0.05)
    began = agent.heard[0] if agent.heard else {}
    check("and began a conversation about the scene's folder", began.get("type") == "start"
          and os.path.realpath(began.get("folder", "")) == os.path.realpath(folder), f"{began}"[:300])
    dojo.stop()

    # The state the first one left would pass for the second one's
    shutil.rmtree(dojo.inspect, ignore_errors=True)
    dojo = start(args, sandbox, work, [], "again", started)
    if check("the scene loads in a Dojo started again", dojo.wait_for_generation(0) is not None):
        ok, seen = wait_for_colours(dojo, BLUE, GREEN)
        check("the picture has what the changed shader paints", ok, f"{seen}")
        # Otherwise it would be this start that translated it
        check("and it was translated before", "Baked" not in read_log(dojo.log_path))
    dojo.stop()


def model(args, work, started):
    folder = os.path.join(work, "model")
    os.makedirs(folder)
    sandbox = os.path.join(folder, "Sandbox.qml")
    for path, text in ((sandbox, MODEL_SANDBOX), (os.path.join(folder, "plate.obj"), MODEL)):
        with open(path, "w") as f:
            f.write(text)
    dojo = start(args, sandbox, work, [], "model", started)
    if check("a scene reads a 3D model when it runs",
             wait_for_log(dojo.log_path, "The model was read.", args.timeout),
             "".join(line for line in read_log(dojo.log_path).splitlines() if "The model was not" in line)):
        end = time.time() + 20
        while True:
            corner, middle = colours(dojo)
            seen = alike(corner, BLUE) and len(middle) == 3 and not alike(middle, BLUE)
            if seen or time.time() > end:
                break
            time.sleep(0.2)
        check("and the picture has it in front of the scene's colour", seen, f"{corner} {middle}")
    dojo.stop()


def modules(args, work, started):
    folder = os.path.join(work, "modules")
    os.makedirs(folder)
    sandbox = os.path.join(folder, "Sandbox.qml")
    shutil.copyfile(args.modules, sandbox)
    dojo = start(args, sandbox, work, [], "modules", started)
    check("a scene can import every module the package promises",
          wait_for_log(dojo.log_path, "Every module of Qt is there.", args.timeout))
    dojo.stop()


def start(args, sandbox, work, extra, tag, started):
    # The computer's own platform, not the one without a screen
    dojo = Dojo(argparse.Namespace(loader=os.path.abspath(args.dojo), timeout=args.timeout),
                sandbox, work, extra, tag, {"QT_QPA_PLATFORM": None})
    started.append(dojo)
    return dojo


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dojo", required=True)
    ap.add_argument("--modules")
    ap.add_argument("--timeout", type=float, default=30.0)
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    work = tempfile.mkdtemp(prefix="clay-dojo-")
    started = []
    try:
        scene(args, work, started)
        model(args, work, started)
        if args.modules:
            modules(args, work, started)
    finally:
        for dojo in started:
            dojo.stop()
        if any(not ok for _, ok in CHECKS):
            for dojo in started:
                print(f"--- {os.path.basename(dojo.log_path)} ---\n" + read_log(dojo.log_path)[-6000:])
        shutil.rmtree(work, ignore_errors=True)
    failed = [n for n, ok in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
