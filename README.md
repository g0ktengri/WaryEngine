# Wary Engine

A lightweight, offline-first **2D Game Engine & Studio IDE** built from scratch in **C++20**, **SDL2**, **OpenGL 3.3**, and **Dear ImGui** (docking branch).

Designed with a data-oriented **Sparse-Set ECS**, **dual offscreen OpenGL FBO viewports** (`Scene` + `Game`), **real-time 2D dynamic lighting**, **120 Hz fixed-timestep physics**, **zero-dependency SDL2 software audio**, an embedded **WaryScript** runtime, **keyframe animation**, **interactive tilemaps**, **standalone build export**, and a sharp architectural studio UI.

![Wary Engine Studio IDE — Platformer Demo](docs/screenshots/editor-platformer.png)

---

## Visual Showcase

| 2D Dynamic Lighting & Tilemap Dungeon | Dual `Scene` + `Game` Play Mode & Console |
| :---: | :---: |
| ![Tilemap Dungeon](docs/screenshots/editor-dungeon-lighting.png) | ![Split Scene and Game Play Mode](docs/screenshots/editor-split-play.png) |

| Animation Timeline & WaryScript Editor |
| :---: |
| ![Animation Timeline and Script Editor](docs/screenshots/editor-animation-script.png) |

---

## Architecture & Key Features

### 1. 12-Component Sparse-Set ECS & Scene Graph
- **Packed Sparse-Set Storage (`SparseSet<T>`, `Registry`)**: Cache-friendly `O(1)` component pools, monotonic `EntityID` allocation, `Exists()` safety guards, recursive subtree `Duplicate()` / `Destroy()`, and lossless scene-graph `Snapshot()` / `Restore()`.
- **Parent-Child Scene Graph**: Local-to-world transform composition (`GetWorldTransform` / `SetWorldTransform`), cycle-safe `SetParent(..., keepWorldTransform)`, hierarchical activation (`ActiveInHierarchy`), drag-and-drop reparenting in the Hierarchy, and scene-view parent-link overlays.
- **Tags, Layers & 8×8 Collision Matrix**: Per-entity `Tag`, `Layer` (0–7: `Default`, `Player`, `Ground`, `Enemy`, `Collectible`, `Projectile`, `Trigger`, `IgnoreRaycast`), `Locked` flag, and a symmetric 8×8 `LayerMatrix` configurable in **Project Settings**.
- **Prefab Workflow (`.prefab`)**: Save any entity subtree with normalized root origin (`SavePrefab`), spawn instances (`InstantiatePrefab`) tracking `PrefabSource`, and **Apply**, **Revert**, or **Unpack** directly from the Inspector.
- **All 12 Components (`include/Components.h`)**:
  - `Transform` — Local 2D position `(x, y)`, rotation, and scale `(sx, sy)`.
  - `Sprite` — Tint, alpha/opacity, Z-layer, `flipX`/`flipY`, procedural `SpriteShape` (`Quad`, `Circle`, `RoundedQuad`, `SoftGlow`), and sprite-sheet slicing (`gridCols`, `gridRows`, `frameIndex`).
  - `Physics` (`Rigidbody2D` / `Collider2D`) — `BodyType` (`Dynamic`, `Kinematic`, `Static`), `ColliderShape` (`Box`, `Circle`), collider offset & scale, trigger mode, mass, linear drag, restitution (bounce), friction, gravity scale, angular velocity, and freeze rotation.
  - `Camera2D` — In-scene game camera with primary flag, zoom/ortho size, background color, smooth player follow, and deadzone `(deadzoneX, deadzoneY)`.
  - `Light2D` — Real-time 2D point lights with RGB color, intensity, radius, falloff, and additive halo toggle (`castGlow`).
  - `AudioSource` — Clip name, volume, pitch, loop, `playOnAwake`, and 2D spatial distance attenuation/panning (`spatial`, `maxDistance`).
  - `Animator2D` — Multi-track keyframe timelines (`PosX`, `PosY`, `Rotation`, `ScaleX`, `ScaleY`, `Alpha` with smoothstep ease-in-out) and sprite-sheet frame animation (`startFrame..endFrame`, `spriteFps`).
  - `Tilemap2D` — Grid-based 2D tilemaps (`cellWidth`, `cellHeight`, Z-layer, per-cell color/shape/texture/solid flags) with interactive painting and seam-free physics collision.
  - `ScriptComponent` — Sandboxed embedded **WaryScript** behavior attached per entity with persistent `varA`, `varB`, `timer`, and live validation/error diagnostics.
  - `UIElement` — Canvas HUD widgets (`Text`, `Panel`, `ProgressBar`) with 7 viewport anchors and live Score / Coins / Timer bindings.
  - `ParticleEmitter` — Continuous emission rate, emitter shapes (`Point`, `Circle`, `Box` + `shapeRadius`), speed/angle/lifetime ranges, size & color interpolation, and gravity.
  - `Gameplay` — Built-in entity roles (`Player`, `Collectible`, `Hazard`, `Goal`, `MovingPlatform`, `BouncePad`) and gameplay tuning parameters.

