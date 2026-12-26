---
layout: docs
title: Working on a Scene Together
permalink: /docs/manual/session/
---

You share a sandbox from your Dojo, and a friend on the same Wi-Fi sees it on
their own computer or in their Quest 3. Every save of yours that loads shows
there too, whether you made it or an agent did. Each of you moves freely, and
you see where the other one is.

> **Status.** Tried with two processes on one Mac, and in Meta's simulator with
> either side in the headset. Nobody has used it between two computers or on a
> Quest 3 yet.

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

Install the app *Clayground Live* once, with the headset on the cable and the
[tools for it](../vr-quest-setup/):

```bash
tools/quest-run/quest-run xr_live
```

From then on it starts from the headset's library, under *Unknown Sources*,
without a computer. Type the code on its board with a controller. A on the right
controller brings the board back, to leave.

It has to be the same version of Clayground as the other one's Dojo, so install it
again after an update.

### With you in the headset

`--share --xr` shares the sandbox while the [Dojo shows it in your own
headset](../vr/#in-the-dojo-on-a-mac). Read the code from the window before you put
the headset on.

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

## Who can join, and what runs where

What your friend sees is a program from your computer. It runs on theirs with
their rights and could read their files, and so could every change you save.
That is why they are asked, by name, before anything is fetched. Join only
somebody you trust, and share a code only with whom you mean.

- **The code is the key.** Nobody without it gets an answer, and your friend's
  computer takes nothing from anybody who cannot prove it knows the code. The code
  itself is never sent. Every start of the Dojo makes a new one.
- **On the Wi-Fi** others can see that there is a session and at which address, not
  whose it is or what is in it. What you send each other is encrypted.
- **Without `--share` or `--join`** none of this is there: nothing listens, and
  nothing is announced.
- **An app made for testers** cannot join a session. Only the Dojo and
  *Clayground Live* can, and `quest-upload` refuses to upload that one.

## What is sent

The files in the sandbox's folder and below, and nothing else:

- no hidden file or folder, and nothing git ignores there;
- no built library, and no link that leads out of the folder;
- not the notes you [left in the scene](../vr/#leaving-notes-in-a-scene), which are
  kept elsewhere.

A file you add later goes with the next save, and the line names it as new. The
folder has to be in a git checkout (`git init` in it is enough), with up to 500
files and 50 MB. If it is not, the line says why nothing is shared.

A sandbox that imports from outside its folder, such as a lab with `../kits`, does
not load at your friend's. The line names such an import.

## What is not shared

- **What happens in the running scene.** Each of you has your own copy: a box you
  push falls at yours only. A sandbox can share such things itself through
  [`Clayground.Network`](../multiplayer/).
- **Editing.** The files are yours; your friend looks on and moves.
- **Plugins that have to be built.** A sandbox that uses one works only for
  somebody who has it.
- **Laser pointers and notes.** Each sees their own.
- **The internet.** Both have to be on the same Wi-Fi.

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
| *Both have to be the same version* | Update one of the two. For a Quest, install *Clayground Live* again |
| *could not prove the code* | Something answered in place of the session. Nothing was taken from it. Try another Wi-Fi |
| *The last change did not load here* | It loaded at the other one's and not at yours, for instance for a plugin you do not have. You keep the scene before it |
