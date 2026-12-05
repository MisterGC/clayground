---
layout: docs
title: Keeping State Across Reloads
permalink: /docs/manual/scene-state/
---

When the Dojo reloads a sandbox after you saved a file, it builds the scene
again from scratch in a new QML engine. Every object starts from the values
its code declares, so whatever you did in the running scene - the health you
lost, the enemies you spawned, the door you opened - is gone, unless the
scene says which of its state should come back. This page is about saying
that.

> **Preview.** `SceneState` and the two functions `Clayground.captureState()`
> and `Clayground.applyState()` are a preview: their shape may still change
> until the providers built on them - the Lab, a 2D world and a game - have
> settled it.

## Declaring a part

A `SceneState` (from `Clayground.Common`) names one part of the state. Put
one beside each object that has something to keep, as many as the scene
needs; the sandbox root needs no code for it.

For an object whose state is a few of its own properties, give a `target`
and the names of those `properties`:

```qml
import QtQuick
import Clayground.Common

Item {
    Item {
        id: player
        property int health: 100
        property var inventory: []
        property int shownHealth: health * 2   // bound: not listed
    }

    SceneState {
        name: "player"
        target: player
        properties: ["health", "inventory"]
    }
}
```

For a part that has to rebuild something when its state comes back, give
`save` and `load` instead. `save` returns the state, `load` gets it back:

```qml
SceneState {
    name: "spawned"
    save: () => game.spawned.map(e => ({ name: e.objectName, kind: e.kind }))
    load: (list) => {
        for (const rec of list)
            if (!game.find(rec.name)) game.spawn(rec.name, rec.kind)
    }
}
```

The state must be plain data: numbers, strings, booleans, null, and arrays
and objects of them - what can be written to a file.

## What to list, and what not

**List only properties the scene assigns.** Writing a value back replaces
whatever binding the property had, so a bound property that is listed
stops following its binding after a reload. In the example above
`shownHealth` is not listed: after the reload it is computed from the
restored `health` by the new code. Leaving bound and derived values out is
also what you want from a reload - they come from the code you just
changed.

**Name what the state is of**, and keep names unique: the state comes back
to the part with the same `name` in the new scene. When two parts share a
name, only the first one gets the state back, and the console says so.

## Objects created at run time

An object the game made with `createObject` is not in the new scene. The
part that knows about such objects creates them again in its `load`, as
`spawned` does above, skipping a name that already exists. If each object
declares a part of its own, it gets its own state back as soon as it
exists:

```qml
component Enemy: Rectangle {
    id: enemy
    property int hp: 10
    SceneState { name: enemy.objectName; target: enemy; properties: ["hp", "x"] }
}

function spawn(name, kind) {
    // the name as an initial property: the part has it when it registers
    return enemyComponent.createObject(arena, { objectName: name, kind: kind })
}
```

This works for objects made inside another part's `load` and for objects
made later, for example on the next turn of the event loop: a part that
registers after the state came back takes its share at that moment. Each
share is handed out once, and the next restore replaces whatever no part
took.

**Order.** Parts get their state in the order they registered, which is the
order they completed. QML does not promise in which order the objects of one
file complete, so a part must not rely on another part of the same file
having loaded first. When one part creates the objects of others, the late
pickup above already takes care of it.

## How it comes back

Before a reload, the loader asks the outgoing scene for its state, and once
the new scene is up it hands that state back:

- If the sandbox root defines `viewState()` and `applyViewState(s)`, those
  two decide alone, as before - a Lab is such a root. Such a root can carry
  the declared parts too, by putting `Clayground.captureState()` into what
  `viewState()` returns and passing it to `Clayground.applyState()` in
  `applyViewState()`.
- Otherwise the loader takes the parts through `Clayground.captureState()`
  and hands them back through `Clayground.applyState()`. That includes a
  root with only one of the two functions: half of the pair carries
  nothing of its own, and the loader says so in its log on every reload.

The rest is the same for both, and the [Inspector
manual]({{ site.baseurl }}/docs/manual/inspector/#view-state-preservation)
has the details: the state is saved to `.clay/inspect/view-state.json`
every 2 s and before every reload, so a crash or a plugin rebuild of the
Dojo comes back to it too (`--restore-view`); `state.json` says
`"viewRestore": "restored"` once it is back; an agent reads it in a
`snapshot` response under `viewState`.

## Starting fresh

To get the sandbox exactly as its code declares it, ask the loader for a
fresh reload:

```json
{"action": "reload", "fresh": true}
```

It neither captures the outgoing state nor applies one it still holds, and
it deletes the saved file. The next plain reload keeps state again. In the
Dojo, restarting it without `--restore-view` starts fresh as well.

## What is not kept yet

- The bodies of a `ClayWorld2d` start where their code puts them. Until the
  world keeps them by itself, a sandbox can hand them over by hand - the
  [Inspector manual]({{ site.baseurl }}/docs/manual/inspector/#view-state-preservation)
  says how.
- Running animations, timers, sound and a network session start over.

## Try it

```bash
./build/bin/claydojo --sbx tools/loader/tests/reload/scenestate/Sandbox.qml
```

Click the arena a few times: each click spawns an enemy and costs the player
health. Save `Sandbox.qml` and everything is still there. The test
`loader_scene_state_reload` drives the same sandbox through a reload, an
edit of the file, a restart and a fresh reload.
