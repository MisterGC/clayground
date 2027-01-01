---
layout: page
title: Features
permalink: /features/
---

# What You Can Build with Clayground

Clayground is a modular toolkit — pick the capabilities you need and compose them into your game. Each section below shows what's possible and how the code looks.

---

## Development with Dojo

Dojo is the Clayground development environment — available as a desktop app with deep OS integration and as the browser-based Web Dojo for zero-install prototyping.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

### Desktop Dojo

- **Hot reload** — Save a file, see the change instantly
- **Multiple sandboxes** — Switch between test scenarios with `Ctrl+1`–`5`
- **Logging overlay** — Inspect property values live with `Ctrl+L`
- **C++ plugin reloading** — Even compiled plugins reload when rebuilt

```bash
claydojo --sbx game.qml --sbx test.qml --sbx debug.qml
```

### Web Dojo

- **Zero-install prototyping** — Open the Web Dojo, pick an example, start editing
- **Load your own code** — Serve QML locally and pass the URL as `clay-src`
- **Load from GitHub** — Point directly at a raw GitHub URL to run any public QML file
- **Share instantly** — Generate a link with your code baked in

```
https://clayground.mistergc.dev/webdojo/#clay-src=https://raw.githubusercontent.com/user/repo/main/Main.qml
```

</div>
<div class="feature-visual" markdown="1">

![Dojo live reloading]({{ site.baseurl }}/assets/images/dojo_live.png)

</div>
</div>

[Dojo documentation →]({{ site.baseurl }}/docs/manual/dojo/) · [Web Dojo guide →]({{ site.baseurl }}/docs/getting-started/webdojo/)

---

## 2D Game Development

A world coordinate system with camera tracking, Box2D physics, and SVG-based level loading. Draw your levels in Inkscape, load them as game worlds.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

```qml
ClayWorld2d {
    anchors.fill: parent
    gravity: Qt.point(0, 10)
    observedItem: player

    RectBoxBody {
        id: player
        xWu: 10; yWu: 10
        widthWu: 2; heightWu: 2
        color: "blue"
        bodyType: Body.Dynamic
    }
}
```

Camera following, collision detection, and physics simulation — all declarative.

</div>
<div class="feature-visual" markdown="1">

![2D game example]({{ site.baseurl }}/assets/images/2d_game.png)

</div>
</div>

[Canvas]({{ site.baseurl }}/docs/plugins/canvas/) · [Physics]({{ site.baseurl }}/docs/plugins/physics/) · [World]({{ site.baseurl }}/docs/plugins/world/)

---

## 3D Worlds and Voxels

3D primitives with toon shading, edge rendering, and voxel maps. Build low-poly 3D scenes with the same declarative approach.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

```qml
View3D {
    anchors.fill: parent

    Box3D {
        width: 100; height: 100; depth: 100
        color: "red"
        useToonShading: true
    }

    VoxelMap {
        id: terrain
        cellSize: 10
        dynamicMode: true
    }
}
```

Greedy meshing optimizes voxel rendering automatically. Toon shading and edge lines give a distinctive look.

</div>
<div class="feature-visual" markdown="1">

![3D voxel world]({{ site.baseurl }}/assets/images/3d_voxel.png)

</div>
</div>

[Canvas3D]({{ site.baseurl }}/docs/plugins/canvas3d/) · [World]({{ site.baseurl }}/docs/plugins/world/)

---

## CAD Files in 3D

Read a CAD file - a building, a machine part, a site plan - and show it in a 3D scene. Clayground reads DXF, which every CAD program writes; in the Dojo a DWG comes in through a converter program you install.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

```qml
CadView3D {
    id: plan
    file: CadFile { source: "pavilion.dxf" }
    viewportSize: Qt.vector2d(view.width, view.height)
    onReady: frame(orbit)
}

Button {
    text: "Hide the grid"
    onClicked: plan.setLayerVisible("Grid", false)
}
```

- **Meshes and line work** — meshes as lit shapes, lines, arcs and circles as lines, in the file's colours
- **Detailed models** — exact solid bodies such as pipes and flanges, and blocks placed many times over
- **Parts** — each with its name, layer and attributes, for a scene to ask for
- **Layers** — listed and switched on and off from QML
- **Saving** — a scene, or a part of it, as a DXF file with named parts for somebody with a CAD program
- **Real size** — one world unit is a metre, whatever unit the file is in; or any scale you set
- **Nothing left out silently** — texts and whatever else is not read are counted by name
- **Large files** — read in the background while the scene goes on; at most two draw calls per layer, however many shapes it holds

