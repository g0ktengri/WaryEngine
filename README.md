# Wary Engine

A lightweight, offline-first 2D Game Engine and Studio IDE written in **C++20** with **SDL2**, **OpenGL 3.3**, and **Dear ImGui** (docking branch).

---

## Architecture & Key Features

### 12-Component Sparse-Set ECS & Scene Graph
- **Packed Sparse-Set Storage (`SparseSet<T>`, `Registry`)**: Cache-friendly `O(1)` component pools, monotonic `EntityID` allocation, `Exists()` safety guards, recursive subtree `Duplicate()` / `Destroy()`, and lossless scene-graph `Snapshot()` / `Restore()`.
- **Parent-Child Scene Graph**: Local-to-world transform composition (`GetWorldTransform` / `SetWorldTransform`), cycle-safe `SetParent(..., keepWorldTransform)`, hierarchical activation (`ActiveInHierarchy`), drag-and-drop reparenting in the Hierarchy, and scene-view parent-link overlays.
- **Tags, Layers & 8×8 Collision Matrix**: Per-entity `Tag`, `Layer` (0–7: `Default`, `Player`, `Ground`, `Enemy`, `Collectible`, `Projectile`, `Trigger`, `IgnoreRaycast`), `Locked` flag, and a symmetric 8×8 `LayerMatrix` configurable in **Project Settings**.
- **Prefab Workflow (`.wprefab` / `.prefab`)**: Save any entity subtree with normalized root origin (`SavePrefab`), spawn instances (`InstantiatePrefab`) preserving `PrefabSource`, and **Apply**, **Revert**, or **Unpack** directly from the Inspector.
- **All 12 Components (`include/Components.h`)**:
  - `Transform` — Local 2D position `(x, y)`, rotation, and scale `(sx, sy)`.
  - `Sprite` — Tint, alpha, Z-layer, flipX/Y, procedural `SpriteShape` (`Quad`, `Circle`, `RoundedQuad`, `SoftGlow`), and sprite-sheet slicing (`gridCols`, `gridRows`, `frameIndex`).
  - `Physics` (`Rigidbody2D` / `Collider2D`) — `BodyType` (`Dynamic`, `Kinematic`, `Static`), `ColliderShape` (`Box`, `Circle`), collider offset & scale, trigger mode, mass, linear drag, restitution, friction, gravity scale, angular velocity, and freeze rotation.
  - `Camera2D` — Primary in-scene game camera with zoom/ortho size, background color, smooth player follow, and deadzone `(deadzoneX, deadzoneY)`.
  - `Light2D` — Real-time 2D point lights with RGB color, intensity, radius, falloff, and additive halo toggle (`castGlow`).
  - `AudioSource` — Clip name, volume, pitch, loop, `playOnAwake`, and 2D spatial attenuation/panning (`spatial`, `maxDistance`).
  - `Animator2D` — Multi-track keyframe timelines (`PosX`, `PosY`, `Rotation`, `ScaleX`, `ScaleY`, `Alpha` with ease-in-out) and sprite-sheet frame animation (`startFrame..endFrame`, `spriteFps`).
  - `Tilemap2D` — Grid-based 2D tilemaps (`cellWidth`, `cellHeight`, Z-layer, per-cell color/shape/texture/solid flags) with live interactive painting and physics collision.
  - `ScriptComponent` — Sandboxed embedded **WaryScript** behavior attached per entity with persistent `varA`, `varB`, `timer`, and live error diagnostics.
  - `UIElement` — Canvas HUD widgets (`Text`, `Panel`, `ProgressBar`) with 7 viewport anchors and live Score / Coins / Timer bindings.
  - `ParticleEmitter` — Continuous rate, emit shapes (`Point`, `Circle`, `Box` + `shapeRadius`), speed/angle/lifetime ranges, size & color interpolation, and gravity.
  - `Gameplay` — Entity roles (`Player`, `Collectible`, `Hazard`, `Goal`, `MovingPlatform`, `BouncePad`) and gameplay parameters.

