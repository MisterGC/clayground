# Changelog

All notable changes to Clayground are documented in this file. The format
follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions are
calendar-style (`VERSION` at the repository root). Releases up to 2026.7 are
described on their [GitHub release pages](https://github.com/MisterGC/clayground/releases).

## [Unreleased]

### Added

- **A friend in another place can join your Dojo.** Start it with `--share --internet` and tell them the eighteen digits it shows. They type them after `--join`, or in Clayground Live Preview on a Quest 3, and need no option. Saves, heads and hands, pointers, notes and the agent's voice arrive as on the same Wi-Fi. A public meeting server brings the two of you together by the first six digits. The other twelve stay on your devices, and the server cannot join, read along or find them out by trying; you can use a server of your own. Some networks do not allow a direct connection, and then both of you read so. It was run on one Mac with a meeting server beside it, and nobody has tried it between two networks yet. The manual says [what others on the internet can see](https://clayground.mistergc.dev/docs/manual/session/#over-the-internet). ([#796](https://github.com/MisterGC/clayground/issues/796))
- **A session over the internet can go through a relay server where a network blocks direct connections.** Mobile networks and offices often do. Write the relay's address and your login into a file and start your Dojo with `--share --internet --relay relay.json`. Your friend needs nothing for it, and your login goes to nobody but the relay. The line under the scene says for everybody whether they are connected directly or through the relay. The relay passes on encrypted data it cannot read. Clayground brings no relay along: the manual says [when you need one, what it can see and how to run one](https://clayground.mistergc.dev/docs/manual/session/#a-relay-server). It was run on one Mac, with the open relay server coturn, and nobody has tried it between two networks yet. ([#797](https://github.com/MisterGC/clayground/issues/797))
- **A player whose connection drops for some seconds comes back as the same player.** Before, a Wi-Fi that was gone for longer than five seconds made them somebody new, and their objects were gone. Now `Network` connects them again by itself, on desktop, mobile and in the browser: they keep their `nodeId` and their objects, and get every message they missed. The host keeps the place for 30 seconds, and `holdTime` changes that; with 0 it is as it was. Meanwhile the others find them in `awayNodes` and hear `nodeAway()` and `nodeBack()`, and only after the time is over `nodeLeft()`. Everybody in a game needs a build of this version, and an older one is refused with `incompatible-version`. It was run on one Mac with links that were cut on purpose. ([#325](https://github.com/MisterGC/clayground/issues/325))
- **In a shared session, somebody whose connection drops stays where they were.** They are drawn paler until they are back, on the same Wi-Fi, over the internet and through a relay server, and nobody is asked again whether to join. What was saved meanwhile arrives with them. After 30 seconds they have left; `CLAY_SESSION_HOLD` sets another time. It was run on one Mac, and nobody has tried it with a real Wi-Fi yet. ([#325](https://github.com/MisterGC/clayground/issues/325))
- **You can ask an agent about the scene you look at, and it answers aloud.** Hold Option (Alt) in the Dojo, speak and let go. When you say "this", it knows what the mouse is on. What was understood and the answer show as text, and each sentence is read aloud as soon as it is written, in the voice you chose for the language you asked in. A tap on the key stops it, and a save while it speaks does not. The agent changes files of the sandbox only while you have switched that on. The agent and the speech are two services on your own computer that Clayground does not bring along; `--agent agent.json` says where they are, and without it nothing is different. The manual page [Talking to an Agent](https://clayground.mistergc.dev/docs/manual/agent/) has the file and says what a program has to understand to be such a service. One person has talked to an agent this way. ([#761](https://github.com/MisterGC/clayground/issues/761))
- **A character stands in the scene for the agent.** It looks at you while you hold the key or the button, thinks as soon as you let go, and moves its mouth and hands while it speaks. When it talks about something that has a name in your scene, it points there with a beam. While it changes a file it turns to the thing and works. A sign over its head tells listening, thinking and changing apart from far off. Its text stands over its head and its voice comes from where it stands, and in a shared session everybody sees it at the same place. It is in every sandbox with a 3D view while the agent's service is connected, and in none without it. One person has talked to it in a Quest 3. ([#763](https://github.com/MisterGC/clayground/issues/763))
- **The agent's character shows a thing before it goes on talking to you, and comes along when you go somewhere else.** It turns to the thing with its whole body, points for a moment, lowers its arm, turns back to you and then talks with its hands, one after the other. In the headset these ran over each other, and it looked away from you or turned to and fro. What you pointed at with your question it shows at that very spot, also on a long pipe or when several things have the same name. When you go to another place it glides after you, around you and not through what you look at; when you only turn, lean over something or take a step or two, it stays. It stands on the ground you stand on and never on a table. In a shared session everybody sees it at the same place. It is smaller than before, 125 high instead of 165, and stands nearer; `character` in `agent.json` changes that. While the agent searches the web, a magnifying glass moves over its head. One person has tried it in a Quest 3; where it points, stands and comes along was changed after that and has only been run with scripted answers. ([#771](https://github.com/MisterGC/clayground/issues/771))
- **You can close the agent's text as soon as you have read it.** In a headset you point a controller at it and pull the trigger, at a window you click it. The voice goes on, and the text is back with the next question, the next answer or a message that something went wrong. In a shared session it closes for you alone. It was run without a headset. ([#811](https://github.com/MisterGC/clayground/issues/811))
- **You switch the language of a scene from your headset.** In a shared session with an agent, hold Y on the left controller for a second. The scene needs one function for it, `switchAgentLanguage()`, and the language you talk in goes along. It was run without a headset. ([#771](https://github.com/MisterGC/clayground/issues/771))
- **A voice can come from the left or the right.** `SpeechPlayer` with `placed: true` plays from the side that `pan` says, and follows while it plays, for somebody who turns their head. ([#763](https://github.com/MisterGC/clayground/issues/763))
- **A character or a box can be seen without a light.** `glow` on `Character` and `Box3D` shows that much of its own colours where no light reaches it. ([#763](https://github.com/MisterGC/clayground/issues/763))
- **In a shared session you ask the agent from your headset, and everybody hears the answer.** Start the Dojo with `--share` and `--agent`, join with your Quest and pick it under *Which headset is mine?*. Then hold B on the right controller and speak; what your laser pointer is on is told with the question, so "paint this red" works. Each of you hears the answer from your own device and reads it. Only whoever shares the scene can ask, and a session without an agent is as before. One person has asked from a Quest 3. The manual page [Working on a Scene Together](https://clayground.mistergc.dev/docs/manual/session/#asking-an-agent-together) has the rest. ([#762](https://github.com/MisterGC/clayground/issues/762))
- **You choose the language you talk to the agent in.** *Language* under the scene has German, English and every other language you have a voice for, and *As spoken*, which is how it was. With one chosen, your question is understood in it and answered in it with its voice, also when it has a word of another language. The choice is kept for the next start. A scene that can be switched between languages takes the choice along with one line, `property string agentLanguage`, in a shared session also from your headset. Another voice in `agent.json` is used from the next question on, without a new start. It was run with scripted services. ([#768](https://github.com/MisterGC/clayground/issues/768))
- **You can allow the agent to search the web.** *May search the web* is beside *May change files*, off at first, and only there when the agent's service can search. While it searches, the line under the scene and the text in the headsets say so. A search leaves your computer; the agent is told not to put anything from the scene's files into it, which is no guarantee. It was run with a scripted agent. ([#768](https://github.com/MisterGC/clayground/issues/768))
- **You can let the agent look at the scene.** *May take pictures* is beside *May change files*, off at first. With it on, the agent can take a picture of what you see, at the window or in your headset, or from a place it chooses, for instance to check what it has just built. Your own view does not change meanwhile, and the line under the scene says when a picture was taken. The pictures go to the agent's service and from there to its model. The switch is there only when the service asks for pictures; [the manual](https://clayground.mistergc.dev/docs/manual/agent/#what-the-service-can-ask-for) says how it does that. It was run with a scripted service, and no model has looked at a picture yet. ([#798](https://github.com/MisterGC/clayground/issues/798))
- **The agent hears right after a change whether it worked.** The Dojo tells it whether the scene loaded and what went wrong, with file and line, also when a mistake shows only while a part runs or when you use it later. What was wrong before the change is marked as old. It is also told how many pictures a second the scene is drawn with, at the window and in your headset, so it can notice that it built something too heavy. It happens when the agent's service listens for it; [the manual](https://clayground.mistergc.dev/docs/manual/agent/#what-came-of-a-change) says how. It was run with a scripted service, and no model has heard of a mistake this way yet. ([#799](https://github.com/MisterGC/clayground/issues/799))
- **The agent knows the exact place you point at, on every thing.** When you say "put a pond there", it is told the spot and the way the surface faces, so it can put something onto a wall or a slope, too. Before, it only knew what the thing is called. It is also told where you are in the scene. This works at the window and in your headset, and for things without a name. The agent's service has to pass it on; [the manual](https://clayground.mistergc.dev/docs/manual/agent/#what-they-point-at) says how it is sent. It was run with a scripted service, and no model has used it yet. ([#800](https://github.com/MisterGC/clayground/issues/800))
- **An app can record what you say and play a voice, on a Mac and in a Quest 3.** `SpeechRecorder` from `Clayground.Sound` records while a button is held, and `SpeechPlayer` plays the recording or any other voice. The microphone is open only while it records, and in the headset a red dot shows it. The system asks you the first time; if you say no, the rest of the app works. An app names its reason with `MICROPHONE` in its `clay_app()` call. The new example `xr-voice` plays back what you said. It was built for the Quest and run with a file in place of the microphone; nobody has spoken into it yet. ([#760](https://github.com/MisterGC/clayground/issues/760))
- **An app says when the headset's volume is at 0.** A voice then plays to its end and nobody hears it. `XrScene` shows a line about it while a `SpeechPlayer` plays, and `SpeechState.deviceVolume` has the number on Android. ([#760](https://github.com/MisterGC/clayground/issues/760))
- **The Dojo comes as a folder to unpack for Windows.** It needs no Qt and no compiler: unpack it and start `claydojo.exe` with your scene. Sharing a scene, joining a friend's, `--agent` and the translation of shaders work as in a Dojo you built, and the licences of everything in it are in the folder. For now it is a download of the workflow *Dojo Package* on GitHub, which needs a login there. It was tried on GitHub's Windows computers and on nobody's own yet, and the programs are not signed, so Windows may ask before it starts them. The page [Desktop Packages](https://clayground.mistergc.dev/docs/getting-started/desktop-packages/#the-dojo-as-a-package) has the rest. ([#786](https://github.com/MisterGC/clayground/issues/786))
- **The Dojo comes as a folder to unpack for a Mac with an Apple chip, too.** It needs macOS 15 or later, no Qt and no compiler. Unpack it, type one line in Terminal that allows its programs, and start `./claydojo` with your scene. The line is needed because the package has no Apple developer id, so macOS holds back every program of it that a browser downloaded. It is a download of the same workflow on GitHub as the one for Windows, and both of one run are from one commit, so they can share a scene. It was tried on GitHub's Macs and on nobody's own yet. The page [Desktop Packages](https://clayground.mistergc.dev/docs/getting-started/desktop-packages/#starting-it-on-a-mac) has the line and says what macOS asks the first time. ([#808](https://github.com/MisterGC/clayground/issues/808))
- **`clay_app_package` can put several programs and the licence texts into a package.** `PROGRAMS` names the further ones, and `LICENSES` adds a folder with the licences of Qt and of every library, and stops when it does not know one. On a Mac it does the same for a program that is no app bundle. ([#786](https://github.com/MisterGC/clayground/issues/786), [#808](https://github.com/MisterGC/clayground/issues/808))
- **You can make the Quest app that fits a packaged Dojo with one command.** `tools/quest-run/quest-run --for ClaygroundDojo-windows-x64.zip` builds and signs it on a Mac from the commit the package names, and it installs over an earlier one. The Dojo says its commit with `claydojo --version` and in `commit.txt`, the app on the board where you type the code. The manual page [Working on a Scene Together](https://clayground.mistergc.dev/docs/manual/session/#an-app-for-somebody-elses-dojo) also says how to put the app on a headset from Windows; nobody has gone through that yet. ([#788](https://github.com/MisterGC/clayground/issues/788))
- **An Android app brings the licence texts of everything in it.** They are in `assets/licenses`: Qt's, those of what Qt has in it, and those of every library Clayground builds in. Before, only those of the network libraries were there. Packing an Android app needs Python 3 now. ([#731](https://github.com/MisterGC/clayground/issues/731), [#788](https://github.com/MisterGC/clayground/issues/788))

- **There is an empty room in which you build by talking.** The new example `empty-room` is a wide, bright space with a line on the floor every metre and nothing in it. Point somewhere and say what you want to see there; the agent builds it, changes it, makes it move, or takes it away again. It can also build a part of a lab, with buttons, switches and sliders that you use with the mouse or, in a headset, with the trigger. Every thing is a file of its own, so one with a mistake in it leaves the room and the others standing. The manual says [how to start it](https://clayground.mistergc.dev/docs/manual/agent/#an-empty-room-to-build-in). A real agent has built in it, asked by text; nobody has stood in it in a headset yet. ([#789](https://github.com/MisterGC/clayground/issues/789))
- **What the agent builds in the empty room can make sounds.** Ask for a volcano that rumbles, a frog that croaks or a monster that roars at the press of a button. The agent describes each sound in a few lines, so no sound file is needed. You hear a thing from where it stands, louder the nearer you come, at a window and in a headset. In a shared session everybody hears what sounds by itself; a button is heard where it was pressed. A sound ends when its thing is taken away or the scene is loaded again. A real agent has built three such things, asked by text. Their side and loudness were measured; nobody has listened to them yet. ([#802](https://github.com/MisterGC/clayground/issues/802))
- **Animals and plants that the agent builds in the empty room look of one piece and bend.** Ask for an elephant that walks and lifts its trunk: its back, its legs and its trunk are smooth bodies that get thicker and thinner, and not rows of balls. The agent also has an example for hills, shells and other surfaces it works out point by point. A real agent has built an elephant four times, asked by text, without a mistake in the scene; nobody has seen it in a headset yet. ([#803](https://github.com/MisterGC/clayground/issues/803))
- **`Limb3D` draws a trunk, a leg, a tail or a branch in your own scenes.** You give it the points of a line and how thick it is at each, and `bend` turns it at its points as a knee turns a shin. The skin has no gap, and what you point at or click is the shape you see, bent as it is. The manual shows [how to use it](https://clayground.mistergc.dev/docs/plugins/canvas3d/#limb3d). ([#803](https://github.com/MisterGC/clayground/issues/803))
- **A sound effect can come from a thing in your scene.** `SoundPlace` from `Clayground.Sound` says from which side and how loud somebody hears it, and `SfxPlayer` with `placed: true` plays it from there while both move. `SfxPlayer` also takes its `recipe` right in the QML, and `playing` says whether it still sounds. ([#802](https://github.com/MisterGC/clayground/issues/802))
- **A scene can use the trigger of a VR controller while you edit it.** `XrScene` says when a trigger is pulled and let go, with `triggerPressed` and `triggerReleased`, as long as no panel is open and no notes are taken. An action of the scene's own stopped working, and took others with it, as soon as the scene was loaded again. ([#789](https://github.com/MisterGC/clayground/issues/789))

### Changed

- **The Quest app is called *Clayground Live Preview* until the next release.** It is installed beside *Clayground Live* of version 2026.16, which stays as it is. Both devices of a session need the same version, so a Dojo of this version is joined with the new app. ([#762](https://github.com/MisterGC/clayground/issues/762), [#763](https://github.com/MisterGC/clayground/issues/763))
- **A joiner learns later that its host has crashed.** The host could only be away, so `hostLost()` comes after the 5 seconds of `gracePeriod` and the 30 of `holdTime`. On a local network it still comes after `gracePeriod`, because the host's computer says that the program has ended. When the host leaves with `leave()`, it comes at once as before. ([#325](https://github.com/MisterGC/clayground/issues/325))
- **A game that joins a code nobody hosts hears of it after some five seconds.** On desktop and mobile, `Network` reports it with `errorOccurred()` as soon as the server says that nobody is there; it was the 15 seconds of `connectionTimeout` before. ([#796](https://github.com/MisterGC/clayground/issues/796))
- **Clayground Live can ask for the microphone.** A scene you look at in it can record you once you have allowed that, so the question before you join somebody's session now says so. ([#760](https://github.com/MisterGC/clayground/issues/760))

### Fixed

- **A line that runs past the camera keeps the width you gave it.** On a `LineBatch3D` with its width in pixels, a line of 8 pixels that starts behind the camera grew to about 60 at the edge of the picture. A pattern measured in pixels (`patternUnits: "screen"`) had a wrong length on it as well, also with the line's width in the scene's units. ([#806](https://github.com/MisterGC/clayground/issues/806))
- **A broken message from outside no longer ends your Dojo or your game.** Over the internet a meeting server, or somebody who knew the first six digits or a game's network code, could end the program of the host or of a joiner with one message that made no sense. On the same Wi-Fi it was enough to hang up right after the first message. Now such a message is ignored: a try to join that it belongs to ends, and those who are connected stay connected. ([#833](https://github.com/MisterGC/clayground/issues/833))
- **The empty room names the file of a broken part correctly when a folder has a space in its name.** Its red sign, and the name an agent is told, had a piece of the path in front. ([#799](https://github.com/MisterGC/clayground/issues/799))
- **One player's relay server is enough for a network over the internet.** When only the host had a TURN server in `iceServers`, a joiner on a mobile network often did not get through to it on desktop and mobile. ([#797](https://github.com/MisterGC/clayground/issues/797))
- **A build directory you already have takes a changed patch of a fetched library.** It stayed with the copy it had fetched first, without a word. ([#797](https://github.com/MisterGC/clayground/issues/797))
- **A joiner who never gets through no longer takes a place in a network.** Their place counted towards `maxNodes` until the host left. It is free again after 20 seconds at most. ([#796](https://github.com/MisterGC/clayground/issues/796))
- **Labels written as a list in the QML show their text.** With `labels: [...]` on a `LabelBatch3D` only the plate was drawn, and without a plate nothing; the text came only when code called `setLabels()`. A change of the font no longer makes the text disappear either. ([#789](https://github.com/MisterGC/clayground/issues/789))
- **A scene with a `CustomMaterial` opens without a false error.** The Dojo and `clayrender` gave the shaders of such a material to `qsb`, which cannot compile them, and reported "qsb failed" at every start. ([#789](https://github.com/MisterGC/clayground/issues/789))
- **Android packages carry the part of Qt that plays sound files.** It was missing, so `Music` and a character's recorded speech had nothing to play with. An app grows by about 18 MB. Nobody has listened on a device yet. ([#760](https://github.com/MisterGC/clayground/issues/760))
- **The Dojo can compile a scene's shaders on a computer without Qt.** It takes the program for it, `qsb`, from the folder it lies in itself, if there is one, and only then looks in a Qt installation. When `qsb` cannot be started, the message says that; it spoke of a timeout before. ([#783](https://github.com/MisterGC/clayground/issues/783))
- **On Windows a scene can lie in a folder with an umlaut in its path.** Its SVG pictures were missing, and the log showed other letters in the path. ([#783](https://github.com/MisterGC/clayground/issues/783))
- **A reload no longer writes to a database under `/tmp`.** Nothing read it, and on Windows there is usually no such folder. ([#783](https://github.com/MisterGC/clayground/issues/783))
- **When the Dojo ends, nothing of it stays behind.** The live loader, the second program that shows your sandbox, stayed with its window, its session and its connection to the agent when the Dojo was killed or crashed. It now ends too, within five seconds. You can also stop the Dojo from a script: `kill` or `Ctrl+C` on macOS and Linux, `taskkill /PID` without `/F` on Windows, and its exit code is 0. ([#784](https://github.com/MisterGC/clayground/issues/784), [#522](https://github.com/MisterGC/clayground/issues/522))
- **On Windows a note in a scene is stored also when another program has its file open.** A virus scanner does that for a moment. The note showed, but was missing in the file until the next change to one. ([#787](https://github.com/MisterGC/clayground/issues/787))

## [2026.16] - 2026-12-27

You can walk through a 3D scene in a Meta Quest 3, change its code while you
stand in it, and let a friend on the same Wi-Fi see every change you save. A
scene can show a CAD file, in a window or in the headset. And a 3D world keeps
its moving things and its camera across a hot reload, as a 2D world already did.

VR is a preview. It was tried on one Quest 3 and a Mac, and so were the sessions
with a friend. Not tried yet: two headsets in one scene, a session between two
computers or on Windows, the upload to Meta's store for testers, the example
`xr-hall` and the Dojo's `--xr` in a headset, and `quest-run --wifi`.

### Added

- **You can walk through a 3D scene in a VR headset.** Put the scene inside `XrScene` from the new module `Clayground.Xr`. Real steps move you one to one, the left stick walks, and the right stick turns you in steps or aims a teleport. The same scene also shows in an ordinary window, so you can build it without the headset on; the example `xr-room` is a room to try both in. The module is built only when your Qt has its VR module, and without it everything builds as before. ([#672](https://github.com/MisterGC/clayground/issues/672), [#733](https://github.com/MisterGC/clayground/issues/733))
- **Each person chooses in the headset how they are moved, to keep motion sickness down.** While the stick moves you, the edge of the view is covered. A panel, shown at the first start and later with the left menu button, sets how much is covered, how you turn, and whether you walk by stick or only teleport. With the choice "Monitor" you stand still and watch the walk on a screen in front of you; this needs Qt 6.11. The choices are kept for the next start. ([#673](https://github.com/MisterGC/clayground/issues/673), [#706](https://github.com/MisterGC/clayground/issues/706), [#733](https://github.com/MisterGC/clayground/issues/733))
- **The same movement works without VR.** `Locomotion3D` from `Clayground.Canvas3D` moves a viewer by teleport, turns and walking, stops at walls and follows ramps and low steps. `ComfortVignette3D` covers the edge of the view meanwhile. Both take plain values, so a test, a keyboard or a gamepad can drive them, as in the example `locomotion`. ([#668](https://github.com/MisterGC/clayground/issues/668), [#669](https://github.com/MisterGC/clayground/issues/669), [#736](https://github.com/MisterGC/clayground/issues/736))
- **You can point at things in the headset with a laser pointer.** The grip, the button under your middle finger, switches a beam on and off that ends in a dot on what you point at. You can walk, turn and teleport with it. An app reads the place and the object it meets from `laser` on `XrScene`. ([#734](https://github.com/MisterGC/clayground/issues/734))
- **You can leave notes in a scene while you are in the headset.** Switch on *Take notes* in the settings, point at a place, pull the trigger, and pick a phrase or type a text. The notes are still there after a restart, and `quest-run <app> --notes` copies them to your computer as JSON. An app offers this with one line, `notes.scene: "hall"`. ([#735](https://github.com/MisterGC/clayground/issues/735), [#742](https://github.com/MisterGC/clayground/issues/742))
- **One command brings an app onto the Quest.** Add `QUEST` to an app's `clay_app()` call, and `tools/quest-run/quest-run xr_room` builds it, signs it, installs it, starts it and prints its log. It works for apps in your own project too, and builds only what changed. ([#672](https://github.com/MisterGC/clayground/issues/672), [#699](https://github.com/MisterGC/clayground/issues/699))
- **A scene can be changed while you stand in it.** `tools/quest-run/quest-run --sbx Sandbox.qml` shows a sandbox on the Quest, and each save shows there one to two seconds later while you stay where you are. A save with an error leaves the last good scene standing. On a Mac, `claydojo --xr --sbx Sandbox.qml` does the same in Meta's simulator. ([#676](https://github.com/MisterGC/clayground/issues/676), [#700](https://github.com/MisterGC/clayground/issues/700))
- **A friend on the same Wi-Fi can join your Dojo and see every change you save.** Start it with `--share` and tell them the twelve digits it shows; they start theirs with `--join`, or the app Clayground Live on a Quest 3, and type them. They are asked before your program runs on their device, and then you see where the other one is and looks. Only the sandbox's folder is sent, without hidden files and what git ignores. Both need the same version of Clayground; the manual page [Working on a Scene Together](https://clayground.mistergc.dev/docs/manual/session/) has the rest. ([#743](https://github.com/MisterGC/clayground/issues/743))
- **In a session you can point at things and leave notes for each other.** A beam from your hand, or from your mouse at a window (`Ctrl+P`), shows everybody what you mean. A note (`Ctrl+N` at a window) shows for everybody within a second, and everybody can change or delete it. The notes stay in a file on the computer of whoever shares the scene. ([#746](https://github.com/MisterGC/clayground/issues/746), [#747](https://github.com/MisterGC/clayground/issues/747))
- **Two people can meet in one VR scene.** In the new example `xr-meet` one person opens a room, the other finds it on a board and joins with a click, and each sees the other's head and hands move. On your own you can meet a made-up person that a Mac plays. ([#702](https://github.com/MisterGC/clayground/issues/702))
- **A Quest app can go to testers through a private channel of Meta's store.** `tools/quest-run/quest-upload xr_room` signs the app with your release key, checks it against Meta's packaging rules and uploads it; `--dry-run` does all of that but the upload. The key and the passwords stay outside the repository. The manual page "Quest Apps for Testers" has the steps, from registering the app to the invite. ([#701](https://github.com/MisterGC/clayground/issues/701))
- **The example `xr-hall` shows how to build a larger VR scene.** It is an exhibition hall with columns, a gallery with stairs and six named exhibits. Its many equal parts are drawn together to save time. For a shader of your own, `encodesColors` on `XrScene` says how to write colours so that they look right on a Quest and in Meta's simulator. ([#736](https://github.com/MisterGC/clayground/issues/736))
- **The manual says how to start with VR.** The page "VR" explains how you move, every comfort setting, how to check an app without a headset, and what is not supported. "VR Setup on a Mac" goes step by step from the tools to an app on the Quest. ([#670](https://github.com/MisterGC/clayground/issues/670), [#675](https://github.com/MisterGC/clayground/issues/675))
- **A CAD file can be shown in a 3D scene.** `CadFile` from the new module `Clayground.Cad` reads a DXF file, a format most CAD programs can write, and `CadView3D` from `Clayground.Cad3d` draws its solid shapes and its lines in their colours. It has the size the file's unit says, or a scale you set, and its layers can be switched on and off. Texts, blocks and other parts that are not read are counted by name, so you know what is missing. The example `cad` and the manual page "CAD Files" show how. ([#663](https://github.com/MisterGC/clayground/issues/663), [#664](https://github.com/MisterGC/clayground/issues/664), [#666](https://github.com/MisterGC/clayground/issues/666))
- **The Dojo shows a DWG file and follows it when it is saved.** DWG is AutoCAD's own format. The Dojo converts it to DXF with a program you install and name in `CLAY_DWG_CONVERTER`, such as LibreDWG's `dwg2dxf`; Clayground brings none along. When you save the drawing in your CAD program, the scene reloads. ([#665](https://github.com/MisterGC/clayground/issues/665))
- **You can walk around a CAD file in the headset.** The new example `xr-cad` puts it on a table, or on the floor once it is too large for one, and buttons on the controllers change its scale between 1 : 1000 and 1000 : 1. Its script `show.sh` takes a DXF or DWG file of your own. ([#674](https://github.com/MisterGC/clayground/issues/674))
- **The entities of a 3D world are where they were after a reload.** A `ClayWorld3d` keeps the place, rotation and speed of every moving entity directly in its `root` that has an `objectName`, with no code in the game. Joints, a character's fall speed and bodies inside other nodes start anew. ([#661](https://github.com/MisterGC/clayground/issues/661))
- **A 3D scene's camera looks where it looked after a reload.** The free camera of a `ClayWorld3d` is kept by itself; `keepCameraState: false` switches that off. An `OrbitCamera3D` is kept once you give it a `stateName`, and any other camera with a `SceneState` part, which the manual shows. ([#662](https://github.com/MisterGC/clayground/issues/662))
- **A game says which entities its world keeps across a reload.** When all enemies share one `objectName`, set `entityKey` to a property that differs for each, and every one gets its own state back. `keepState: false` makes an entity start where the code puts it. ([#657](https://github.com/MisterGC/clayground/issues/657))
- **The Dojo can watch a folder outside the sandbox's own.** With `--watch ../sound` it also reloads when a file in that folder changes, for a game whose sounds or pictures lie elsewhere. ([#461](https://github.com/MisterGC/clayground/issues/461))
- **Far labels can be kept large enough to read.** `minViewAngle` on `LabelBatch3D` is the smallest size, as an angle, that a label has for the eye. It is off by default. ([#748](https://github.com/MisterGC/clayground/issues/748))
- **Networking works in Android apps, and games find each other on the same Wi-Fi.** `LanRooms` from `Clayground.Network` lists the open games of the same app nearby, so nobody types a code. An open game lets in whoever asks on that Wi-Fi; a `password` keeps others out. It was used between a Mac and a Quest 3; a browser page cannot search. ([#702](https://github.com/MisterGC/clayground/issues/702))
- **An app can tell which encrypted connection it is on.** `Network.connectionFingerprints(nodeId)` gives both ends the same text, and a different one for every connection, so a tool can tie something to it. It is empty in a browser. ([#743](https://github.com/MisterGC/clayground/issues/743))

### Changed

- **Labels with a plate that may overlap belong into one `LabelBatch3D`.** There a near label still covers a far one. A label of another batch, or a half-transparent line, can now show in front of a nearer plate when it is drawn later; the fix for the Quest below needs this. In a scene that is not for a Quest, `writesDepth: true` on each batch brings the old order back. ([#748](https://github.com/MisterGC/clayground/issues/748))
- **A saved entity state waits one second for its entity, no longer for the whole session.** Before, an entity the game created minutes after a reload could jump to the place an older one of the same name had. `stateWaitMs` on the world changes the time. ([#657](https://github.com/MisterGC/clayground/issues/657))
- **An Android app has another id by default, `org.clayground.<name>`.** It was `clayground.examples.<name>`, and Android takes an app with another id for a new one. `APP_ID` in the `clay_app()` call sets your own, also the old one. `Clayground.Ai` is no longer part of Android builds, because it would make every app much larger. ([#672](https://github.com/MisterGC/clayground/issues/672))
- **The web runtime is built with Qt 6.11.3.** It was Qt 6.10.1 before. The largest file a player downloads grows from 40 to 43 MB.

### Fixed

- **Labels with a plate are drawn whole on a Quest 3.** Parts of the letters or of the plate were missing while the head moved. Letters and plate are now drawn in one step. ([#748](https://github.com/MisterGC/clayground/issues/748))
- **The text of far labels is steady and easier to read.** Letters a few pixels high shimmered when the camera moved, because their thin strokes were in one picture and not in the next. This holds for `LabelBatch3D`, and for `PathLabel3D` with `glyphPlacement: true`. ([#748](https://github.com/MisterGC/clayground/issues/748))
- **Android apps build again, with the files of the Qt you use.** The template that `clay_app()` used dated from before Qt 6.6. A folder named with `ANDROID_DIR` was ignored and is now used. ([#672](https://github.com/MisterGC/clayground/issues/672))
- **An Android app keeps what it stores.** `KeyValueStore`, and anything else that uses `QtQuick.LocalStorage`, could store nothing there, because the package lacked the database driver. ([#673](https://github.com/MisterGC/clayground/issues/673))
- **Opening a network on a Mac no longer fails now and then.** With `signalingMode` set to `Local`, about one try in 200 ended with "WebSocket connection failed", because another program was using the same port. ([#702](https://github.com/MisterGC/clayground/issues/702))
- **On Windows opening a network no longer fails until a restart.** The part that serves all connections could stop while the game went on. The fix comes from libdatachannel 0.22, the library Clayground uses for this. ([#421](https://github.com/MisterGC/clayground/issues/421))
- **Closing a network no longer crashes now and then.** A game that had opened one with `signalingMode` set to `Local` could crash when it closed it or quit.
- **A 3D world stops while the Dojo is paused.** Its bodies went on falling while a 2D world beside them stood still. Stepping by frames and slowing down still reach only a 2D world. ([#660](https://github.com/MisterGC/clayground/issues/660))
- **What a lab scene declares with `SceneState` comes back after a reload.** It started anew without a word, because a lab decides by itself what is kept. Where any other sandbox leaves such a part out, the log now names it. ([#656](https://github.com/MisterGC/clayground/issues/656))
- **The inspector and `clayrender` find the 3D view in more scenes.** They said "no View3D in this scene" when the `View3D` had a property or function of its own, as every `ClayWorld3d` has. ([#700](https://github.com/MisterGC/clayground/issues/700))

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

[2026.16]: https://github.com/MisterGC/clayground/compare/v2026.15...v2026.16
[2026.15]: https://github.com/MisterGC/clayground/compare/v2026.14...v2026.15
[2026.14]: https://github.com/MisterGC/clayground/compare/v2026.13...v2026.14
[2026.13]: https://github.com/MisterGC/clayground/compare/v2026.12...v2026.13
[2026.12]: https://github.com/MisterGC/clayground/compare/v2026.11.1...v2026.12
[2026.11.1]: https://github.com/MisterGC/clayground/compare/v2026.11...v2026.11.1
[2026.11]: https://github.com/MisterGC/clayground/compare/v2026.9...v2026.11
[2026.9]: https://github.com/MisterGC/clayground/compare/v2026.8...v2026.9
[2026.8]: https://github.com/MisterGC/clayground/compare/v2026.7...v2026.8
