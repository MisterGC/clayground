---
layout: docs
title: VR
permalink: /docs/manual/vr/
---

A Clayground 3D scene can be shown in a VR headset and walked through with its
controllers. The headset it is made for is the Meta Quest 3, where the app runs
by itself, without a computer. Start on this page; it links to the ones that
go deeper.

> **Status.** The example room, its movement and the comfort settings were run
> in Meta's simulator on a Mac. On a Quest 3 itself only Qt's own example
> `xr_simple` has been installed and seen. The movement was tried in a Quest 3
> with a test app that ran on a Mac and streamed its picture to the headset.
> Nobody has seen `XrScene`, the comfort settings or the examples below in a
> headset yet.

## Try it without a headset

The example `examples/xr-room` is a room with a ramp and a few loose boxes. It
opens in a window like any other app:

```bash
cmake --preset default && cmake --build --preset default
./build/bin/xr_room.app/Contents/MacOS/xr_room          # macOS
./build/bin/xr_room                                     # Linux
```

W A S D walk, Q and E turn, Space aims a teleport and letting go jumps. M opens
the comfort settings.

The example is built only when your Qt has its VR module, Qt Quick 3D Xr, which
belongs to Qt Quick 3D.

## Set up the tools

The simulator and the Quest need more than Qt for the desktop.
[VR Setup on a Mac](../vr-quest-setup/) installs it step by step on a Mac with
Apple Silicon:

| For | You need |
|---|---|
| the simulator | Qt 6.11.1 for macOS, Meta XR Simulator |
| a Quest 3 | Qt 6.11.1 for macOS and for Android, Java 21, the Android SDK and NDK, a headset in developer mode |

With that in place:

```bash
./build/bin/xr_room.app/Contents/MacOS/xr_room --xr     # the simulator
tools/quest-run/quest-run xr_room                       # the Quest 3
```

