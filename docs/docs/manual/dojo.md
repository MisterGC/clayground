---
layout: docs
title: Dojo - Live Reloading
permalink: /docs/manual/dojo/
---

Dojo is the primary development tool for Clayground projects. It monitors your source files and automatically reloads the sandbox when changes are detected.

## Basic Usage

```bash
# Run a single sandbox
./build/bin/claydojo --sbx examples/platformer/Sandbox.qml

# Run multiple sandboxes (switch with Ctrl+1-5)
./build/bin/claydojo \
    --sbx examples/platformer/Sandbox.qml \
    --sbx examples/topdown/Sandbox.qml \
    --sbx examples/visualfx/Sandbox.qml
```

For Windows and for a Mac with an Apple chip the Dojo also comes [as a package]({{ site.baseurl }}/docs/getting-started/desktop-packages/#the-dojo-as-a-package)
that needs neither Qt nor a compiler.

## Command-Line Options

| Option | Description |
|--------|-------------|
| `--sbx <path>` | QML sandbox file to load (can be used multiple times) |
| `--sbxindex <n>` | Which sandbox to load initially (0-based) |
| `--dynplugin <src,bin>` | Watch plugin source and binary directories |
| `--import <dir>` | Add QML import directory |
| `--watch <dir>` | Watch a folder the sandbox reads files from, also outside its own; see [Files Outside the Sandbox's Folder](#files-outside-the-sandboxs-folder) |
| `--guistyle <style>` | Set Qt Quick GUI style |
| `--xr` | Show the sandbox's 3D scene in a VR headset and keep hot reload; see [Editing a Scene While You Stand in It]({{ site.baseurl }}/docs/manual/vr/#editing-a-scene-while-you-stand-in-it) |
| `--share` | Let friends on the same Wi-Fi see the sandbox and every save; see [Working on a Scene Together]({{ site.baseurl }}/docs/manual/session/) |
| `--internet` | With `--share`: a friend in another place joins, with a code of eighteen digits; see [Over the internet]({{ site.baseurl }}/docs/manual/session/#over-the-internet) |
| `--relay <file>` | With `--share --internet`: go through a relay server where a network blocks direct connections; the file has its address and your login, see [A relay server]({{ site.baseurl }}/docs/manual/session/#a-relay-server) |
| `--join` | See a friend's sandbox: asks for their code. Without `--sbx` |
| `--as <name>` | Your name in such a session, instead of your login name |
| `--agent <file>` | Ask an agent about the sandbox by voice and hear its answer; the file says where the two services for it are, see [Talking to an Agent]({{ site.baseurl }}/docs/manual/agent/) |

## Starting and Stopping It from a Script

The Dojo runs your sandbox in a second program, `clayliveloader`. That one ends
within five seconds after the Dojo, also when the Dojo is killed or crashes, so
a script only has to end the Dojo:

```bash
# macOS, Linux
./build/bin/claydojo --sbx Sandbox.qml &
dojo=$!
# ...
kill $dojo; wait $dojo      # exit code 0
```

```powershell
# Windows
$dojo = Start-Process .\claydojo.exe -ArgumentList "--sbx", "Sandbox.qml" -PassThru
# ...
taskkill /PID $dojo.Id      # closes its window, exit code 0
```

`Ctrl+C` in the terminal it runs in does the same on macOS and Linux. On
Windows every program a sandbox starts ends with the Dojo as well.

## Keyboard Shortcuts

| Shortcut | Action |
|----------|--------|
| `Ctrl+G` | Toggle guide overlay |
| `Ctrl+L` | Toggle logging overlay |
| `Ctrl+F` | [Flag a moment]({{ site.baseurl }}/docs/manual/inspector/#ctrlf--flag-a-moment) — screenshot + annotation |
| `Ctrl+T` | [Toggle trace]({{ site.baseurl }}/docs/manual/inspector/#ctrlt--toggle-trace) recording |
| `Ctrl+E` | [Save the 3D scene as a CAD file]({{ site.baseurl }}/docs/manual/save-as-cad/) |
| `Ctrl+P` | In a session, switch your [pointer]({{ site.baseurl }}/docs/manual/session/#showing-what-you-mean) on and off |
| `Ctrl+N` | In a session, switch [leaving notes]({{ site.baseurl }}/docs/manual/session/#leaving-notes-for-each-other) on and off |
| Hold `Option` (`Alt`) | With `--agent`, [ask the agent]({{ site.baseurl }}/docs/manual/agent/#asking) something; a tap stops its answer |
| `Ctrl+1` to `Ctrl+5` | Switch between loaded sandboxes |

## How Live-Reloading Works

At the heart of Dojo is a sophisticated hot-reload system. When you save a QML file, changes appear within milliseconds.

**The reload process:**

1. A recursive file watcher monitors your sandbox directory
2. A fresh QML engine is created for each reload
3. Changes fade in with a brief loading indicator
4. Session statistics persist across reloads

The 50ms debounce window catches rapid file changes from editor auto-saves.

The new scene starts from the values its code declares. What a scene wants
back after a reload - the player's health, the enemies it spawned - it
declares with `SceneState`; see [Keeping State Across
Reloads]({{ site.baseurl }}/docs/manual/scene-state/).

## A Sandbox's Own Shaders

A `ShaderEffect` only takes compiled `.qsb` files. The Dojo compiles a
sandbox's shaders for you: every `*.frag` and `*.vert` under the sandbox
directory is baked with Qt's `qsb` into `<name>.frag.qsb` right beside it —
when the Dojo starts (only sources newer than their `.qsb`) and again each
time you save one, before the reload. `clayrender` does the same before it
loads a sandbox.

```qml
ShaderEffect {
    fragmentShader: "shaders/floor.frag.qsb"   // baked from shaders/floor.frag
}
```

The shaders of a `CustomMaterial` in a 3D scene are left alone: they have a
`MAIN()` instead of a `main()`, and Qt compiles them itself when it draws.

A shader that does not compile does not reload silently into an effect that
stopped drawing: qsb's message, with file and line, shows up in the Dojo and
in the inspector log. The targets are the ones `qt_add_shaders()` uses by
default (GLSL 100 es/120/150, HLSL 50, MSL 12) plus GLSL 300 es, which the
browser runtime needs: WebGL2 refuses to link a fragment shader of another
version than its 300 es vertex shaders. So the same `.qsb` files work when
the game is served to the web runtime. For the shipped app, bake the same
files into the resources at the same relative path, with 300 es added to
`qt_add_shaders()`' GLSL list — without it the app works on the desktop and
draws nothing of that effect in the browser:

```cmake
qt_add_shaders(my_game "my_game_shaders" PREFIX "/"
    GLSL "100 es,120,150,300 es"
    FILES src/shaders/floor.frag)
```

Keep `*.qsb` out of version control — they are build output. The `qsb` that
compiles them is looked for beside the Dojo's own program first and then in the
Qt it was built with, so a copied Dojo needs no Qt installation for it. Set
`CLAY_QSB` to use another one.

## Files Outside the Sandbox's Folder

The Dojo watches the sandbox's own folder. A game whose sandbox is
`src/Game.qml` and whose sounds land in `sound/` beside `src/` gives that
folder to `--watch`, as often as it has such folders:

```bash
./build/bin/claydojo --sbx src/Game.qml --watch sound
```

A file written into a watched folder, or changed there, reloads the sandbox
in the same loader process. The folder is watched and nothing else: it does
not go on the QML import path. The built-in noise rules below apply to it,
so a Finder writing `.DS_Store` into it reloads nothing; a sandbox's
`.dojoignore` covers its own folder only.

A CAD drawing saved as `.dwg` is watched without `--watch`, wherever it
lies: the Dojo converts it to DXF and reloads when it is saved again. It
needs a converter program you name in `CLAY_DWG_CONVERTER`; see [A DWG file
in the Dojo]({{ site.baseurl }}/docs/manual/cad-files/#a-dwg-file-in-the-dojo).

## Ignoring Files — `.dojoignore`

Dojo watches the sandbox directory recursively, so **any** file change in
that tree (including data files your sandbox edits live, song sources,
generated caches, etc.) triggers a full scene reload. For files that your
sandbox handles itself at runtime — e.g. a song file being hot-reloaded
by `SongPlayer` — that full reload is counter-productive: it drags the
playhead back to zero and throws away the live state you were tuning.

Editor and tool noise is filtered out by default, with no configuration:
`*~`, `.#*`, `#*#`, `*.swp`/`*.swo`/`*.swx`, `4913`, `.DS_Store`,
`Thumbs.db`, `*.tmp`, `*.temp`, `*.bak`, `*.orig`, `*.rej`, `__pycache__/`,
`*.pyc` and `.git/`. A vim swap file or a rejected patch landing next to
your sandbox used to restart the running scene, which reads as a random
reset. Sources and assets are never on that list — a `.qml`, `.png` or
shader change still reloads, as it should.

Drop a `.dojoignore` file next to your `Sandbox.qml` to exclude paths
from the reload trigger. Same spirit as `.gitignore`:

```text
# ignore a single file, anywhere under the sandbox dir
notes.txt

# ignore all song sources
*.song.json

# ignore an entire subdirectory and its contents
songs/

# anchor to the sandbox dir (exact path)
data/level1.json
```

Semantics:

| Pattern                  | Matches                                                        |
|--------------------------|----------------------------------------------------------------|
| `name`                   | any file/dir named `name` under the sandbox tree               |
| `*.ext`                  | basename wildcard, matches in any subdirectory                 |
| `name/`                  | the directory and everything beneath it                        |
| `sub/file.txt`           | path-anchored (no match on `other/sub/file.txt`)               |
| `/file.txt`              | path-anchored (leading `/` optional; same meaning as above)    |
| `**`                     | any number of path segments                                    |
| `!pattern`               | un-ignores; last matching rule wins, as in `.gitignore`        |

Comments start with `#`; blank lines are ignored. The file is re-read
automatically when you save it, so you can add/remove patterns without
restarting the dojo.

Use `!` when a built-in default gets in your way — `!*.bak` makes the dojo
reload on `.bak` files again. A literal leading `!` is escaped as `\!`.

`.dojoignore` only ever *subtracts* from the watched set — it cannot make
the dojo watch files it would otherwise miss (except for un-ignoring a
built-in default, which is what `!` is for).

## Dynamic Plugin Development

Beyond QML hot-reloading, Dojo supports live development of C++ plugins:

```bash
./build/bin/claydojo \
    --sbx examples/pluginlive/Sandbox.qml \
    --dynplugin examples/pluginlive/plugin,build/examples/pluginlive/plugin
```

The format is `--dynplugin <source_dir>,<binary_dir>`. Dojo detects when your plugin binary is rebuilt and automatically restarts with the updated code.

## Tips

1. **Keep the sandbox visible** while editing for immediate feedback
2. **Use multiple sandboxes** to quickly switch between different test scenarios
3. **Watch the console** for QML errors during reload
4. **Use the guide overlay** (`Ctrl+G`) when learning the shortcuts

## Next Steps

- Use the [Inspector]({{ site.baseurl }}/docs/manual/inspector/) for structured state snapshots and flagging moments
- Learn about the [Logging Overlay]({{ site.baseurl }}/docs/manual/logging/)
- Create your own [plugins]({{ site.baseurl }}/docs/manual/plugin-development/)
