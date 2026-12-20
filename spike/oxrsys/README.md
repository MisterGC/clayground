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

Not checked: anything with a headset, the `adb reverse` step (no device yet),
and whether macOS asks for local network access on the first Wi-Fi run.

## Before the look

The Mac side is in place: OXRSys 1.3.0 in `~/Applications/OXRSys-macOS/`
(zip SHA-256 `d378cee9c42d0291a19214e1cf74ad224677742340ba4ef4e0770c314f951589`),
and the apps built with `spike/oxrsys/run.sh build`. Left to do:

1. **Developer mode and `adb`** from #670: the headset on the cable,
   "Always allow from this computer" accepted, `adb devices` lists it, and
   the Android platform-tools are on `PATH`.
2. **OXRSys on the headset:** `adb install -r oxrsys-metaquest-1.3.0.apk`,
   the apk from github.com/demonixis/oxrsys/releases/tag/1.3.0. Risk: low;
   `adb uninstall net.demonixis.oxrsys.android` removes it.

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
   terminal.

Over Wi-Fi (cable out, headset and Mac on the same network):
repeat 1 and 3 with `wifi` instead of `usb`. macOS may ask whether the app
may find devices on the local network: allow it, OXRSys finds the headset
that way.

After each run the script prints a summary and keeps it, with the app's log
and OXRSys's samples, under `build-xrspike/runs/`: the frame rate the app
saw (`xr_locomotion` only), the headset's refresh rate, the frames OXRSys
encoded per second, and its latencies.

What to write down for each run: whether it showed; how the delay feels when
you turn your head (none, slight, the picture swims); anything odd: floor too
high or low, one eye dark, stutter, the picture breaking up. Paste back the
summaries, `cat build-xrspike/runs/*-summary.txt`.

## When it does not show

- the app's log: `build-xrspike/runs/<run>.log`
- OXRSys's state: `~/Library/Application Support/OXRSys/runtime_status.json`
  (`last_error`, `last_disconnect_reason`) and its log files in the same folder
- the headset:
  `adb logcat -v time -s 'OXRSys-Android:*' 'OXRSys-Network:*' 'OXRSys-Decoder:*' 'OXRSys-Tracking:*'`
- more from Qt's loader: `XR_LOADER_DEBUG=all spike/oxrsys/run.sh ...`
