---
layout: docs
title: Desktop Packages
permalink: /docs/getting-started/desktop-packages/
---

An app built with `clay_app` runs from the build tree. To hand it to someone
without Qt, call `clay_app_package` after it: you get a target that writes a
package carrying the app, Qt, and every Clayground plugin with the libraries
they link.

| Platform | Package | What a player does |
|---|---|---|
| macOS | `<FILE_NAME>-macos-<arch>.zip` with `<NAME>.app` | unzip, start the app |
| Windows | `<FILE_NAME>-windows-x64.zip` with the folder `<NAME>` | unzip, start `<app>.exe` in it |
| macOS, for a program that is no app bundle | `<FILE_NAME>-macos-<arch>.zip` with the folder `<NAME>` | unzip, start the program in it from Terminal |
| Linux | `<FILE_NAME>-linux-<arch>.AppImage` | `chmod +x`, start it |

## Example

```cmake
include(clayapp)

clay_app(shapes_and_stone
    VERSION 0.1
    LINK_LIBS Qt::Core Qt::Qml Qt::Quick
    QML_FILES src/Main.qml src/Game.qml
)

clay_app_package(shapes_and_stone
    NAME "Shapes and Stone"       # the .app, the folder, the desktop entry
    FILE_NAME ShapesAndStone      # ShapesAndStone-macos-arm64.zip, ...
    ICON packaging/icon.png       # Linux desktop entry, square PNG up to 512 px
)
```

```bash
cmake --build build --target shapes_and_stone_package
# -> build/package/ShapesAndStone-macos-arm64.zip
```

Every option can be left out: `NAME` defaults to the target name, `FILE_NAME`
to `NAME` without spaces, `ICON` to Clayground's app icon, and `OUTPUT_DIR`
(where the package is written) to `<build dir>/package`. The target is not
part of `all`, and an app that does not call `clay_app_package` builds as it
did before.

### More than one program, and licence texts

These options are for a package that is a folder: on Windows, and on macOS for a
program that is no app bundle, one of a plain `add_executable`. For an app of
`clay_app` on macOS, and on Linux, configure stops with a message.

| Option | Meaning |
|---|---|
| `PROGRAMS <target>...` | Further programs of the build that go beside the app |
| `QT_TOOLS qsb` | Programs of Qt's own that go beside it |
| `QML_DIRS <dir>...` | More directories whose QML says which Qt modules to bring along, for what is loaded at run time and not compiled in |
| `WITHOUT <target>...` | Modules that are built and stay out, an example's for instance |
| `FILES <file>...` | Files copied into the package's folder |
| `LICENSES` | Adds the folder `licenses` with the licence texts of Qt, of what Qt has in it and of every other library, and a `README.txt` that says which file is whose. Building the package needs Python 3, configuring does not. The target fails when the package has a library it does not know |

A library of your own that you build in says where its licence is, before
`clay_app_package` is called:

```cmake
set_property(GLOBAL APPEND PROPERTY CLAY_LICENSE_TEXTS
    "mylib|${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/mylib/LICENSE")
```

## What each platform needs

- **macOS:** nothing besides Qt; `macdeployqt` is taken from the Qt the app
  is built with. The app is signed ad hoc, so without an Apple developer id
  macOS asks the player once (System Settings, Privacy & Security, *Open
  Anyway*).
- **Windows:** build from an MSVC developer shell: `windeployqt` comes from
  Qt, `dumpbin` and the compiler runtime from MSVC. The runtime ships as DLLs
  beside the app, not as an installer.
- **Linux:** [linuxdeploy](https://github.com/linuxdeploy/linuxdeploy/releases)
  and [linuxdeploy-plugin-qt](https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases)
  on `PATH`, or `-DCLAY_LINUXDEPLOY=<path to linuxdeploy>` with the plugin
  beside it. An AppImage runs on systems at least as new as the one it was
  built on, so build it on the oldest you want to support. The graphics stack
  (OpenGL, EGL) is the player's system's and is never bundled.

## What the target repairs

The deploy tools leave gaps that only show on a machine without Qt.
`clay_app_package` closes these:

- **macOS:** Clayground's libraries keep the build's rpaths into the Qt kit
  and the build tree, so the package would load Qt from there on the build
  machine; they are removed, and the bundle is signed again. `bin/qml` is
  copied again from the finished build, as the copy `clay_app` makes is only
  refreshed when the app links.
- **macOS, 3D models:** Qt's plugin that `RuntimeLoader` reads a model with
  (`assetimporters/libassimp.dylib`) is added when the package has
  `QtQuick3D.AssetUtils`.
- **macOS, a folder:** `macdeployqt` works on app bundles only, so the programs
  lie in one until it is done. Then they move to the top of the folder, with
  `Frameworks`, `plugins`, `qml` and a `qt.conf` beside them, and each program
  and library is signed by itself.
- **Windows:** Qt modules that only Clayground's DLLs link (Multimedia,
  Widgets, Concurrent) are deployed as well, and what no deploy tool knows
  about - OpenSSL for libdatachannel, the compiler runtime, OpenMP for ggml -
  is copied in.