</div>
<div class="feature-visual" markdown="1">

![A CAD file in a 3D scene]({{ site.baseurl }}/assets/images/cad_file.png)

</div>
</div>

[CAD Files manual →]({{ site.baseurl }}/docs/manual/cad-files/) · [Saving a Scene as a CAD File]({{ site.baseurl }}/docs/manual/save-as-cad/) · [CAD]({{ site.baseurl }}/docs/plugins/cad/) · [CAD 3D]({{ site.baseurl }}/docs/plugins/cad3d/)

---

## VR on the Quest 3

Put a 3D scene into `XrScene` and walk through it in a Meta Quest 3. The same scene file also shows in a window, so you can build it without the headset on.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

```qml
XrScene {
    startPosition: Qt.vector3d(0, 0, 250)
    Room {}     // any 3D scene
}
```

- **Moving included** — walk for real, walk by stick, turn in steps or teleport with the controllers
- **Made to be gentle** — the edge of the view is covered while the stick moves you, and each person picks in the headset how they are moved
- **One command to the headset** — `quest-run` builds the app, installs it, starts it and shows its log
- **Checked without a headset** — in tests, in a window and in Meta's simulator on a Mac

Two people on the same Wi-Fi can meet in one scene and see each other's head and hands; the example `xr-meet` shows how.

VR is a preview: it was tried on one Quest 3, and nobody has met in two headsets yet.

</div>
<div class="feature-visual" markdown="1">

![A room to walk through in VR]({{ site.baseurl }}/assets/images/vr_room.png)

</div>
</div>

[VR manual →]({{ site.baseurl }}/docs/manual/vr/) · [XR]({{ site.baseurl }}/docs/plugins/xr/) · [CAD Files in the headset]({{ site.baseurl }}/docs/manual/cad-files/#a-cad-file-in-the-headset)

---

## SVG-Based Level Design

Design your levels in Inkscape (or any SVG editor), then load them directly as game worlds. Named rectangles in the SVG become game entities with properties.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

```qml
ClayWorld2d {
    scene: "levels/level1.svg"

    components: new Map([
        ["Wall",   wallComponent],
        ["Enemy",  enemyComponent],
        ["Coin",   coinComponent]
    ])
}
```

Each named rectangle in the SVG spawns the matching component at that position and size. Change the SVG, reload, and the level updates.

</div>
<div class="feature-visual" markdown="1">

![SVG level design]({{ site.baseurl }}/assets/images/svg_level.png)

</div>
</div>

[SVG]({{ site.baseurl }}/docs/plugins/svg/) · [World]({{ site.baseurl }}/docs/plugins/world/)

---

## Input and Controls

A unified input system inspired by NES-style simplicity. One API covers keyboard, physical gamepads, and on-screen touch controls — with debug visualization built in.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

```qml
GameController {
    id: ctrl
    Component.onCompleted: {
        selectKeyboard()
    }
}

// Use anywhere
if (ctrl.axisX > 0) player.moveRight()
if (ctrl.buttonB)   player.jump()
```

Switch between keyboard, gamepad, and touchscreen without changing game logic.

</div>
<div class="feature-visual" markdown="1">

![Input controls]({{ site.baseurl }}/assets/images/input_controls.png)

</div>
</div>

[GameController]({{ site.baseurl }}/docs/plugins/gamecontroller/)

---

## Multiplayer Networking

Peer-to-peer networking with automatic discovery on local networks. Join a group, send messages — no server setup required. Also includes an HTTP client for web APIs.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

```qml
ClayPeer {
    id: peer
    groupId: "my-game"
    onMessageReceived: (msg) => {
        handleGameState(msg)
    }

    function broadcast(data) {
        sendToAll(JSON.stringify(data))
    }
}
```

</div>
<div class="feature-visual" markdown="1">

![Networking]({{ site.baseurl }}/assets/images/networking.png)

</div>
</div>

[Network]({{ site.baseurl }}/docs/plugins/network/)

---

## On-Device AI

Run LLM inference directly on the user's device — no cloud API needed. Streaming text generation with automatic model management, built on llama.cpp.

<div class="feature-section" markdown="1">
<div class="feature-text" markdown="1">

```qml
ClayLLM {
    id: llm
    onResponseChanged: {
        npcDialog.text = response
    }
}

// Generate NPC dialog
llm.generate("You are a village elder. Greet the player.")
```

</div>
<div class="feature-visual" markdown="1">

![AI integration]({{ site.baseurl }}/assets/images/ai_integration.png)

</div>
</div>

[AI]({{ site.baseurl }}/docs/plugins/ai/)
