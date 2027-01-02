---
layout: docs
title: VR
permalink: /docs/manual/vr/
---

A Clayground 3D scene can be shown in a VR headset and walked through with its
controllers. The headset it is made for is the Meta Quest 3, where the app runs
by itself, without a computer. Start on this page; it links to the ones that
go deeper.

> **Status.** The example room, its movement, the comfort settings and the
> examples below were tried on a Quest 3, over the cable. Where the settings
> stand in front of you and the choice of your height have changed since then,
> and nobody has seen those changes in a headset yet. What else is still open is
> said where it is described.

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
| the simulator | Qt 6.11.3 for macOS, Meta XR Simulator |
| a Quest 3 | Qt 6.11.3 for macOS and for Android, Java 21, the Android SDK and NDK, a headset in developer mode |

With that in place:

```bash
./build/bin/xr_room.app/Contents/MacOS/xr_room --xr     # the simulator
tools/quest-run/quest-run xr_room                       # the Quest 3
```

The second line builds the app, signs it, installs it, starts it and shows its
log. `tools/quest-run/quest-run xr_cad` does the same for the second example, a
[CAD file you walk around](../cad-files/#a-cad-file-in-the-headset).

`examples/xr-hall` is an exhibition hall of 26 x 18 m with columns, a gallery you
take the stairs up to, and six exhibits with their names on. A on the right
controller goes to the next exhibit, B back to the entrance; in the window it is N.
It shows two things for a scene of your own: columns and lamps drawn
[instanced](https://doc.qt.io/qt-6/quick3d-instancing.html), and a shader whose
colours are right on a Quest and in the simulator.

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
| grip, either controller | switches that hand's laser pointer on and off |

The stick walk stops before walls, goes up and down ramps and low steps, and
does not go over a high edge. While it moves you, a grid that stands still
covers the edge of the view, because being moved without walking is what makes
people sick. [VR Movement](../vr-movement/) has the distances, speeds and
limits, and says how to use the same movement without `XrScene`.

## Showing what you mean

Press the grip, the button under your middle finger, and a beam goes from that
hand to a dot on what you point at. Another press puts it away, and a press of
the other hand's grip moves it over. The dot is as large 30 m away as it is
near by. The pointer is off whenever the app starts.

- **You can do everything else meanwhile**: walk, turn, teleport and open the
  settings. While the settings are open they alone can be pointed at; the beam
  is back afterwards.
- **While you walk by stick** the main hand also says where you go. To point
  elsewhere, use the other hand, or set *Walk where* to *I look*.
- **With the look *Monitor*** you point at the screen or at the dark room around it. The
  dot is where you see it: on the picture, or on the thing in the room. Behind
  the screen there is none.
- **On a part of a [CAD file](../cad-files/#pointing-at-a-part)** its name stands
  beside the dot, with its tag and the part it lies in. Not while the look *Monitor*
  shows a walk.
- **When there is no dot**, the beam meets nothing: it goes through whatever is
  not `pickable: true`, except a [CAD file](../cad-files/#pointing-at-a-part), and ends after
  10 m.
- **Others see your beam** in a [session](../session/#showing-what-you-mean) of the
  Dojo. Somebody you meet in an app's own scene, as in `examples/xr-meet`, does not.

An app can read the place and the object, and can switch the pointer or give it
another button: [XR Plugin](../../plugins/xr/#a-laser-pointer).

> **Status.** Used on a Quest 3, in a session with a Mac.

## Your voice

`examples/xr-voice` records what you say while you hold B on the right
controller, and plays it to you when you let go. A plays a sound file.

```bash
tools/quest-run/quest-run xr_voice                              # an app of its own
tools/quest-run/quest-run --sbx examples/xr-voice/Sandbox.qml   # in Clayground Live Preview
./build/bin/clayliveloader --sbx examples/xr-voice/Sandbox.qml  # on the Mac: hold the space bar
```

- **The first press asks.** The headset wants to know whether the app may use the
  microphone; the next press records. If you say no, everything else works.
- **You see that it records**: a red dot and the word *Recording* at the lower edge
  of your view, in every `XrScene`, while a `SpeechRecorder` has the microphone open.
- **With the headset's volume at 0** a voice plays and you hear nothing. A line in the
  same place says so.
- **The log**, which `quest-run` prints, has a line for each recording and each
  playback: how long, how loud, whether it reached its end, and the headset's volume.

For a scene of your own see [Sound Plugin](../../plugins/sound/#recording-and-playing-speech).

> **Status.** Built for the Quest and run in a window with a file in place of the
> microphone. Nobody has tried this example in a headset yet. The microphone of a Quest 3 was
> used to [ask an agent](../session/#asking-an-agent-together).

## Leaving notes in a scene

Something is too low, a part is missing, a label is wrong: point at the place and
leave a note there. It is there again when you come back.

An app has this when it names its scene, `examples/xr-room` for one; so do the two
ways to [edit a scene while you stand in it](#editing-a-scene-while-you-stand-in-it).

1. Press the menu button on the left controller and pick *Take notes*. The
   settings close, and an amber beam comes from your main hand.
2. Point at the place and pull the trigger. A page opens in front of you.
3. Pick a phrase, such as *too low*: that is the whole note, and it is left. Or
   type a text with the beam and the trigger, and pick *Leave it here*.

The note stands there as a small amber mark. Its text shows within two and a half
metres of you, or when you point at the mark; from 20 m the mark is still to be
seen. The menu button and *Stop taking notes* put all of it away. Nothing of the
notes is drawn then, and the controllers do what they did before.

- **Change a note**: pull the trigger on its mark or its text. Another phrase takes
  the place of a phrase at once; a text is changed with the keyboard, where a pull
  into the text says where to go on.
- **Delete a note**: open it, *Delete this note*.
- **Delete all of them**: the small button *Delete all …* at the bottom of any open
  note asks first and says how many there are.
- **The keyboard** has umlauts on every headset, and *y* and *z* the German way when the
  app sets `Qt.uiLanguage` to German, or sets none and the headset is in German. A text
  has up to 200 letters.
- **A note stays at its place**, also when the thing it is about moves or is taken
  out. Opened, it says what it was about, if the app gave that thing a name.
- **The other hand**: its first pull only brings the beam over, so that you see where
  it points. So does its grip.
- **With the look *Monitor*** you leave and open notes on the picture as well. The walk
  ends when the page opens.
- **The menu button while a note is open** shows the settings; the note is back
  afterwards, with what you had typed.

### Reading them on the computer

```bash
tools/quest-run/quest-run xr_room --notes
```

This copies the notes from the headset and says where they are. Nothing is built or
started, and the headset keeps its own. Each scene has one file, plain JSON with the
text, the place, the name of the thing and the time of each note. For a sandbox it is
`quest-run --sbx path/Sandbox.qml --notes`; notes left through the Dojo are on the Mac
already, and its log says where. In a [session](../session/#leaving-notes-for-each-other)
everybody sees and changes them, and they stay with whoever shares the scene.

Notes belong to one scene. An app gives its scenes names; a sandbox is known by where
its file lies on your computer, so it keeps its notes while you change it, and the same
sandbox in another checkout has its own. Removing the app from the headset deletes them.

In an app of your own it is one line, `notes.scene: "hall"`:
[XR Plugin](../../plugins/xr/#notes-in-the-scene).

> **Status.** Used on a Quest 3, in a session with a Mac.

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
| My height | **as I am**, raised | `raised` |
| Raised by | 0 to 120 cm, there while raised | `raisedBy` |

*Monitor* covers nothing: you stand still while the stick walks, and watch the
walk on a flat screen in front of you. *Cover the edge* set to *Off* switches
the grid, the black and the monitor off.

*As I am* puts the scene's ground where the real floor is, whether you stand or
sit. *Raised* lets you look from higher up, for instance to see from a standing
height while you sit: the ground is then below the real floor. Picking it while
you sit measures how much that takes, and minus and plus change it. The app does
not ask about this on its first start.

Three presets set several of these at once:

| Preset | What it decides |
|---|---|
| Comfortable | teleport only, turning in steps |
| Default | stick and teleport, turning in steps, fixed speed, the edge covered at *high* |
| Advanced | stick and teleport, smooth turning, speed by stick |

Picking a preset also puts the step, the speed and the two cover settings back
to their defaults where it does not decide them. The way to walk, the main hand
and your height stay as they are.

An app sets what a person starts with, for example `comfort.turnAngle: 30` in
the `XrScene`; what the person chose wins over it. More is on
[XR Plugin](../../plugins/xr/#comfort-settings).

## Two people in one scene

`examples/xr-meet` is a place where two people in headsets meet. Each sees the
other's head and hands as simple shapes, moving as they move. Both headsets have
to be on the same Wi-Fi.

1. Install the app on both, one after the other on the cable:

   ```bash
   tools/quest-run/quest-run xr_meet
   ```

   Ctrl+C and the cable out: the app stays installed and starts from the
   headset's library, under *Unknown Sources*. People without developer mode get
   it through [a release channel](../vr-quest-testers/).
2. One picks *Open a room*. The board then says which number the room has.
3. The other one picks *Join Room 43*, or whatever the number is, on theirs.

You start 2.4 m apart, looking at each other over a table. A on the right
controller brings the board back, to leave. More than two are not let in, and
neither is another app; anybody on the Wi-Fi who has this app can join an open
room, though. If you are both in the same real room, keep apart there: the scene
does not know where the other headset really is.

**When no room is found.** Some Wi-Fi access points hold back what the search
sends. *Join by number* asks the other headset directly. If that finds nothing
either, the access point keeps its devices apart, as guest networks often do;
use another Wi-Fi.

**What you see of the other one** is a few hundredths of a second old. That much
is needed to show it evenly, and it grows with a bad Wi-Fi. A message that gets
lost does not show. After half a second without any, a hand stands still and then
glides to where it is; after a whole second the other one turns pale, and when
they are gone their shapes go too.

### Trying it alone

The Mac can be the other one. Started in a window, the app shows the same place
and is moved with the keyboard, and with `--made-up` it is somebody who walks in a
circle and waves:

```bash
./build/bin/xr_meet.app/Contents/MacOS/xr_meet --host --made-up
tools/quest-run/quest-run xr_meet -- --join --measure      # the headset
```

The headset's log then has a line every five seconds:

```
xr-meet: 60 poses a second, shown 41 ms behind, longest wait 22 ms, 0 gaps, 72 pictures a second, round trip 2 ms; ...
```

With `--measure` it also says how far the shown hand is from where the made-up
one was, which only works with `--made-up` on the other side. Two people get the
line as well, without that part. `--xr` in place of `quest-run` starts the app in
Meta's simulator.

### In an app of your own

Sending is a line per frame, and `StateInterpolator` shows what arrives evenly;
[Multiplayer Games](../multiplayer/) explains both. Three things are particular
to a headset, and the example has them in one file each:

- **Where the person is** comes from `locomotion.headScenePosition()` and, for
  the hands, from the place of `locomotion.origin`; not from `head`. While the
  still screen shows a walk, the headset is where the walk began and the person is
  on the way (`Headset.qml`).
- **Rotations** are blended number by number. A rotation can be written in two
  ways, and the sender has to stay with the one it used last, or a head turns
  the long way around (`poses.js`).
- **Nothing to type.** `LanRooms` finds the open rooms; on the Quest that needs
  the permission in `CMakeLists.txt` (`Meeting.qml`).

> **Status.** One Quest 3 found a room that a Mac had opened on the same Wi-Fi,
> joined it by itself and showed the made-up person, with 60 to 72 poses a second
> in one run. Nobody has met in this example with two headsets yet.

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
   builds and signs the app and needs no headset. Clayground's CI builds the
   VR examples for Android too; it does not start them.

None of these tells you whether moving feels right, whether the picture is right
for both eyes, or how fast the Quest draws it. For the first, `xr-room` has a
[comfort check](../vr-quest-setup/#claygrounds-example-room) of two minutes that
ends in a mark from 0 to 10.

## Editing a scene while you stand in it

You save the file, and the scene changes around you. There are two ways: use the
[Dojo](#in-the-dojo-on-a-mac) for quick work at the Mac, and
[`quest-run --sbx`](#on-the-quest-itself) to see the scene as the Quest itself
draws it, at its speed, or when OXRSys is not set up. Both take the same file
and treat you the same:

- **Which file.** The one that shows the scene in a window, with a `View3D`. A
  file that is an `XrScene` itself, like `Headset.qml` in the examples, is
  refused; use the `Sandbox.qml` beside it.
- **Where you start.** Under the sandbox's camera, looking its way: on the ground
  below it, or at height 0 when there is no `pickable` ground. What counts is
  where the camera is when the file is loaded; a map that moves it later comes too
  late.
- **After a save** you stand where you stood, in the scene and in your room, and
  face the same way, with the comfort settings you chose. A save with an error
  leaves the old scene standing until the next good one.
- **What you notice** you can [note at the place](#leaving-notes-in-a-scene); the
  notes stay across saves.
- **How you move** is `XrScene`'s: the sticks, the teleport and the comfort
  settings above. The sandbox's own keyboard control does not move you.

### On the Quest itself

With the headset on the cable, in developer mode, and the
[Android tools](../vr-quest-setup/) installed:

```bash
tools/quest-run/quest-run --sbx examples/xr-room/Sandbox.qml
```

This installs one app, *Clayground Live Preview*, and starts it. The app fetches the
sandbox from your computer and fetches what you change. Another sandbox is
another start of the command, with no new install.

- **What needs a new install.** Your sandbox's own QML and JS never do. A change in
  Clayground's own code does, whether it is C++, JS or QML, because all of it is
  built into the app. So does one in any plugin that has to be built; for your own,
  see the next point. The terminal and a board in the
  headset say so while you work. Ctrl+C and the same command again build and
  install it.
- **Plugins of your own.** A module of QML and JS only comes along when it lies in
  the sandbox's folder or is imported by a relative path, and it changes like the
  sandbox. A plugin that has to be built cannot get into the app yet: the board
  and the terminal name it and say why, and the last scene stays. Such a sandbox
  shows in the headset through the [Dojo](#in-the-dojo-on-a-mac), with
  `QML_IMPORT_PATH` set to the folder your plugin's build puts its modules in.
- **When the connection breaks** the last scene stays around you, and a board
  says that the computer does not answer. Plug the cable in again, and it goes on
  where it was. When the app itself ends, you start under the camera again.
- **Errors** show on the board, with file and line, and in the terminal, where
  the sandbox's `console.log` shows too.
- **What does not show:** the sandbox's 2D parts, as there is no window for them.
- **What does not come along:** a file named by a path outside the sandbox's
  folder, unless its folder is one that a QML file imports; a `.dwg` as such,
  so save a DXF beside it; and a changed shader of a 2D effect until you have
  made its `.qsb`. The Dojo does the last two for you.
- **What starts anew:** the sandbox's own state, except what it declares in
  `SceneState` parts. A lab that carries its state by itself starts anew here.
- `Clayground.Ai` is not part of the app.

#### What is copied to the headset, and who can reach it

The sandbox's folder is copied, with the folders its files import by a relative
path. The terminal says how many files and megabytes that is before they go.
Hidden files stay here, and so does a link that points out of the folder.

A sandbox that is in no git checkout is refused, so that one in your downloads
does not take the whole folder along, and so are more than 500 files or 50 MB.
`--send-anyway` lifts that for one run.

The app keeps the version it shows and deletes older ones. The last one stays on
the headset until the next start. To take it off, remove the app:

```bash
adb uninstall org.clayground.xr_live_preview
```

Your computer opens nothing to the network. The files are served to itself only,
at 127.0.0.1, and `adb` carries them to the headset; only the app this command
started gets an answer. That app runs whatever it is sent, so it is for you
alone, and `quest-upload` refuses it.

`--wifi` works here too, once the cable has been in: `adb` then carries the files
over Wi-Fi. That opens the headset, not your computer. The headset takes `adb`
connections from the network, only from computers you allowed, and what goes over
is not encrypted. `adb usb` or a restart of the headset switches it off.

> **Status.** On a Quest 3 on the cable, a changed colour, a save with an error
> and its repair showed one to two seconds after the save, and the person stayed
> in place. What the headset says when the cable comes out or when the app has to
> be installed again, and `--wifi`, have not been tried on one yet.

### In the Dojo on a Mac

The Dojo itself runs on the Mac and sends the picture to the headset:

```bash
./build/bin/claydojo --xr --sbx examples/xr-room/Sandbox.qml
```

This is an optional way to work. Qt does not support macOS as a VR platform, and
no app you ship needs any of it: on the Quest an app runs by itself.

- **After a change in Clayground's own code** build it and start the Dojo again.
  When a plugin given with `--dynplugin` was built, the Dojo restarts the loader
  by itself. Either way you start under the camera again.
- **What stays in the window** on the Mac: the sandbox's 2D parts, such as a help
  text, buttons, or a sky painted behind a transparent view. A line at the bottom
  says where the 3D scene is.
- **Effects** of an `ExtendedSceneEnvironment` were not tried in the headset.

Without a VR runtime the line says so, and the sandbox shows and reloads in the
window as it does without `--xr`.

#### Through OXRSys to a Quest 3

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
- **AI on the Quest.** `Clayground.Ai` is left out of Android builds.
- **Talking to each other.** Two people in one scene see each other's head and
  hands; nothing carries their voices. An app can record and play
  [speech](#your-voice), and sends it nowhere by itself.
- **The monitor before Qt 6.11.** The panel does not offer it there, and a
  stored *Monitor* is the still grid.
- **`ClayWorld3d` in an app for the headset.** It has a window of its own, and
  its gravity is meant for metres. A physics world in an `XrScene` needs a gravity
  of 981. [Editing a scene in the headset](#editing-a-scene-while-you-stand-in-it)
  does show such a world, one unit a centimetre.
- **Hand tracking and the camera's view of the real room.** `XrScene` is used
  with the controllers and has nothing for either.
- **Hot reload in an app of your own on the Quest.** Your app needs a new build for
  every change. Its scene can be [edited in the headset](#on-the-quest-itself)
  through the app Clayground has for that.

Qt calls its VR module a preview and may still change it. The module needs Qt
Quick 3D, which is under the GPL.

## Where to go next

- [Working on a Scene Together](../session/) - a friend sees every save of yours,
  in the headset or at a window
- [VR Setup on a Mac](../vr-quest-setup/) - the tools, the simulator, one
  command to the Quest
- [VR Movement](../vr-movement/) - how the movement works and what can be set
- [Multiplayer Games](../multiplayer/) - what to send, and how to show it
- [XR Plugin](../../plugins/xr/) - the types, a panel of your own, lines and
  labels
- [CAD Files](../cad-files/#a-cad-file-in-the-headset) - a CAD file to walk
  around
- [Quest Apps for Testers](../vr-quest-testers/) - your app on other people's
  headsets
