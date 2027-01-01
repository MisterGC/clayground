# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build, run, test

Qt (>= 6.10) is the one thing the committed presets cannot know — it comes from
the environment:

```bash
git submodule update --init --recursive
export CMAKE_PREFIX_PATH=~/Qt/6.11.3/gcc_64      # or .../macos, .../msvc2022_64

cmake --preset default            # Release + tests -> ./build
cmake --build --preset default
ctest --preset default            # the full suite, 8 tests at a time
./verify.sh                       # build, then only the tests this change can reach
```

`./verify.sh` without `CMAKE_PREFIX_PATH` takes the newest Qt >= 6.10 under
`~/Qt` for a first configure and prints which; set the variable to choose.

`debug` is the same into `build-debug/`. `macos` adds a Homebrew `OPENSSL_ROOT_DIR`
for libdatachannel. Machine-specific settings belong in a gitignored
`CMakeUserPresets.json` inheriting from `default` — never in `CMakePresets.json`.

The presets generate Ninja. In a fresh worktree `./verify.sh` alone is enough:
it initialises the submodules, and the first build takes llama.cpp and
libdatachannel from a fetch cache shared by every checkout and the objects from
ccache keyed relative to the checkout (`cmake/claybuildcache.cmake`, README "A
fresh checkout or worktree"). Measured: 36 s instead of 7.3 min (#385).

Binaries land in `build/bin/`, QML modules in `build/bin/qml` (the QML import path).

### Tests

Three kinds, all under one `ctest`:

| Name pattern | Registered by | What it is |
|---|---|---|
| `qml_<name>` | `clay_add_qml_test()` | Qt `qmltestrunner` over a `tests/` dir of `tst_*.qml` |
| `node_<name>` | `clay_add_node_test()` | pure-JS suite, run by `node`, skipped when node is absent |
| `test<app>` | `clay_app()` (automatic) | every app/example launched headless as a smoke test |

```bash
ctest --preset default -R qml_lab_qml        # one suite
ctest --preset default -L node               # all pure-JS suites
ctest --preset default -L '^plugins/clay_network$'   # one plugin's tests
node labs/kits/circuit/circuit.test.js       # a JS suite directly, no build
```

`./verify.sh` is the check before a commit or PR: it builds, diffs against the
branch's base (the closest of `origin/main` and `origin/release/*`, or
`--base <ref>`), and runs the tests that change can reach - the changed
plugins and tools, everything that links or QML-imports them (from the CMake
File API target graph and the `import` lines), and every test whose command
runs one of their targets. A change to the top-level `CMakeLists.txt`,
`cmake/`, the presets or anything it cannot map runs everything; so do
`./verify.sh --all` and CI. `./verify.sh --list` prints the selection and runs
nothing. The selector is `tools/verify/select_tests.py`.

Every test carries a label naming its component - `plugins/<p>`, `tools/<t>`,
`examples/<e>`, `labs` - from the directory that registered it
(`clay_label_tests_by_component`, `cmake/claytest.cmake`). A test that reads
files of another component outside its command adds that component's label
by hand (`lab_catalog` reads `docs/` and writes `skills/`).

Tests run in parallel (`execution.jobs` in the test presets), each with a
settings store of its own (`CLAY_STORAGE_DIR` = `build/test-storage/<test>`).
A test that starts several processes says so with `PROCESSORS` (the net gyms,
4); one that needs something no other test may use at the same time says so
with `RESOURCE_LOCK` - none does today: ports come from the OS, and a test's
sandbox is a temp copy or, for a lab check, its own lab. Keep it that way
rather than serializing the suite.

