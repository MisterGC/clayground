# Changelog

All notable changes to Clayground are documented in this file. The format
follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions are
calendar-style (`VERSION` at the repository root). Releases up to 2026.7 are
described on their [GitHub release pages](https://github.com/MisterGC/clayground/releases).

## [2026.16] - 2026-12-12

### Added

- **A 2D world can be told which of its entities it keeps across a reload.** A game that uses `objectName` as a type tag - every enemy named `"enemy"` - sets `entityKey` on its `ClayWorld2d` to another property, one whose value differs per entity, and the world files each entity's state under that value instead of keeping only the first of a name. An entity that should start where its code puts it after every reload sets `keepState: false`. Both rules, and the wait below, live in `ClayWorldBase`, so the 3D world gets the same ones. ([#657](https://github.com/MisterGC/clayground/issues/657))
- **The entities of a 3D world are where they were after a reload.** A `ClayWorld3d` keeps every entity in its `root` that has an `objectName` and moves - a dynamic body with its place, rotation and velocity, a kinematic body with its kinematic pose, a character controller with its place and rotation - across a reload and an edit of the file, with no code in the game; static bodies stand where the new code puts them. The rules of the 2D world hold: `entityKey`, `keepState: false`, and a state that waits `stateWaitMs` for an entity the map or the game creates later. Qt Quick 3D has no way to read a body's velocity, so the world measures it from the last two frames of its physics world: in the reload test every ball came back within 0.01 % of its speed. An entity loaded from an SVG map into a 3D world is now named after its element's id, as in a 2D world. Not kept: a character controller's fall speed, sleep, contacts in progress, joints, and the run to the frame, since the 3D physics world cannot be stepped. ([#661](https://github.com/MisterGC/clayground/issues/661))
- **A 3D scene's camera looks where it looked after a reload.** The free camera of a `ClayWorld3d` comes back with its place and direction across a reload, an edit of the file and a restart, kept in the world's own part; `keepCameraState: false` lets it start where the code puts it, and a camera that follows an object comes back with that object. An `OrbitCamera3D` given a `stateName` keeps its pivot, yaw, pitch and distance - the pose it was gliding to - and is there at once after the reload; without a name it starts fresh. Any other camera is kept by a `SceneState` part of its own, and the manual's new section "A 3D scene keeps its camera" shows one for a plain `PerspectiveCamera`. The neoncity example keeps its fly camera and its display toggles that way instead of a hand-written `viewState()`. ([#662](https://github.com/MisterGC/clayground/issues/662))
- **A CAD file can be read into a scene.** The new module `Clayground.Cad` reads a DXF file - the text format every CAD program writes and every DWG converter produces - with `CadFile`: meshes as triangles, and lines, polylines with arc segments, arcs and circles as straight pieces to a tolerance, each with its layer and its colour, also when the colour comes from the layer. It reports the file's unit and extents, and counts every entity type it does not read by name, such as texts and blocks, instead of leaving them out silently. Positions are made relative to the centre of the file, so a site plan in survey coordinates keeps its small details. The module needs no Qt Quick, so an app that only reads a file stays clear of Qt's GPL module Qt Quick 3D. The manual has a new page "CAD Files". ([#663](https://github.com/MisterGC/clayground/issues/663))
- **A CAD file shows in a 3D scene.** `CadView3D` from the new module `Clayground.Cad3d` draws what a `CadFile` read: the meshes of each layer as one solid shape, lit by the scene and shaded smooth up to a crease angle, in the colour of their layer or entity, and the line work of each layer as lines - at most two draw calls per layer however many shapes it holds. The file is drawn at the size its unit says, one world unit per metre, or at a scale you set, with Z or Y up; its layers can be listed and switched on and off from QML, and `frame()` brings the whole file into the picture of an `OrbitCamera3D` or any other camera. A file of 200,000 triangles shows within 0.15 s after it is named and draws in about 1.2 ms of GPU time a frame on the Mac it was measured on. The module is apart from `Clayground.Cad`, so an app that only reads a file still links no Qt Quick 3D. The manual page "CAD Files" has a new section on it. ([#664](https://github.com/MisterGC/clayground/issues/664))
- **The Dojo shows a DWG file and follows it when it is saved.** A `CadFile` whose source is a `.dwg` is converted to DXF by the program you name in the environment variable `CLAY_DWG_CONVERTER` - LibreDWG's `dwg2dxf`, for example - into the sandbox's `.clay/cad/`, and the `.dwg` is watched wherever it lies: saving it again, in place or the way CAD programs do, converts it and reloads the sandbox without restarting the loader, and a `.dwg` that is not there yet is shown as soon as it arrives. A sandbox cannot name the program; only the environment the Dojo was started in does, a program is looked up in the absolute folders of the `PATH` only, and the file names stand only as whole arguments of the converter's command line, never inside one. Without the setting, or when the converter fails, the `CadFile` and the Dojo's diagnostics say why. Clayground never links, bundles or downloads a converter, and outside the Dojo a `.dwg` stays an error. The manual page "CAD Files" has a new section "A DWG file in the Dojo". ([#665](https://github.com/MisterGC/clayground/issues/665))
- **An example shows a CAD file in a scene.** `examples/cad` shows a small pavilion, a drawing written for the example, with a list that switches its layers on and off and a slider that draws it from an eighth to eight times its real size beside a figure 1.8 m tall; it also names what the file holds that is not read. The manual page "CAD Files" now starts with the example and a list of what is shown and what is not, and says that the DWG converter is a separate program under its own licence, which an app built with Clayground never contains. The features page has a section on CAD files. ([#666](https://github.com/MisterGC/clayground/issues/666))
- **The Dojo watches a folder outside the sandbox's own.** `--watch <dir>` reloads the sandbox when a file in that folder is written or changed - a game's `../sound/`, say - without putting the folder on the QML import path, and the built-in noise rules keep a `.DS_Store` there from reloading. ([#461](https://github.com/MisterGC/clayground/issues/461))
- **A viewer can be moved through a 3D scene by teleport, turns and stick walking, with no VR needed to test it.** `Locomotion3D` from `Clayground.Canvas3D` moves the node that carries the camera from stick, head and hand values: a teleport aimed with an arc from the hand, shown with a landing marker, allowed only on ground facing up and done with a 150 ms fade; turning in steps of 45 degrees (30 or 90 if set) or smoothly; walking by stick at a fixed 1.4 m/s in the direction of the hand or the head, starting and stopping at once, stopping 25 cm short of a wall, going up and down ramps and steps of up to 30 cm and never falling off a higher edge; and a height setting for seated use. Where the head is inside the room counts, so a turn pivots around the head and a teleport puts the head on the marker. The type imports nothing from Qt's VR module, so a test can feed it made-up values and the example `locomotion` walks a small room with the keyboard or a gamepad. The manual has a new page "VR Movement". ([#668](https://github.com/MisterGC/clayground/issues/668))
- **A 3D scene shows in a VR headset, and you move through it with the controllers.** Put the scene inside `XrScene` from the new module `Clayground.Xr`: walking in the real room moves you one to one, the left stick walks at 1 m/s with the edge of the view covered by a still grid, and the right stick turns by 45 degrees when pushed sideways and aims a teleport when pushed forward. The same scene file also shows in an ordinary window. The module is built only when Qt has its VR module, which Qt still calls a preview; without it everything builds as before. It was run in Meta's simulator on a Mac and has not been checked in a headset yet. The new example `xr-room` is a room with a ramp and a few loose boxes to try it in. ([#672](https://github.com/MisterGC/clayground/issues/672))
- **A CAD file can be walked around in a VR headset, at a scale you choose.** The new example `xr-cad` puts a CAD file on a table, or on the floor once it is too large for one; you walk and teleport around it, and the controllers' buttons step through the scales of drawings from 1 : 1000 to 1000 : 1, as far as the file stays between 5 cm and 60 m. The scale and the size it gives are written above the left controller. The example comes with a small pulley made for it, and its script `show.sh` shows a DXF or DWG file of your own in a window, in Meta's simulator or on the Quest 3, without copying it into the repository. It was run in Meta's simulator on a Mac and has not been checked in a headset yet. The manual page "CAD Files" has a new section on it. ([#674](https://github.com/MisterGC/clayground/issues/674))
- **An app builds for the Meta Quest with one option.** `QUEST` in the `clay_app()` call gives the Android build Meta's VR manifest and the Android level its store asks for, and `APP_ID` sets the app's id. The manual page "VR Setup on a Mac" has the steps from the build to the headset. ([#672](https://github.com/MisterGC/clayground/issues/672))
- **One command brings an app onto the Quest and shows its log.** `tools/quest-run/quest-run xr_room` builds the app, rebuilding only what changed, signs it with a development key of your own, installs it on the headset, starts it and prints the app's log lines until you press Ctrl+C or close the app. With `--wifi` it does so without the cable, after one run with it. At the end it says whether it went well, on which headset, with which build and where the full log is, as text or with `--json`; with no headset connected it says so and exits with an error. Any `clay_app()` with `QUEST` works, also one in a project of your own. Installing, starting and the log have not been checked with a headset yet. The manual page "VR Setup on a Mac" describes it. ([#699](https://github.com/MisterGC/clayground/issues/699))
- **A Quest app can go to testers through a private release channel of Meta's store.** `tools/quest-run/quest-upload xr_room` builds the app, signs it with your release key, checks it against the packaging requirements Meta applies to every upload and uploads it to the channel *alpha*, or another private one, for the people you invited; `--dry-run` does everything but the upload. The key, its password and the app secret stay outside the repository, the two secrets in the Mac's Keychain or in the environment. `APP_NAME` in the `clay_app()` call is the name people see in the headset, and every upload gets a version code of its own. The new manual page "Quest Apps for Testers" has the steps from registering the app to the invite, which of them cannot be undone, and what Meta asks for on the way. No app has been registered or uploaded with it yet, and no tester has installed one. ([#701](https://github.com/MisterGC/clayground/issues/701))
- **While the viewer is moved by stick, the edge of the view is covered, to keep motion sickness down.** `ComfortVignette3D` from `Clayground.Canvas3D` goes inside the camera: at rest it covers nothing; while a stick walk or a smooth turn moves the viewer, a dark edge closes in, the hole in the middle shrinking by how fast the viewer moves, and when the movement stops it opens again within 0.3 s. Real walking, step turns and teleports are not narrowed. The strength is off, low, medium (the default) or high - at full speed the hole ends 55, 45 or 35 degrees off the centre of the view - and a second look draws a faint grid in place of black that stands still in the room the person stands in. `Locomotion3D` now tells how fast it moves and turns the viewer (`speed`, `turnRate`), and in the example `locomotion` N changes the strength and L the look. The manual page "VR Movement" has a new section on it. ([#669](https://github.com/MisterGC/clayground/issues/669))
- **In the headset, each person chooses how they are moved.** An app shown by `XrScene` asks on its first start, and the menu button on the left controller brings the settings up later, on a panel used with the controller's ray and trigger. One switch picks a preset: "Comfortable" only teleports and turns in steps, "Default" also walks by stick with the edge of the view covered, and "Advanced" turns smoothly, walks at a speed set by the stick and may leave the edge uncovered. Each choice can also be made by itself: the turning angle, how much of the edge is covered and with what, walking where the hand points or the head looks, the main hand, and being raised above your own height, for instance to see from a standing height while you sit. The choices are stored and hold on the next start. `examples/xr-room` has a two-minute comfort check that ends in a mark from 0 to 10, to compare two presets. It was run in Meta's simulator on a Mac and has not been checked in a headset yet. ([#673](https://github.com/MisterGC/clayground/issues/673))
- **You can walk through a VR scene on a still screen.** For those whom a covered edge does not help enough, the comfort settings offer "Monitor" beside the still grid and black: while the stick walks, you stand still and a flat screen a metre ahead shows the walk, with the room around it still and darkened. When you let the stick go, you stand where the walk ended. Teleport, turns and real steps work as before, and a real step taken meanwhile ends at a wall you could not see. It needs Qt 6.11; with 6.10 the look is the still grid. An app sets the screen's size and distance with `monitorWidth` and `monitorDistance` on `XrScene`. It was run in Meta's simulator on a Mac and has not been checked in a headset yet. ([#706](https://github.com/MisterGC/clayground/issues/706))
- **A scene can be edited while you stand in it.** `claydojo --xr --sbx Sandbox.qml` shows the sandbox's 3D scene in a VR headset: you save the file, the scene changes around you, and you stand where you stood, in the scene and in your room. A save with an error leaves the old scene standing. Any sandbox with a `View3D` works as it is, moved through with `XrScene`'s controls and comfort settings; its 2D parts stay in the window, which says where the scene is. It goes through whichever VR runtime is active on the Mac, Meta's simulator for example, or through OXRSys to a Quest 3 on the cable. This is an optional way to develop that Qt does not support on macOS, and no app needs it; without `--xr`, or without a VR runtime, the Dojo works as before. It was run in Meta's simulator and through OXRSys without a headset, and has not been seen in a headset yet. The manual page "VR" has a new section on it. ([#700](https://github.com/MisterGC/clayground/issues/700))
- **A scene can be edited on the Quest itself while you stand in it.** `tools/quest-run/quest-run --sbx Sandbox.qml` shows the sandbox in the headset, drawn by the Quest, and every save on your computer changes the scene around you: you keep your place, your direction and your comfort settings. A save with an error, or a cable that comes out, leaves the last good scene standing. One app does this for every sandbox; your sandbox's own QML and JS never need a new install, a change in Clayground's own code does, and the terminal and the headset say when. A plugin of your own that has to be built cannot get into the app yet; it is named when a sandbox imports it. The files go over the cable, and your computer opens nothing to the network. A sandbox outside a git checkout, or one of more than 500 files or 50 MB, is not copied unless you ask for it. Not yet run on a headset. ([#676](https://github.com/MisterGC/clayground/issues/676))
- **Two people in VR headsets can meet in one scene.** The new example `xr-meet` shows each of them the other's head and hands as simple shapes that move as they move. Both have to be on the same Wi-Fi: one opens a room, the other finds it on a board and joins with a click, and they start face to face, 2.4 m apart. The other one is shown about 40 ms late, which is what it takes to show them evenly; a message that gets lost is not seen, and after an outage a hand glides to where it is instead of jumping there. When one leaves, their shapes go. On your own you can meet a made-up person in a window on the Mac, and the log then says how true they are shown. Two apps met on one Mac, one of them in Meta's simulator; nobody has met in two headsets yet. The manual page "VR" has a new section on it. ([#702](https://github.com/MisterGC/clayground/issues/702))
- **A game finds the open networks on the same Wi-Fi, so nobody types a code.** `LanRooms` from `Clayground.Network` lists what other devices host there for the same app, each with its name and the code to join with. Where an access point holds the search back, one device can be asked directly by the last number of its address, and a host that cannot be found can say so. An open network lets in whoever asks on that Wi-Fi with the same `appId`; a `password` keeps people out. It is for desktop and mobile; a browser page cannot search. ([#702](https://github.com/MisterGC/clayground/issues/702))
- **Networking works in Android builds.** `Clayground.Network` was left out there because Android brings no OpenSSL; it now comes with Mbed TLS, built from source along with the app, and adds about 1.4 MB to a Quest package. A signaling server's certificate is checked against those the device trusts, as on the desktop. Every Android package carries the licence texts of Mbed TLS (Apache-2.0) and of the libraries it comes with, in `assets/licenses`. `ANDROID_PERMISSIONS` in the `clay_app()` call names what an app may do beyond using the network, which `LanRooms` needs to be found. It builds, and the same library passes the network tests on a Mac; it has not run on a headset yet. ([#702](https://github.com/MisterGC/clayground/issues/702))
- **The manual has one page to start VR from.** The new page "VR" says how to try a scene without a headset, what to set up for Meta's simulator and the Quest 3, how you move, what every comfort setting does, how to check a VR app before it goes into a headset, and what is not supported; it links to the pages on setup, movement and testers for the rest. The features page has a section on VR. Every pull request now also builds the VR examples for the Quest, so a change that breaks that build shows before it is merged. ([#675](https://github.com/MisterGC/clayground/issues/675))

### Changed

- **A saved entity state waits one second for its entity, no longer for the rest of the session.** An entity the game spawned minutes after a reload under a name from before it used to jump to the old place and raise `Clayground.restoring` in the middle of play, and the world kept listening to every entity that entered it. Now a state no entity took is dropped `stateWaitMs` (1000 ms by default) after the state came back or the map finished loading, whichever is later; an entity created afterwards starts at its own place, and the world stops listening. ([#657](https://github.com/MisterGC/clayground/issues/657))

### Fixed

- **Android apps build again.** The template `clay_app` used for Android dated from before Qt 6.6, and an app with its manifest no longer built. The files now come from the Qt you build with, and a folder named by `ANDROID_DIR`, which was ignored before, is used. `Clayground.Ai` is not part of Android builds: it would put llama.cpp into every app. ([#672](https://github.com/MisterGC/clayground/issues/672))
- **An Android app keeps what it stores.** An app built for Android carried no SQLite driver, so a `KeyValueStore`, or anything else kept through `QtQuick.LocalStorage`, could not store anything there. Every app built with `clay_app` now has the driver in its package. ([#673](https://github.com/MisterGC/clayground/issues/673))
- **Opening a network on a Mac no longer fails now and then.** With `signalingMode` set to `Local`, the host now and then got a port that another program on the Mac was already using, reached that program instead of itself and gave up with "WebSocket connection failed" - about once in 200 tries on a Mac with 85 such programs running. It now always gets a port of its own. ([#702](https://github.com/MisterGC/clayground/issues/702))
- **Picking and projecting work in more 3D scenes.** The Dojo's inspector and `clayrender` said "no View3D in this scene" when the `View3D` declared a property or a function of its own, as `voxelworld` and every `ClayWorld3d` do. ([#700](https://github.com/MisterGC/clayground/issues/700))
- **A 3D world stops while the Dojo is paused.** A `ClayWorld3d` kept simulating through a pause, so its bodies went on falling while a 2D world beside them stood still. Now its physics world stops while `Clayground.paused` is true and runs again with its own `running` value when the pause is lifted. Stepping by frames and slowing down still reach only the 2D world: the physics world of Qt Quick 3D has no step function and no time scale, which the manual's Inspector page now says. ([#660](https://github.com/MisterGC/clayground/issues/660))
- **A `SceneState` part in a lab scene comes back after a reload.** A lab's root has its own `viewState()`, which decides alone what a reload keeps, and it left the scene's declared parts out - a world's entities or a named camera rig in a lab started fresh after every reload, with no word in the log. `Lab.viewState()` now carries the parts (under `sceneState`) and `Lab.applyViewState()` hands them back last. Any other root with its own `viewState()` that leaves a part out gets that part named in the loader's log, once per part. ([#656](https://github.com/MisterGC/clayground/issues/656))

## [2026.15] - 2026-12-08

A situation in a game survives a hot reload. A scene declares which of its
state comes back after a reload, an edit of the file or a restart, and a 2D
world puts its moving entities back where they were and as fast as they were,
so a change to an animation or a rule can be tried in the same fight instead
of playing back to it.

### Added

- **A scene can declare which of its state survives a reload.** A `SceneState` from `Clayground.Common` names a part of the state - an object and a list of its properties, or `save` and `load` functions that rebuild what the part needs - and the Dojo hands each part back after a reload, an edit of the file or a restart, with no `viewState()` in the sandbox root. An object a part creates again in its `load`, or the game a moment later, gets its own state as soon as it exists; a reload with `fresh` starts without any of it. A root with both `viewState()` and `applyViewState()` keeps working as before and decides alone; a root with only one of the two carries nothing of its own, its scene's parts come back, and the loader says so in its log. `SceneState` is a preview, and the manual has a new page "Keeping State Across Reloads". ([#647](https://github.com/MisterGC/clayground/issues/647))
- **The entities of a 2D world are where they were after a reload.** A `ClayWorld2d` keeps every entity that has an `objectName` and a moving body - its place, rotation and velocity - across a reload, an edit of the file and a restart, with no code in the game; static bodies stand where the new code puts them. An entity loaded from an SVG map is named after its element's id unless it has a name of its own, and an entity the game creates again after the reload gets its place and velocity as soon as its body exists. `Clayground.restoring` is true until the first physics step of a world that put an entity back, so a contact handler can skip the effect of the contacts that begin again. Sleep, contacts in progress and a joint's motor state are not kept. ([#648](https://github.com/MisterGC/clayground/issues/648))
- **The manual says how to carry physics bodies across a reload by hand.** The Inspector page's view state section shows what a sandbox hands over in `viewState()` and `applyViewState()` so that its bodies come back where they were and at their speed: the values to keep per entity, writing them once, creating spawned entities again by name, and that contacts begin again on the first step. The new reload test `loader_physics_reload` measures it: bodies come back 0.0 px from their place, and a joint keeps holding its pair. Why: it settled whether scene state could be built on putting bodies back after a reload. ([#646](https://github.com/MisterGC/clayground/issues/646))

### Changed

- **A map entity keeps its velocity when the scene loader switches it between static and dynamic.** The switch used to set the body's velocities to zero, so an entity restored after a reload stopped dead. ([#648](https://github.com/MisterGC/clayground/issues/648))

## [2026.14] - 2026-11-22

The labs teach and are fast to work in. electronics-101 explains before it
computes and gains a lesson on series and parallel circuits, and the lab check
holds a teaching lab to the rules a program can test. A running lab can be put
back to a clean start, asked one question in one call, saved and restored at a
point in time, and reloaded without losing the lesson; the loader survives 200
reloads in a row, a kernel edit is live without a rebuild, and a lab with
nothing moving draws nothing.

### Added

- **The clay-lab skill says how to teach with a lab.** `skills/clay-lab/references/teaching.md` is what an agent reads before it writes a lesson: a term defined before it is used, one idea per step, predict before observing, a task that needs more than a click, a check for understanding, a closing task that transfers the idea, scenarios as a progression and one word per thing, each with what to do, what to avoid and an example from electronics-101 or hydraulics-101. It also says how to write the German (a word list per kit, no word-for-word translation, a read-through as a German reader) and how narration clips are made and kept in step with their text, and it ends with a checklist to go through before handing a lab over. The skill's definition of done for a teaching lab now points to it. Why: a lab could pass every rule of the skill and still only narrate, and electronics-101 did. ([#530](https://github.com/MisterGC/clayground/issues/530))
- **A lab answers a one-off question in one call.** `Lab.run()` takes a scenario, a seed, parameters, warm-up steps, steps and probe names, runs the experiment and returns each probe's summary as JSON, and its series when asked. `Lab.schema()` lists every parameter with its range, unit and description and every probe with its unit, so an agent can see what a lab can be asked. A lesson's failed expect now says what value it saw. Why: trying five values of a parameter meant writing seed, scenario, reset, warm-up and recording by hand, and knowing which state leaks between runs. ([#567](https://github.com/MisterGC/clayground/issues/567))
- **A running lab can be saved and restored at a point in time.** `Lab.snapshot()` returns the lab's state as plain data (clock, random numbers, parameters, probe samples and the model) and `Lab.restore()` puts it back, so the run goes on exactly as the uninterrupted one would have; a snapshot can be written to a file and loaded in a new process. Restoring 60 simulated seconds takes about 5 to 12 ms. A reload now restores from the snapshot instead of replaying the clock from 0, so a lab that has run a minute reloads in about 0.1 s instead of 3 to 5 s. A kit says in the kernel README what it has to offer for it. ([#568](https://github.com/MisterGC/clayground/issues/568))
- **A running lab can be put back to a clean start.** The inspector's `reload` with `fresh: true` comes up in the scenario it names with the parameters as declared, `Lab.resetParameters()` puts every parameter back, and `Lab.set()` refuses a value outside a parameter's range and says so instead of clamping it. Two fresh reloads followed by the same steps give byte-identical records. ([#566](https://github.com/MisterGC/clayground/issues/566))
- **A hot reload keeps the running lesson and the selection.** After a reload the same lesson is at the same step and the same part is selected, and the loader reports `viewRestore` in `state.json` once the view is back, after `ready`. A loader started with `--restore-view`, as the dojo does on every respawn, comes back to the same place after a rebuild or a crash. ([#569](https://github.com/MisterGC/clayground/issues/569))
- **An edit to the lab kernel is live without a rebuild.** Start the dojo, the loader or `clayrender` with `--lab-src` and `Clayground.Lab` loads from `plugins/clay_lab`: a saved edit to a kernel file is live in the dojo within a second. ([#570](https://github.com/MisterGC/clayground/issues/570))
- **`clayrender --stats n` tells what a lab's frame costs.** Over `n` frames it prints the frames really drawn, CPU time per frame with the machine's load average beside it, instructions per frame on macOS, draw calls and vertices. A run that only asks a question writes no picture, and without `--out` none lands in the current folder any more. ([#571](https://github.com/MisterGC/clayground/issues/571))
- **`lab-check --json` gives a program the result.** Every check comes with its name, verdict, detail and seconds, and the README documents the JSON and every exit code. Lessons are checked in every language a lab registers, and a lab copied out of the repository is checked with no extra option, using the build beside the tool; `lab-sweep` works there too. ([#573](https://github.com/MisterGC/clayground/issues/573))
- **The lab check holds a teaching lab to the lesson rules a program can test.** Every flow has a step the learner acts on and an expect, no narration line is longer than 240 characters in any language, and no line is written into the lab's QML. The clay-lab skill marks each of its rules as checked or as judgement. ([#542](https://github.com/MisterGC/clayground/issues/542))
- **electronics-101 has a guided lesson on series and parallel circuits.** The learner predicts, rewires two bulbs, sees a short circuit and reads the meters. A lesson task can now lend the board's wiring to the learner. ([#540](https://github.com/MisterGC/clayground/issues/540))
- **An LED in electronics-101 burns out past its 30 mA maximum.** It stays dark until it is replaced, and the LED lesson ends with the learner finding that limit. ([#539](https://github.com/MisterGC/clayground/issues/539))
- **Every lab gets its page on the website,** character-101 included; until now a lab had to be added to a list by hand to get one. ([#533](https://github.com/MisterGC/clayground/issues/533))
- **The manual walks a lab from `lab-new` over `lab-check` to a study.** A new page "Building a lab" does it, and the README's testing section names the `lab_check` gates. ([#256](https://github.com/MisterGC/clayground/issues/256))

### Changed

- **A lab with nothing moving draws nothing.** electronics-101 with no current and hydraulics-101 with no flow render 0 frames instead of 60 a second, at under 1 % CPU, and start again the moment a current or a flow does; a professor who is not on stage runs no timer and loads no model. `SimClock.resting` and `wake()` let any lab do the same; stepping is unaffected, so records do not change. ([#575](https://github.com/MisterGC/clayground/issues/575))
- **electronics-101 draws a large board with a tenth of the vertices.** The half adder takes 90,642 vertices a frame instead of 1.4 million, and the opening scene 45 draw calls instead of 105, with one shadow map; labs can set `LabStage3D.shadowSplits`. ([#576](https://github.com/MisterGC/clayground/issues/576))
- **The lab check runs side by side and takes a fraction of the time.** A lab's stepped runs, flows and record regeneration run in parallel (`--jobs`, 4 by default), so hydraulics-101 checks in about 2 s instead of 11 and sensor-fusion-101 in about 10 s instead of 27. `clayliveloader --paused` starts a lab with its clock paused. ([#572](https://github.com/MisterGC/clayground/issues/572))
- **The electronics-101 lessons explain before they compute.** The LED lesson says what voltage, resistance, current and power are and names Ohm's law, each on the part that shows it, and the logic lesson says what NOT and NAND mean before it builds XOR from them. ([#537](https://github.com/MisterGC/clayground/issues/537))
- **electronics-101's resistor covers 1 Ω to 1 MΩ,** so a transistor's base can be starved into its active region. The cell's and the bulb's cards say the model is direct current only with a fixed-resistance bulb, and the paper describes the exercises, keys and three guided lessons the lab has. ([#541](https://github.com/MisterGC/clayground/issues/541))
- **`./verify.sh` finds Qt by itself.** Without `CMAKE_PREFIX_PATH` it takes the newest Qt from 6.10 on under `~/Qt` for a first configure and prints which; a path that is set is used as it is. Why: a fresh shell or a timer-started run stopped in configure. ([#559](https://github.com/MisterGC/clayground/issues/559))
- **CI reruns a network test that fails on a signaling timeout,** up to twice, and names every test that needed a rerun in the job summary, so a pull request that never touched the network no longer turns red on it. ([#574](https://github.com/MisterGC/clayground/issues/574))

### Fixed

- **The live loader survives 200 hot reloads in a row.** It crashed within a handful: when a reload came right after the first load, it built its overlays twice on one engine, and the extra set crashed the next reload. The inspector also handles diagnostics from other threads on its own thread, so none are lost. The rule to start the loader with `QT_DISABLE_SHADER_DISK_CACHE=1` is gone; it never prevented the crash. ([#565](https://github.com/MisterGC/clayground/issues/565))
- **A switch flip on a large board answers at once.** A flip, a resistor step or a battery change on electronics-101's XOR board takes about 4 ms instead of about 100, and the board opens in about 30 ms instead of about 90; changing one part reroutes no wire and rebuilds no other part. ([#577](https://github.com/MisterGC/clayground/issues/577))
- **The lab check fails a lab whose kit or kernel throws while it loads.** Any warning or error at load fails the `load` check and is printed with the file and line it names, whether that file belongs to the lab, a kit under `labs/kits/` or the kernel; a message that names no file, such as a `console.warn`, fails it too. Only a short list of named messages counts as the machine's, and `tools/lab-check/README.md` lists them. Lab plots, minimaps and electronics-101's labels fall back to the default fonts where the theme's are not installed, and log no warning. ([#534](https://github.com/MisterGC/clayground/issues/534))
- **The lab check no longer counts a records check it could not run as passed.** It prints `NOT RUN`, the summary says how many, and `--strict` fails on one. It renders records with the `clayrender` passed to it, also for a lab made outside the repository, and ignores the `session.labrec` that Shift+R writes. ([#535](https://github.com/MisterGC/clayground/issues/535))
- **The lab check fails within seconds when the loader dies,** printing its exit code and last output, and a lab that never gets ready fails after a stated timeout, 90 s by default; the checks that need no loader still report. ([#536](https://github.com/MisterGC/clayground/issues/536))
- **A research lab made by `lab-new` passes `lab-check` from its first commit.** It comes with a skeleton study and its records, and a generated lab's check runs every flow it publishes, including ones added later. ([#531](https://github.com/MisterGC/clayground/issues/531))
- **A lab's clock steps on time.** An advance of one step always gives one step, and the step cap no longer throws away part of a step. The clock, scenarios, probes, recorder and language lookup have tests of their own, and the kernel demo page and the professor kit's sandbox are loaded by a test that fails on any warning; committed study records were regenerated with the fixed clock. ([#532](https://github.com/MisterGC/clayground/issues/532))
- **The electronics-101 professor says what the board shows.** The transistor's legs are named where the preset puts them, the XOR lesson no longer says the learner wired a board the lesson loaded, it counts the nine resistors the board has, and it calls the LED an LED. English and German say the same in every line, and the German calls the board "Brett" throughout. The LED lesson's directed lines moved from the lab's QML into its strings, so German gets the same pointing and gestures as English; eight English clips were rendered again. ([#529](https://github.com/MisterGC/clayground/issues/529))
- **The clay-lab skill's commands and rules hold again.** A stepped run starts with `clayrender --paused`, `qmllint` comes with where to find it, and what the skill calls mandatory for every lab is what `lab-check` demands. New references list every `lab-check` failure line with what to do about it and say how a part is added to a kit. `skills/clay-lab/install.sh` installs into the repository's root from any of its folders, refuses an unknown argument and installs clay-crew as well. ([#538](https://github.com/MisterGC/clayground/issues/538))
- **A checkout builds on a Mac with Homebrew OpenSSL 4.** The cloud signaling test sets its certificate's name itself, so it compiles against OpenSSL 4 as well as 3; before, the whole build stopped at that file. ([#527](https://github.com/MisterGC/clayground/issues/527))

## [2026.13] - 2026-11-14

A world can run a slow motion on simulated time, so a bench that steps it by
hand sees it end on the same step every run; a song moves on where no audio
output device opens; and the dojo and the inspector log nothing a sandbox did
not cause.

### Added

- **A slow motion that runs on simulated time.** `ClayWorld2d.slowMotion(ms, scale)` slows the world to `scale` for `ms` milliseconds of physics time: at 0.25, 300 ms of slow motion take 1.2 s on the wall clock. A pause or a full hit stop holds it, and a test or bench that steps the world by hand sees it end on the same step every run; with the dojo's single step of 1/60 s, 300 ms are 18 steps. Its scale multiplies with a running hit stop's and the global time scale, and `slowMotionActive` and `clayInspect().slowMotion` tell whether one runs. In `hitStopMode: "view"` it holds the picture instead and lets it move on at `scale`, for as long as it would have slowed the physics. Why: `hitStop()` ends on the wall clock, so a bench could not tell which steps a slow motion covered, and a game that needed that had to set the physics time scale itself. ([#506](https://github.com/MisterGC/clayground/issues/506))

### Fixed

- **The inspector reports only what a sandbox logged.** A sandbox without errors gets an `errors` answer with no errors and no warnings from the loader itself: on macOS every answer carried one from the annotation overlay and one about the missing font "Monospace". The loader's and the dojo's own text now use the system's fixed-width font (Menlo on macOS), so it is monospaced there too. Under `QT_QPA_PLATFORM=offscreen` on macOS, Qt itself still warns once that its default font "Sans Serif" is missing; that warning comes from Qt's offscreen platform, so the loader leaves it. Why: an agent reading the answer could not tell those warnings from the sandbox's own. ([#408](https://github.com/MisterGC/clayground/issues/408))
- **Closing the dojo logs no `TypeError`.** It used to print three, `Cannot read property 'openAnnotations' of null`, on every shutdown. ([#408](https://github.com/MisterGC/clayground/issues/408))
- **A song moves on where no audio output device opens.** On a machine without one, such as a CI runner, the sound engine now runs on a clock of its own: it renders in real time and nothing is heard. A version 2 song's playhead moves, its `segment` follows its `state` on the bar, and its transitions and stingers play, with or without `CLAY_SOUND_MUTE=1`. Until now the engine stood still there, so a muted bench could not check the music moving from one part to the next. A device that opens later takes over where the clock is. ([#507](https://github.com/MisterGC/clayground/issues/507))

## [2026.12] - 2026-11-14

A song can sound like the SNES: it sets the console's echo and a reverb, and
it can play through a SNES-style output, resampled to 32 kHz with the chip's
soft top end. Live playback and `renderOffline()` give the same samples with
all three, and a song that sets none of them sounds as before.

### Added

- **A song has an echo and a reverb.** A version 2 song sets an `echo` with `delay` in ms, `feedback`, `volume` and up to 8 `fir` taps, and a `reverb` with `roomSize`, `damping` and `volume`. The echo is the SNES echo, and as on the console only the tracks named in `echo.tracks` feed it; left out, every track does. Both play beside the dry tracks, which sound as they did, live and in `renderOffline()` alike; a song without them renders exactly as before. Why: much of the 16-bit sound is its echo, and until now a song could not set one, so every song played dry. ([#508](https://github.com/MisterGC/clayground/issues/508))
- **A song can play through a SNES-style output.** `"output": "snes"` in a version 2 song resamples the music to 32 kHz through the gaussian the SNES sound chip smooths every sample with, and brings it back with nothing above 16 kHz. On the adaptive demo song that takes about 15 dB off above 10 kHz and leaves what lies below 4 kHz within 0.05 dB. It works on every bus the song's instruments play on, after the echo and reverb, from the song's first frame, live and offline alike, and the bus sounds 0.36 ms (16 frames) later with it on. `"clean"`, the default, leaves the buses as they are. Why: part of the 16-bit sound is how the chip played its samples back, not the notes. In C++ every bus has the output, `engine.snesOutput(bus)`, off by default. ([#509](https://github.com/MisterGC/clayground/issues/509))
- **Two song players on one bus share its SNES output**: the last one to play sets it. A player that is destroyed, or loads a song without `"output": "snes"`, turns it off only if no other player started it since, and `stop()` leaves it on so what still rings rings out through it. In C++ the engine keeps the same rule: `snesOutput(bus).start(frame)` returns a token, and `release(token)` turns the output off only if nothing started it again after that start; `setEnabled(true)` on an output already on counts as such a start and leaves its 32 kHz grid where it is. The `SongPlayer` docs and the sound README describe the rule. ([#509](https://github.com/MisterGC/clayground/issues/509), [#513](https://github.com/MisterGC/clayground/issues/513))

## [2026.11.1] - 2026-11-05

Firefox reads gamepads wherever it reads them correctly; until now a pad in
Firefox was listed but drove no input.

### Changed

- **Firefox reads gamepads**: every pad on Linux, SteamOS included, and every pad but Nintendo's Switch pads on macOS and Windows, where Firefox misreads their input; there such a pad stays listed as `unsupported`, and on Windows the Pro Controller is read from Firefox 155 on. A page on the website shows what `navigator.getGamepads()` returns, raw. (#474)

## [2026.11] - 2026-11-01

Games read physical gamepads on Linux (the Steam Deck included), Windows,
macOS, iOS and in the browser, through the one `GameController` a game already
uses, and a controller picks a `layout` with two sticks, ABXY, shoulders and
triggers. `clay_sound` designs effects from templates and gains grains, FM,
coloured noise, drive and envelope curves.

### Added

#### Gamepads

- **`GameController` takes a `layout`**: `nes` (stick and A/B, as before) or `full` (two sticks, ABXY, shoulders, triggers, Start and Select). Keyboard, touch and the Dojo's synthetic pad deliver in the layout's terms. (#463)
- **Physical gamepads through SDL3** on Linux (the Steam Deck included), Windows and macOS: `selectGamepad(i)` drives every input of the layout from a pad, and the demo lists each pad by name with every button and axis it reports, live. (#82)
- **Gamepads in the browser** through `navigator.getGamepads()`, listed once a button is pressed. Firefox is not supported yet: a pad there is listed but drives no input (#474). (#464)
- **Gamepads on iOS** through SDL3 and Apple's GameController framework, and an `examples/gamecontroller` app that runs the demo on a device. (#465)
- **`InputAction` takes a controller button**, like `key` and `mouseButton`, with the same tap, hold and buffered press. (#466)

#### Sound

- **Effect design files**: a template, macro values and overrides compile to a recipe in the engine library. (#446)
- **Grains**: a recipe layer can emit a seeded burst of grains, capped by the recipe's `maxVoices`. (#448)
- **Two-operator FM and ring modulation** on a layer. (#450)
- **Noise has a colour and a rate**, and detune moves a clocked noise layer. (#449)
- **Random LFO shapes**, and the LFO can drive the filter cutoff. (#451)
- **Drive and bit-crush** on a layer. (#452)
- **Envelope segments and the pitch sweep take a curve** from linear to exponential. (#447)
- **`SfxPlayer` plays a recipe transposed** by a detune in semitones. (#439)
- **`SynthInstrument` voices get a resonant filter** with its own cutoff envelope, and square waves a pulse width. (#424)
- **`CLAY_SOUND_MUTE=1`** opens every `clay_sound` output at volume 0, so test runs stay silent. (#478)

### Changed

- **iOS builds leave `clay_network` and `clay_ai` out for now**, so an app builds for iOS again. (#472)

### Fixed

- **WASM pages start their sound on the first click**, and Chrome 156's uncaught `resume()` error is gone. (#480)

## [2026.9] - 2026-10-10

Input gets a game's timing: one action reads its tap, hold and buffered press
on the game clock, and the keyboard gamepad no longer keeps a key held after
the window loses focus. A view-mode hit stop keeps the camera shake.

### Added

- **`InputAction`** in `Clayground.GameController`: one action bound to a key and/or a mouse button reports `pressed`, `heldMs`, `pressedAgoMs` and `releasedAgoMs`, the signals `tapped`, `holdStarted` and `released(heldMs)`, and `consume()` for a press buffered for `bufferMs`. Its clock is the given `world`, so pause and hit stop hold every reading; without one it is wall clock. (#416)

### Changed

- **A view-mode hit stop keeps the camera shake and kick**, and a slowed one (`scale > 0`) captures the canvas again every 1 / `scale` frames, so the world moves on in steps instead of standing frozen. `clayInspect().hitStop` reports `heldShiftPx` and `heldCaptures`. (#415)

### Fixed

- **The keyboard gamepad knows which keys are held**: opposite keys cancel, releasing one leaves the other in effect, and every held key is released when the window's focus item changes or the window becomes inactive. (#413)

## [2026.8] - 2026-10-07

Games get a networking foundation: a host every node knows, a join handshake,
keyed state in batches, a session clock and replicated objects, on native and
in the browser, over LAN and the internet. The 2D world gains coloured lights,
screen effects and impact feel, and the Web Runtime runs a game that brings
its own shaders. One-line `broadcastState(data)` is unchanged; everything new
is opt-in.

### Added

#### Networking (#310)

- **Every node knows the host, and a sender cannot be forged.** `Network.hostId` names the host on every node (`"HOST"` with Local signaling, the network code with Cloud). Both backends credit a message to the node at the other end of the connection it arrived on; a `from` written by the sender no longer counts. (#298)
- **A join handshake.** A joiner is a node only once the host welcomes it: its first message carries the wire version, `appId`, room `password` and `clientToken`, and the host answers with a welcome or a refusal with a reason, `joinRefused(reason, message)`. `Network` gains `password`, `appId`, `clientToken`, `clientTokens` and `wireVersion`; with no password and no `appId`, joining works as before. (#323)
- **Keyed state in batches.** `broadcastState(data, key)` sequences state per sender and key, so a late update for one object is not dropped behind another's; one frame's keyed states leave packed into datagrams of at most 1136 B. `stateReceived` gains `key`, `flushState()`, `stateAgeMs(nodeId, key)` and per-key `syncStats` report it. (#302)
- **A session clock.** `Network.sessionTime` is the host's monotonic time, shared by every node through the pings joiners already send; every message and state carries `sentAt` on it, and `messageReceived(fromId, data, sentAt)` passes it on. `Network.transitMs(nodeId)` gives each sender's offset, which `StateInterpolator { network; nodeId }` uses instead of estimating its own. (#304)
- **Replicated objects.** `Network.spawn(type, props, {owner, onOwnerLeft})` creates an object with a network-made id on every node; only its owner's state counts, the host orders spawns, despawns and owner changes, and a node that joins late gets every live object with its last state and the host's session properties. In QML, `ReplicatedObject` binds an item's properties to an object and `Replicas` makes an item per object of a type. (#306)
- **`ReplicatedObject.steppedProperties`** lists numbers a receiver never blends, such as HP: each switches with its snapshot at the interpolator's render delay (`StateInterpolator.stepKeys`). (#368)
- **An object that stops dead comes to rest where its owner stopped it**: `ReplicatedObject` sends its state once more 1.5 update periods after the last change, before the reliable settle. (#367)
- **Sender-timed state and an automatic delay.** `StateInterpolator.push(state, sentAt)` places snapshots on the sender's timeline instead of their arrival time; `autoDelay` sizes the render delay from the sender's period and the recent lateness, within `minDelayMs..maxDelayMs`, and `effectiveDelayMs` reports it. (#290–#294)
- **Leaving is noticed.** `leave()` sends a goodbye, a peer silent for `Network.gracePeriod` (5000 ms) is dropped, and a joiner whose host goes away ends with `nodeLeft` for every node and `status` `Disconnected`. `Network.hostLostReason` (`host-left`, `host-timeout`, `connection-lost`) is set before `connected` turns false, and `hostLost(reason, message)` follows. (#299, #376)
- **Signaling survives a drop.** A lost Cloud signaling connection reconnects under the same id instead of ending the session (`signalingLost()`, `acceptingJoins`); native Cloud signaling sends the PeerJS heartbeat every 5 s. (#299, #320)
- **TLS is verified.** Native Cloud signaling checks the server's certificate; `Network.verifySignalingCertificate` (default `true`) is the explicit opt-out. (#320)
- **LAN join secret.** LAN codes are `L<ip>-<port>-<secret>`; the embedded signaling server refuses a wrong or missing secret with "Wrong LAN code". (#290–#294, #321)
- **A session property may hold an object or an array**, nested, and arrives whole on every joiner and on a late joiner. (#375)
- **A link conditioner.** `Network.linkConditions` puts a node behind a simulated bad link on both backends: `loss`, `latencyMs`, `jitterMs`, `bandwidthKbps`, `blackout`, `dropSignaling`. (#301)
- **Browser parity.** The browser's state channel is a second, unordered `RTCDataChannel` without retransmits on the node's connection, like native's; browser `peerStats` carry native's fields, plus `stateOrdered` and `stateMaxRetransmits` on both. (#307, #363)
- **Net gyms** that run loss, latency, a blackout, the host leaving, the handshake, keyed objects at 30 Hz and the session clock natively over Local and Cloud signaling, in the browser, and with a native and a browser node in one network (`run_net_gym_mixed.py`). (#301, #307)

#### 2D world, physics and behaviour

- **Coloured 2D lights.** `LightLayer2d` / `Light2d` draw coloured lights with soft shadows from a grid of occluders in one WebGL-safe overlay; `emissive` draws flames, sparks and eyes above the darkness. (#296)
- **Screen effects.** `ScreenFx2d` adds vignette, grade, flash, pulse and a low-health heartbeat to the world canvas only, the HUD untouched. (#296)
- **Impact feel.** `ClayWorld2dCamera` gets trauma shake and a spring-back `kick()`; `ClayWorld2d.hitStop(ms, scale)` slows physics, and `hitStopMode: "view"` instead holds the picture while physics steps on, exposed as `ClayWorld2d.picture`. (#296, #309)
- **`PhysicsTimer`**, a timer with the interface of a QML `Timer` whose clock is a Box2D `World`, so cooldowns and AI stand still with a paused, single-stepped or hit-stopped world. (#329)
- **A sensor hears a body destroyed inside it**: `PhysicsItem` and `VisualizedPolyBody` send `endContact` to every fixture they touch before the item goes, with the item still readable. (#371)

#### Web Runtime, tools and build

- **A game with its own shaders runs in the dojo, `clayrender` and the Web Runtime**: a sandbox's `*.frag`/`*.vert` are baked into `.qsb` beside them, GLSL 300 es included; a `Window` root is shown and gets keyboard focus without a click; `tools/webdojo/run_in_browser.py` serves a local game and checks it in headless Chromium. (#296)
- **Music plays on the Web Runtime** (`.mp3`, after a user gesture) instead of taking the page down, and the shared sound sink counts as running only once an audio device really opened. (#261, #262)
- **`KeyValueStore` keeps its data across a browser reload**: a WebAssembly app linking `Clayground.Storage` keeps its data directory in IndexedDB; `StorageSync.persist()` writes it back. (#341)
- **`clay_app_package(<app> ...)`** gives an app a `<app>_package` target that writes a package carrying the app, Qt and every Clayground plugin: a macOS `.app` zip, a Windows folder zip, a Linux AppImage. See the Desktop Packages page. (#380)
- **`ExplodedView3D`** in `Clayground.Lab`: any composition of named parts comes apart along its axes, staged and labelled, by id. (#274)
- **Board pieces on the canvas**: `Poly`, `Connector` and `Text` take a `sketch` pen and a draw-on `progress`, `Connector` grows arrow heads, a new `Axes` item draws labelled axes in world units, and `ClayCanvas.fit()` frames a world rectangle. (#272)
- **The inspector's `eval` returns objects** as their properties, and JS arrays as arrays, instead of `null`. (#336)
- **`./verify.sh`** builds and runs only the tests a change can reach; `ctest --preset default` runs 8 tests at a time, and every test carries a component label. (#384)
- **`CHANGELOG.md`**, this file. (#330)

### Changed

- **The wire version is 5.** A node from an earlier build is refused with `incompatible-version`, so every node of a session needs 2026.8. (#323, #302, #304, #306, #307)
- **A native Cloud node rejects a `wss` signaling server whose certificate does not verify**, where it connected before. Set `verifySignalingCertificate: false` for a server with a self-signed certificate. (#320)
- **LAN codes changed format** to `L<ip>-<port>-<secret>`; a code from 2026.7 does not join a 2026.8 host. (#290–#294, #321)
- **An id already registered is refused** with `ID-TAKEN` by the LAN signaling server and clay-dev-server's relay, instead of replacing the first registration. (#321)
- **ICE `Disconnected` is no longer a leave**; only a failed or closed connection and silence past `gracePeriod` are. (#299)
- **`stateReceived(fromId, data, sentAt, key)`** carries two more arguments; `sentAt` is session time. Two-argument handlers keep working. (#295, #302, #304)
- **`MoveTo` re-aims on simulated time** (a `PhysicsTimer`), so a paused world holds its heading and a single-stepped run takes the same path. (#340)
- **A resumed physics world steps by one frame**, not by the whole pause; the `thirdparty/qml-box2d` submodule moves to a per-world step clock. (#338)
- **The presets generate Ninja**, llama.cpp and libdatachannel are fetched once into a cache every checkout shares, and the compiler runs through ccache. A build directory configured with Makefiles has to be configured anew. (#385)
- **`-DCMAKE_POLICY_VERSION_MINIMUM=3.5` is no longer needed** under CMake 4, also for a game adding Clayground with `add_subdirectory`. (#334)
- **CI runs on PRs into `release/**`**, caches its dependencies and runs the desktop tests in shards, with `BUILD_TESTING` on. (#311, #386)

### Fixed

- A libdatachannel callback arriving after a `ClayNetwork` was destroyed called into freed memory. (#357)
- A socket reusing a just-closed socket's file descriptor received that socket's poll events (patched libdatachannel). (#348)
- `LocalSignalingClient` resets its socket callbacks before it closes. (#359)
- A `StateInterpolator` at rest kept its frame loop running and made a new object every frame. (#305)
- The auto delay drifted after an interpolator's clock changed, and doubled after an object's rest. (#363, #366, #374)
- A body moved by setting its position did not begin contact with a sleeping sensor. (#369)
- `ClayWorld2d` logged a `TypeError` on every room change. (#335)
- An app could copy `bin/qml` before every QML plugin, `Clayground.Svg` and Box2D's module were built into it. (#350, #381, #380)
- `clay_sound` did not build with GCC 11. (#382)
- Patch files and lab records broke in a CRLF checkout on Windows. (#383, #330)
- Under Qt 6.10 a hot reload in the dojo showed the previous file instead of the saved one. (#385)
- `LightLayer2d`, `ScreenFx2d` and `AnchoredMask` drew nothing in the browser: their shaders were baked without GLSL 300 es, which WebGL2 needs to link them. The webdojo smoke test now fails on a shader link error, and the `qt_add_shaders()` example for games in the dojo manual adds 300 es. (#330)
- In the browser, a `TextInput` in a game whose root is a `Window` got no keys: after a click the runtime page gave focus to the input of its own hidden window. It now gives it to the window clicked, and only when Qt holds none. (#405)
- A note card exactly as tall as the annotation list was scrolled 6 px past its top. (#330)
- `Poly.closed` was always true, so every open poly drew a closing edge. (#272)

[2026.12]: https://github.com/MisterGC/clayground/compare/v2026.11.1...v2026.12
[2026.11.1]: https://github.com/MisterGC/clayground/compare/v2026.11...v2026.11.1
[2026.11]: https://github.com/MisterGC/clayground/compare/v2026.9...v2026.11
[2026.9]: https://github.com/MisterGC/clayground/compare/v2026.8...v2026.9
[2026.8]: https://github.com/MisterGC/clayground/compare/v2026.7...v2026.8
