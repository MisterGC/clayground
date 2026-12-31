# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""What the agent can look up works as it is written (#801).

  run_agent_reference_test.py --loader <clayliveloader>

A stand-in for the agent's service says that it looks things up. In here:

  1. the loader tells it the overview when the conversation begins, and hands
     over each page of it, though nobody has asked a question. The scene's
     folder has nothing but the scene, and dojo-package.yml runs this on the
     packaged Dojo, so the pages come from the program;
  2. every example of every page is loaded by that same loader, shown for a
     moment and taken away again, without an error or a warning, and without one
     that a thing in it keeps to itself, as an SfxPlayer does in its `error`;
  3. what the tables of a page name - "| `Limb3D` |" above, "| `points` |"
     below - is there;
  4. a few of them do what they say, as a wrong value can go without a word:
     people stand where they were put, a ball falls, a tree has its trunk;
  5. and this finds what it is for: examples that use a type, a property, a
     function or a value that is not there each give an error.
"""
import argparse
import json
import os
import re
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "reload"))
sys.path.insert(0, os.path.join(HERE, "..", "..", "dojo", "tests"))
from run_dojo_scene_test import ScriptedAgent  # noqa: E402
from run_umlaut_path_test import read_log, wait_for_log  # noqa: E402
from run_view_reload_test import CHECKS, Loader  # noqa: E402
from run_view_reload_test import check as say  # noqa: E402

# What the issue asks for at least
NEEDED = {"shapes", "lines", "labels", "voxels", "physics", "characters", "sounds", "lab"}

# What is said about the scene: with a file of it or of Clayground, about an
# object, or by one of Clayground's types. Those in C++ name no file, and some
# begin with a word of their own. The rest is Qt's word about the computer: no
# graphics card, no sound library, a missing font.
ABOUT_THE_SCENE = re.compile(r"file:///|qrc:/|of the example|\.qml|of the object|of base|is overridden|"
                             r"\b(Box3D|Poly3D|Line|Label|Limb|Voxel|Sfx|Synth|Mood|Chip[A-Z]|Sound|Lab|Character|Clay[A-Z])|"
                             r"^WARNING  (poly3d|voxel fill): ")

# A page's example, the change that makes it wrong, and what it stands for
WRONG = [
    ("voxels", "StaticVoxelMap {", "StaticVoxelMapp {", "a type"),
    ("voxels", "voxelSize:", "voxelLength:", "a property"),
    ("voxels", "fill([", "fillAll([", "a function"),
    ("labels", "LabelBatch3D.World", "LabelBatch3D.Global", "a value"),
    ("shapes", "import Clayground.Canvas3D", "import Clayground.Canvas4D", "a module"),
    ("voxels", '["#e0483d", 0.2]', '["#e0483d", "some"]', "a way to write shares"),
    ("shapes", "holes: [[Qt.vector2d(-20, -20), Qt.vector2d(20, -20), Qt.vector2d(20, 20), Qt.vector2d(-20, 20)]]",
     "holes: [[Qt.vector2d(-20, -20)]]", "a way to write holes"),
    ("sounds", "fm: {", "fmm: {", "a field of a sound"),
    ("sounds", 'type: "bandpass"', 'type: "bandpas"', "a value of a sound"),
]

# What a table names and is not there: called only by the mouse, so no example
# that is just shown tells of it
WRONG_TABLES = [
    ("shapes", "Box3D", {"width": "breadth"}),
    ("scene", "OrbitInput3D", {"begin": "beginn", "move": "moove", "end": "endd", "wheel": "weel"}),
]

# An example is shown until it gives true for this, for ten seconds at most
DOES = """({
    "characters-1": it => it.children[0].scenePosition.x < -50 && it.children[1].scenePosition.x > 10,
    "physics-1": it => { const last = named(it.scene, "Block 4"); return !!last && last.scenePosition.y < 139; },
    "voxels-1": it => String(it.children[0].get(12, 6, 12)) === "#7a5230" && it.children[0].get(0, 20, 0).a === 0,
    "world2d-1": it => { const ball = named(it.children[0].room, "Ball"); return !!ball && ball.yWu < 11.9; }
})"""

SANDBOX = """// (c) Clayground Contributors - MIT License, see "LICENSE" file
import QtQuick
import QtQuick3D
import "todo.js" as Todo

