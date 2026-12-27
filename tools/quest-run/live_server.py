# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Hands a sandbox's files to the app on the headset and tells it when one of
them changed (#676). Part of quest-run --sbx, and running only as long as it.

What an app loads from here it also runs, and what is listed here leaves this
computer. So:

  - it listens on 127.0.0.1 only; adb carries the port to the headset
  - it answers nobody who does not know the word made for this run. The word
    itself never goes over: each side shows a checksum made with it
  - a file is asked for by its checksum, never by a path, so only what is
    listed can be had
  - listed are the sandbox's folder and what its files import by a relative
    path, inside the sandbox's git checkout; no hidden file, and no link that
    points out of a listed folder

    GET /turn                   {turn}: what the next questions are made with;
                                another one after each renew()
    GET /state?known=<stamp>    answers when there is another stamp, or after
                                HOLD seconds: {stamp, version, entry, scene,
                                install, files: [{path, size, sha256}]}
    GET /file/<sha256>          the content; 409 when the file has changed since

A question has a random Clay-Nonce and, but for /turn, a Clay-Proof over it, the
turn and the target. An answer has a Clay-Proof over the question's nonce, the
target and the content, so an older answer is no answer. proof() says how.
"""

import hashlib
import hmac
import json
import os
import re
import secrets
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

HOLD = 10           # seconds a question for news is held back
SCAN = 0.3          # seconds between two looks at the files
MAX_FILES = 500
MAX_BYTES = 50_000_000

# import "folder", import "file.js" as X, and .import "file.js" as X in a script
IMPORT = re.compile(r'^\s*\.?import\s+"([^"]+)"', re.M)
SCRIPTS = (".qml", ".js", ".mjs")
CPP = (".cpp", ".cc", ".cxx", ".h", ".hpp", ".mm")
COMMENT = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)
ROOT_TYPE = re.compile(r"(?:^|\s)(?:\w+\.)?([A-Z]\w*)\s*\{")


def proof(word, *parts):
    """The checksum both sides make with the word: over each part's length and
    content, so that no two lists of parts read the same."""
    mac = hmac.new(word.encode(), digestmod=hashlib.sha256)
    for part in parts:
        part = part if isinstance(part, bytes) else part.encode("utf-8", "replace")
        mac.update(str(len(part)).encode() + b":" + part)
    return mac.hexdigest()


class Refused(Exception):
    """This sandbox is not handed out, and why."""


def scene_name(entry):
    """What tells this sandbox from any other, for the notes the app keeps of it
    (#735). The same as ClayScene::sandboxName() gives the dojo."""
    path = os.path.realpath(entry)
    return "-".join([os.path.basename(os.path.dirname(path)), os.path.splitext(os.path.basename(path))[0],
                     hashlib.sha256(path.encode("utf-8", "surrogateescape")).hexdigest()[:8]])


def inside(path, folder):
    return path == folder or path.startswith(folder.rstrip(os.sep) + os.sep)


def read_text(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""       # gone since it was listed


def checkout_of(folder):
    """The git checkout a folder is in, or None."""
    try:
        p = subprocess.run(["git", "rev-parse", "--show-toplevel"], cwd=folder,
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    except OSError:
        return None
    return os.path.realpath(p.stdout.decode().strip()) if p.returncode == 0 else None


class Sandbox:
    """The files that make up a sandbox, found anew on every look."""

    def __init__(self, entry, anything=False):
        entry = os.path.realpath(entry)
        if not os.path.isfile(entry):
            raise Refused(f"there is no {entry}")
        self.entry = entry
        self.folder = os.path.dirname(entry)
        self.anything = anything
        self.limit = checkout_of(self.folder)
        if not self.limit:
            if not anything:
                raise Refused(f"{self.folder} is in no git checkout, and everything in it would be "
                              "copied to the headset. --send-anyway does it for this run.")
            self.limit = self.folder
        root = ROOT_TYPE.search(COMMENT.sub("", read_text(entry)))
        if root and root.group(1) in ("XrScene", "XrStage", "XrView"):
            raise Refused(f"{os.path.basename(entry)} is a headset view itself, and there can be only "
                          "one. Use the file that shows the scene in a window, with a View3D.")

    def _walk(self, folder, found, deep):
        real = os.path.realpath(folder)
        try:
            entries = sorted(os.scandir(folder), key=lambda e: e.name)
        except OSError:
            return
        for e in entries:
            if e.name.startswith("."):
                continue
            target = os.path.realpath(e.path)
            if e.is_symlink() and not inside(target, real):
                continue
            if os.path.isdir(target):
                # A link to a folder inside this one would list it twice, or for ever
                if deep and not e.is_symlink():
                    self._walk(e.path, found, deep)
            elif os.path.isfile(target):
                found.add(e.path)
                if not self.anything and len(found) > MAX_FILES:
                    raise Refused(f"{self.folder} and what it imports has more than {MAX_FILES} files, "
                                  f"the last ones in {folder}. All of them would be copied to the "
                                  "headset; --send-anyway does it for this run.")

    def files(self):
        """Absolute paths, sorted."""
        found, seen, scripts = set(), set(), []
        self._walk(self.folder, found, True)
        scripts = [f for f in found if f.endswith(SCRIPTS)]
        while scripts:
            script = scripts.pop()
            if script in seen:
                continue
            seen.add(script)
            for name in IMPORT.findall(read_text(script)):
                if ":" in name:
                    continue        # qrc:, http:, file:
                target = os.path.normpath(os.path.join(os.path.dirname(script), name))
                real = os.path.realpath(target)
                hidden = any(p.startswith(".") for p in os.path.relpath(target, self.limit).split(os.sep))
                if hidden or not inside(real, self.limit) or inside(real, self.folder):
                    continue
                before = set(found)
                if os.path.isdir(target):
                    # A folder that holds the sandbox gives its own files only
                    self._walk(target, found, not inside(self.folder, real))
                elif os.path.isfile(target):
                    found.add(target)
                scripts += [f for f in found - before if f.endswith(SCRIPTS)]
        return sorted(found)

    def signature(self):
        """What tells a changed file: path, time and size."""
        out = []
        for path in self.files():
            try:
                s = os.stat(path)
            except OSError:
                continue
            out.append((path, s.st_mtime_ns, s.st_size))
        size = sum(s for _, _, s in out)
        if size > MAX_BYTES and not self.anything:
            raise Refused(f"{self.folder} and what it imports are {size / 1e6:.0f} MB in {len(out)} files, "
                          f"more than {MAX_BYTES / 1e6:.0f} MB. All of it would be copied to the headset; "
                          "--send-anyway does it for this run.")
        return out


class AppSources:
    """What the installed app was built from. A change here is not in it: not in
    Clayground's own code, be it C++, JS or QML."""

    FOLDERS = ("cmake", "plugins", "thirdparty", "tools/scene", "tools/session", "tools/xr-live")
    LEAVE_OUT = {"tests", "docs", "demo", ".git"}
    TEXTS = (".md", ".qdoc")

    def __init__(self, source, sandbox):
        self.source = source
        self.sandbox = sandbox
        self.before = self.signature()

    def signature(self):
        out = {}
        for folder in self.FOLDERS:
            for at, folders, names in os.walk(os.path.join(self.source, folder)):
                folders[:] = [f for f in folders if f not in self.LEAVE_OUT]
                for name in names:
                    if name.startswith(".") or name.endswith(self.TEXTS):
                        continue
                    path = os.path.join(at, name)
                    try:
                        out[path] = os.stat(path).st_mtime_ns
                    except OSError:
                        pass
        return out

    def own_plugin(self):
        """C++ in the sandbox's files, or None. A plugin built from it is in no
        app this command installs."""
        return next((path for path, _, _ in self.sandbox.signature() if path.endswith(CPP)), None)

    def changed(self):
        """The first file that is another one than at the start, or None."""
        now = self.signature()
        for path in sorted(set(now) | set(self.before)):
            if now.get(path) != self.before.get(path):
                return path
        return None


class Http(ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, request, client_address):
        # The cable came out: said by quest-run, and no reason for a traceback
        if not isinstance(sys.exc_info()[1], ConnectionError):
            super().handle_error(request, client_address)


class LiveServer:
    """Serves one sandbox until close()."""

    def __init__(self, sandbox, word, sources=None, port=0, tell=lambda text: None):
        self.sandbox = sandbox
        self.word = word
        self.sources = sources
        self.tell = tell
        self.news = threading.Condition()
        self.known = {}             # path -> ((time, size), sha256)
        self.by_hash = {}           # sha256 -> path
        self.state = {}
        self.versions = 0
        self.install = None         # the file whose change needs a new install
        self.stopping = False
        self.turn = secrets.token_hex(16)
        self.base = ""
        self._publish(sandbox.signature())
        self.http = Http(("127.0.0.1", port), self._handler())
        plugin = sources and sources.own_plugin()
        if plugin:
            tell(f"{os.path.relpath(plugin, sandbox.folder)} has to be built and cannot get into the "
                 "app. A sandbox that imports a plugin made of it does not load there; in the dojo it "
                 "does, with QML_IMPORT_PATH set to where the plugin is built.")
        self.port = self.http.server_address[1]
        self.threads = [threading.Thread(target=self.http.serve_forever, kwargs={"poll_interval": 0.1},
                                         daemon=True),
                        threading.Thread(target=self._watch, daemon=True)]
        for t in self.threads:
            t.start()

    def size(self):
        """(files, bytes) of the version served now."""
        files = self.state["files"]
        return len(files), sum(f["size"] for f in files)

    def renew(self):
        """After a lost connection: what was asked before it counts no more."""
        self.turn = secrets.token_hex(16)

    def close(self):
        with self.news:
            self.stopping = True
            self.news.notify_all()
        self.http.shutdown()
        self.http.server_close()

    # -- what is served ------------------------------------------------------

    def _publish(self, signature):
        known, files = {}, []
        # Paths are given from the folder that holds them all, so that
        # "../kits" means the same on the headset
        self.base = os.path.commonpath([self.sandbox.folder] + [os.path.dirname(p) for p, _, _ in signature])
        for path, at, size in signature:
            old = self.known.get(path)
            if old and old[0] == (at, size):
                digest = old[1]
            else:
                try:
                    with open(path, "rb") as f:
                        content = f.read()
                except OSError:
                    continue
                digest, size = hashlib.sha256(content).hexdigest(), len(content)
            known[path] = ((at, size), digest)
            files.append({"path": os.path.relpath(path, self.base).replace(os.sep, "/"),
                          "size": size, "sha256": digest})
        entry = os.path.relpath(self.sandbox.entry, self.base).replace(os.sep, "/")
        version = hashlib.sha256(json.dumps([entry, files]).encode()).hexdigest()
        with self.news:
            self.known = known
            self.by_hash = {digest: path for path, (_, digest) in known.items()}
            if version != self.state.get("version"):
                self.versions += 1
            self.state = {"version": version, "entry": entry, "files": files,
                          "scene": scene_name(self.sandbox.entry)}
            self._stamp()

    def _stamp(self):
        self.state["install"] = self.install is not None
        self.state["stamp"] = f"{self.state['version'][:16]}-{int(self.state['install'])}"
        self.news.notify_all()

    def _watch(self):
        served = last = self.sandbox.signature()
        refused, looked = "", time.monotonic()
        while not self.stopping:
            time.sleep(SCAN)
            try:
                now = self.sandbox.signature()
                refused = ""
            except Refused as why:
                if str(why) != refused:
                    refused = str(why)
                    self.tell(f"not sent: {why}")
                continue
            # Half-written: only what two looks agree on is a version
            if now != served and now == last:
                before = self.state["version"]
                self._publish(now)
                served = now
                if self.state["version"] != before:
                    self.tell("changed, sent to the headset")
            last = now
            if self.sources and not self.install and time.monotonic() - looked > 2:
                looked = time.monotonic()
                try:
                    changed = self.sources.changed()
                except Refused:
                    changed = None
                if changed:
                    self.tell(f"{os.path.relpath(changed, self.sources.source)} changed. It is "
                              "Clayground's own code and built into the app: end this and start it "
                              "again to install a new one.")
                    with self.news:
                        self.install = changed
                        self._stamp()

    # -- the answers ---------------------------------------------------------

    def _handler(server):        # noqa: N805 - `self` is the request below
        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *_):
                pass

            def answer(self, code, body=b"", kind="application/octet-stream"):
                self.send_response(code)
                self.send_header("Content-Type", kind)
                self.send_header("Content-Length", str(len(body)))
                if code == 200:
                    self.send_header("Clay-Proof", proof(server.word, "answer", self.nonce, self.path, body))
                self.end_headers()
                self.wfile.write(body)

            def do_GET(self):
                try:
                    self.get()
                except (BrokenPipeError, ConnectionResetError):
                    pass        # the headset is gone

            def get(self):
                self.nonce = self.headers.get("Clay-Nonce", "")
                if self.path == "/turn":
                    self.answer(200, json.dumps({"turn": server.turn}).encode(), "application/json")
                    return
                said = self.headers.get("Clay-Proof", "").encode("utf-8", "replace")
                right = proof(server.word, "question", self.nonce, server.turn, self.path)
                if not self.nonce or not hmac.compare_digest(said, right.encode()):
                    self.answer(403)
                    return
                url = urlsplit(self.path)
                if url.path == "/state":
                    known = parse_qs(url.query).get("known", [""])[0]
                    with server.news:
                        server.news.wait_for(
                            lambda: server.stopping or server.state["stamp"] != known, HOLD)
                        body = json.dumps(server.state).encode()
                    if server.stopping:
                        # Or the app goes on asking on the connection it has
                        self.close_connection = True
                        self.answer(503)
                        return
                    self.answer(200, body, "application/json")
                elif url.path.startswith("/file/"):
                    self.file(url.path[len("/file/"):])
                else:
                    self.answer(404)

            def file(self, digest):
                path = server.by_hash.get(digest)
                if not path:
                    self.answer(404)
                    return
                try:
                    with open(path, "rb") as f:
                        content = f.read()
                except OSError:
                    content = None
                if content is None or hashlib.sha256(content).hexdigest() != digest:
                    self.answer(409)
                else:
                    self.answer(200, content)

        return Handler
