# Spike: ten questions about VR on the Quest 3 (#671)

Throwaway. This folder is not part of the clayground build and nothing in
clayground uses it. It holds one probe app, `xr_probe`, whose scenes each
answer one or more of the questions of #671, a script that builds and runs
it on the Mac (desktop window, Meta's XR Simulator, OXRSys) and on the Quest
3, and the steps for the runs only the headset can give. The answers are on
the answers page of #671 (`mgc/groundwork/vr-quest-answers-2026-12-19.md`,
"The ten questions of #671").

`Clayground.Canvas3D` is compiled into the app from `plugins/clay_canvas3d`
as a static QML module of the same URI. That keeps the Quest build to the 3D
types the questions need; a Quest build of the whole of clayground is #672's.

| Scene | Questions | What it shows |
|---|---|---|
| `card` | 1, 2 | `LineBatch3D` (pixel and world width, flat), `LabelBatch3D` (screen and world size), `Box3D`, `Poly3D`, `StaticVoxelMap`, each beside small white spheres of Qt's own material at points the shape must touch |
| `scale` | 3 | a 1 m cube 2 m ahead, a 1.6 m pole, a 1 m floor grid, and a box dropped from 2 m every 3 s, its fall timed; built in `--unit` units per metre |
| `comfort` | 4 | the room of `examples/locomotion` with the comfort shell held open, fully narrowed (clayground's blended shell) or as an opaque shell that writes depth, optionally behind a wall of pixel work (`burn`) |
| `walls` | 5 | a scripted 45° walk into a wall and on to a pillar, by `Locomotion3D`'s rays or by Qt's `CharacterController` |
| `voxel` | 6 | one `StaticVoxelMap` around the viewer, 96 x 24 x 96 voxels of 10 cm by default (`n`) |
| `mesh` | 6 | a sphere of 200,704 triangles 2 m ahead (`tris`, `copies`) |
| `remote/Remote.qml` | 9 | a scene served over HTTP: two `Box3D` from a second file beside it and a label |

Once a second the app writes one `xrprobe: stats` line (frame rate, frame,
render, prepare and sync times, GPU time where Qt has one, draw calls,
vertices) with the scene's status, and in XR shows the same on a panel.

## Running it

    spike/xr671/run.sh build mac       # the macOS app, build-xr671/mac
    spike/xr671/run.sh build quest     # the signed Quest apk, build-xr671/xr_probe-quest.apk
    spike/xr671/run.sh desk <scene> [args]     # a window of one eye's size; GPU time
    SHOTS="8" spike/xr671/run.sh sim <scene> [args]   # Meta's simulator, a picture at 8 s
    spike/xr671/run.sh oxrsys <scene> [args]   # through OXRSys over USB
    spike/xr671/run.sh quest <scene> [args]    # on the headset (installs once)
    spike/xr671/headset.sh                     # every headset run in one go

Arguments: `--seconds`, `--param key=value`, `--backend vulkan|opengl|metal`,
`--unit`, `--origin-scale`, `--url`. Logs, pictures and summaries land in
`build-xr671/runs/` (gitignored). The simulator's picture is of its window
only (`winid.swift` finds it), never of the rest of the screen; it shows the
left eye, the simulator's default "Viewport". `imgdiff.swift` compares two
pictures pixel by pixel.

The Quest build needs Java 21 and takes it from Homebrew's `openjdk@21`
(`QUEST_JAVA_HOME`), not from `JAVA_HOME`: a shell's own Java 11 there made
Gradle refuse to run. The apk is signed with a throwaway key in
`build-xr671/keys/`, never a store key.

## What ran on 21 Dec (Mac, Qt 6.11.1, Meta XR Simulator 207.1, no headset)

- **1** `sim card`: the scene shows in the simulator, 72 fps, multiview on,
  Metal; OXRSys (`oxrsys card`, no headset) starts it at 72 fps too.
- **2** `sim card`, left eye: every shape touches its markers. With
  `QT_QUICK3D_XR_DISABLE_MULTIVIEW=1` the left eye's picture is the same to
  the pixel outside the stats panel (0 of 1,451,584 pixels differ). The
  right eye is not in a picture: the simulator chooses the eye in its window
  only. Side finding: `LabelBatch3D` with a declarative `labels:` list draws
  nothing, also in clayground's own build; `setLabels()` draws.
- **3** `sim scale`: a 2 m fall takes 0.625 s (free fall: 0.64 s) in a
  centimetre scene with gravity 981 and in a metre scene with the
  `XrOrigin` scaled by 0.01; with the content scaled by 100, or with
  ClayWorld3d's gravity of 9.81 in a centimetre scene, the box falls 0.39 m
  in 2.8 s. The scaled origin needs its camera's clip planes scaled too:
  with `clipNear: 5` everything nearer than 5 m was cut.
- **4** `desk comfort`, GPU per frame: open 1.13 ms, blended shell 1.42 ms,
  opaque shell 0.76 ms; with `burn=300`: 9.25, 9.49 and 4.95 ms. In the
  simulator the hole sits about 100 of 1226 pixels further right in the
  left eye at a radius of 20 cm than at 2 m.
- **5** `desk walls`, `sim walls`: rays and the character controller both
  stop 25 cm before the wall, slide along it and stop 25 cm before the
  pillar, to the centimetre; rays through `XrView.rayPick` the same.
- **6** `desk` GPU per frame, a 3024x2036 window: card 0.93 ms, voxel world
  (221,184 voxels) 1.11 ms, 1,769,472 voxels 1.46 ms, mesh (200,704
  triangles) 1.00 ms, five meshes 2.06 ms; in the simulator voxel and mesh
  hold 72 fps.
- **9** `desk card --url http://127.0.0.1:8671/Remote.qml`: the probe fetched
  `Remote.qml`, `qmldir` and `RemoteBlock.qml` and drew them with the
  compiled-in `Clayground.Canvas3D`.

## The look (the owner's)

Headset on the cable, developer mode on, the OXRSys client installed (#698).
`adb` on `PATH`:

    export PATH="/opt/homebrew/share/android-commandlinetools/platform-tools:$PATH"

**Through OXRSys, nothing installed** (start OXRSys on the headset first,
Library > Unknown Sources):

1. `spike/xr671/run.sh oxrsys card --seconds 120` - with both eyes open,
   and then each eye closed in turn: does every line end, label and corner
   sit on its white sphere, in both eyes? Does anything look doubled or at a
   different depth than its spheres?
2. `spike/xr671/run.sh oxrsys comfort --seconds 60 --param only=blend --param radius=20`,
   then the same with `radius=200`: at which distance does the edge of the
   narrowed view seem to be, and which of the two is more comfortable?

**Standalone on the Quest** (installs the probe, `org.clayground.xrprobe`;
`adb uninstall org.clayground.xrprobe` removes it):

3. `spike/xr671/headset.sh` - about 8 minutes, ten runs of 30 s; with the
   headset on, look at the first run (the test card, as in 1); the others
   only need it on, or start with `--awake` to run it off the face. Paste
   back what it prints at the end.

## When it does not show

- the app's log: `build-xr671/runs/<run>.log`; on the headset also
  `<run>-all.log` (the whole logcat)
- OXRSys: `~/Library/Application Support/OXRSys/runtime_status.json`
- the simulator: `~/Library/Application Support/MetaXR/MetaXrSimulator/logs/`