### 2. Dual-FBO OpenGL 3.3 Renderer & 2D Dynamic Lighting
- **Dual Offscreen Framebuffers**: Independent OpenGL FBO targets for the **Scene** viewport (editor camera, infinite grid, gizmos, overlays) and **Game** viewport (active primary `Camera2D`, aspect-ratio letterboxing, live Canvas `UIElement` HUD), with automatic backbuffer fallback.
- **Z-Layer Sorted Texture Batching**: Combines active `Sprite`s and `Tilemap2D` cells in world space, stably sorts by Z-layer, and batches consecutive same-texture quads using dedicated SDF shape coordinates so procedural shapes stay sharp even during sprite-sheet UV slicing.
- **Real 2D Dynamic Lighting & Post-FX**: Up to 32 simultaneous `Light2D` sources per frame with world-space radial falloff, configurable ambient tint/intensity with lifted visibility floor, emissive `SoftGlow` particles/beacons, additive light halos, and an optional fullscreen vignette pass.
- **Softly Translucent 3-Tier Infinite Grid**: Anti-aliased sub-grid (`0.25`), unit grid (`1.0`), and major grid (`5.0`) lines with muted non-neon origin axes designed to stay clearly legible without glaring over scene art.
- **Live Telemetry (`RenderStats`)**: Tracks draw calls, texture batches, entity quads, tile quads, particle quads, visible entities, and active lights.

### 3. Fixed-Timestep 2D Physics, Audio, Scripting & Animation
- **120 Hz Fixed-Timestep Physics (`PhysicsSystem`)**: Box-Box, Circle-Box, Circle-Circle, and solid `Tilemap2D` collisions filtered by the 8×8 `LayerMatrix`, plus `PhysicsSystem::Raycast(...)` returning `RaycastHit2D`, coyote-time & jump-buffered platformer controls, moving platform rider carrying, bounce pads, hazards, collectibles, goal triggers, and a 4,000-particle pool.
- **Zero-Dependency SDL2 Software Audio Mixer (`AudioSystem`)**: Core SDL2 Float32 stereo 44.1 kHz mixer (up to 32 simultaneous voices, linear fractional pitch resampling, constant-power stereo panning, soft clipping, graceful headless fallback) with **10 built-in procedural SFX** (`jump`, `coin`, `bounce`, `hit`, `victory`, `explosion`, `laser`, `click`, `step`, `chime`) plus automatic `.wav` loading from `assets/audio/`.
- **WaryScript Runtime (`ScriptEngine`)**: Safe recursive-descent expression parser and statement runner supporting `on_start:` / `on_update:`, math/input functions (`sin`, `cos`, `tan`, `abs`, `sqrt`, `min`, `max`, `clamp`, `lerp`, `floor`, `key_down`, `key_pressed`), entity commands (`rotate`, `move`, `set_pos`, `set_vel`, `play_sound`, `spawn_burst`, `add_score`, `log`, `destroy_self`), conditionals (`if ... then ...`), live `Validate()`, `.ws` file persistence, and 6 built-in snippets.
- **Keyframe Animation System (`AnimationSystem`)**: Evaluates eased keyframe tracks and sprite-sheet frames during Play/Step and supports live Edit-mode timeline scrubbing.
- **Play / Pause / Step / Stop & 64-Step Undo/Redo**: Entering Play snapshots the entire scene graph and camera; stopping restores the exact pre-play state cleanly.

