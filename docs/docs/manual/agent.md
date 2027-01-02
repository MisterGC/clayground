---
layout: docs
title: Talking to an Agent
permalink: /docs/manual/agent/
---

While a sandbox runs in the Dojo you hold a key, ask something about it, let go and
hear the answer. In a 3D scene a character stands for the agent: it looks at you while you
speak, thinks, and points at what it talks about. If you allow it, the agent changes the
sandbox's files, and the scene shows the change as after any save of yours.

> **Status.** An agent was asked by voice from a Quest 3 in a shared session, on the same Wi-Fi and
> over the internet. Asking with the key at the window was run with recorded questions and scripted
> services only.

The agent and the speech are two programs of your own that run on your computer.
Clayground brings neither along; any program that understands the calls
[below](#what-the-agents-service-has-to-understand) will do. Without `--agent` the Dojo
is as it always was: it looks at no key and connects to nothing.

## Start

1. Start the two services.
2. Say in a file where they are, `agent.json` for instance:

   ```json
   {
     "agent":  { "address": "ws://127.0.0.1:8766/v1/agent",
                 "tokenFile": "~/agent/token" },
     "speech": { "address": "http://127.0.0.1:8765",
                 "voices": { "de": "anna", "en": "ben" } }
   }
   ```

3. Start the Dojo with it:

   ```bash
   ./build/bin/claydojo --agent agent.json --sbx examples/xr-hall/Sandbox.qml
   ```

| Setting | Meaning |
|---|---|
| `agent.address` | The agent's service |
| `agent.tokenFile` | A file with the token it asks for; a path that is not absolute starts at the settings file. Leave it out for a service without one |
| `speech.address` | The speech service |
| `speech.voices` | The voice for each language, by the language's code. Its names are the service's. The file is read again with every question, so another voice is heard from the next one on |
| `character.size`, `character.ahead`, `character.side` | Optional: how high the [character](#the-character-in-the-scene) is, and how far ahead and to the right of where people start it stands, in the scene's units. Left out they are 125, 220 and 80, which suits a scene for a headset, where a unit is a centimetre: a small person some two metres away. A negative `side` is to the left |
| `speech.hearModel`, `speech.sayModel` | The models to ask for, `whisper-1` and `tts-1` when left out. Many local services ignore them |

Changes to anything but the voices need a new start of the Dojo. Both addresses have to be of this computer, because your voice and the token go there
without encryption. The Dojo needs a Qt with *Qt WebSockets*; without that module it
builds, and `--agent` says what is missing.

## Asking

The line under the scene says what goes on.

- **Hold Option (⌥)**, Alt on other keyboards, and speak. The line is red while the
  microphone is open, which is only while you hold the key. The first time macOS asks
  whether it may be used; answer, then hold the key again.
- **Let go**, and it is asked. What was understood and the answer show as text over the
  lower edge of the scene. The answer is read aloud sentence by sentence, beginning while
  the rest is still being written.
- **Tap the key** to stop the answer, or press *Stop*. A new question stops the old answer,
  too. When nothing is said any more, a tap or *Hide text* takes the text away.
- **Click the text** to close it as soon as you have read it. The voice goes on, and the rest
  of that answer stays closed. Your next question, the first words of the next answer or a
  message that something went wrong show it again. The scene hears nothing of the click; a drag
  that begins on the text is the scene's, and a text that is too long can still be scrolled.
- **The scene never gets this key.** Together with another key or a mouse button it is not
  for the agent: the recording is dropped, and the scene gets the other key as ever. So you
  can still type `@` on a keyboard where that takes Option.
- **"This" is what the mouse is on.** The question carries its name, so "paint this red" is
  understood. It is the thing under the mouse when you let go, or when you began if there is
  nothing then. A thing without an `objectName` is told by its type and the file it is in, so
  give names to what people will talk about.
- **"There" is the exact place you point at.** In a 3D scene the question also carries that place, on any
  thing and also on one without a name, the way the surface faces there, and where you are yourself.
  An agent's service that does not know these fields passes on the name alone.
- **A save** changes nothing about the answer: its sound and its text go on, and so does
  the conversation. The agent remembers what was said until you open another sandbox, which
  begins a new conversation, or the Dojo starts its loader again, after a rebuilt plugin for
  instance.

A question is a minute long at most.

## The character in the scene

While the agent's service is connected, a character stands in every sandbox that has a 3D view.
Your sandbox needs nothing for it and does not know of it. Without the service nobody is there,
and in a sandbox without a 3D view the answer is text and voice alone.

> **Status.** One person has tried it in a Quest 3. Where it points, what it stands on and when it
> comes along were changed after that, and have been run with scripted answers only.

| It | shows it by |
|---|---|
| listens | looking at you and nodding, with green bars moving over its head |
| thinks | looking up and away, with three blue dots over its head. It begins when you let go |
| searches the web | looking from side to side, with a violet magnifying glass going to and fro over its head |
| speaks | moving its mouth and its hands, or pointing |
| changes the scene | turning to the thing and working, with an amber wheel over its head |

- **It points at things by their name.** The Dojo tells the agent every `objectName` in the 3D
  scene, up to 200, and the agent marks the one it means in its answer. When that sentence begins,
  the character turns there with its whole body, then stretches out its arm for a moment, and a blue
  beam goes from its finger to the thing. Then the arm comes down, it turns back to you and goes on
  talking with its hands. When the next thing follows soon, it turns straight to that one. The mark
  is neither shown nor spoken. What you pointed at yourself it shows at the very spot, also when the
  thing is long or others have the same name, and it needs no name for that. Of anything else with the
  name it shows the place that is nearest to you. So it pays to give names to what people will talk
  about.
- **The text stands over its head**, and moves there with your view. While the character is not
  in the picture, the text is at the lower edge of the scene. In a headset you close it by pointing
  a controller at it and pulling the trigger, with or without the beam. The pull does nothing in
  the scene, unless something you can point at is nearer than the text. While the settings or
  another panel are open, or you take notes, the trigger is theirs.
- **The voice comes from where it stands**: from the left or the right, and a little quieter from
  far off.
- **Where it stands.** A person of 125 units, to the right of where people start and a little
  ahead, or to the left when something is there. In a window a scene can have any size, so when a
  person would not be seen there it gets the size that fits and stands at the edge of the picture,
  clear of the panels. With `character.size` in the settings it has that size everywhere. In
  a headset only what is `pickable` counts as a wall or as the ground, as it does for walking.
- **On the ground.** It stands at the height you stand on. A step or a ramp is no matter, and where
  a table or anything else stands it takes the next place, provided that this is `pickable`.
- **It comes along when you go to another place.** In a headset that is more than 2.5 m from where
  you came to rest. When it is far behind then, or you do not have it before you once you stand
  there, it glides to a place as far ahead of you and to the side as at the start, on the side it is
  on already. It goes around you and not through what you look at. When you turn, lean over something
  or take a step or two, it stays, also while you ask, and so it does while it points at something.
  In a window it comes when you ask and do not see it.
- **You can put it somewhere else** when it stands in your way. In a window press the left mouse
  button on it, drag it and let go. In a headset point a controller at it, with or without the beam,
  hold the trigger, point to where it is to stand and let go. It goes along with your hand, on the
  ground or onto what stands there, such as a table. At a wall it stands before the wall, and where
  there is no room for it, it stays at the last place that had some. In a headset it knows only what
  is `pickable`, in a window everything you see. More than some 20 m away you cannot put it.
- **It stays where you put it**, also while it talks, points and changes files, and after a save. In
  a headset it comes along again when you go more than 2.5 m from where you stood when you let go of
  it; turning round does not count. In a window it comes only when you ask, do not see it, and your
  camera is farther than twice its height from where it was when you let go. Another sandbox, or a
  new start of the Dojo, begins as ever.
- **A short press on it does nothing**, neither to it nor to what is behind it. What is nearer than
  the character keeps the press for itself, and so does a panel, a page or an open dialog over the
  picture. While you take notes, the mouse and the trigger are theirs.
- **After a save** it is still there and goes on with what it did. It is no part of the scene: it
  adds no light, the beam and your question about "this" go through it to what is behind, and you can
  walk through it. It casts a shadow where your lights do.

What the character cannot know: a scene that draws many things as one, as instances for example,
hides behind them what stands there, and none of them has a name of its own.

## An empty room to build in

`examples/empty-room` is a scene with nothing in it: a bright space without an end, with a line
on the floor every metre. There you say what you want to see, "put a table there", "make it swing",
"build something that shows how a lever balances", and the agent builds it. "Empty the room" takes
everything away again.

The agent changes files, so give it a copy of the room, in a git repository of its own:

```bash
cp -R examples/empty-room ~/my-room
git -C ~/my-room init && git -C ~/my-room add . && git -C ~/my-room commit -m "An empty room"
./build/bin/claydojo --agent agent.json --sbx ~/my-room/Sandbox.qml
```

Switch on *May change files*, then ask. With `--share` as well you do it
[from your headset](../session/#asking-an-agent-together).

- **"There" is the place you point at**, with the mouse or the laser pointer, on the floor or on
  anything else. While that is the floor its name has the place in it as well, for a service that passes on names alone.
- **Everything is a part of its own**, a file in the folder `parts`, and `parts.js` lists those that
  stand in the room. What was taken away keeps its file, so the agent can bring it back.
- **A part with a mistake is left out**, and the others stay. A red sign to the left of the start says
  what is wrong. The agent is told it [right after its change](#hearing-whether-a-change-worked) when its
  service listens for that, and with your next question in any case: ask it to repair that.
- **What is made to be used** you press, pull or carry: with the mouse in a window, and with the
  trigger in a headset, where the grip shows you the beam you aim with. It works in a headset that
  joined your session or shows the room through the Dojo.
- **What is built can make sounds**: a volcano that rumbles, a frog, a machine with a switch. The agent
  describes the sound itself, no sound file is needed. You hear it from where the thing stands, louder
  the nearer you come. While the microphone is open, the things are quiet. In a shared session everybody
  hears what sounds by itself; what a button starts is heard only where it was pressed.
- **Living things bend**: an animal, a person or a plant is made of smooth bodies that get thicker and
  thinner, so an elephant walks and lifts its trunk without a gap in its skin. Say what it is to do.
- **Every change begins all parts anew**: what you had set goes back, and what fell falls again. You
  stay where you are.
- **In a window** W A S D walk, Q and E turn, dragging looks around, and Space aims a teleport.

What the agent knows about building is in the room's `agent.md`: the examples in it are what it goes by,
so add your own there. What else there is it [looks up](#knowing-what-clayground-offers). How the room looks is at the top of `Room.qml`.

> **Status.** A real agent has built, changed, set in motion and taken away things in it, asked by
> text and, from a Quest 3, by voice. Two people with a Quest 3 each stood in it together, in a session over the
> internet, and saw what the agent built. Asked by text, it has given a dinosaur its roar, a steam engine its puffing
> and a bird its call. Where these are heard from and how loud was measured; nobody has listened to them yet.

## The language

*Language* under the scene has every language with a voice in your settings, and *As spoken*.

- **With a language chosen**, what you say is understood in it, the agent is told to answer in
  it, and its voice reads the answer. A word of another language in your question changes
  nothing about that. For a language that has no voice, which only a scene can bring in, the
  English one is used.
- **As spoken**, the speech service finds out the language of each question, and that decides
  the voice. When a short question is taken for a language without a voice, the voice of the
  question before is used, and at first the English one. It is so until you choose.
- **What you choose** holds from the next question on, and at the next start of the Dojo.

**A scene with a language of its own** can tell it. Give the root of the sandbox a property
`agentLanguage` with the code of the language, bound to whatever switches its texts:

```qml
Item {
    property bool german: true
    property string agentLanguage: german ? "de" : "en"
    function switchAgentLanguage() { german = !german }
}
```

In a [lab](../building-a-lab/) that is `property string agentLanguage: LabLang.lang`.

The function `switchAgentLanguage()` goes on to the next language, and is there so that the scene
can be switched from a headset. In a
[shared session](../session/#asking-an-agent-together) with an agent, Y on the left controller, held
for a second, calls it. The scene needs no import for headsets, so the same file works in a window.
While there is no agent, or in a scene without the function, nobody listens to that button. A scene
that uses Y on the left controller itself leaves the function out, since both would be called.

What the Dojo makes of the scene's language:

- As long as you have chosen nothing, the language of the scene is the one you talk in.
- When the scene is switched to another language, *Language* goes along, also when you had
  chosen one. That is not kept for the next start.
- When you choose one after that, yours counts until the scene is switched again. A save after
  which the scene begins in its first language is no switch.
- What you chose earlier also holds for a scene that begins in another language.

## What it may change

*May change files* in the line under the scene is off when the Dojo starts. Switched on it is
amber, and it holds from your next question on. It stays on when you go to another sandbox.

> **Read this before you switch it on.**
>
> - **What the agent writes runs at once, and nobody asks you first.** It runs with the rights of
>   whoever started the Dojo: it could read your files and listen through your microphone.
> - **In a shared session it runs on your guests' devices too**, as soon as it has loaded at yours.
> - **Do not switch on *May search the web* as well.** A text on a web page could mislead the agent, and
>   what it then writes runs here.

With each conversation the Dojo tells the service the folder of the sandbox and whether the
agent may change files there. It is the service that has to keep the agent to it; the Dojo
cannot. Read what your service says about that before you switch it on, and keep the folder
in git.

## Searching the web

*May search the web* is there when the agent's service says that it can search. It is off when
the Dojo starts and amber while it is on, and it holds from your next question on. While the
agent searches, the line under the scene says so.

- **A search leaves your computer.** Its words go to whoever runs the search and the model.
- **The agent is told not to put anything from the scene's files into a search**, unless you said
  it in your question. That is an instruction to a model and no guarantee, and the Dojo does not
  see what is searched for. When nothing of a scene may leave your computer that way, leave the
  switch off.
- **What it finds was written by strangers.** Such a text could mislead the agent, and with *May change
  files* on as well, what it then writes [runs at once](#what-it-may-change). So better not switch on both
  together. Nor one right after the other: the agent can remember what it has read until you open another
  sandbox or start the Dojo again.

## Letting it look at the scene

*May take pictures* lets the agent see the scene and what came of its changes. It is there when the
agent's service says that it asks for pictures. It is off when the Dojo starts and amber while it is
on, and it stays on when you go to another sandbox. Switched off, it holds at once: no picture is taken
from then on, and one that is being taken is not sent.

- **What you see.** When you ask at the window, that is all the sandbox shows in it, also in 2D. The
  text of the answer and the line under the scene are not in it. When you ask from a headset, the Dojo
  draws the scene as it is seen from where your head is. In a shared session that is the Dojo's own copy of
  the scene: what you moved in your headset alone is not moved in the picture.
- **From a place it chooses**, in a scene with a 3D view: looking at a place, or at the middle of a
  thing by its name. That is a picture of the 3D scene alone.
- **You notice nothing of it in your view.** It neither moves nor flickers, as the picture is drawn beside
  it. The character and the people of a session are in the picture where they stand.
- **The line under the scene says so**, and in a session the text in the headsets does: *The agent took a
  picture of the scene*. Until your next question it goes on saying how many there were.
- **After a change it sees the new scene.** The Dojo waits until the scene is loaded again. When it does
  not load, the agent gets a picture of the one before and is told that.

A picture is taken by the Dojo's window, so the window must not be minimised.

> **Status.** It was run with a scripted service, at a window, with a headset's app that joined a session,
> and with `--xr` in Meta's simulator. A real agent has looked at a picture from a window, and none at one from a headset yet.

## Hearing whether a change worked

After each change of the agent the Dojo tells it what came of that, so that it can repair a mistake before
it says that it is done. There is no switch for it. It happens when the agent's service listens for it, and
only for changes the agent has made, not for a save of yours.

- **Whether the scene loaded**, and each mistake with its file and line, also one that shows only while a
  part runs, and what the scene writes with `console.warn` or `console.error`.
- **What is new.** What went wrong before the change already is marked as old.
- **How many pictures a second** the scene is drawn with: at the window, and in the headset you have marked as
  yours, or in the one of `--xr`. A window draws a scene that stands still only once, so for the second of
  counting it draws all the time.
- **When.** Once the scene is loaded again and nothing new has gone wrong for half a second, which takes some
  two seconds from the change. A scene that always finds something new to complain about is waited for five
  seconds, and a headset eight.
- **What goes wrong later**, when you press a button for instance, is told as well, also after the answer.

> **Status.** It was run with a scripted service, at a window and with a headset's app that joined a session.
> A real agent has heard of a mistake of its own and repaired it, at a window. Nobody has compared the number with
> what a Quest 3 shows.

## Knowing what Clayground offers

The agent may read nothing but the sandbox's folder, so the Dojo has a short reference for it: one page for
each thing a sandbox can use, with a small example. The agent gets the list when the conversation
begins and looks a page up when it needs it. That works in every sandbox and in a packaged Dojo, when the agent's
service [asks for pages](#what-the-service-can-ask-for). There is no switch for it, as nothing of yours is in them.

There are pages about a whole 3D scene, shapes, curved surfaces, limbs, lines, labels, voxels, physics, characters, sounds, music,
flat drawings, a 2D game world, keys and gamepads, what stays after a change, a lab, and its instruments. What
the sandbox's own [`agent.md`](#what-the-scene-says-about-itself) says comes before them.

The pages are the files in `tools/agent/reference`. Add one there and build, and the agent knows it: its name is the
file's, and the first paragraph below its heading is its line in the list. The test `loader_agent_reference` loads every
example and looks whether what the tables name is there. It fails when a type, a property, a function or a field of a
sound is gone. What an example calls only when somebody uses the mouse or a key has to stand in a table to be noticed,
and a wrong word that Clayground takes without complaint, the name of a line's pattern for instance, is not noticed.

> **Status.** It was run with a scripted service. A model that was handed the list and the pages by hand built a castle
> of voxels, somebody who walks around and a flowing line, without an error in the scene. A real agent has
> asked for a page through its service, to repair its own mistake.

## What the scene says about itself

A text file `agent.md` beside the sandbox's file goes to the agent with the Dojo's own
instructions, for what cannot be read from the code: what the parts are called, what matters
about them, how to talk about them.

```markdown
This is the engine room of a ship. The green machine is the bilge pump; people
call it Berta. Visitors are often children: explain things simply.
```

It is read when a conversation begins, so a change to it holds the next time you open the
sandbox. It can be 100 KB long. In a [shared session](../session/#what-is-sent) it goes to the
others with the sandbox's other files.

## When it does not work

| What you see | What it means |
|---|---|
| *The agent's service is not there*, *The speech service is not there* | It does not run, or at another address. The Dojo looks again every three seconds, and the scene goes on. Until both are there the key records nothing |
| *it refused the token* | `tokenFile` names another file than the one of the service |
| *another program talks to it* | The service has one connection at a time: another Dojo, for instance |
| *The microphone heard nothing* | macOS gives silence to a program that may not listen. *System Settings*, *Privacy & Security*, *Microphone* has the Dojo, or the terminal you started it from |
| *Nothing was understood* | There was sound and no words in it |
| *The speech service did not speak the answer* | The text goes on without sound. Often a voice in the settings that the service does not have |
| The first answer takes long | The speech service loads its models with the first request. Some can do that at their start |

The Dojo's log has a line for how long each step took: until the question was understood,
until the first sentence was there, and until the end. It does not have what was said.

## Where things go

- **Your recording** goes to the speech service and is kept nowhere by the Dojo.
- **The text of your question**, your name, what you point at, where you are in the scene, the folder and
  the instructions go to the agent's service. Your name is your login name, or the one after `--as`. Where the service sends
  them is its own matter.
- **Pictures of the scene** go to the agent's service while *May take pictures* is on, and from there to its
  model, which may run on somebody else's computer. What is in them goes along: everything the sandbox
  shows, and in a session the shapes of the others and notes that show at your computer. The Dojo keeps none, writes none to
  a file, and its log has only their size.
- **What the agent looks up about Clayground** is in the Dojo. Nothing is fetched for it.
- **What went wrong in the scene after a change** goes to the agent's service, when it listens for that, with
  the names of files in the sandbox's folder and what the scene itself wrote about it.
- **With `--share`** you can also ask from your headset, and
  [everybody hears the answer](../session/#asking-an-agent-together). Their devices talk to your
  Dojo only, never to the two services. With `--join` you have no agent of your own: the sandbox
  is somebody else's.

## What the agent's service has to understand

It is a WebSocket server. Each message is one text frame with one JSON object that has a
`type`. Either side skips fields and types it does not know. This is version 1 of the
messages.

**Connecting.** The Dojo opens `agent.address` with the header
`Authorization: Bearer <token>`, when there is a token. A service refuses a wrong token with
the HTTP status 401, and a second program with 409. Otherwise it speaks first, within five
seconds:

```json
{"type":"hello","protocol":1,"agent":{"name":"my-agent","model":"some-model","canSearchWeb":true,"canTakePictures":true,"hearsOutcomes":true,"looksThingsUp":true}}
```

`canSearchWeb` says whether the agent can search the web when it is allowed to, and `canTakePictures`
whether the service asks for [pictures of the scene](#what-the-service-can-ask-for). Without the
field it does not, and the Dojo offers no switch for it, says nothing about it and is as it was before
there was one. `hearsOutcomes` says that the service wants to hear [what came of a change](#what-came-of-a-change).
Without it the Dojo sends no `outcome` and does not speak of any in the `instructions`.
`looksThingsUp` says that the service asks for [pages about what Clayground offers](#what-clayground-offers). Then the
`instructions` have the list of them, one line for each, and without it not a word about them.

**From the Dojo:**

| `type` | Fields | Meaning |
|---|---|---|
| `start` | `instructions`, `folder`, `mayChangeFiles`, `maySearchWeb`, `mayTakePictures` | A new conversation that knows nothing of the one before. `folder` is absolute. It can come again before the first question, when the language was changed: that is in the `instructions`. `maySearchWeb` is there only for an agent that can search, and `mayTakePictures` only for a service that asks for pictures |
| `ask` | `id`, `text`, `asker`, `pointsAt`, `from` | A question. The `id` is new for every question. It can come right after `start`. `pointsAt` is [what they point at](#what-they-point-at), and without it they point at nothing. `from` is where their eyes are, `[x, y, z]` in the coordinates of the 3D scene: the camera at a window, the head in a headset. It is there also when they point at nothing, and left out in a scene without a 3D view. When the language they chose is another one than the instructions of this conversation say, an empty line and a line such as `(From now on answer in German.)` follow the question in `text`, once. After that `text` can end in a line of its own in square brackets with the names in the scene, the first time and whenever they are others |
| `stop` | `id` | The answer to this question is not wanted any more. The conversation goes on |
| `permit` | `mayChangeFiles`, `maySearchWeb` or `mayTakePictures` | From the next question on; the conversation goes on. What is left out stays as it is. For pictures it holds at once, and the Dojo itself keeps to it |
| `reply` | `request`, and what was asked for, or `failed` and `message` | The answer to a [`request`](#what-the-service-can-ask-for) |
| `outcome` | `id`, `result`, `files`, `mistakes`, `more`, `rate`, `later` | [What came of a change](#what-came-of-a-change) of the agent, some two seconds after it |

**From the service:**

| `type` | Fields | Meaning |
|---|---|---|
| `started` | `mayChangeFiles`, `filesUsable`, `message` | The conversation is there. With `filesUsable` false the agent cannot use the folder, and `message` says why |
| `permitted` | the same | The answer to `permit` |
| `closed` | `message` | There is no conversation, or no longer. The Dojo sends a new `start` before the next question |
| `state` | `id`, `state` | What the agent does: `thinking`, `writing`, `changing` a file, or `searching` the web |
| `text` | `id`, `text` | A piece of the answer, which can end within a word. All of them in their order are the answer |
| `sentence` | `id`, `text` | A whole sentence of what came as `text`, to be spoken at once. A name in double square brackets, in `text` and here, is what the character points at with this sentence; the instructions tell the agent so |
| `changed` | `id`, `path` | A file was changed. `path` is absolute or starts at the `folder` |
| `request` | `id`, `request`, `what`, and more for each `what` | The service wants [something of the Dojo](#what-the-service-can-ask-for) while it works on this question |
| `end` | `id`, `result`, `message` | The question is over: `answered`, `stopped`, or `failed`, and `message` says why |
| `error` | `message` | A message could not be used |

Every `ask` gets exactly one `end`, and nothing about that question comes after it. A new
question ends the one before it. When the connection is lost the conversation is over; the Dojo
connects again and sends `start`, and never asks a question a second time. A message is at most
1 MiB.

```
> {"type":"start","instructions":"You talk with ...","folder":"/Users/me/pumps","mayChangeFiles":false}
< {"type":"started","mayChangeFiles":false,"filesUsable":true}
> {"type":"ask","id":"q1","text":"What is this?","asker":"Ada","pointsAt":{"name":"pump_2","kind":"Pump","source":"Hall.qml"}}
< {"type":"state","id":"q1","state":"writing"}
< {"type":"text","id":"q1","text":"That is a pu"}
< {"type":"text","id":"q1","text":"mp."}
< {"type":"sentence","id":"q1","text":"That is a pump."}
< {"type":"end","id":"q1","result":"answered"}
```

### What they point at

`pointsAt` in an `ask` is an object. Each field is left out when it is not known, so an empty one is something
that nothing is known of.

| Field | Meaning |
|---|---|
| `name` | What the scene calls the thing, or the nearest one with a name that it is a part of |
| `kind`, `source` | Its type, and the file it is in |
| `at` | The exact place on it, `[x, y, z]` in the coordinates of the 3D scene. A thing without a name has it, too |
| `normal` | The way the surface faces there, `[x, y, z]` of length 1 and towards who points: `[0, 1, 0]` is a floor, `[0, 0, 1]` a wall that faces +z, and anything between is a slope |

`at` and `normal` are there in a 3D scene only, and are given in the coordinates of the whole scene. A file whose
root is moved or turned has others inside.

On a part of a [CAD file](../cad-files/#pointing-at-a-part), `name` is the name of that part and
`kind` is `Part`. The name comes out of the file, without brackets and cut to 100 letters. Nothing else
of the part is sent.

At the window `pointsAt` is the nearest thing that is seen under the mouse, marked as `pickable` or not. From a
headset it is what the beam of the pointer ends on, and the beam goes through whatever is not `pickable`.
What a scene draws as instances, `DynamicVoxelMap` and `LineBatch3D` for
instance, cannot be pointed at unless its model is `pickable`, and a surface that is seen from its back never can.
Then `pointsAt` is what is behind it, or it is left out.

```
> {"type":"ask","id":"q2","text":"Put a pond there.","asker":"Ada","pointsAt":{"name":"Hill","kind":"Model","source":"parts/Hill.qml","at":[119.6,42.5,-40.2],"normal":[0,0.89443,0.44721]},"from":[0,165,300]}
```

### What the service can ask for

While a question is open the service can ask the Dojo for something, and for a [page](#what-clayground-offers) at any time. `request` is a name of its own for
that, a new one each time, and `what` is the thing. The Dojo answers each `request` with one `reply` that
has the same `request`. Several can be open; the Dojo does them one after the other. After the question's
`end` there is no `reply` any more, so take that as the end of the wait, too.

A `reply` with `failed` brings nothing. `failed` is one of these words, and `message` says it in a sentence
that can be given to the agent:

| `failed` | |
|---|---|
| `unknown` | This Dojo does not have such a `what`. Older and newer ones have others |
| `notAllowed` | The switch under the scene is off |
| `over` | The question was stopped, or there is no such question |
| `notUnderstood` | A field is not what it has to be |
| `notFound` | Nothing in the scene has this name, or no page |
| `noScene` | No scene is shown, or one without a 3D view when a place was given |
| `notThere` | Whoever asked is not in the scene now, their headset has lost the connection for instance. From a place there is a picture |
| `notDrawn` | The scene was not drawn in time, eight seconds at most |

**`"what": "picture"`** is a picture of the scene.

| Field of the `request` | Meaning |
|---|---|
| `from` | The place it is taken from, `[x, y, z]` in the coordinates of the 3D scene. It needs `at`. Left out it is where the eyes of whoever asked are |
| `at` | What is in its middle: a place, or the name of a thing, as in the question's list of names. `"this"` is where they pointed with their question. Of several things with the name it is the nearest to `from` |

Without either it is what they see at this moment.

| Field of the `reply` | Meaning |
|---|---|
| `mime`, `data` | `image/jpeg`, or `image/png` from a Dojo that cannot write that, and the file in base64 |
| `width`, `height` | Its size. The longer side has 1024 pixels at most |
| `from`, `way` | Where it was taken from, and the direction it looks in, of length 1. Not there in a scene without a 3D view |
| `old` | `true` when the last save did not load, and this is the scene from before it |

A picture that would make the message longer than 1 MiB is made smaller. After a `changed` the Dojo waits for the
scene to be loaded again, or for one and a half seconds when it is not, so send `changed` before the `request`.

```
< {"type":"request","id":"q1","request":"r1","what":"picture","from":[0,120,300],"at":"pump_2"}
> {"type":"reply","request":"r1","what":"picture","mime":"image/jpeg","data":"/9j/4AAQ...","width":1024,"height":768,"from":[0,120,300],"way":[0,-0.2,-0.98]}
< {"type":"request","id":"q1","request":"r2","what":"picture","at":"pump_9"}
> {"type":"reply","request":"r2","what":"picture","failed":"notFound","message":"Nothing in the scene is called \"pump_9\"."}
```

#### What Clayground offers

**`"what": "reference"`** is a page about something a sandbox can use, for a service that says `looksThingsUp`. No question
has to be open for it, so `id` can be left out, and there is always a `reply`: a service can fetch all pages at the start of a
conversation and hand them out itself.

| Field of the `request` | Meaning |
|---|---|
| `about` | The name of the page, as in the list. Left out it is the list itself |

| Field of the `reply` | Meaning |
|---|---|
| `about`, `text` | The name as it was asked for, and the page in Markdown, 6 KB at most. Its examples are code blocks marked `qml` |

When there is no such page the `message` says which pages speak of it, so the name of a type leads there as well.

```
< {"type":"request","id":"q1","request":"r3","what":"reference","about":"voxels"}
> {"type":"reply","request":"r3","what":"reference","about":"voxels","text":"# voxels\n\nThings and landscapes built of small cubes ..."}
< {"type":"request","id":"q1","request":"r4","what":"reference","about":"StaticVoxelMap"}
> {"type":"reply","request":"r4","what":"reference","failed":"notFound","message":"There is no page \"StaticVoxelMap\". It is on: voxels."}
```

### What came of a change

A service that says `hearsOutcomes` gets an `outcome` after each `changed`. Several changes shortly after one
another have one together, with all of their `files`.

| Field | Meaning |
|---|---|
| `id` | The question the change was made for. It may be over by now |
| `result` | One of the words below |
| `files` | The `path` of each `changed` that this is the outcome of |
| `mistakes` | A list, empty when there are none. What is new comes first, and there are 20 at most |
| `more` | How many mistakes are not in the list; left out for none |
| `rate` | Pictures a second: `window`, and `headset` for that of whoever shares the scene. What could not be counted is left out, a minimised window or a headset that did not answer in time for instance, and with it `rate` when nothing was counted |
| `later` | `true` for what went wrong after the outcome. `files` and `rate` are left out then |

| `result` | |
|---|---|
| `loaded` | The scene was loaded again and is shown |
| `failed` | It did not load. The scene from before is still shown |
| `unchanged` | It was not loaded again within one and a half seconds, because nothing uses these files: a new part that is in no list yet, for instance. Should it be loaded after all within ten seconds, another `outcome` follows |
| `unfinished` | Loading it did not come to an end within 15 seconds |

| Field of a mistake | Meaning |
|---|---|
| `text` | What Qt or the scene says, up to 500 letters |
| `file`, `line` | Where, as far as it is known. `file` starts at the sandbox's folder. A type of Clayground's own begins with `Clayground/` |
| `old` | `true` when it was there before the change. An edit moves the lines below it, so the line can be another one |
| `where` | `headset` when the scene loaded here and not in the headset |

The same mistake is told once, however often it happens. With `later` there can be up to ten more messages until
the scene is loaded again. They can come after the question's `end`: keep them for the next one. When somebody
opens another sandbox, no `outcome` comes for a change in the one before, so do not wait for one after a
`start`, and never longer than half a minute.

```
< {"type":"changed","id":"q3","path":"parts/Ball.qml"}
< {"type":"changed","id":"q3","path":"parts.js"}
> {"type":"outcome","id":"q3","result":"loaded","files":["parts/Ball.qml","parts.js"],"mistakes":[{"text":"ReferenceError: ball is not defined","file":"parts/Ball.qml","line":5}],"rate":{"window":60,"headset":72}}
< {"type":"changed","id":"q3","path":"parts.js"}
> {"type":"outcome","id":"q3","result":"failed","files":["parts.js"],"mistakes":[{"text":"Expected token `]'","file":"parts.js","line":10}]}
> {"type":"outcome","id":"q3","result":"loaded","later":true,"mistakes":[{"text":"TypeError: Cannot read property 'x' of null","file":"parts/Ball.qml","line":12}]}
```

## What the speech service has to understand

Two calls that many such programs have, below `speech.address`:

- `POST /v1/audio/transcriptions`: a form with `file` (a WAV of 16 kHz and one channel),
  `model`, and `response_format` = `verbose_json`. With a language chosen there is `language` as
  well, its code. The answer is JSON with `text` and `language`, as a code or an English word.
- `POST /v1/audio/speech`: JSON with `model`, `voice`, `input` and `response_format` = `wav`.
  The answer is the sound. A piece of text has up to 400 letters, and the next one is asked for
  when the last one is there.