The second line builds the app, signs it, installs it, starts it and shows its
log. `tools/quest-run/quest-run xr_cad` does the same for the second example, a
[CAD file you walk around](../cad-files/#a-cad-file-in-the-headset).

## A scene of your own

Put the scene inside `XrScene` from [`Clayground.Xr`](../../plugins/xr/):

```qml
import QtQuick3D
import Clayground.Canvas3D
import Clayground.Xr

XrScene {
    startPosition: Qt.vector3d(0, 0, 250)
    DirectionalLight { eulerRotation: Qt.vector3d(-60, -30, 0) }
    Box3D { y: -20; width: 800; height: 20; depth: 800; pickable: true }
}
```

- One unit is one centimetre, so the floor above is 8 m x 8 m.
- Floors and walls need `pickable: true`. Without it nothing stops the walk and
  no teleport finds a target.
- Kept in a file of its own with a plain `Node` as its root, the same scene also
  shows in a window. [XR Plugin](../../plugins/xr/) shows how, and has the
  settings that keep shadow edges still.
- `QUEST` in the `clay_app()` call makes the app
  [build for the Quest](../vr-quest-setup/#a-quest-app-of-your-own).

## How you move

This is what `XrScene` does as long as neither the app nor the person changes
anything:

| Input | What it does |
|---|---|
| walking in the real room | moves you one to one |
| left stick | walks at 1 m/s where the right controller points |
| right stick sideways | turns by 45 degrees |
| right stick forward | aims a teleport; letting go jumps |
| menu button, left controller | opens and closes the comfort settings |

The stick walk stops before walls, goes up and down ramps and low steps, and
does not go over a high edge. While it moves you, a grid that stands still
covers the edge of the view, because being moved without walking is what makes
people sick. [VR Movement](../vr-movement/) has the distances, speeds and
limits, and says how to use the same movement without `XrScene`.

## The comfort settings

What makes one person sick another does not notice, so the person in the headset
decides. The app asks on its first start, and the menu button brings up all the
settings later. They are stored and hold on the next start.

| On the panel | Choices, the default in bold | Property of `comfort` |
|---|---|---|
| Moving | **both**, teleport, stick | `movement` |
| Turning | **in steps**, smoothly | `turning` |
| One step | 30, **45** or 90 degrees | `turnAngle` |
| Speed | **fixed**, by how far the stick is pushed | `speedByStick` |
| Cover the edge | off, low, medium, **high** | `narrowing` |
| Cover with | **still grid**, black, monitor | `narrowingLook` |
| Walk where | **my hand points**, I look | `steering` |
| Main hand | left, **right**; it aims and turns, the other one walks | `mainHand` |
| I am | **standing**, sitting | `seated` |
| Raised by | 0 to 120 cm, there while sitting; choosing *Sitting* measures it | `seatedLift` |

*Monitor* covers nothing: you stand still while the stick walks, and watch the
walk on a flat screen in front of you. *Cover the edge* set to *Off* switches
the grid, the black and the monitor off.

Three presets set several of these at once:

| Preset | What it decides |
|---|---|
| Comfortable | teleport only, turning in steps |
| Default | stick and teleport, turning in steps, fixed speed, the edge covered at *high* |
| Advanced | stick and teleport, smooth turning, speed by stick |

Picking a preset also puts the step, the speed and the two cover settings back
to their defaults where it does not decide them. The way to walk, the main hand
and sitting stay as they are.

An app sets what a person starts with, for example `comfort.turnAngle: 30` in
the `XrScene`; what the person chose wins over it. More is on
[XR Plugin](../../plugins/xr/#comfort-settings).

## Checking without a headset

In this order, the quickest first:

1. **Tests.** `Locomotion3D` takes made-up stick and head values and can be
   stepped by hand, so a test gets exact results;
   [Testing without a headset](../vr-movement/#testing-without-a-headset) shows
   how. Clayground's own VR tests run with `ctest --preset default -R xr_`.
2. **A window.** The same scene in a `View3D`, moved with the keyboard, as in
   `examples/xr-room/Sandbox.qml`. `clayrender` takes a picture of it:
   `./build/bin/clayrender examples/xr-room/Sandbox.qml --out room.png`.
3. **Meta's simulator.** The app with `--xr` on a Mac: what the headset would
   show, the comfort settings included.
4. **The build for the Quest.** `tools/quest-run/quest-run xr_room --build-only`
   builds and signs the app and needs no headset. Clayground's CI builds both
   examples for Android too; it does not start them.

None of these tells you whether moving feels right, whether the picture is right
for both eyes, or how fast the Quest draws it. For the first, `xr-room` has a
[comfort check](../vr-quest-setup/#claygrounds-example-room) of two minutes that
ends in a mark from 0 to 10.

## Editing a scene while you stand in it

On a Mac the Dojo can show a sandbox in the headset. You save the file, and the
scene changes around you:

```bash
./build/bin/claydojo --xr --sbx examples/xr-room/Sandbox.qml
```

This is an optional way to work. Qt does not support macOS as a VR platform, and
no app you ship needs any of it: on the Quest an app runs by itself.

- **Which file.** The one that shows the scene in a window, with a `View3D`. A
  file that is an `XrScene` itself, like `Headset.qml` in the examples, is
  refused; use the `Sandbox.qml` beside it.
- **Where you start.** Under the sandbox's camera, looking its way: on the ground
  below it, or at height 0 when there is no `pickable` ground. What counts is
  where the camera is when the file is loaded; a map that moves it later comes too
  late.
- **After a save** you stand where you stood, in the scene and in your room, and
  face the same way. A save with an error leaves the old scene standing until the
  next good one. After a change in C++ the Dojo restarts the loader, and you start
  under the camera again.
- **How you move** is `XrScene`'s: the sticks, the teleport and the comfort
  settings above. The sandbox's own keyboard control does not move you.
- **What stays in the window** on the Mac: the sandbox's 2D parts, such as a help
  text, buttons, or a sky painted behind a transparent view. A line at the bottom
  says where the 3D scene is.
- **Effects** of an `ExtendedSceneEnvironment` were not tried in the headset.

Without a VR runtime the line says so, and the sandbox shows and reloads in the
window as it does without `--xr`.

### Through OXRSys to a Quest 3

The Dojo uses the VR runtime that `XR_RUNTIME_JSON` names, else the one that is
active on the Mac, for example Meta's simulator. To reach a real headset you need
[OXRSys](https://github.com/demonixis/oxrsys), an open-source runtime by an
independent project that streams the picture to the Quest over the cable. Its client is
installed on the headset, which has to be in
[developer mode](../vr-quest-setup/).

1. In `oxrsys-runtime.toml`, in the `runtime` folder of OXRSys, set
   `abr_mode = "off"`, `bitrate_mbps = 50`, `resolution_scale = 1.0` and
   `client_sharpening = 0.3`. With its own settings the picture was blurry.
2. Connect the headset with the cable and pass on the four ports OXRSys uses:

   ```bash
   for port in 9944 9945 9946 9948; do adb reverse tcp:$port tcp:$port; done
   ```

3. Start the Dojo, then the OXRSys client in the headset:

   ```bash
   XR_RUNTIME_JSON=~/Applications/OXRSys-macOS/runtime/oxrsys-runtime.json \
     ./build/bin/claydojo --xr --sbx examples/xr-room/Sandbox.qml
   ```

> **Status.** The Dojo with `--xr` was run in Meta's simulator, and through
> OXRSys 1.3.0 without a headset connected. Nobody has worn a headset with it
> yet. Other apps were seen in a Quest 3 through OXRSys over the cable; over
> Wi-Fi the headset never connected.

## What is not supported

- **macOS as a VR platform.** Qt does not list it as one. A VR app runs there in
  Meta's simulator, which is for checking, and
  [through OXRSys](#through-oxrsys-to-a-quest-3), which is for developing.
- **Other headsets.** Nothing has been tried on any but the Quest 3.
- **Networking and AI on the Quest.** `Clayground.Network` and `Clayground.Ai`
  are left out of Android builds, so two people cannot meet in one scene yet.
- **The monitor before Qt 6.11.** The panel does not offer it there, and a
  stored *Monitor* is the still grid.
- **`ClayWorld3d` in an app for the headset.** It has a window of its own, and
  its gravity is meant for metres. A physics world in an `XrScene` needs a gravity
  of 981. The Dojo with `--xr` does show such a world, one unit a centimetre.
- **Hand tracking and the camera's view of the real room.** `XrScene` is used
  with the controllers and has nothing for either.
- **Hot reload in an app that runs on the Quest itself.** There a change needs a
  new build. [On a Mac](#editing-a-scene-while-you-stand-in-it) the Dojo has it.

Qt calls its VR module a preview and may still change it. The module needs Qt
Quick 3D, which is under the GPL.

## Where to go next

- [VR Setup on a Mac](../vr-quest-setup/) - the tools, the simulator, one
  command to the Quest
- [VR Movement](../vr-movement/) - how the movement works and what can be set
- [XR Plugin](../../plugins/xr/) - the types, a panel of your own, lines and
  labels
- [CAD Files](../cad-files/#a-cad-file-in-the-headset) - a CAD file to walk
  around
- [Quest Apps for Testers](../vr-quest-testers/) - your app on other people's
  headsets