### Dual-FBO OpenGL 3.3 Renderer & 2D Dynamic Lighting
- **Dual Offscreen Framebuffers**: Independent OpenGL FBO targets for the **Scene** viewport (editor camera, grid, gizmos) and **Game** viewport (active primary `Camera2D`, aspect ratio letterboxing, live Canvas `UIElement` HUD), with automatic backbuffer fallback.
- **Z-Layer Sorted Texture Batching**: Combines active `Sprite`s and `Tilemap2D` cells in world space, stably sorts by Z-layer, and batches consecutive same-texture quads with dedicated SDF coordinates so procedural shapes stay sharp even with sprite-sheet UV slicing.
- **Real 2D Dynamic Lighting & Post-FX**: Up to 32 simultaneous `Light2D` sources per frame with world-space falloff attenuation, ambient tint/intensity control, emissive `SoftGlow` shapes, additive light halos, and a fullscreen vignette pass.
- **Live Telemetry (`RenderStats`)**: Tracks draw calls, texture batches, entity quads, tile quads, particle quads, visible entities, and active lights.

### Fixed-Timestep 2D Physics, Audio, Scripting & Animation
- **120 Hz Physics (`PhysicsSystem`)**: Box-Box, Circle-Box, Circle-Circle, and seam-free solid `Tilemap2D` collisions filtered by the 8×8 `LayerMatrix`, plus `PhysicsSystem::Raycast(...)` returning `RaycastHit2D`, coyote-time/buffered platformer movement, moving platform rider carry, bounce pads, hazards, collectibles, goal triggers, and a 4,000-particle pool.
- **Zero-Dependency SDL2 Audio Mixer (`AudioSystem`)**: Core SDL2 Float32 stereo 44.1 kHz software mixer (up to 32 simultaneous voices, fractional pitch resampling, stereo panning, soft clipping, graceful headless fallback) with **10 built-in procedural SFX** (`jump`, `coin`, `bounce`, `hit`, `victory`, `explosion`, `laser`, `click`, `step`, `chime`) plus automatic `.wav` loading from `assets/audio/`.
- **WaryScript Engine (`ScriptEngine`)**: Safe recursive-descent expression parser and statement runner supporting `on_start:` / `on_update:`, math/input functions (`sin`, `cos`, `clamp`, `lerp`, `key_down`, `key_pressed`), entity commands (`rotate`, `move`, `set_pos`, `set_vel`, `play_sound`, `spawn_burst`, `add_score`, `log`, `destroy_self`), live `Validate()`, `.ws` file persistence, and 6 built-in snippets.
- **Keyframe Animation System (`AnimationSystem`)**: Evaluates eased keyframe tracks and sprite-sheet frames during Play/Step and supports live Edit-mode timeline scrubbing.
- **Play / Pause / Step / Stop & 64-Step Undo/Redo**: Entering Play snapshots the full scene graph; stopping restores it cleanly.

