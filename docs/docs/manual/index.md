---
layout: docs
title: Manual
permalink: /docs/manual/
---

The Clayground manual covers the development tools and workflows in detail.

## Development Tools

- **[Dojo - Live Reloading]({{ site.baseurl }}/docs/manual/dojo/)** - The primary development environment with hot-reload
- **[clayrender]({{ site.baseurl }}/docs/manual/clayrender/)** - One sandbox, one picture, no session - and scene queries to go with it
- **[Inspector]({{ site.baseurl }}/docs/manual/inspector/)** - File-based introspection, snapshots, and flagging moments
- **[Keeping State Across Reloads]({{ site.baseurl }}/docs/manual/scene-state/)** - Declare with `SceneState` what of a running scene comes back after a reload
- **[Logging Overlay]({{ site.baseurl }}/docs/manual/logging/)** - Real-time debugging and property watching
- **[Multiplayer Games]({{ site.baseurl }}/docs/manual/multiplayer/)** - Smooth state sync with Clayground.Network
- **[Plugin Development]({{ site.baseurl }}/docs/manual/plugin-development/)** - Creating your own Clayground plugins
- **[CAD Files]({{ site.baseurl }}/docs/manual/cad-files/)** - Read a DXF file into a scene and show it in 3D: what comes in, its units, its coordinates and its layers
- **[Saving a Scene as a CAD File]({{ site.baseurl }}/docs/manual/save-as-cad/)** - Hand what you built in a 3D scene to somebody with a CAD program, as a DXF or a DWG: its parts, names, layers and colours
- **[Working on a Scene Together]({{ site.baseurl }}/docs/manual/session/)** - Share a sandbox with a friend on the same Wi-Fi or over the internet, who sees every save at a window or in a Quest 3
- **[Talking to an Agent]({{ site.baseurl }}/docs/manual/agent/)** - Ask an agent about the scene by voice, hear its answer, and let it build and change things
- **[VR]({{ site.baseurl }}/docs/manual/vr/)** - Walk through a 3D scene in a Quest 3: where to start, how you move, the comfort settings, checking it without a headset, and what is not supported
- **[Building a lab]({{ site.baseurl }}/docs/manual/building-a-lab/)** - From `lab-new` over `lab-check` to a study, with the `clay-lab` skill

## Core Concepts

### Live Development

Clayground is built around the concept of instant feedback. Edit your QML files while the sandbox is running, and changes appear within milliseconds.

### Plugin Architecture

The framework is modular - each plugin provides specific functionality that you can mix and match:

```qml
import Clayground.Common
import Clayground.Canvas
import Clayground.Physics
```

Some plugins build on others:
- **World** requires Canvas (2D) or Canvas3D (3D) and Physics
- **Behavior** works best with World and Physics
- Most plugins use Common for utilities

### Scene Loading

Use SVG files for level design with `SceneLoader2d` or `SceneLoader3d`. World components often have built-in camera tracking via `observedObject`.

## Best Practices

1. **Prototype in the Sandbox First** - Test ideas quickly before creating standalone apps
2. **Small Incremental Changes** - Make small changes to leverage instant feedback
3. **Watch Properties** - Use `Clayground.watch()` to monitor game state
4. **Check Examples** - The examples demonstrate most common patterns
5. **Read Plugin Docs** - Each plugin has comprehensive documentation

## Next Steps

- Explore [Dojo]({{ site.baseurl }}/docs/manual/dojo/) in detail
- Learn about the [Logging Overlay]({{ site.baseurl }}/docs/manual/logging/)
- Create your own [plugins]({{ site.baseurl }}/docs/manual/plugin-development/)