QML suites run with `QT_QPA_PLATFORM=minimal` and `QT_OPENGL=software`. A suite
that needs a *built* Clayground module (C++ types, singletons) must pass
`IMPORTS_BUILT_MODULE` to `clay_add_qml_test` — those are currently DISABLED on
Windows (#192).

### Running a sandbox

```bash
./build/bin/claydojo --sbx examples/platformer/Sandbox.qml     # live-reloading dev loop
./build/bin/clayliveloader --sbx path/Sandbox.qml              # the loader alone
./build/bin/clayrender Sandbox.qml --out shot.png --size 1400x900
```

Headless: add `QT_QPA_PLATFORM=offscreen`.

**After touching plugin QML, rebuild the plugin and restart the loader.** Plugin
QML is compiled into the plugin's Qt resources, so hot reload cannot pick it up
and the fix looks applied while the old file is still live. Build targets are
named after the QML module, not the directory: `ClayCanvas3D`, `ClayLab` — not
`clay_canvas3d`. When in doubt, `cmake --build build`.

The lab kernel is the exception: `--lab-src` on the dojo, the loader and
`clayrender` loads `Clayground.Lab` from `plugins/clay_lab` instead of the
plugin (through `build/lab-src`, written by the default build), and the
dojo and loader watch that directory, so a saved edit to a kernel file is
live on the next reload — no rebuild, no restart.

## Architecture

Layered: foundation plugins (`clay_common`, `clay_storage`, `clay_text`,
`clay_svg`, `clay_network`) → rendering (`clay_canvas`, `clay_canvas3d`) → game
systems (`clay_physics`, `clay_world`, `clay_behavior`, `clay_gamecontroller`) →
Dojo (live-reloading sandbox) → apps. Plugins are independent; an app imports
any subset. QML-first — game logic in QML/JS, C++ only where it must be.

### The CMake layer is the framework

Almost every `CMakeLists.txt` in `plugins/`, `examples/` and `tools/` is a call
into `cmake/clayplugin.cmake` or `cmake/clayapp.cmake`. Read those two before
changing any build file.

- `clay_plugin(World ...)` → target `ClayWorld`, QML URI `Clayground.World`,
  output under `build/bin/qml/Clayground/World`. The directory name
  (`plugins/clay_world`) does not enter the target name.
- Args are `SOURCES` (C++), `QML_FILES`, `RESOURCES` (shaders and other
  non-QML files shipped beside it), `LINK_LIBS` (Qt libs keep the `Qt::`
  prefix; `find_package` is derived from them).
- QML singletons need
  `set_source_files_properties(X.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)`
  *before* the `clay_plugin()` call, or the `qmldir` entry is not generated.
- Plugins link SHARED on desktop, STATIC on WASM/Android/iOS
  (`cmake/clayinit.cmake`); static builds accumulate `Q_IMPORT_QML_PLUGIN`
  lines via `extend_static_plugin_cfg()`.
- Every plugin attaches to the aggregate `clay_qml_modules` target and every app
  depends on it — that edge exists to stop apps copying a half-filled
  `bin/qml` on a first parallel build (#188). Don't remove it.
- `clay_app()` generates `main.cpp` unless given `CUSTOM_MAIN`, handles iOS/
  Android dirs, and registers the app as a CTest smoke test.

`docs/docs/manual/plugin-development.md` predates the current macro (it says
`QML_SOURCES`); trust the cmake modules and an existing plugin instead.

### Labs and kits

`labs/` builds nothing — a lab is QML + Markdown, loaded by the dojo or the web
runtime. `labs/CMakeLists.txt` exists only to register the kits' node suites.

- `plugins/clay_lab` is the kernel (`Lab`, `Parameter`, `Probe`, `SimClock`,
  `Plot2D`, `Flow`, instruments, `LabTheme`/`LabLang` singletons).
- `labs/kits/<kit>/` are domain kits. **A kit's model code is deliberately
  Qt-free** (`.pragma library`, no engine, no clock, no randomness of its own)
  precisely so `node` can check it in a second via `labs/kits/kitcheck.js`.
  Keep it that way when editing `circuit.js`, `traffic.js`, `roadgraph.js`, etc.
- A lab is a triad plus strings: `Sandbox.qml`, `paper.md`, `overview.grafli`,
  `strings.js` (EN + DE from the first commit). Labs are deterministic: same
  seed + same stepped frames ⇒ identical probe series. Papers quote committed
  `.labrec` records; `tools/lab-sweep` turns a `studies/<slug>/study.md`
  manifest into records and a results table.
- The `skills/clay-lab` skill is the authoring contract — load it before
  creating or extending anything under `labs/`.

### Agent-facing tooling

- `clayrender` is the default way to *look at* a sandbox: `--set`/`--eval`/
  `--script` (applied in command-line order), `--wait-for`, `--dump`, `--pick`,
  `--crop`. Exit 1 = never loaded, 2 = loaded with scene errors, 3 = `--wait-for`
  never satisfied. Prefer querying the scene over screenshotting for anything
  numeric.
- `tools/quest-run/quest-run <app>` builds a `clay_app(... QUEST)`, installs it
  on the connected Quest, starts it and prints its log; `--seconds N` ends the
  run, `--json` gives the result as one document, `--build-only` needs no
  headset. Exit 3 = no headset. Manual: `docs/docs/manual/vr-quest-setup.md`.
- `tools/quest-run/quest-run --sbx path/Sandbox.qml` shows a sandbox on the
  Quest itself and exchanges it on every save, through the app in
  `tools/xr-live`. After a change in Clayground's own code, C++, JS or QML, that
  app has to be built and installed again. Manual: `docs/docs/manual/vr.md`.
- `tools/quest-run/quest-run --for <package of the Dojo, or commit>` builds and signs
  the headset app of that very commit, for somebody who has the packaged Dojo. Which
  commit a build is from is written by `tools/session/commit.cmake`.
- `claydojo --share --sbx path/Sandbox.qml` opens a session on the Wi-Fi and
  `claydojo --join` shows it at another computer, with every save that loads;
  `xr_live` joins one from the Quest (`tools/session`, `tools/loader/sessionmode`).
  With `--internet` it is found at a PeerJS server instead of on the Wi-Fi; tests use
  the one in `tools/session/tests/meetingserver.*`, never the public one.
  `--relay file` adds a relay server for networks that block direct connections; only
  the host has its login. `tools/session/tests/relayserver.*` is one, and the NAT
  without which two on one computer always find the direct way.
  It runs one person's code on another's device: what goes, who gets an answer
  and the question before it are held by `ctest -R session`. An app that links
  `claysession` has to be `DEVELOPMENT`. Manual: `docs/docs/manual/session.md`.
- `claydojo --agent agent.json --sbx path/Sandbox.qml` lets the person at the window
  ask an agent by voice (`tools/agent`, `tools/loader/agentmode`): hold Option, speak,
  let go. The agent's service and the speech service are programs of the user's own;
  `ctest -R agent` runs the whole way against scripted ones, without a microphone, a
  sound or a model. Manual: `docs/docs/manual/agent.md`. What the agent can look up about
  Clayground is `tools/agent/reference/*.md`: change the page with the type it describes;
  `ctest -R agent_reference` loads every example in them.
- `tools/quest-run/quest-upload <app> --dry-run` signs a Quest app with the
  owner's release key and checks it against Meta's packaging rules; exit 6 =
  Meta would refuse it. Without `--dry-run` it uploads to Meta: only when the
  owner asked for that upload. Manual: `docs/docs/manual/vr-quest-testers.md`.
- The dojo/loader inspector speaks a file protocol under `.clay/` in the
  sandbox's directory (`request.json` → `response.json`, one request in flight
  at a time). Normative contract: `docs/docs/manual/inspector.md`. The
  `skills/clay-crew` skill covers attaching, the command set, and the user's
  annotation channel (`.clay/crew/annotations/index.json`) — read annotations
  when you attach and again before reporting done.

### Website / API docs

`docs/` is a Jekyll site. Pipeline: QDoc (`cmake --build build --target docs`,
needs `-DCLAY_BUILD_DOCS=ON`) → `docs/scripts/*` generate `_includes/api/*` →
Jekyll → Pagefind. `-DCLAY_BUILD_WEBSITE=ON` under an Emscripten toolchain adds
the WASM demos (`--target website-dev`). Details in
`docs/docs/development/website.md`. API prose lives in `*.qdoc` files and QML
doc comments next to the sources; qdoc parses only the first command of a
comment, so one-line property docs must be expanded.

## Conventions

- Commit subjects: `<area>: <what changed, lowercase> - <why or consequence> (#issue)`,
  e.g. `canvas3d: a hand on the rig turns the glide off - an eased pose cannot keep
  the point under the cursor (#204)`. State the substance, not the file touched.
- Comments in build files and non-obvious code explain *why* — several encode a
  bug that cost a session (see the `#NNN` issue references). Preserve them.
- Every source file starts with the license header:
  `// (c) Clayground Contributors - MIT License, see "LICENSE" file` (`#` in CMake files).
- `VERSION` at the repo root drives the project version (calendar-style, `2026.6`).
- `.clay/` is generated next to sandboxes and is gitignored.
