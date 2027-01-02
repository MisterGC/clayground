---
layout: docs
title: Working on a Scene Together
permalink: /docs/manual/session/
---

You share a sandbox from your Dojo, and a friend sees it on their own computer or
in their Quest 3, on the same Wi-Fi or [in another place](#over-the-internet). Every
save of yours that loads shows there too, whether you made it or an agent did. Each of
you moves freely, and you see where the other one is, what they point at, and the notes
they leave.

> **Status.** A Quest 3 has joined a session of a Mac over the Wi-Fi, and the
> shared pointer and shared notes worked. Two computers have not been tried yet. Over the
> internet two people with a Quest 3 each, in two different networks, joined a scene shared from a Mac.
> Both were connected directly, saw the same room, and had the part an agent built there. Before that,
> one Quest 3 on a phone's hotspot was in for a minute and a half: 168 ms there and back, and a save
> showed after about two seconds. A network that was made to drop out has not been tried, and a relay
> server only on the same Mac.

## Start

Both of you need the same version of Clayground, [built](../../getting-started/),
and the same Wi-Fi.

1. **You** share a sandbox:

   ```bash
   ./build/bin/claydojo --share --sbx examples/xr-hall/Sandbox.qml
   ```

   The line under the scene shows a code of twelve digits, the folder that is
   shared, and how many files that is and how large. Look at that line before you
   tell anybody the code.
2. **Your friend** joins:

   ```bash
   ./build/bin/claydojo --join
   ```

   and types the code you read to them.
3. Your friend is asked whether to join *your* session, and picks *Join and run it
   here*. The scene comes up, and your line says that they are here.
4. Change something and save.

You are shown to each other by your login name; `--as Anna` gives another one.

On a Mac, macOS may ask at the first start whether the program may find devices
on your local network, and whether it may accept incoming connections. Both of
you say yes to both; without that you do not find each other. Said no by
mistake? It is under *System Settings*, *Privacy & Security*, *Local Network*, and
under *Network*, *Firewall*.

### In a Quest 3

Install the app *Clayground Live Preview* once, with the headset on the cable and the
[tools for it](../vr-quest-setup/):

```bash
tools/quest-run/quest-run xr_live
```

Somebody without these tools gets the app from you as a file, see
[below](#an-app-for-somebody-elses-dojo).

Until the next release it has this name and an id of its own, so *Clayground Live* of version
2026.16 stays installed beside it. That one joins only a Dojo of version 2026.16.

From then on it starts from the headset's library, under *Unknown Sources*,
without a computer. Type the code on its board with a controller. A on the right
controller brings the board back, to leave.

It has to be the same version of Clayground as the other one's Dojo, so install it
again after an update. That includes the changes that brought the pointers, the notes, the
agent, its character and the way to move it, and what the agent hears of its changes: an app or a
Dojo from before says when joining that the two do not fit together.

### An app for somebody else's Dojo

Whoever has the [Dojo as a package](../../getting-started/desktop-packages/#the-dojo-as-a-package)
needs the headset app that was built from the same commit: two builds with the same version
number can refuse each other. One command on a Mac with the [tools for it](../vr-quest-setup/)
makes that app from the package, its zip or the unpacked folder:

```bash
tools/quest-run/quest-run --for ClaygroundDojo-windows-x64.zip
```

The package for a Mac, `ClaygroundDojo-macos-arm64.zip`, works the same; both of one run of the
workflow are from one commit and fit the same app. The command reads the commit from `commit.txt` in
the package, builds the app from that commit in a
checkout of its own and signs it. The last lines name the file, for example
`xr_live-2026.16-1a2b3c4d.apk`. A commit in place of the package works as well. It has to be on a
branch or a tag of your repository or of its origin; a package that a pull request built names
one that is not, so take a package built from a branch.

**To compare the two:** the app shows its commit at the bottom of the board where you type the
code. The Dojo says it with `claydojo --version`.

**A later app installs over an earlier one**, because all of them have the same id, are signed
with the same key and count their version code up. The key is
`~/dev-keys/quest-dev.keystore` on your Mac. Keep a copy of it: an app signed with another key
installs only after the old one was removed.

**With the release of v2026.17** the app gets the name *Clayground Live* and the id
`org.clayground.xr_live` back. An installed *Clayground Live Preview* is then a second app
that is not updated any more. Remove it with
`adb uninstall org.clayground.xr_live_preview`.

The licences of Qt and of every library in the app are in the file itself, which is a zip:
`assets/licenses/README.txt` says what is whose.

### Putting the app on a headset from Windows

You need the app's file, a USB-C data cable and `adb`, a small program of Google's. Qt, Android
Studio and Java are not needed.

> **Status.** Written from Google's and Meta's pages. Nobody has gone through it on Windows yet.

1. **Switch developer mode on.** In the Meta Horizon app on your phone, tap the headset icon,
   your headset, *Headset Settings*, *Developer Mode*. Meta asks for a
   [developer account](../vr-quest-setup/#the-quest-3-in-developer-mode-checked) before that.
2. **Install Meta's driver.** Download the
   [Oculus ADB Drivers](https://developers.meta.com/horizon/downloads/package/oculus-adb-drivers/),
   unpack them, right-click `android_winusb.inf` and choose *Install*. On Windows 11 it can be
   under *Show more options*.
3. **Get `adb`.** Download Google's
   [platform tools for Windows](https://developer.android.com/tools/releases/platform-tools) and
   unpack them. Put the app's file into the unpacked folder `platform-tools`.
4. **Connect the headset** with the cable and put it on. When it asks whether to allow USB
   debugging, choose *Always allow from this computer*.
5. **Open a terminal in the folder** `platform-tools`: right-click in it, *Open in Terminal*.
   See whether the headset is there:

   ```powershell
   .\adb devices
   ```

   It has to say `device` behind a number. `unauthorized` means that the question in the headset
   is still open; an empty list, that the cable or the driver does not work.
6. **Install the app**, with the name of your file:

   ```powershell
   .\adb install -r xr_live-2026.16-1a2b3c4d.apk
   ```

   It ends with `Success`. The app is in the headset's library under *Unknown Sources*, and the
   cable can go.

To see which one a headset has, without putting it on:

```powershell
.\adb shell dumpsys package org.clayground.xr_live_preview | findstr versionName
```

| What `adb install` says | What to do |
|---|---|
| `INSTALL_FAILED_UPDATE_INCOMPATIBLE` | The app there was signed with another key. Remove it with `.\adb uninstall org.clayground.xr_live_preview`, and install again |
| `INSTALL_FAILED_VERSION_DOWNGRADE` | The app there was made later than this one. Have the one you need made again, or remove the one that is there |

### With you in the headset

`--share --xr` shares the sandbox while the [Dojo shows it in your own
headset](../vr/#in-the-dojo-on-a-mac). Read the code from the window before you put
the headset on.

## Over the internet

Your friend is somewhere else? Add `--internet`:

```bash
./build/bin/claydojo --share --internet --sbx examples/xr-hall/Sandbox.qml
```

The code has eighteen digits then. Your friend needs no option: they start with `--join`, or
*Clayground Live Preview* in the Quest, and type all eighteen. Everything on this page works as on
the same Wi-Fi. To talk to each other, call each other on the phone.

- **The first six digits say where the session is.** A meeting server on the internet brings the
  two of you together by them. After that you are connected directly, and what you send does not go
  through it.
- **The other twelve are the secret.** They never leave your two devices.
- **Without `--internet` nothing leaves your Wi-Fi**, and a code of twelve digits is never looked up
  outside it, also with a wrong digit or one too many.

Not every pair of networks lets two devices connect directly. When it does not work, both of you
read so. Then one of you takes another network, or you name [a relay server](#a-relay-server).

While it is tried, your friend reads what goes on and for how many seconds. *Stop* leads back to the
code, which is still there. After 30 seconds without a connection it ends by itself and says why;
*Find it* tries again. On the same Wi-Fi it is the same. A connection that is lost later, in the
scene, is [brought back](#when-a-connection-drops) without an end.

Once you are connected, the line under the scene says which way it goes, for you behind each name and
for your friend behind yours: *direct* or *through the relay*.

### What others on the internet can see

| Who | What they learn |
|---|---|
| The meeting server, by default the public one of the [PeerJS](https://peerjs.com/) project | The six digits, that it is a session of Clayground, when it is there, and the network addresses of the two of you. No name, no file and none of the twelve digits |
| A server that tells your device its address as seen from outside, by default Google's (*STUN*) | Your network address, and when you asked |
| Your friend, and you of them | Each other's network address |
| [A relay server](#a-relay-server), only when you name one | Your network address and your login there, the network address of everybody who tries to join, and when and how much goes through it. No name, no file and none of the eighteen digits |
| Somebody who guesses the six digits | That a session is there, and your network address. Without the twelve they learn no name and get no file |

What goes between you is encrypted. Both of you make the key for it from the twelve digits and from
this one connection, so somebody in between ends up with another key, the meeting server included.
It cannot find the digits out from what it has seen either. It can only guess: one code for each
connection, and after ten wrong ones your Dojo answers one a second. For all codes that takes some
30,000 years. What it can do is keep you from finding each other, also again after a dropout. Those who
are connected stay so whatever it says. A broken message, from the server or from somebody who
guesses the six digits, is ignored, and a try to join that it belongs to starts again.

### A meeting server of your own

Any [PeerJS server](https://github.com/peers/peerjs-server) will do. Both of you name it before you
start the Dojo:

```bash
export CLAY_SESSION_MEETING=wss://meet.example.org/peerjs
export CLAY_SESSION_STUN=stun:meet.example.org:3478
```

A `wss` server needs a certificate that each of your devices trusts. When a device refuses it, you
only read that the meeting server does not answer. Why it was refused is in the terminal the Dojo was
started in. The `verifySignalingCertificate` named there is for apps of your own: a session has no
such switch.

`CLAY_SESSION_STUN` is the server that tells a device its address, and `none` asks nobody: that
works only when one of you can be reached without. The headset's app is given both when you start it
from the computer, each time:

```bash
tools/quest-run/quest-run xr_live -- --meeting wss://meet.example.org/peerjs --stun stun:meet.example.org:3478
```

### A relay server

You need one when both of you read that *no direct connection comes about* and neither can take
another network. It is a computer on the internet that both of you can reach. It takes what one of you
sends and passes it on to the other. While a direct connection comes about, nothing goes through it.

Only you name it, whose sandbox it is. Put its address and your login there into a file, for example
`~/.config/clayground/relay.json`:

```json
{
  "address": "turn:relay.example.org:3478",
  "username": "anna",
  "password": "a-long-password"
}
```

and start your Dojo with it:

```bash
./build/bin/claydojo --share --internet --relay ~/.config/clayground/relay.json --sbx examples/xr-hall/Sandbox.qml
```

- **Your friend needs nothing for it**, neither the file nor a login, also in the headset. Your Dojo gets
  an address at the relay, and your friend is connected to that.
- **The login stays with you.** It is used at the relay and goes to nobody else. No sandbox can read it
  from the session, and the Dojo does not start when the file lies in the sandbox's folder, which goes to
  your friend.
- **You read at once when it does not work.** The Dojo asks the relay when it starts. If that does not
  answer, or not to your login, the line under the scene says so within ten seconds.

**What it can see** is in [the table above](#what-others-on-the-internet-can-see). What goes through it is
encrypted between your two devices as on the direct way, so the relay can neither read nor change it. It
can hold it back.

**What it does not help with:** a network that lets no UDP out at all, as some offices and hotels do.
Clayground reaches a relay by UDP only, so an address that begins with `turns:` or ends with
`?transport=tcp` is refused.

#### Running one

Any TURN server will do, a paid service with a fixed login or a program of your own, such as
[coturn](https://github.com/coturn/coturn), on a computer with an address on the internet. This is a whole
`turnserver.conf` for it:

```ini
listening-port=3478
min-port=49152
max-port=49251

realm=relay.example.org
user=anna:a-long-password

# A place on it is held for ten minutes, and each try to join takes one
user-quota=50
total-quota=50

# Only what a session needs
no-tcp
no-tls
no-dtls
no-tcp-relay

# It must not lead into the network it stands in
no-multicast-peers
denied-peer-ip=10.0.0.0-10.255.255.255
denied-peer-ip=100.64.0.0-100.127.255.255
denied-peer-ip=169.254.0.0-169.254.255.255
denied-peer-ip=172.16.0.0-172.31.255.255
denied-peer-ip=192.168.0.0-192.168.255.255
denied-peer-ip=fc00::-fdff:ffff:ffff:ffff:ffff:ffff:ffff:ffff
denied-peer-ip=fe80::-febf:ffff:ffff:ffff:ffff:ffff:ffff:ffff
```

Its firewall has to let in UDP on port 3478 and on 49152 to 49251. When the computer has another address
itself than the one it is reached at, as with many providers, add `external-ip=` with both, the outer one
first: `external-ip=203.0.113.7/10.0.0.5`.

The user is only for you, so take a password you use nowhere else. To change it, change it in both files
and start both programs again.

> **Status.** A session ran through coturn 4.6.3 with these lines, on one Mac on which nothing else was let
> through. No relay has been tried on the internet yet.

### Trying it between two networks

With a Mac, a Quest 3 and a phone, in some ten minutes:

1. Install the app from the same state of the code as your Dojo:
   `tools/quest-run/quest-run xr_live`.
2. Leave the Mac in your Wi-Fi. Switch your phone's Wi-Fi off and its hotspot on, and choose that
   hotspot in the Quest's Wi-Fi settings.
3. Start the session on the Mac:
   `./build/bin/claydojo --share --internet --sbx examples/xr-hall/Sandbox.qml`. Go on when the
   line under the scene no longer says *Asking the meeting server*.
4. Start *Clayground Live Preview* in the Quest, type the eighteen digits, and join.
5. Look into the Dojo's log. Some six seconds after you came in it says how you are connected and
   how long there and back takes, for example *Session: the connection to Quest 3 is direct, from
   one network to another, 48 ms there and back*. *In the same network* means that the Quest is still
   in your Wi-Fi, and *goes through a relay server* that there was no direct way.
6. Change something and save, point at something, leave a note, and walk about while you look at
   yourself in the Mac's window.

When it says that no direct connection comes about, note which networks they were. That is the case
[a relay server](#a-relay-server) is for.

To see where it stops, let both sides write down what the network library does:

```bash
CLAY_NETWORK_LOG=1 ./build/bin/claydojo --share --internet --sbx examples/xr-hall/Sandbox.qml 2>&1 | tee dojo.log
tools/quest-run/quest-run xr_live -- --network-log 2>&1 | tee quest.log
```

In `quest.log`, `Message type: "CANDIDATE"` is an address of the other one that arrived, and
`Changed ICE state to` says how the search for a way went on. Without these options nothing of it is
written. Both files hold your addresses and the keys of this connection: read them before you give
them to anybody.

## What you see of each other

- Somebody in a headset is a head and two hands that move as theirs do.
  Somebody at a window is a head with a screen in front of it, where the camera is,
  looking where it looks.
- You start at the same place, the one the sandbox's camera has. A head nearer
  than 40 cm is not drawn, so walk a step to see each other.
- A person is drawn as large as in real life when one unit is one centimetre, as
  in the headset. A scene in other units still works; the heads in it are too
  large or too small.
- A sandbox without a `View3D` works too, without anybody in it.
- After a save everybody stands where they stood. At a window that is the camera,
  unless the save itself gave it another start.

### When a connection drops

A Wi-Fi that is gone for some seconds ends nothing. Whoever dropped out stays where they
were and is drawn paler, and your line says *Ben (away)*. Their line says that the
connection was lost and that it is being brought back, and to them everybody else is
paler. The devices find each other again by themselves, also through a relay server. What
was saved, said by the agent or done to the notes meanwhile arrives then, and nobody is asked
again whether to join.

A place is kept for 30 seconds. After that the figure goes, and your line says that they
have left. They keep the last scene, and come in again by themselves once the session can be
reached. To keep places for another time, set the seconds before you start your Dojo; it is
the one of whoever shares that counts, and `0` keeps none:

```bash
export CLAY_SESSION_HOLD=60
```

> **Status.** Run on one Mac, directly and through a relay server on the same Mac, with
> connections that were cut on purpose. Nobody has tried it with a real Wi-Fi yet.

## Showing what you mean

Switch your pointer on, and everybody in the session sees a beam from you to a dot
on what you point at, in your colour.

- **In a headset** press the grip, the button under your middle finger. It is the
  [laser pointer](../vr/#showing-what-you-mean) you have without a session, too, and
  looks the same to you.
- **At a window** press *Pointer* in the line under the scene, or `Ctrl+P` (`Cmd+P` on
  a Mac), and point with the mouse. The scene still gets the mouse, so you can drag to
  look around meanwhile. You see your own beam in red. When the mouse leaves the
  scene, the beam is gone until it is back.
- **The same again** switches it off.

The dot is where you see it, at the same place of the scene for everybody, also while
you walk and right after a save. The beam starts in your hand, or at the lower edge
of the screen in front of your head. Each of the others has a colour of their own,
the one of their head and hands. It can be another one in your picture than in
somebody else's, so say "the box on the left" and not "where the blue one points".

- **When there is no dot**, you point at nothing that can be met: a model has to be
  `pickable: true`, as for the laser pointer in a headset. The beam then ends after
  10 m.
- **Your pointer is off** when you have just joined, and when you had left. When somebody
  else's connection is lost, their beam goes after a second.
- **While you take notes** in a headset, the beam you do it with is only yours. If you
  pointed before, the others see your beam again when you are done.

## Leaving notes for each other

Everybody in the session sees the same notes, each at its place in the scene, with its
text and the name of who left it. A new one, a change and a deletion show for all of you
within a second. Everybody may change and delete every note, also one of somebody else.

- **In a headset** it goes as [without a session](../vr/#leaving-notes-in-a-scene): *Take
  notes* on the comfort settings, then the trigger.
- **At a window** press *Notes* in the line under the scene, or `Ctrl+N` (`Cmd+N` on a
  Mac). An amber beam goes to the place under the mouse; click there, then pick a phrase
  or type a text, and press Return to leave it. A click on a note opens it, to read, change
  or delete it; Escape gives up what you typed. While *Notes* is on, a click for a note
  presses nothing in the scene. You can still drag to look around, and a click where there is
  nothing to leave a note on is the scene's.
- **The notes show all the time**, also while you take none. Their texts show when you are
  near: 2.5 m in a headset, 6 m at a window.
- **A note can only be left on what is `pickable`**, as with the pointer.

What two of you do at once comes out the same for both:

- When you change the same note, the later change stays. If somebody changes or deletes a
  note while you have it open, the page says so, and what you typed is still there.
- A save leaves the notes where they are, and the page you are writing in stays open.
- When the connection is lost, you still see the notes. What you leave
  [while it is being brought back](#when-a-connection-drops) goes to the others then. Later a
  page that is open keeps your text, and you leave it when the session is back.

A note has up to 200 letters on one line, and a scene up to 500 notes in a session. Text
from somebody else is always shown as plain text.

### Who keeps the notes

You do, whose sandbox it is. They are in one file on your computer, the same one the Dojo
uses for this sandbox [when you are in the headset](../vr/#reading-them-on-the-computer), so
they are there after the session and in the next one. The Dojo's log says where:
*the notes of this scene are kept in ...*. The file has the names, too.

- **Notes from before go along.** Those you left in this scene without a session are in that
  file, and whoever joins sees them. The line under the scene says how many there are before
  anybody has joined. Notes of your other scenes stay with you.
- **Your friend keeps nothing.** On their side the notes are gone when they leave. Notes of
  their own are never sent, also not those of a scene of the same name.
- **"Delete all" is for everybody**, says so, and also empties your file, whoever pressed it.
  Before that the file is copied beside itself, as the same name with `.before-delete-all` at
  the end. To have the notes back, end the Dojo and give the copy the name of the file. Every
  "Delete all" leaves a copy of its own: the later ones end in `2`, `3` and so on. They stay
  until you delete them.

## Asking an agent together

Start your Dojo with `--agent` as well, and you can ask an
[agent](../agent/) about the scene while you stand in it with the others. Everybody hears the
answer, each from their own device, and reads the question and the answer.

```bash
./build/bin/claydojo --share --agent agent.json --sbx examples/xr-hall/Sandbox.qml
```

> **Status.** One person has asked from a Quest 3 and heard the answer. In a session over the internet with
> two Quest 3, one of the two people asked by voice, and both saw what the agent built. Everything else with
> two guests was run as programs on one Mac, with recorded questions and scripted services.

- **Say which headset is yours.** Join with it like anybody else. Then press *Which headset is
  mine?* in the line under the scene and pick it. That headset says that it is yours now. If it is
  the other one, pick again.
- **Ask from there.** Hold B on the right controller, speak, and let go. The headset asks once
  whether the app may use the microphone. A red dot shows while it records, and what you say goes to
  your Dojo.
- **Point at what you mean.** With the [laser pointer](#showing-what-you-mean) on something,
  "paint this red" is understood. It counts what the beam is on when you let go, or when you began
  if it is on nothing then.
- **A short press of B** stops the answer for everybody.
- **Everybody sees the agent's [character](../agent/#the-character-in-the-scene)** at the same
  place, beside where people start. It looks at your eyes while you speak, and thinks from the moment
  you let go of B. When you go to another place, it comes along with you, and not with the others. Each of you
  hears its voice from where it stands.
- **You can put the character somewhere else**, from the window of your Dojo with the mouse or from
  the headset you marked with the trigger, as
  [without a session](../agent/#the-character-in-the-scene). Everybody sees it go there and stand
  there. Nobody else can move it: when they press on it, that goes to what is behind it. Once you go
  to another place, it comes along again.
- **The text** stands over the character's head. From more than some 6 m away it stands below your
  line of sight instead and comes along when you walk on, and so does what is said about your headset
  alone. It goes 15 seconds after the answer has ended.
- **Close the text** when you have read it: point a controller at it and pull the trigger, or click
  it at a window. It closes for you alone, and the voice goes on. It is
  [back with something new](../agent/#asking).
- **At your computer** you can still ask with the key. The answer is heard there only while no
  headset is marked, so you do not hear it twice; *Sound here* switches it on again.
- **Whether it may change files, search the web or take pictures** is switched under the scene, as
  without a session. What it changes shows for everybody like any save of yours, and
  [runs on their devices](../agent/#what-it-may-change). While it searches, or when it took a
  picture, everybody reads that.
- **A picture it takes** is [what you see in your headset](../agent/#letting-it-look-at-the-scene), or the
  scene from a place it chooses. The others are in it where they stand, and notes that show at your
  computer can be.
- **The language** you talk in is chosen there as well. A scene that
  [tells its language](../agent/#the-language) does it from your headset, too: hold Y on the left
  controller for a second to switch the scene, and you ask in the language it shows then. It needs a
  scene that [can be switched](../agent/#the-language). What the others do with theirs changes nothing.

Only you can ask, because it is your agent. Somebody else who presses B is told so, and their
microphone stays closed. The mark holds until you take it away, the headset leaves, or your Dojo
starts again.

Without `--agent`, or while the agent's service is not there, a session is as it always was:
nothing about an agent shows, no character is there, and B does nothing.

## Who can join, and what runs where

What your friend sees is a program from your computer. It runs on theirs with
their rights, and so does every change you save. It could read their files. It could
also listen through their microphone: when they allowed the Dojo or the headset's app
to use it at any time before, a scene can do so without asking them again.
That is why they are asked, by name, before anything is fetched. Join only
somebody you trust, and share a code only with whom you mean.

**When you are the guest:** if the other one's agent may change files, what it writes
runs on your device at once and with your rights too, and a text on a web page could have
[misled it](../agent/#what-it-may-change).

- **The code is the key.** Nobody without it gets an answer, and your friend's
  computer takes nothing from anybody who cannot prove it knows the code. The code
  itself is never sent. Every start of the Dojo makes a new one. Over the internet that goes
  for the last twelve digits; the first six only say
  [where the session is](#what-others-on-the-internet-can-see).
- **On the Wi-Fi** others can see that there is a session and at which address, not
  whose it is or what is in it. What you send each other is encrypted.
- **Without `--share` or `--join`** none of this is there: nothing listens, and
  nothing is announced.
- **An app made for testers** cannot join a session. Only the Dojo and
  *Clayground Live Preview* can, and `quest-upload` refuses to upload that one.

## What is sent

The files in the sandbox's folder and below, and the
[notes left in this scene](#who-keeps-the-notes). Of the files:

- no hidden file or folder, and nothing git ignores there;
- no built code: no library, no program, nothing that ends in `.bundle` or lies in such a
  folder, and no `qmldir` with a `plugin` line, as that loads a library;
- no name that Windows takes for another one: none that ends in a dot or a space, and no
  device name such as `con` or `aux.qml`, for files and folders;
- no link that leads out of the folder;
- [no CAD file](#cad-files).

Your friend's device refuses the same by itself. When a Dojo sends such a file all the same,
nothing of that version of the scene is shown there.

A file you add later goes with the next save, and the line names it as new. The
folder has to be in a git checkout (`git init` in it is enough), with up to 500
files and 50 MB. If it is not, the line says why nothing is shared.

A sandbox that imports from outside its folder, such as a lab with `../kits`, does
not load at your friend's. The line names such an import.

### CAD files

A CAD file stays with you: no `.dxf`, no `.dwg`, and nothing else that looks like one
or that a `CadFile` of the scene reads, whatever it is called. Nor does a copy that a
converter made. Your friend's scene shows the model all the same, from a file that is
ready to draw, and converts nothing.

**What they do receive** is what the picture needs, and what a part is called:

- the shapes of the parts, as triangles and lines, and where each stands. Those on a
  layer that is switched off go along too, as the scene can switch it on: to keep one at
  home, delete it in the CAD program first;
- the names and colours of the parts and layers;
- the unit, the size and the place of the model in the file's coordinates, and how many
  things of which kind were not read.

**What stays with you:** the attributes of the parts, such as a tag, a maker or a
price; the exact solid bodies; the numbers the parts have in the file, and how its blocks
are built; texts, dimensions and hatches, which Clayground does not read; and where the
file lies on your computer. So at your friend's `attributes` of a part is empty, and the
laser pointer writes a part's name without its tag.

A `.claycad` file in your folder goes the same way: without the attributes, and with a
line why when it is too large or damaged. The rest of the scene is shared all the same.

A model in survey coordinates says where on earth it stands, as its place goes along.
Of a model that is missing your friend reads the file's name and the reason. Somebody who
knows how can take the shapes and names out of it, so share a model only with people who
may see it.

It goes for every CAD file the scene has opened, also one from outside the folder or
one that git ignores: whoever shares a scene shows what is in it. A CAD file in the
folder that the scene has not opened goes ready to draw as well, unless git ignores
it, as the scene may open it later.

- **While a large file is being read** for the first time, your friend sees the scene
  without it. It follows by itself.
- **When a model is too large** for the 50 MB of a session, the rest of the scene is
  shared without it. The line under your scene says so, and so does your friend's:
  *plant.dxf is not in this session: it has 72 MB ready to draw, and a session sends
  at most 50 MB in all*. In a headset a board says it for some seconds. 1.5 million
  triangles that are all different take about 8.5 MB. A larger `tolerance` of the
  `CadFile` makes round faces coarser, and the file smaller.

With an agent, the text of the question and of the answer and the sound of the answer go to
everybody. What you say goes from your headset to your Dojo and to nobody else, and a picture the
agent takes goes from your Dojo to the agent's service. After a change of the agent your own headset tells your
Dojo how many pictures a second it draws, or why the scene did not load in it.

## What is not shared

- **What happens in the running scene.** Each of you has your own copy: a box you
  push falls at yours only. A sandbox can share such things itself through
  [`Clayground.Network`](../multiplayer/).
- **Editing.** The files are yours; your friend looks on and moves.
- **Plugins that have to be built.** A sandbox that uses one works only for
  somebody who has it.
- **Notes for an agent**, the ones you make in the Dojo with `Ctrl+F`.
- **Your voices.** Over the internet a phone call does it.

## Leaving

*Leave* under the scene ends it for your friend: the scene stops and its files are
deleted. Closing the Dojo or the app ends it too; the files then go the next time
they join, at the latest. *End session* or closing your Dojo ends it for everybody;
they keep the last scene on the screen until they leave.

When your Dojo restarts by itself, after a rebuild for instance, your friend's
comes back in without another question. When you start it anew there is a new code.

## When it does not work

| What you see | What it means |
|---|---|
| *No session found on this Wi-Fi yet* | You are in different networks, or macOS was told no, see above. Or the Wi-Fi hides devices from each other in the search: type the longer code from the end of the other one's first line, fifteen digits at most |
| the longer code finds nothing either | The Wi-Fi keeps its devices apart altogether, as guest networks in hotels and offices often do. Use another one, or a phone's hotspot |
| *has another code* | A session is there, and a digit is wrong |
| *Both have to be the same version* | Update one of the two. For a Quest, install *Clayground Live Preview* again. When it says *older* or *newer* with the same number on both sides, build the two from the same state of the code. For a packaged Dojo that is [one command](#an-app-for-somebody-elses-dojo) |
| *could not prove the code* | Something answered in place of the session. Nothing was taken from it. Try another Wi-Fi |
| *The meeting server does not answer* | Over the internet: your device is not online, or the public meeting server is down. With [a server of your own](#a-meeting-server-of-your-own) its certificate may have been refused; then the terminal says why. It goes on trying. Those who are in a session already stay in it |
| *no session with these first six digits* | One of the first six digits is wrong, or the other one's Dojo is not running with `--internet` |
| *another session has the same first six digits* | It happens by chance once in a million. Your Dojo goes on trying; if it stays so, start it again for another code |
| *check the last twelve digits* | One of them is wrong. When you are sure of them, somebody has answered in place of the session. Nothing was taken from them, and nothing said to them |
| *no direct connection comes about* | One of your two networks does not let it through; mobile networks and offices often do not. Let one of you use another network, for example a phone's hotspot, or name [a relay server](#a-relay-server) |
| *no connection comes about, and none through the relay server either* | The network of whoever wants to join lets nothing of this kind out. They need another one |
| *The relay server ... does not answer, or not to the login* | Its address or your login in the file is not right, it is not running, or a firewall keeps UDP from it. Whoever can be reached directly still gets in |
| *That was too much at once* | More than twenty changes to notes in a moment. Wait a second |
| *The last change did not load here* | It loaded at the other one's and not at yours, for instance for a plugin you do not have. You keep the scene before it |