Item {
    id: root
    width: 640; height: 480
    property int at: -1
    property int waits: 0
    property var shown: null

    View3D {
        id: view
        anchors.fill: parent
        PerspectiveCamera { position: Qt.vector3d(0, 120, 350); eulerRotation.x: -12 }
        DirectionalLight { eulerRotation.x: -40 }
    }
    Item { id: place; anchors.fill: parent }

    function named(node, name) {
        if (node.objectName === name) return node;
        for (const child of node.children) {
            const found = named(child, name);
            if (found) return found;
        }
        return null;
    }
    readonly property var does: DOES

    // What the things in an example say in a property of theirs and nowhere else
    function tellErrors(thing, seen) {
        if (!thing || seen.includes(thing)) return;
        seen.push(thing);
        if (typeof thing.error === "string" && thing.error !== "")
            console.warn("a thing of the example has the error: " + thing.error);
        for (const list of [thing.data, thing.children, thing.resources])
            for (let i = 0; list && i < list.length; ++i) tellErrors(list[i], seen);
    }

    // A type as a page's table names it, and which of these it does not have
    function missing(table) {
        let more = "";
        for (let tries = 0; tries < 4; ++tries) {
            try {
                const it = Qt.createQmlObject(table.imports + "\\nQtObject { property var it: " + table.type + " { " + more + " } }", place).it;
                return table.names.filter(name => !(name in it));
            } catch (error) {
                const needed = /Required property (\\w+) was not/.exec(error.message);
                if (!needed) return ["(" + error.message + ")"];
                more += needed[1] + ": null; ";
            }
        }
        return ["(cannot be made)"];
    }

    Timer {
        id: next
        interval: Todo.showMs
        running: true
        repeat: true
        onTriggered: {
            const what = root.shown ? root.does[Todo.examples[root.at].name] : undefined;
            if (what) {
                const done = what(root.shown);
                if (!done && ++root.waits * interval < 10000) return;
                console.log("DOES " + Todo.examples[root.at].name + ": " + done);
            }
            root.waits = 0;
            tellErrors(root.shown, []);
            if (root.shown) root.shown.destroy();
            root.shown = null;
            if (root.at >= 0 && root.at < Todo.examples.length) console.log("<<< " + Todo.examples[root.at].name);
            if (++root.at === Todo.examples.length) {
                for (const table of Todo.tables)
                    console.log("TABLE " + table.page + " " + table.type + ": " + JSON.stringify(root.missing(table)));
                console.log("All of them were shown.");
                running = false;
            } else {
                const example = Todo.examples[root.at];
                console.log(">>> " + example.name);
                const component = Qt.createComponent(Qt.resolvedUrl(example.file));
                if (component.status === Component.Error) console.warn(component.errorString());
                else root.shown = component.createObject(example.in3D ? view.scene : place);
                if (root.shown) console.log("... " + example.name + " is there");
            }
        }
    }
}
"""


WHY = {}


def check(name, ok, detail=""):
    WHY[name] = detail
    return say(name, ok, detail)


def examples_of(page):
    return re.findall(r"```qml\n(.*?)```", page, re.S)


def tables_of(name, page):
    """The types a page has a table for, and what the table says they have."""
    out = []
    imports = "\n".join(re.findall(r"^import .*$", examples_of(page)[0], re.M))
    for head, rows in re.findall(r"^\| `([A-Z][\w.]*)` \|[^\n]*\n\|[-| ]+\|\n((?:\|.*\n)+)", page, re.M):
        names = []
        for row in rows.splitlines():
            for one in re.findall(r"`(\w+)[^`]*`", row.split("|")[1]):
                # onTapped is the signal tapped
                names.append(re.sub(r"^on([A-Z])", lambda m: m[1].lower(), one))
        out.append({"page": name, "type": head, "imports": imports, "names": names})
    return out


def faults(log, name):
    """What was said between the beginning of an example and its end."""
    part = re.search(rf"^>>> {re.escape(name)} .*?$(.*?)^<<< {re.escape(name)} ", log, re.M | re.S)
    if not part:
        return ["it was not shown"]
    out = [line for line in part[1].splitlines()
           if re.match(r"(WARNING|ERROR|FATAL)\b", line) and ABOUT_THE_SCENE.search(line)]
    if f"... {name} is there" not in part[1] and not out:
        out.append("nothing came of it")
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loader", required=True)
    ap.add_argument("--timeout", type=float, default=60.0)
    ap.add_argument("--show-ms", type=int, default=400)
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    work = tempfile.mkdtemp(prefix="clay-reference-")
    started = []
    try:
        run(args, work, started)
    finally:
        for ld in started:
            ld.stop()
        if any(not ok for _, ok in CHECKS):
            for ld in started:
                print(f"--- {os.path.basename(ld.log_path)} ---\n" + read_log(ld.log_path)[-8000:])
        shutil.rmtree(work, ignore_errors=True)
    failed = [n for n, ok in CHECKS if not ok]
    # Again, as they are far above by now, and run_on_package.py shows the end
    print("".join(f"\nFAILED  {name}  ({WHY[name]})" for name in failed))
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    return 1 if failed else 0


def run(args, work, started):
    ns = argparse.Namespace(loader=os.path.abspath(args.loader), timeout=args.timeout)

    # ------------------------------------------------ what the Dojo hands over
    folder = os.path.join(work, "empty")
    os.makedirs(folder)
    sandbox = os.path.join(folder, "Sandbox.qml")
    with open(sandbox, "w", encoding="utf-8") as f:
        f.write("import QtQuick\nItem {}\n")
    agent = ScriptedAgent(looksThingsUp=True)
    agent.start()
    settings = os.path.join(work, "agent.json")
    with open(settings, "w", encoding="utf-8") as f:
        json.dump({"agent": {"address": f"ws://127.0.0.1:{agent.port}/v1/agent"},
                   "speech": {"address": "http://127.0.0.1:9", "voices": {"en": "ben"}}}, f)
    ld = Loader(ns, sandbox, work, ["--agent", settings], "service")
    started.append(ld)
    end = time.time() + args.timeout
    while not agent.heard and time.time() < end:
        time.sleep(0.05)
    told = agent.heard[0].get("instructions", "") if agent.heard else ""
    overview = agent.ask("reference").get("text", "") if agent.heard else ""
    if not check("the service gets the overview when the conversation begins", overview and overview in told):
        return
    names = re.findall(r"^- (\w+): .+$", overview, re.M)
    check("it has what a sandbox can use", NEEDED <= set(names), f"{names}")
    pages = {name: agent.ask("reference", about=name).get("text", "") for name in names}
    ld.stop()
    without = [name for name, page in pages.items() if not examples_of(page)]
    if not check(f"each of the {len(names)} pages comes, with an example", not without, f"{without}"):
        return

    # ------------------------------------------------ and whether it is right
    folder = os.path.join(work, "examples")
    os.makedirs(folder)
    examples, tables = [], []

    def add(name, code):
        file = f"example{len(examples)}.qml"
        with open(os.path.join(folder, file), "w", encoding="utf-8") as f:
            f.write(code)
        examples.append({"name": name, "file": file, "in3D": bool(re.search(r"^Node \{", code, re.M))})

    for name, page in pages.items():
        for number, code in enumerate(examples_of(page), 1):
            add(f"{name}-{number}", code)
        tables += tables_of(name, page)
    good = [example["name"] for example in examples]
    for name, right, wrong, what in WRONG:
        code = next((c for c in examples_of(pages[name]) if right in c), "")
        if check(f"the page {name} has {right}", bool(code)):
            add(f"without-{what[2:]}", code.replace(right, wrong))
    for page, kind, changes in WRONG_TABLES:
        table = next((t for t in tables if t["page"] == page and t["type"] == kind), {"names": []})
        if check(f"the page {page} has {', '.join(changes)} of {kind}", set(changes) <= set(table["names"])):
            tables.append({**table, "page": "wrong", "names": [changes.get(name, name) for name in table["names"]]})

    sandbox = os.path.join(folder, "Sandbox.qml")
    with open(sandbox, "w", encoding="utf-8") as f:
        f.write(SANDBOX.replace("DOES", DOES, 1))
    with open(os.path.join(folder, "todo.js"), "w", encoding="utf-8") as f:
        f.write(f".pragma library\nvar showMs = {args.show_ms};\nvar examples = {json.dumps(examples)};\n"
                f"var tables = {json.dumps(tables)};\n")
    ld = Loader(ns, sandbox, work, [], "examples")
    started.append(ld)
    if not check("all examples are shown", wait_for_log(ld.log_path, "All of them were shown.", args.timeout)):
        return
    log = read_log(ld.log_path)
    for name in good:
        found = faults(log, name)
        check(f"example {name} loads and says nothing", not found, " | ".join(found)[:600])
    done = dict(re.findall(r"^DOES ([\w-]+): (\w+)", log, re.M))
    for name in re.findall(r'^    "([\w-]+)":', DOES, re.M):
        check(f"example {name} does what it says", done.get(name) == "true", f"{done.get(name)}")
    for name, right, wrong, what in WRONG:
        found = faults(log, f"without-{what[2:]}")
        check(f"{what} that is gone is noticed", bool(found) and found != ["it was not shown"], f"{right} -> {wrong}")
    for page, kind, missing in re.findall(r'^TABLE (\w+) ([\w.]+): (\[.*?\]) \(', log, re.M):
        if page == "wrong":
            changes = next(changes for _, of, changes in WRONG_TABLES if of == kind)
            check(f"what is gone of {kind} in a table is noticed", json.loads(missing) == list(changes.values()), missing)
        else:
            check(f"{kind} has what the page {page} says", json.loads(missing) == [], missing)
    check("every table was looked at", log.count("\nTABLE ") == len(tables), f"{log.count(chr(10) + 'TABLE ')} of {len(tables)}")


if __name__ == "__main__":
    sys.exit(main())
