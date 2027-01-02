# Clayground: Flow, Form, Create

![clayground](docs/assets/images/clayground_logo.png)

## Overview

When participating at [Ludum Dare 44](https://ldjam.com) I started to develop
utilities and a live loading app to ease game creation. As I really enjoyed
using these components, I decided to create a separate project and to make it
open source.

Clayground is a [Qt](https://www.qt.io) based toolset that allows using C++, JavaScript
and [QML](https://doc.qt.io/qt-6/qtqml-index.html) to rapidly develop apps in a sandbox
environment with live loading capabilities.  It provides tools that try both, facilitating
learning and allowing more focused and faster development by reducing typical build and restart times significantly.

Before distributing a Clayground-based app, please read the LICENSE file for important information
about the Qt dependency and related licensing considerations.

📖 **[Documentation](https://clayground.mistergc.dev/)** - Getting started guides, plugin docs, and more.

![Platformer Screenshot](docs/assets/images/screenshot_platformer.png)

Goals/Basic Design Decisions:

- Target Scope: Optimize for (rapid) prototyping and small/medium app development
- Focus on written source code and keyboard actions not for usage of graphical tools
- Full control: Add dedicated APIs but allow bypassing them easily (full power of C++, Qt/Qml, JavaScript)
- Don't provide (graphical) tools: Go for approaches that allow usage of freely available, popular tools like Qt Creator, Git and Inkscape
- Qt as Foundation: Don't write everything from scratch, but think how to re-combine Qt's capabilities

## Architecture

Clayground follows a layered plugin architecture where each layer builds upon the previous:

```
┌─────────────────────────────────────────────────────────────────┐
│                        YOUR APPLICATION                         │
│                   (Examples: platformer, topdown)               │
├─────────────────────────────────────────────────────────────────┤
│                           DOJO                                  │
│              Live-reloading sandbox environment                 │
├─────────────────────────────────────────────────────────────────┤
│                       GAME SYSTEMS                              │
│  ┌─────────┐  ┌─────────┐  ┌──────────┐  ┌──────────────────┐  │
│  │  World  │  │ Physics │  │ Behavior │  │ GameController   │  │
│  │  2D/3D  │  │ Box2D   │  │ Movement │  │ Keyboard/Gamepad │  │
│  └─────────┘  └─────────┘  └──────────┘  └──────────────────┘  │
├─────────────────────────────────────────────────────────────────┤
│                        RENDERING                                │
│         ┌──────────────┐         ┌──────────────┐              │
│         │    Canvas    │         │   Canvas3D   │              │
│         │   2D world   │         │  3D/Voxels   │              │
│         └──────────────┘         └──────────────┘              │
├─────────────────────────────────────────────────────────────────┤
│                        FOUNDATION                               │
│  ┌────────┐  ┌─────────┐  ┌──────┐  ┌─────┐  ┌─────────────┐  │
│  │ Common │  │ Storage │  │ Text │  │ SVG │  │   Network   │  │
│  └────────┘  └─────────┘  └──────┘  └─────┘  └─────────────┘  │
├─────────────────────────────────────────────────────────────────┤
│                     Qt 6 / QML / C++17                          │
└─────────────────────────────────────────────────────────────────┘
```

**Key principles:**
- **Pick what you need**: Plugins are independent - use any subset for your project
- **QML-first**: Write game logic in QML/JavaScript, drop to C++ only when needed
- **Live reload**: Edit code while running - changes apply instantly via Dojo
- **Leverage Qt**: Don't reinvent - combine Qt's capabilities in game-friendly ways

Main components:

- **Dojo**: Sandbox environment which is designed to be used for rapid dev, it is typically put next to a code editor/IDE, code changes are automatically applied
- **Plugins**: Different packages that can be used to build (interactive) apps
- **Examples**: Demonstrate the usage of Clayground, all examples can be either used with Dojo or standalone

Certainly, let's make it more compact while retaining the essence:

### Plugins: Your Building Blocks in Clayground

Each plugin comes with comprehensive documentation. Click the links to learn more about each one.

**Foundation Plugins:**

- **[Common](plugins/clay_common/README.md)**: Essential utilities and timing tools used across the framework
- **[Storage](plugins/clay_storage/README.md)**: Persistent key-value storage for game data and settings
- **[Text](plugins/clay_text/README.md)**: CSV parsing, JSON transformations, and text highlighting
- **[SVG](plugins/clay_svg/README.md)**: Read/write SVG files and use them as image sources for game assets
- **[CAD](plugins/clay_cad/README.md)**: Read CAD files (DXF) into a model a scene can draw: meshes, lines, arcs and circles

**Rendering Plugins:**

- **[Canvas](plugins/clay_canvas/README.md)**: 2D world coordinate system with camera and viewport management
- **[Canvas3D](plugins/clay_canvas3d/README.md)**: 3D primitives including boxes, lines, and voxel maps with toon shading
- **[CAD 3D](plugins/clay_cad3d/README.md)**: Show a CAD file in a 3D scene, a large one too, and say which of its parts is pointed at
- **[XR](plugins/clay_xr/README.md)**: Show a 3D scene in a VR headset and move through it with the controllers

**Game System Plugins:**

- **[Physics](plugins/clay_physics/README.md)**: Box2D-based 2D physics with world unit integration
- **[World](plugins/clay_world/README.md)**: Complete game world management for both 2D and 3D games
- **[Behavior](plugins/clay_behavior/README.md)**: Reusable entity behaviors like movement, path following, and triggers

**Input/Output Plugins:**

- **[GameController](plugins/clay_gamecontroller/README.md)**: Unified input system supporting keyboard, gamepad, and touch
- **[Network](plugins/clay_network/README.md)**: Peer-to-peer networking and HTTP client for multiplayer and web APIs

### Examples: See how problems can be solved with Clayground

A bunch of example application allow you to try it out easily:

- GUI: Visual training app for keyboard shortcuts, comes with a configuration for Inkscape.
- VisualFX: Implementation of different visual effects, includes usage of the [Qt Particle System](https://doc.qt.io/qt-6/qtquick-effects-particles.html).
- Platformer: Starting point for a platformer game.
- TopDown: Starting point for a topdown game (for example a classical RPG), comes with network support
- PluginLive: Demonstrates how to use the Clayground LiveLoader to develop a C++ plugin
- CAD: A CAD file (DXF) in a 3D scene, with a list to switch its layers and a control for its scale
- CAD Plant: A made-up plant of 6,000 parts at real size, to walk through in a window or a VR headset, and to read a part's name by pointing at it
- Locomotion: Walk, turn and teleport through a small 3D room in a window, the way a VR viewer moves
- XR Room, XR Hall, XR CAD: A room, an exhibition hall and a CAD file to walk through in a VR headset or in a window
- XR Meet: Two people meet in one VR scene and see each other's head and hands
- XR Voice: Say something into the headset's or the computer's microphone and hear it again
- Empty Room: A bright space with nothing in it, in which an agent builds what you ask for

### How to build?

```bash
git submodule update --init --recursive

# Tell CMake where Qt is - the one thing the presets cannot know
export CMAKE_PREFIX_PATH=~/Qt/6.11.3/macos   # or .../gcc_64, .../msvc2022_64

cmake --preset default
cmake --build --preset default
ctest --preset default
```

`cmake --preset default` configures a Release build with tests into `build/`,
with the Ninja generator. `--preset debug` is the same into `build-debug/`.
Ninja has to be on the `PATH` (Qt's installer puts one in `~/Qt/Tools/Ninja`,
or `brew install ninja` / `apt install ninja-build`; on Windows, configure
from a Visual Studio developer prompt). A `build/` made with another generator
before cannot be reconfigured by the preset: remove it, or configure it with
`cmake build`.

#### A fresh checkout or worktree

`./verify.sh` initialises missing submodules, configures and builds, so it is
all a new worktree needs. Its first build takes from the builds before it, by
default, with nothing to set up:

- **The fetched dependencies** (llama.cpp, libdatachannel) are cloned once, into
  `~/Library/Caches/clayground/fetch` on macOS, `$XDG_CACHE_HOME/clayground/fetch`
  or `~/.cache/clayground/fetch` on Linux, `%LOCALAPPDATA%\clayground\fetch` on
  Windows - one copy per pinned tag and patch, shared by every checkout. Another
  place: `-DCLAY_FETCH_CACHE=<dir>` or the `CLAY_FETCH_CACHE` environment
  variable; `-DCLAY_FETCH_CACHE=` (empty) keeps them in `build/_deps` as before.
  When the `CI` environment variable is set it is off, as CI caches
  `build/_deps` itself.
- **Compiled objects** come from [ccache](https://ccache.dev) when it is
  installed: the build compiles through it with `CCACHE_BASEDIR` at the
  checkout, so the same file in another worktree is the same cache entry.
  `-DCLAY_CCACHE=OFF`, or a compiler launcher of your own
  (`-DCMAKE_CXX_COMPILER_LAUNCHER=...`), turns that off.

Measured on an 18-core Mac (#385): a fresh worktree's `./verify.sh` up to its
tests takes 36 s with both caches warm; the very first one on a machine, which
fills them, about 100 s (7.3 min before: one file compiled at a time, both dependencies cloned and everything compiled again for every worktree).

Two things stay out of the committed presets, on purpose:

- **Qt** comes from `CMAKE_PREFIX_PATH` in your environment (or a Qt already on
  the default search path). No machine path is committed. `./verify.sh` run
  without the variable takes the newest Qt from 6.10 on under `~/Qt` for a
  first configure and prints which one; a build folder that exists keeps its Qt.
- **OpenSSL**, if the libdatachannel dependencies cannot find one. On macOS use
  `cmake --preset macos`, which adds `OPENSSL_ROOT_DIR=/opt/homebrew/opt/openssl`,
  a stable Homebrew symlink rather than a versioned directory, so it survives
  `brew upgrade`. `linux` and `windows` presets exist as host-restricted
  equivalents of `default`.

For anything else machine-specific, add a `CMakeUserPresets.json` next to this
file - it is gitignored, and it can inherit from `default`.

Without presets (CMake < 3.21, or a one-off configuration) the explicit form
still works:

```bash
cmake -B build -DCMAKE_PREFIX_PATH=~/Qt/6.11.3/macos -DBUILD_TESTING=ON
cmake --build build
```

### How to work with a sandbox?

1. Clone this repo and build it as above (Qt 6.10.0+). Make sure to pull the submodules `git submodule update --recursive --init`
2. Start the dojo app `claydojo --sbx <clone-dir>/examples/void/Sandbox.qml`
3. Move the created windows to a location that allows you to keep them visible even when your are editing code.
4. Make changes to `<clone-dir>/examples/void/Sandbox.qml` -> see the changes applied automatically
5. Press `Ctrl+G` in the app window to show the Guide/Help overlay.
6. Check out the other sandboxes in the same way :)

### How to work with multiple sandboxes?

If you pass multiple `--sbx` args (up to 5) to the dojo app, you can switch between them by using `Ctrl+(1|2|3|4|5)`.
Alternatively, you can just edit one sandbox file and the dojo app will change to the sandbox automatically if needed.
This allows you for example to work on a complete app using one `sbx` and quickly doing isolated experiments with a
minimal `sbx` like `examples/void/Sandbox.qml`.

#### Using the Logging Overlay

The sandbox comes with a logging overlay that shows all `console.log(...)` messages in a continous log view and watched properties/expressions in a sticky section. You can
easily show/hide the logging overlay by pressing `Ctrl+L` when the Sandbox Window has the focus.

<img src="docs/assets/images/log_overlay.png" width="50%" height="50%" alt="LogOverlay Screenshot">

Have a look at the `onMapLoaded` signal handler of the Platformer Sandbox to see how you can use them.

### How to create a deployable app?

Each of the demo sandboxes also comes with a CMake application configuration which
allows to build a standalone app. So you can just use one as a template to build your own app.

### Is there any recommended development setup?

- OS: Linux (fastest and easy to use) - I have also used it on macOS and Windows 10, still good but use Linux if you can
- IDE/Editor: Qt Creator as it also allows you to easily debug and profile resulting apps - additionally I use Vim and VS Code for various text processing tasks

### What platforms are supported for deployment?

- **Desktop**: Linux, macOS, Windows
- **Mobile**: iOS, Android
- **Web**: WebAssembly (Emscripten) - see [Getting Started](https://clayground.mistergc.dev/docs/getting-started/wasm-builds/) for build instructions

### Testing

Clayground uses a layered testing approach:

```
              ┌───────────────────────┐
             ╱  Integration Tests     ╲   Examples run as smoke tests
            ╱   (all examples in CI)   ╲  ensuring basic functionality
           ├───────────────────────────┤
          ╱     Plugin Tests            ╲  Each plugin's Sandbox.qml
         ╱      (Sandbox validation)     ╲ validates its components
        ├─────────────────────────────────┤
       ╱         Unit Tests               ╲  QML TestCase for
      ╱          (per component)           ╲ individual components
     └─────────────────────────────────────┘
```

**Running tests:**
```bash
cmake --preset default && cmake --build --preset default
ctest --preset default          # the full suite, 8 tests at a time
./verify.sh                     # build, then the tests your change can reach
./verify.sh --all               # build, then the full suite

# without presets
ctest --test-dir build --output-on-failure
```

**Test infrastructure:**
- `clay_app()` automatically registers apps as integration tests
- `clay_add_qml_test()` macro for QML unit tests using Qt's qmltestrunner
- `clay_add_node_test()` macro for the pure-JS lab and kit suites (label `node`);
  skipped when `node` is not installed
- `lab_check_<lab>` - one gate per lab under `labs/`, registered for every
  directory with a `Sandbox.qml`; it runs `tools/lab-check/lab-check` on the lab
  (`ctest --preset default -R lab_check`). How a lab is built and checked:
  [Building a lab](https://clayground.mistergc.dev/docs/manual/building-a-lab/)
- Tests run headless (`QT_QPA_PLATFORM=minimal`) in CI on Linux and Windows

**Adding plugin tests:**
```cmake
clay_add_qml_test(MyPlugin
    DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests
)
```

### Building the Website Locally

The documentation website includes live WASM demos and API reference. To build and test locally:

**Prerequisites:**
- Qt 6.10+ (desktop and wasm_multithread kits)
- Emscripten SDK (`~/dev/emsdk` or set `EMSDK` env var)
- Ruby with Bundler (for Jekyll)

**Build steps:**

```bash
# 1. Activate Emscripten
source ~/dev/emsdk/emsdk_env.sh

# 2. Build WASM demos (multithread required for Qt Quick 3D)
~/Qt/6.11.3/wasm_multithread/bin/qt-cmake -B build-wasm -DCLAY_BUILD_WEBSITE=ON .
cmake --build build-wasm --target website-dev

# 3. Build API documentation (requires desktop Qt)
cmake -B build -DCMAKE_PREFIX_PATH=~/Qt/6.11.3/macos
cmake --build build --target docs

# 4. Start Jekyll server
cd docs
bundle install
bundle exec jekyll serve --baseurl ""
```

Then open http://localhost:4000 in your browser.

**Note:** The `website-dev` target copies the WASM artifacts to `docs/_site/demo/<demo>/`. The `docs` target generates API reference HTML in `docs/api/`.

### Plugin Development

ClayDojo and ClayLiveLoader support dynamic plugin development using the `--dynplugin` command-line argument. This feature allows you to specify source and binary directories for plugins, enabling hot-reloading during development.

#### Using the `--dynplugin` argument

The `--dynplugin` argument takes two directory paths separated by a comma:

```
--dynplugin <source_dir>,<binary_dir>
```

- `<source_dir>`: The directory containing the plugin source code
- `<binary_dir>`: The directory where the compiled plugin binary will be placed

You can specify multiple `--dynplugin` arguments for different plugins.

#### Example usage

```bash
./claydojo --dynplugin /path/to/plugin/src,/path/to/plugin/build/bin
```

When using this feature:

1. The tools will monitor both the source and binary directories for changes.
2. When changes are detected in the source directory, the tool will wait for the binary directory to be updated (assuming you have a build process in place).
3. Once the binary is updated, the tool will automatically reload the plugin by restarting the LiveLoader.

Feel free to contact me, create issues or to contribute :)

Enjoy life,<br>
`mgc`
