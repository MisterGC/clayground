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

Not checked: the STAGE floor, the sharper picture and the steady frame rate
in the headset; head turning, controllers and buttons, the delay felt;
Wi-Fi, and whether macOS asks for local network access on the first Wi-Fi
run.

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

Over USB (cable in; the script sets the `adb reverse` ports):

1. `spike/oxrsys/run.sh xr_simple usb` - the green cube about a metre and a
   half up in front, the text "On OXRSys Runtime ... with Metal". Turn your
   head: the view turns. Move the controllers: the blue and red cubes follow.
   Close the app's window (or Ctrl-C in the terminal).
2. `spike/oxrsys/run.sh xr_input usb` - point the right controller at the
   panel; hold the trigger: the ray turns blue; trigger on "Red", "Green" or
   "Blue": the teapot changes colour.
3. `spike/oxrsys/run.sh xr_locomotion usb` - the room. Left stick walks,
   right stick to the side turns in 45 degree steps, right stick forward aims
   the arc and letting go jumps. Press A, B, X, Y, both triggers and both grips
   one after another: the panel on the far wall shows each, and so does the
   terminal. Note where the floor is, then press Y on the left controller
   (the panel says "space floor", Qt's own floor) and note it again.

Over Wi-Fi (cable out, headset and Mac on the same network):
repeat 1 and 3 with `wifi` instead of `usb`. macOS may ask whether the app
may find devices on the local network: allow it, OXRSys finds the headset
that way.

After each run the script prints a summary and keeps it, with the app's log
and OXRSys's samples, under `build-xrspike/runs/`: the frame rate the app
saw (`xr_locomotion` only), the headset's refresh rate, the frames OXRSys
encoded per second, and its latencies.

What to write down for each run: whether it showed; how the delay feels when
you turn your head (none, slight, the picture swims); where the floor is;
whether the picture is still blurry; anything odd: one eye dark, stutter,
the picture breaking up. Paste back the summaries,
`cat build-xrspike/runs/*-summary.txt`.

## When it does not show

- the app's log: `build-xrspike/runs/<run>.log`
- OXRSys's state: `~/Library/Application Support/OXRSys/runtime_status.json`
  (`last_error`, `last_disconnect_reason`) and its log files in the same folder
- the headset:
  `adb logcat -v time -s 'OXRSys-Android:*' 'OXRSys-Network:*' 'OXRSys-Decoder:*' 'OXRSys-Tracking:*'`
- more from Qt's loader: `XR_LOADER_DEBUG=all spike/oxrsys/run.sh ...`