### 4. Sharp Architectural Studio IDE (`EditorUI`, `EditorIcons` & `Gizmo`)
- **High-Contrast Studio Design System**: Sharp `0 px` square architectural controls, medium-dark studio gray surfaces (`#2F333B` panels, `#383C46` tool strips, `#3C414B` elevated cards, `#474D5A` solid buttons, `#252930` recessed inputs), zero neon glare, destructive crimson strictly reserved for delete/clear/error actions, 5 muted switchable **Theme Accents** (`Steel Blue`, `Graphite Slate`, `Muted Sage`, `Dusty Indigo`, `Warm Bronze`), and multi-font typography (`Segoe UI`, `Semibold`, `Cascadia Mono`).
- **Dual-Coded Iconography (`include/EditorIcons.h`)**: 60 pixel-snapped procedural vector icons paired with clear text labels across toolbars, viewport strips, search inputs, component headers, and panels (automatically switching to compact icons in narrow split layouts).
- **Progressive-Disclosure Workspace & 4 Layout Presets**:
  - **46 px Top Action Bar**: Labeled solid segmented transform tools (`Select`, `Move`, `Rotate`, `Scale`, `Rect`) + `Snap`, centered `Play / Pause / Step / Stop` + live Play HUD, and right-aligned `Save`, `Tools` menu, `Settings`, and clickable `FPS` readout.
  - **Unobstructed `Scene` & `Game` Viewports**: Dedicated 34 px top control strips (`Grid`, `Lights`, `Colliders`, `Gizmos`, `Split`, `Reset`, zoom readout; Game aspect ratios `Free`, `16:9`, `16:10`, `4:3`, `9:16`, `Mute`, `Stats`, `Max`) and a clean 26 px bottom status strip — zero floating translucent clutter over the game canvas.
  - **Calm Grouped Hierarchy**: Full-width `+ Add Object`, embedded-icon search (`name`, `tag:`, `t:Component`), aligned 16 px left disclosure rail, right-aligned child counts & role tags, drag-and-drop reparenting, and collapsible folder groups in built-in demos.
  - **Strict 2-Column Inspector**: Clean object header card (`Active`, `Name`, `Pin`, `Focus`, `Duplicate`, `Tag`, `Layer`, Prefab `Revert`/`Apply`/`Unpack` bar), aligned 2-column property rows across all 12 components, split `Color` + `Opacity` slider, collapsed `Advanced` disclosures, searchable `+ Add Component` with plain-English descriptions, and Scene Quick Setup when deselected.
  - **Bottom Dock (`Assets` & `Console` by default)**: `Assets` features clean horizontal category pills (`All`, `Textures`, `Audio`, `Prefabs`, `Scenes`, `Scripts`) + live OpenGL texture/audio cards; `Console` includes filters, collapse, clear-on-play, and an interactive `>` command bar (`help`, `demo`, `play`, `pause`, `stop`, `gravity`, `spawn`, `mute`, `save`, `export`, `raycast`).
  - **On-Demand Power Tools (`Tools` menu / Layout Presets `Default`, `DualViewport`, `Animation`, `Scripting`)**: **Animation Timeline**, **Tilemap Palette**, **Script Editor**, **Profiler** (120-frame graph + 8 subsystem cards), **Project Settings** (8×8 Layer Matrix, Tags & Layers, Lighting, Audio, Theme), and **Build & Export**.
- **2D Gizmos & Overlays (`Gizmo`)**: `Select`, world/local `Move`, `Rotate` (with swept angle readout & snapping), rotated `Scale`, Unity-style opposite-anchor `RectTool`, rotated entity picking, uncluttered selection-only light radius rings, lightweight camera frustums, collider/velocity overlays, and tilemap brush preview.
- **Offline Standalone Build Exporter (`File > Export Game...`)**: Bundles `scene.wary`, `WaryEngine.exe`, `SDL2.dll`, project asset folders, and a one-click `LaunchGame.bat` running `--play --fullscreen-game`.

