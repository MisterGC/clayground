# Spike: a Qt XR app on this Mac, shown in the Quest 3 through OXRSys (#698)

Throwaway. This folder is not part of the clayground build and nothing in
clayground uses it. It holds what is needed to answer #698 with one sitting
at the headset: three test apps, a script that starts one through OXRSys and
keeps the numbers, and the steps below.

| App | From | What it shows |
|---|---|---|
| `xr_simple` | Qt's example | a green cube turning in the dark, a line of text naming the runtime and the graphics API, a blue and a red cube on the controllers |
| `xr_input` | Qt's example | a room with a table, a teapot and a panel; the right controller's ray turns blue while the trigger is held, and the trigger on a panel button presses it |
| `xr_locomotion` | `xr_locomotion/` here | the room of `examples/locomotion` with `Locomotion3D` and `ComfortVignette3D` from clayground, moved by the Quest sticks; a panel shows the frame rate and the controller state |

`examples/locomotion` itself cannot show in a headset: it is a desktop app, a
`View3D` in a window with keyboard and gamepad input, and has no `XrView`, so
it never asks an OpenXR runtime for anything. `xr_locomotion` is the same room
and the same two clayground types inside an `XrView`, with the Quest sticks as
input. It is a stand-in for this test, not the design of the VR plugin (#672):
it has no teleport fade and no settings.

## What was checked without a headset (19 and 20 Dec)

- The three apps build with the Qt 6.11.1 macOS kit (`run.sh build`, exit 0),
  and start; without a runtime each stops at
  `xrCreateInstance failed: no OpenXR runtime found`. `xr_locomotion` loads
  clayground's `Clayground.Canvas3D` from `build/bin/qml` with no QML error.
- Qt's OpenXR loader on macOS (OpenXR SDK 1.1.54 in Qt 6.11.1) takes the
  runtime from `XR_RUNTIME_JSON`, else from
  `/usr/local/share/openxr/1/active_runtime.json`, and from nowhere else. It
  never reads `~/.config/openxr/1/active_runtime.json`
  (`src/common/platform_utils.hpp` and `src/loader/manifest_file.cpp` in
  qtquick3d v6.11.1). Run: a runtime file in `$HOME/.config/openxr/1/` alone
  gives "failed to determine active runtime file path"; the same file named
  by `XR_RUNTIME_JSON` is opened. So `run.sh` always names the runtime.
- What Qt asks of a runtime, and what OXRSys 1.3.0 offers (read from both
  sources):
  - graphics: Qt's Metal backend needs `XR_KHR_metal_enable`; OXRSys offers it.
  - controllers: Qt suggests `/interaction_profiles/oculus/touch_controller`;
    OXRSys accepts Oculus Touch bindings for a Quest client.
  - floor: Qt asks for OpenXR 1.0.34 and does not enable `XR_EXT_local_floor`,
    so OXRSys does not offer the local floor space, and Qt builds it from the
    STAGE space instead. OXRSys offers STAGE. If the floor is at the wrong
    height in the headset, this is the first place to look.
- OXRSys Home's "Enable OpenXR Registration" writes
  `~/.config/openxr/1/active_runtime.json`, a LaunchAgent and `XR_RUNTIME_JSON`
  for apps started from the Finder (OXRSys `docs/platforms/macos-home.md`).
  Only the last reaches a Qt app. Registration is not needed for this test.

With OXRSys 1.3.0 unpacked in `~/Applications/OXRSys-macOS/`, not registered,
OXRSys Home not running and no headset attached, `run.sh <app> mac` for all
three apps, 20 to 25 seconds each (20 Dec):

- OXRSys loads into the app, creates the instance and a Metal session,
  stores 32 bindings for `/interaction_profiles/oculus/touch_controller`,
  creates a Metal swapchain of 1512x1680 with two layers (one per eye), starts
  its streaming server on Wi-Fi and on the USB ports 9944, 9945, 9946, 9948,
  and logs "waiting for headset connection".
- The session goes to state 5 (focused) and the frame loop runs: OXRSys
  paces it at 72 Hz (mean 13.89 ms a frame), and `xr_locomotion` reports
  72 fps (median, 71 to 73) with the head at 1.60 m, so the floor Qt builds
  from STAGE sits where it should without a headset.
- `runtime_status.json` says `"state": "idle"` with the app's name; no
  streaming numbers until a headset connects.
- Qt's only complaints: OXRSys has no `xrGetHandMeshFB` and no Microsoft
  hand interaction profile. Neither is used by these apps.
- OXRSys Home is not needed: the runtime reads the `oxrsys-runtime.toml`
  beside its manifest. Home's part over USB is four `adb reverse` port
  mappings, which `run.sh ... usb` sets itself.

Over USB with the Quest 3 on the desk, nobody wearing it (20 Dec, headset
woken over `adb`, OXRSys client started with `am start`, `run.sh <app> usb`,
40 seconds each):

| Run | Client | Refresh | Frames encoded/s | OXRSys server | Client decode | Client total | Frame age |
|---|---|---|---|---|---|---|---|
| `xr_simple` | connected, streamed `usb_adb` | 72 Hz | 71.9 | 7.6 ms | 10.8 ms | 12.6 ms | 11.7 ms |
| `xr_input` | connected, streamed `usb_adb` | 72 Hz | 71.9 | 7.7 ms | 13.7 ms | 15.1 ms | 15.0 ms |
| `xr_locomotion` | connected, streamed `usb_adb` | 72 Hz | 71.9 | 7.5 ms | 6.9 ms | 9.3 ms | 7.9 ms |

Medians over about 42 one-second samples. The lowest second, about 9 frames,
was App Nap (below), not the stop. The four `adb reverse` ports were set by
`run.sh` and the client connected over them; H.265 through VideoToolbox,
2272x1264 encoded.

With the owner wearing it (20 Dec evening, settings as above):

- `xr_simple` over USB (20:07): it showed, but "I need to look up extremely".
  72 Hz, but only 9.7 frames encoded a second (median), frame age 57 ms.
- `xr_locomotion` (20:09, started as "mac", it streamed over USB because the
  client was running): the room showed, the head "on floor level", the picture
  "a little bit blurry". Y was not pressed.

Found, and changed in `run.sh` on 20 Dec:

- **About 10 frames a second after 30 seconds: App Nap.** The frame time went
  from 13.9 ms to about 108 ms 31 s after the start, in the worn run and in
  every unattended one; the encoder stayed at about 7 ms. Reproduced on the
  Mac alone: `xr_locomotion` 72 fps for 27 s, then 9. With AppKit's
  `NSAppSleepDisabled` it held 72 fps for 60 s, so `run.sh` now starts every
  app with `-NSAppSleepDisabled YES` (nothing stored; checked for 45 s over
  USB, 72 fps throughout).
- **The floor at eye height.** When the headset connects, OXRSys moves its
  LOCAL space to the head (eye height 1.217 m above its STAGE floor) and sends
  the reference space change event. Qt ignores that event (6.11.1, and still
  in 6.12.1 and `dev`, so 6.12 does not help) and keeps the floor it built
  from STAGE before the connection: the head reads y = 0 and the scene sits
  one eye height too high. OXRSys's STAGE space already carries the headset's
  height above the floor, so `run.sh build` now builds Qt's two examples from
  a copy that asks for STAGE, and `xr_locomotion` starts in STAGE (Y switches
  to Qt's floor and back). Not seen in the headset yet.
- **Blur.** OXRSys's adaptive bitrate walked down to its 10 Mbps floor within
  seconds in every run, and only 0.75 of the 1512x1680 render size per eye
  was encoded. A USB run now uses a copy of the runtime under
  `build-xrspike/oxrsys-usb/` with its own toml: 50 Mbps fixed
  (`abr_mode = "off"`), `resolution_scale = 1.0` (3024x1680 encoded),
  `client_sharpening = 0.3`. The runtime confirms it reads that file.
  OXRSys's own files are unchanged; Wi-Fi keeps its defaults. Not seen in the
  headset yet.
- **"mac" is not off the headset:** with the OXRSys client running, a "mac"
  run streams to the headset too.
- **With nobody wearing the headset**, the system's boundary dialog takes the
  foreground and pauses the OXRSys client; a second `am start` brought it
  back.
- `adb exec-out screencap` shows the camera view of the room, not the
  streamed picture, so it is no evidence of what OXRSys displays.

The owner's looks on 21 Dec morning, over USB, with the three changes above
(STAGE, no App Nap, 50 Mbps fixed at full size):

| Run | What the owner saw | Frames encoded/s | Frame age | OXRSys server | Client decode |
|---|---|---|---|---|---|
| `xr_simple`, 104 s | "the cube is definitely lower", the controllers' cubes "move smoothly", text readable but large, "clear aliasing" on the edges, no performance drop | 72.0 (lowest 71.1) | 14.7 ms | 15.5 ms | 14.0 ms |
| `xr_input`, 113 s | "edges are smoother" (it has 4x MSAA), buttons react to the trigger, height fine, one controller (the example only has the right one) | 72.0 (lowest 66.7) | 13.4 ms | 15.1 ms | 12.6 ms |
| `xr_locomotion`, 240 s | walking and teleporting work; the narrowing while walking should be strong; the shadows, the ramp's most, jitter at their ends | 71.9 (lowest 65.9); app 72 fps | 16.0 ms | 14.2 ms | 15.1 ms |

In `xr_locomotion` the head started at 1.13 m in STAGE, the buttons A, B, X,
Y and pairs of them reached the app, and Y was pressed (which floor felt
right was not said). The full-size encode doubled OXRSys's server time from
about 7.6 to about 15 ms; the frame age stayed under 17 ms.

Changed afterwards (21 Dec):

- **4x MSAA** in the `xr_simple` copy (`run.sh build` adds it where an
  example has none) and in `xr_locomotion`. Qt XR's only switch for it is
  the environment's `antialiasingMode`; Qt resolves into OXRSys's swapchain.
- **Narrowing "high"** in `xr_locomotion`: a 35 degree hole at full speed,
  the strongest `ComfortVignette3D` offers. Narrower needs a change in the
  plugin, where the angle per strength is fixed.
- **Still shadows** in `xr_locomotion`: the sun used Qt's defaults, a 256x256
  shadow map over up to 50 m, fitted to the view anew every frame, so with a
  head that never stops moving the shadow edges crawl. Now
  `lockShadowmapTexels: true` (Qt 6.9+), `shadowMapFar: 1200` and
  `shadowMapQuality: Light.ShadowMapQualityHigh` (1024x1024).
  `examples/locomotion` has the same defaults.
- Checked on the Mac without a headset: `xr_locomotion` 72 fps for 60 s with
  all three.

Then, the same day: X switches the covered edge to a still grid ("helped a
bit"), B the walk to 1.0 m/s (not tried yet). A "monitor while walking"
mode on A was tried twice and dropped: a View3D as a texture source stayed
white in Qt XR (`9c04ade`), and a View3D placed in the XR scene turned the
whole room grey (`031f4ad`); `e1cce99` is back without it. Doing it right
needs C++ (a render extension or a second render control).

Later the same day: "edges (incl. shadows) are better", walking better;
"slow walking with grid feels better" (grid at 1.0 m/s over 1.4 m/s); "head
turns work, stage floor feels right".

Wi-Fi (21 Dec, `xr_simple wifi`, cable out, headset and Mac on the same
network, the Mac's firewall off): the runtime started its server on the
Mac's Wi-Fi address and waited for a headset; the OXRSys client stayed at
"waiting for server"; no error in either log. Started from a tmux session
and from a terminal outside tmux, the same. Suspected, not proven: macOS's
local network permission for the process that sends the discovery
broadcast. Not looked into further: the owner decided the cable is fine for
working through OXRSys, Wi-Fi may come later.

## Before the look

Everything is in place: OXRSys 1.3.0 in `~/Applications/OXRSys-macOS/`
(zip SHA-256 `d378cee9c42d0291a19214e1cf74ad224677742340ba4ef4e0770c314f951589`),
the apps built with `spike/oxrsys/run.sh build`, developer mode on, and the
OXRSys client installed on the headset (`adb uninstall
net.demonixis.oxrsys.android` removes it). `adb` has to be on `PATH`:

    export PATH="/opt/homebrew/share/android-commandlinetools/platform-tools:$PATH"

OXRSys Home does not have to be started. If it is, decline its offer to
register itself as the OpenXR runtime: while registered, every OpenXR app
started from the Finder uses OXRSys, Meta's simulator from #670 included.

## The look

On the headset, start OXRSys from Library > Unknown Sources. It shows a grid
floor and a status panel until the Mac sends a picture.

Next, over USB (cable in; the script sets the `adb reverse` ports):

1. `spike/oxrsys/run.sh xr_locomotion usb` - walk with the left stick: the
   view narrows strongly while moving and opens again when you stop. Look at
   the shadows, the ramp's most, while you move your head: do their ends
   stay still now? Also: does turning your head turn the view, are the
   edges smooth, which floor feels right (Y switches between STAGE and Qt's
   floor; the panel names it).

Over Wi-Fi (cable out, same network) `run.sh <app> wifi` started the runtime,
but the headset never connected (see above); deferred.

Seen already (21 Dec, USB): `xr_simple` (cube height, controllers, frame
rate), `xr_input` (trigger on the panel buttons), `xr_locomotion` (walking,
teleport, buttons). Not yet said in words: that turning the head turns the
view.

After each run the script prints a summary and keeps it, with the app's log
and OXRSys's samples, under `build-xrspike/runs/`: the frame rate the app
saw (`xr_locomotion` only), the headset's refresh rate, the frames OXRSys
encoded per second, and its latencies.

What to write down for each run: whether it showed, how the delay feels when
you turn your head (none, slight, the picture swims), and anything odd. Paste
back the summaries, `cat build-xrspike/runs/*-summary.txt`.

## When it does not show

- the app's log: `build-xrspike/runs/<run>.log`
- OXRSys's state: `~/Library/Application Support/OXRSys/runtime_status.json`
  (`last_error`, `last_disconnect_reason`) and its log files in the same folder
- the headset:
  `adb logcat -v time -s 'OXRSys-Android:*' 'OXRSys-Network:*' 'OXRSys-Decoder:*' 'OXRSys-Tracking:*'`
- more from Qt's loader: `XR_LOADER_DEBUG=all spike/oxrsys/run.sh ...`
