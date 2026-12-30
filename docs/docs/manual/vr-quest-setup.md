---
layout: docs
title: VR Setup on a Mac
permalink: /docs/manual/vr-quest-setup/
---

This page sets up a Mac with Apple Silicon to build a Qt VR app, run it in
Meta's XR Simulator and install it on a Meta Quest 3 over USB. It uses Qt's
own example `xr_simple`, so the tools are proven before any clayground code
goes into the headset; [Clayground's own example](#claygrounds-example-room)
comes after it. [VR](../vr/) is the page to start from; movement in a scene is
on [VR Movement](../vr-movement/), and
[Quest Apps for Testers](../vr-quest-testers/) brings an app to other people.

> **Status.** Steps marked *checked* were run on a Mac with macOS 27.2: the
> builds of the example with Qt 6.11.3, what is said about the simulator and
> the headset with Qt 6.11.1. The others are prepared from Qt's and Meta's
> documentation and have not been run yet; they are corrected here once they
> have.

## What you need

| Tool | Version | Why |
|---|---|---|
| Qt for macOS with Qt Quick 3D | 6.11.3 | the desktop build, and the host tools for Android |
| Qt for Android | 6.11.3, the same as the macOS kit | the Quest build |
| Java | 21 | Qt 6.11's Android build needs JDK 21 or newer |
| Android command line tools, SDK and NDK | API 36, NDK 27.2.12479018 | what Qt 6.11 builds against |
| Meta XR Simulator for Mac | 207.1 | a headset on the desktop |
| A Quest 3 in developer mode | | installing your own apps |

Qt's VR module is in the macOS kit already: `QtQuick3DXr.framework`, an OpenXR
loader built into Qt and the Metal backend. macOS is not on Qt's list of
supported VR platforms. Qt still builds and runs a VR app there, but it needs
an OpenXR runtime to show it in, and the simulator is one.

## The example on the Mac (checked)

```bash
cmake -S ~/Qt/Examples/Qt-6.11.3/quick3d/xr_simple -B xr_simple-macos -G Ninja \
      -DCMAKE_PREFIX_PATH=$HOME/Qt/6.11.3/macos -DCMAKE_BUILD_TYPE=Release
cmake --build xr_simple-macos
./xr_simple-macos/xr_simple.app/Contents/MacOS/xr_simple
```

Without a runtime the app starts and reports
`xrCreateInstance failed: no OpenXR runtime found`. This is the expected
result: the build is fine and only the runtime is missing. What follows it, a
warning about a control's `background` and `xrPollEvent: No active XrInstance
handle` over and over, comes from Qt's own error dialog and from its OpenXR
loader and can be ignored.

## Meta XR Simulator

Steps 1 to 3 are checked.

1. Download "Meta XR Simulator (Mac ARM)" from Meta's developer downloads,
   version 207.1, and install it. It goes to
   `/Applications/MetaXRSimulator.app`.
2. Open the simulator and switch it on with the switch at the top of its
   window; it then says "XR Simulator runtime enabled". This makes
   `/usr/local/share/openxr/1/active_runtime.json` a link to the
   simulator's
   `Contents/Resources/MetaXRSimulator/meta_openxr_simulator.json`, and
   switching it off puts the previous runtime back. Qt's OpenXR loader on
   macOS looks there, so the app needs no environment variable.
3. Start the example as above. Its scene shows in the simulator's window:
   the title "Qt 6 in VR", the line "On Meta XR Simulator 207.1.0 with
   Metal", "Multiview rendering enabled", and three cubes. The simulator
   presents itself as a Meta Quest 3 at 72 frames per second.
4. Hold the right mouse button and move the mouse, or press the arrow keys:
   the head turns and the view turns with it. W A S D move. The bindings are
   in the simulator's "Inputs binding" panel. (Not checked yet.)

Qt renders through Metal, its default on macOS; the simulator takes the
Metal pictures into its own Vulkan compositor through MoltenVK. The app's
log carries the simulator's own lines too, mostly harmless warnings such as
`Metal does not support disabling primitive restart`. OpenGL is not
supported by the simulator. An Xbox controller shows as disconnected on
macOS, because the simulator reads it through a Windows-only API.

## The Android tools (checked)

Java 21 is needed only for the Android build. Homebrew's `openjdk@21` is
keg-only, so it does not replace the Java your shell uses; pass it to the
build instead:

```bash
brew install openjdk@21
brew install --cask android-commandlinetools
export JAVA_HOME=/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home
export ANDROID_SDK_ROOT=/opt/homebrew/share/android-commandlinetools
sdkmanager --sdk_root="$ANDROID_SDK_ROOT" \
    "platform-tools" "platforms;android-36" "build-tools;36.0.0" "ndk;27.2.12479018"
export PATH="$ANDROID_SDK_ROOT/platform-tools:$PATH"    # adb
```

`sdkmanager` asks to accept the Android licences the first time.

The build below found the SDK, the NDK and Java 21 at these paths.

## Qt for Android (checked)

The Android kit has to be the same version as the macOS kit, which provides
the host tools for it. Install it with Qt's maintenance tool, or in its window
under Qt 6.11.3 > Android:

```bash
~/Qt/MaintenanceTool.app/Contents/MacOS/MaintenanceTool install qt.qt6.6113.android
```

It installs all four Android kits; the Quest needs only
`~/Qt/6.11.3/android_arm64_v8a`. Qt's VR module and its OpenXR loader are
in that kit, so the app needs no loader from Meta.

## The Quest 3 in developer mode (checked)

1. Join or create an organization in the Meta Horizon Developer Dashboard and
   verify the account (SMS two-factor, or a payment method).
2. In the Meta Horizon phone app: the headset icon > your headset > Headset
   Settings > Developer Mode, and switch it on.
3. Connect the headset with a USB-C data cable. In the headset accept the USB
   debugging prompt with "Always allow from this computer".
4. `adb devices` lists the headset as `device`. If it says `unauthorized`,
   the prompt in the headset is still open.

## The example on the Quest 3

Building the apk is checked: with `JAVA_HOME` and `ANDROID_SDK_ROOT` set as
above, the first build takes about a minute.

```bash
~/Qt/6.11.3/android_arm64_v8a/bin/qt-cmake \
    -S ~/Qt/Examples/Qt-6.11.3/quick3d/xr_simple -B xr_simple-quest -G Ninja \
    -DQT_HOST_PATH=$HOME/Qt/6.11.3/macos \
    -DANDROID_SDK_ROOT=$ANDROID_SDK_ROOT \
    -DANDROID_NDK_ROOT=$ANDROID_SDK_ROOT/ndk/27.2.12479018 \
    -DCMAKE_BUILD_TYPE=Release
cmake --build xr_simple-quest --target apk
```

A Release build makes an unsigned apk,
`xr_simple-quest/android-build/build/outputs/apk/release/android-build-release-unsigned.apk`,
and the headset installs only signed ones. For testing, sign it with a
development key of your own. Keep the key outside the repository; it is
not the key a store upload is signed with.

```bash
BT=$ANDROID_SDK_ROOT/build-tools/36.0.0
keytool -genkeypair -keystore ~/dev-keys/quest-dev.keystore -alias dev \
    -keyalg RSA -keysize 2048 -validity 10000 \
    -storepass android -keypass android -dname "CN=Android Debug,O=Android,C=US"
$BT/apksigner sign --ks ~/dev-keys/quest-dev.keystore --ks-pass pass:android \
    --ks-key-alias dev --out xr_simple-quest.apk \
    xr_simple-quest/android-build/build/outputs/apk/release/android-build-release-unsigned.apk
$BT/apksigner verify xr_simple-quest.apk
```

The key only has to be made once (`keytool` is in `$JAVA_HOME/bin`). The
apk is for `arm64-v8a` only, needs Android API 28 and targets API 36. Its
manifest comes from the example's `android/AndroidManifest.xml` and carries
what the Quest needs: the VR category `com.oculus.intent.category.VR` and
the head tracking feature.

Installing it over USB (checked: `adb install` prints `Success`; the
Quest 3 runs Android API 34, below the apk's target of 36, and takes it):

```bash
adb install -r xr_simple-quest.apk
```

Starting it (checked), from the Mac:

```bash
adb shell am start -n org.qtproject.example.xr_simple/org.qtproject.qt.android.bindings.QtActivity
```

or in the headset: Library, then the filter at the top > Unknown Sources.
The example shows in the headset, and turning the head turns the view
(checked).
Its log, while it runs:

```bash
adb logcat --pid="$(adb shell pidof org.qtproject.example.xr_simple)"
```

## Clayground's example room

`examples/xr-room` is a room of 8 m x 8 m with a ramp and a few loose boxes,
shown by `XrScene` from [`Clayground.Xr`](../../plugins/xr/).

On the Mac (checked): built with the rest of clayground, it opens in a window,
and with `--xr` in the simulator, once that is switched on.

```bash
cmake --preset default && cmake --build --preset default
./build/bin/xr_room.app/Contents/MacOS/xr_room          # a window
./build/bin/xr_room.app/Contents/MacOS/xr_room --xr     # the simulator
```

On the Quest, with the cable in or over [Wi-Fi](#over-wi-fi), one command
builds the app, installs it, starts it and shows its log:

```bash
tools/quest-run/quest-run xr_room
```

In the room, A on the right controller lets the boxes and the ball fall again,
and B puts you back at the start. The menu button on the left controller opens
the comfort settings, which the app also asks for on its first start. The grip
of either hand switches a laser pointer on and off. *Take notes* on the comfort
settings lets you [leave notes](../vr/#leaving-notes-in-a-scene) in the room.

X on the left controller starts a comfort check: the same way through the room
for two minutes, one marked place after the other, with turns to both sides,
two places to jump to and the ramp. On the monitor an arrow at the edge of the
picture says which way the next place is. At the end it asks how uncomfortable
you feel, from 0 to 10, shows the last mark of each preset beside it and writes
the result into the log. To compare two presets, take a break in between until
you feel as you did before the first.

Every five seconds the app logs how many pictures a second it reaches; the
headset's own count is in the `VrApi` lines of the log file:

```bash
grep -E "xr-room:|VrApi.*FPS=" build-quest/quest-run/xr_room.log
```

### A CAD file in the headset

`examples/xr-cad`, a CAD file to walk around at a scale you choose, goes the
same way:

```bash
tools/quest-run/quest-run xr_cad
```

Its log lines begin with `xr-cad:`. What the buttons do, and how a file of your
own gets onto the headset, is in
[CAD Files](../cad-files/#a-cad-file-in-the-headset).

## One command to the headset

`tools/quest-run/quest-run <app>` takes any app whose `clay_app()` has
`QUEST`, by its name or its folder. Building, signing, installing, starting, the
log and stopping the app from the Mac are checked with a Quest 3 on the cable,
and so is the answer when no headset is connected; `--wifi` has only been run
against a stand-in for `adb`.

- **It finds the tools itself**, where this page installs them: Qt for Android,
  the SDK with `adb`, the NDK, and a Java that is new enough, also when your
  shell's `JAVA_HOME` is an older one. What is missing it names.
- **It builds only what changed**, in `build-quest`. The first build takes some
  minutes, one after an edit of a QML file about six seconds on the Mac this
  was measured on.
- **It signs the app** with `~/dev-keys/quest-dev.keystore` and makes that key
  if there is none. `QUEST_KEYSTORE` names another file and
  `QUEST_KEYSTORE_PASS` its password; the key inside has the alias `dev`.
- **It counts the app's version code up when it has to.** When the headset has an app
  made with `--for` or by `quest-upload`, whose code is higher, it builds yours again
  with a higher one.
- **It shows the app's lines only**, and Android's report when the app
  crashes. The log file it names at the end holds everything the headset
  logged meanwhile, of the last run of that app.
- **Ctrl+C stops the app** on the headset and ends the run. Closing the app in
  the headset ends it too.

The options, `--help` has the rest:

| Option | |
|---|---|
| `--wifi` | over Wi-Fi, see below |
| `--device <serial or IP>` | which headset, when several are connected |
| `--sbx <file>` | show a sandbox and change it on every save, see [VR](../vr/#on-the-quest-itself); no app to name |
| `--notes` | fetch the [notes left in the app](../vr/#reading-them-on-the-computer), or with `--sbx` in that sandbox; starts nothing |
| `--for <package or commit>` | build and sign the headset app that fits a [packaged Dojo](../session/#an-app-for-somebody-elses-dojo); no app to name, no headset needed |
| `--seconds <n>` | stop the app after n seconds |
| `--build-only` | build and sign, no headset needed |
| `--json` | the result as one JSON document on stdout, all else on stderr |
| `--source <folder>` | the CMake project the app is in, when it is not clayground |
| `-- <arguments>` | what follows goes to the app; no spaces inside one argument |

The last lines say how it went:

```
quest-run: ok
  app      xr_room 1.0 (org.clayground.xr_room)
  headset  Quest 3, USB, <serial>, Android 14
  build    fdc0d058, Qt 6.11.1, sha256 67e403428043, .../build-quest/quest-run/xr_room.apk
  ended    it was closed in the headset
  log      .../build-quest/quest-run/xr_room.log
```

| Exit code | |
|---|---|
| 0 | the app ran and was stopped or closed |
| 1 | the app crashed or ended with an error |
| 2 | a wrong call, or a tool is missing |
| 3 | no headset, or the connection to it was lost |
| 4 | the build or the signing failed |
| 5 | the headset did not install or start the app, or did not hand out its notes |
| 130 | stopped before the app ran |

### Over Wi-Fi

With the headset on the cable and in the same network as the Mac, once:

```bash
tools/quest-run/quest-run xr_room --wifi
```

This switches the headset's `adb` to Wi-Fi (`adb tcpip 5555`, then
`adb connect`), and the cable can go. Afterwards the headset counts as
connected, with or without `--wifi`; `--wifi` also connects again to the
address it used last, after the Mac slept for example. A restart of the
headset switches it back, and the cable is needed once more.

While it is on, the headset takes `adb` connections from the network, from
computers you allowed in the headset only, and what goes over is not encrypted.
`adb usb` or a restart of the headset switches it off.

### A Quest app of your own

`QUEST` in the `clay_app()` call is all an app needs. It gives the Android
build Meta's VR manifest, target level 34 and lowest level 32; on other
platforms it does nothing.

```cmake
clay_app( my_room
    VERSION 1.0
    QUEST
    APP_ID com.example.myroom       # org.clayground.my_room without it
    APP_NAME "My Room"              # what the headset's library shows
    LINK_LIBS Qt::Core Qt::Qml Qt::Quick Qt::Quick3D Qt::Quick3DXr
    QML_FILES Main.qml
)
```

The app asks for network access and nothing else. `MICROPHONE "what for"` lets it
ask for the microphone, on a Mac too. One that needs more names it,
without the `android.permission.` in front: `ANDROID_PERMISSIONS
CHANGE_WIFI_MULTICAST_STATE` lets others find a room it opens on the Wi-Fi. What
takes more than a name, hand tracking for example, needs an
`AndroidManifest.xml` of the app's own in a folder named by `ANDROID_DIR`;
`cmake/clay_app/quest/AndroidManifest.xml` is the one to start from.
`Clayground.Ai` is not part of Android builds.

## Qt 6.11.3 or Qt 6.12

Everything on this page is for Qt 6.11.3. Nothing found so far needs
Qt 6.12; a step that turns out to need it is noted here with its reason.