### Ultra-Modern 2026 Studio IDE (`EditorUI` & `Gizmo`)
- **Design System & Typography**: 45 procedural vector icons (`EditorIcons.h`), multi-font typography (Regular, Semibold, Monospace), 5-tier obsidian palette, and 5 live switchable **Theme Accents** (`Crimson`, `Cobalt`, `Emerald`, `Violet`, `Amber`).
- **Unified Top Toolbar & 4 Layout Presets**: Dedicated 40 px toolbar with 6-tool segmented selector (`Select`, `Move`, `Rotate`, `Scale`, `Rect`, `TilePaint`), World/Local toggle, Snap toggle, Play/Pause/Step/Stop transport, Lights/Grid/Colliders/Mute toggles, layout preset switcher (`Default`, `DualViewport`, `Animation`, `Scripting`), Project Settings shortcut, and monospace FPS pill.
- **Unity-Grade Tool Windows**:
  - **Scene & Game Viewports** — `RectTool` (opposite-anchor resize), local/world Move/Rotate/Scale gizmos, rotated picking, collider/velocity/camera-frustum/light-radius overlays, interactive Tilemap painting, and Game aspect ratios (`Free`, `16:9`, `16:10`, `4:3`, `9:16`).
  - **Hierarchy & Inspector** — Tree view with search (`name`, `tag:`, `t:Component`), eye/lock toggles, drag-and-drop reparenting, Inspector Lock, Prefab bar, styled component cards (`Reset`/`Copy`/`Paste`/`Remove`), and searchable `+ Add Component`.
  - **Project Browser** — Folder rail + card grid for Textures, Audio (live preview), Prefabs (one-click spawn), Scenes & Demos, and Scripts.
  - **Console + Command Bar** — Collapse, Clear-on-Play, source & level filters, and an interactive `>` command bar (`help`, `demo`, `play`, `pause`, `stop`, `gravity`, `spawn`, `mute`, `save`, `export`, `raycast`).
  - **Animation Timeline**, **Tilemap Palette**, **Script Editor**, **Profiler** (120-frame graph + 8 subsystem timing/stat cards), and **Project Settings** modal.
- **Offline Standalone Build Exporter (`File > Build & Export...`)**: Bundles `scene.wary`, `WaryEngine.exe`, `SDL2.dll`, project folders (`assets/`, `prefabs/`, `scripts/`, `scenes/`), and a one-click `LaunchGame.bat` running `--play --fullscreen-game`.

### Versioned Serialization (`WARY_SCENE_V3`) & 5 Built-In Demos
- **`WARY_SCENE_V3`**: Persists camera, settings, lighting, 8×8 `LayerMatrix`, tags, parent-child links, and all 12 component pools (including escaped multi-line scripts and tilemaps), with full backward compatibility for `WARY_SCENE_V2` and legacy V1 scenes.
- **5 Built-In Demo Presets**:
  1. **Platformer Course** (`--demo platformer`) — Camera2D, point lights, animated pulsing goal aura, audio, parented Player Visor, 6 collectibles, lava hazard, moving platform, bounce pad, and Canvas HUD.
  2. **Physics Sandbox** (`--demo sandbox`) — Walled arena, Circle-collider bouncing balls, 6-crate pyramid, scripted rotating spinner obstacle, bounce pad, and glowing particle fountain.
  3. **Particle Showcase** (`--demo particles`) — Midnight gallery with 4 lit procedural emitters (*Flame Hearth*, *Cyan Fountain*, *Violet Nebula*, *Golden Sparks*) and HUD banner.
  4. **Tilemap Dungeon** (`--demo dungeon`) — 126-cell `Tilemap2D` chamber with 3 flickering `Animator2D`+`Light2D` torches, scripted patrolling sentry, dungeon relics, exit portal, and Hero with parented Lantern.
  5. **Blank Scene** (`--demo blank`) — Clean `Main Camera`, `Ground Floor`, and `Player`.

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

Run the editor from `SimpleGameEngine`:

```powershell
.\build\bin\WaryEngine.exe
```

### Core Unit Tests

`tests/test_core.cpp` validates `SparseSet<T>`, Parent-Child scene graph & transforms, `LayerMatrix`, all 12 component pools, `WARY_SCENE_V3`/V2/V1 serialization, Prefabs, Standalone Export, all 5 Demo Presets, and `Logger`:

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
| `--tab` | `project` \| `console` \| `animation` \| `tilemap` \| `script` \| `profiler` | Focus a bottom dock tab on startup |
| `--window` | `settings` \| `script` \| `animation` \| `tilemap` \| `game` \| `console` \| `profiler` | Open/focus a specific tool window on startup |
| `--capture` | `<path.bmp>` | Capture the full framebuffer (OpenGL + ImGui) to a BMP file and exit |
| `--frames` | `<N>` | Number of frames to render before `--capture` triggers (default: `12`) |

Example:
```powershell
.\build\bin\WaryEngine.exe --reset-layout --layout dual --demo platformer --play --tab project --frames 25 --capture shot.bmp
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