- **Linux:** the SQLite driver (Clayground.Storage) and the FFmpeg backend of
  Qt Multimedia (Clayground.Sound) are added; a Qt plugin linking a library
  the build system lacks is left out instead of stopping linuxdeploy.
- **Everywhere:** SQL drivers other than SQLite are dropped, as they link
  client libraries a player does not have, and Qt's headless `minimal`
  platform is added so the start check below runs on the package.

On macOS and Windows the target fails if any binary in the package links a
library from outside it and the system.

## Checking a package

`cmake/clay_app/start-check.sh <executable>` (macOS, Linux) and
`start-check.ps1` (Windows) start a packaged app with an emptied environment
and `QT_QPA_PLATFORM=minimal`, the same headless start `clay_app` registers as
a test. They exit with the app's code; on macOS and Linux they also fail when
any library loads from outside the package:

```bash
ditto -x -k build/package/ShapesAndStone-macos-arm64.zip /tmp/unpacked
cmake/clay_app/start-check.sh "/tmp/unpacked/Shapes and Stone.app/Contents/MacOS/shapes_and_stone"
```

Clayground's `Package` workflow (`.github/workflows/package.yml`) packages
the topdown example this way on all three platforms and starts each package
on a fresh runner with no Qt installed.

## The Dojo as a package

The [Dojo]({{ site.baseurl }}/docs/manual/dojo/) itself comes as a package, for
two kinds of computers:

| Computer | Package |
|---|---|
| Windows on Intel and AMD | `ClaygroundDojo-windows-x64.zip` |
| Mac with an Apple chip, macOS 15 or later | `ClaygroundDojo-macos-arm64.zip` |

There is none for a Mac with an Intel chip. Unpack the zip anywhere; the folder
has the Dojo, the live loader, `qsb`, every Clayground module and the Qt modules
listed in `tools/dojo/package/SceneModules.qml`. A scene can import no others of
Qt.

- **To get it:** open the newest run of the workflow *Dojo Package* on GitHub
  and download the zip under *Artifacts*. That needs a GitHub login, and the zip
  is there for 30 days. GitHub puts it into a zip of its own, so unpack twice.
  Both packages of a run are from the same commit, so a Mac and a Windows
  computer can share a scene with them.
- **To make it**, on the kind of computer it is for, with Qt, Qt WebSockets
  included: `cmake --build build --target claydojo_package`. On Windows from an
  MSVC developer shell. One you make on a Mac runs on your version of macOS and
  later ones, unless you configure with an older `CMAKE_OSX_DEPLOYMENT_TARGET`
  and have an OpenSSL for that one.
- **For a Quest 3** that is to join it, make the
  [headset app that fits]({{ site.baseurl }}/docs/manual/session/#an-app-for-somebody-elses-dojo).
  `commit.txt` in the folder and `claydojo --version` say which commit the Dojo is from.
- **Not in it:** `--lab-src` and `--dynplugin` are for people who build
  Clayground, and the labs and examples are in the repository.

### Starting it on Windows

From a terminal in the folder:

```powershell
.\claydojo --sbx C:\scenes\Sandbox.qml
```

The programs are not signed, so Windows may ask before it starts them, and where
*Smart App Control* is on, it can refuse them.

### Starting it on a Mac

Open Terminal, type `cd` and a space, drag the unpacked folder into the window
and press Return. Then, once after each download:

```bash
xattr -dr com.apple.quarantine .
```

and from then on:

```bash
./claydojo --sbx ~/scenes/Sandbox.qml
```

What macOS asks or says the first time:

- **It could not verify the program**, and does not start it. That is what you see
  without the first line. The package has no Apple developer id, and macOS holds
  back what a browser downloaded from somebody it does not know, each program and
  library by itself. *Open Anyway* in *System Settings*, *Privacy & Security* is
  for one program at a time. The line takes the mark of a download off
  everything in this folder and changes nothing for other programs, so use it for
  a package you got from Clayground's own page on GitHub.
- **Whether Terminal may use a folder**, when the package or your scene is in
  *Downloads*, *Documents* or on the *Desktop*. Say yes.
- **Whether a program may find devices on your local network**, when you share a
  scene or join one. Apple allows it
  [without asking](https://developer.apple.com/documentation/technotes/tn3179-understanding-local-network-privacy)
  for what is started from its own Terminal. Started from another terminal
  program, that one may be asked about, with its own name. Say yes; without it you
  do not find each other. The answer is under *System Settings*, *Privacy &
  Security*, *Local Network*.
- **Whether to accept incoming connections**, only when the firewall of macOS is
  on. Say yes for a shared scene.
- **Whether the microphone may be used**, the first time you hold Option to
  [ask an agent]({{ site.baseurl }}/docs/manual/agent/). It is asked for the
  terminal program you started the Dojo from. Without `--agent` nothing listens,
  unless your scene does.

> **Status.** The workflow runs the tests of reloading and of several players on
> both packages, on fresh computers of GitHub's without Qt, and shows a scene with
> them. They also check that the line for the Mac takes the mark off every file.
> Nobody has used a package on a computer of their own yet, so what macOS asks and
> says the first time is not written from having seen it with this one.