### 5. Versioned Serialization (`WARY_SCENE_V3`), Demos & Deterministic Frame Recording
- **`WARY_SCENE_V3`**: Persists camera, settings, lighting, 8×8 `LayerMatrix`, tags, parent-child links, and all 12 component pools (including multi-line scripts and tilemaps), with full backward compatibility for `WARY_SCENE_V2` and legacy V1 scenes.
- **5 Built-In Grouped Demo Presets**:
  1. **Platformer Course** (`--demo platformer`) — `Main Camera`, `Player` (+ child `Player Visor`), `Level` (12), `Collectibles` (6), `Environment` (8), `HUD` (2).
  2. **Physics Sandbox** (`--demo sandbox`) — `Main Camera`, `Arena` (9, incl. scripted rotating spinner & particle fountain), `Balls` (8 Circle colliders), `Crates` (6).
  3. **Tilemap Dungeon** (`--demo dungeon`) — `Main Camera`, `Dungeon Hero` (+ child `Hero Lantern`), 126-tile `Dungeon Tilemap`, `Torches` (3 flickering `Animator2D`+`Light2D`), `World Objects` (5, incl. scripted `Patrol Sentry`).
  4. **Particle Showcase** (`--demo particles`) — `Main Camera`, `Emitters` (4 lit procedural emitters), `Ambient Orbs` (9), `HUD` (1).
  5. **Blank Scene** (`--demo blank`) — Clean `Main Camera`, `Ground Floor`, and `Player`.
- **Deterministic Multi-Frame OpenGL Recorder**: Built-in `--record-dir`, `--record-fps`, and `--record-warmup` CLI flags disable VSync, step simulation at fixed `1 / fps` delta time, and dump sequential framebuffer `.bmp` frames cleanly for video demos and automated visual regression QA.

---

## Project Structure

```text
SimpleGameEngine/
├── include/
│   ├── SparseSet.h         # O(1) packed sparse-set ECS container
│   ├── Components.h        # All 12 ECS components + enum name helpers
│   ├── Entity.h            # Camera, Particle, SceneSettings, LightingSettings, LayerMatrix, stats
│   ├── Registry.h          # Scene graph, 12 component pools, subtree Duplicate/Destroy, Snapshot/Restore
│   ├── SceneSerializer.h   # WARY_SCENE_V3/V2/V1 IO, Prefabs, Standalone Exporter, 5 Demo Presets
│   ├── Renderer.h          # Dual-FBO OpenGL 3.3 batched SDF renderer + 2D lighting + infinite grid
│   ├── PhysicsSystem.h     # 120 Hz Box/Circle/Tilemap physics, LayerMatrix, Raycast, Particle update
│   ├── AudioSystem.h       # Zero-dependency SDL2 44.1 kHz stereo mixer + 10 procedural SFX + WAV
│   ├── ScriptEngine.h      # Sandboxed WaryScript interpreter, validator & snippets
│   ├── AnimationSystem.h   # Multi-track keyframe + sprite-sheet animator
│   ├── Gizmo.h             # 2D Select/Move/Rotate/Scale/Rect gizmos & scene overlays
│   ├── EditorIcons.h       # 60 pixel-snapped procedural vector icons
│   ├── EditorUI.h          # Docked Studio IDE panels, toolbars, modals & layouts
│   ├── Engine.h            # Main loop, Play/Pause/Step/Stop, Undo/Redo, CLI capture/recorder
│   ├── Input.h             # Edge-triggered keyboard & mouse input
│   └── Logger.h            # Timestamped ring-buffer engine logger
├── src/                    # C++20 implementations
├── tests/test_core.cpp     # Standalone unit test suite (374 assertions)
├── assets/                 # Textures & optional assets/audio/*.wav clips
├── docs/screenshots/       # Verified editor screenshots
├── CMakeLists.txt          # CMake + MinGW/Ninja build config
└── run_game.bat            # Quick Windows launcher
```

---

## Dependencies

- **C++20** compiler (MinGW-w64 / GCC 13+ recommended on Windows)
- **CMake 3.20+** & **Ninja**
- **OpenGL 3.3 Core**
- **SDL2** (bundled in `SDL2-2.30.10/`)
- **GLAD** (`glad/`), **Dear ImGui** docking branch (`imgui/`), **stb_image** (`include/stb_image.h`)

---

## How to Build & Test

From the `SimpleGameEngine` directory:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build
```

Run the editor from `SimpleGameEngine` (or double-click `run_game.bat`):

```powershell
.\build\bin\WaryEngine.exe
```

### Core Unit Tests

`tests/test_core.cpp` validates `SparseSet<T>`, Parent-Child scene graph & transforms, `LayerMatrix`, all 12 component pools, `WARY_SCENE_V3`/V2/V1 serialization, Prefabs, Standalone Export, all 5 grouped Demo Presets, and `Logger` (**374 passed, 0 failed**, 0 warnings):

```powershell
g++ -std=c++20 -Wall -Wextra -Iinclude tests/test_core.cpp src/Registry.cpp src/SceneSerializer.cpp -o build/test_core.exe
.\build\test_core.exe
```

---

## CLI Flags

| Flag | Arguments | Description |
| :--- | :--- | :--- |
| `--demo` | `platformer` \| `sandbox` \| `particles` \| `dungeon` \| `blank` | Load a built-in demo preset on startup |
| `--play` | — | Start immediately in **Play** mode |
| `--fullscreen-game` | — | Launch standalone borderless Game-only mode (with HUD; `Esc` to exit) |
| `--colliders` | — | Enable collider wireframe overlays on startup |
| `--layout` | `default` \| `dual` \| `animation` \| `scripting` | Apply a studio workspace layout preset |
| `--reset-layout` | — | Rebuild the dock layout from defaults |
| `--tab` | `assets` \| `project` \| `console` \| `animation` \| `tilemap` \| `script` \| `profiler` | Open/focus a bottom dock tab on startup |
| `--window` | `settings` \| `script` \| `animation` \| `tilemap` \| `game` \| `console` \| `profiler` | Open/focus a specific tool window on startup |
| `--capture` | `<path.bmp>` | Capture a single full framebuffer (OpenGL + ImGui) to a BMP file and exit |
| `--record-dir` | `<dir>` | Record sequential deterministic BMP frames (`frame_0000.bmp..`) and exit |
| `--record-fps` | `<N>` | Fixed simulation FPS for `--record-dir` (`1..240`, default: `30`) |
| `--record-warmup` | `<N>` | Warmup frames rendered before frame 0 in `--record-dir` (default: `8`) |
| `--frames` | `<N>` | Frame count for `--capture` (default: `12`) or `--record-dir` (default: `90`) |

Examples:
```powershell
# Capture a dual-viewport Play screenshot
.\build\bin\WaryEngine.exe --reset-layout --layout dual --demo platformer --play --tab console --frames 25 --capture shot.bmp

# Record 180 deterministic 30 fps frames of standalone gameplay
.\build\bin\WaryEngine.exe --demo dungeon --play --fullscreen-game --record-dir out_frames --frames 180 --record-fps 30
```

---

## Controls

### Viewport & Camera
| Input | Action |
| :--- | :--- |
| **Left Click** | Select entity (rotated picking, top Z-layer first) or paint/erase tile in `TilePaint` mode |
| **Middle / Right Mouse Drag** | Pan Scene camera |
| **Mouse Wheel** | Cursor-anchored zoom (`0.08x` – `12.0x`) |
| **F** | Focus Scene camera on selected entity (or double-click in Hierarchy) |

### Tools & Editing (Edit Mode)
| Input | Action |
| :--- | :--- |
| **Q / W / E / R / T / B** (or **1–6**) | Switch tool: **Select** / **Move** / **Rotate** / **Scale** / **Rect** / **Tile Paint** |
| **Hold Ctrl** (while dragging gizmo) | Temporarily invert grid / rotation snap |
| **Hold Shift** (scaling corners) | Lock uniform aspect ratio |
| **Arrow Keys** (Scene hovered) | Nudge selected entity (with Undo) |
| **Space** (Scene hovered) | Emit test particle burst at selected entity |
| **Ctrl + Z** | Undo |
| **Ctrl + Y** or **Ctrl + Shift + Z** | Redo |
| **Ctrl + D** | Duplicate selected entity (recursive subtree) |
| **Delete** | Delete selected entity (recursive subtree) |
| **Ctrl + S** | Save current scene (`WARY_SCENE_V3`) |

### Simulation & Capture
| Input | Action |
| :--- | :--- |
| **F5** | Toggle **Play** / **Stop** mode |
| **A / D** or **Left / Right** (Play Mode) | Move Player entity |
| **Space / W / Up** (Play Mode) | Jump (with coyote time & jump buffering) |
| **F12** | Save in-process framebuffer screenshot (`.bmp`) |
| **Esc** (`--fullscreen-game`) | Exit standalone game mode |
