#include "Engine.h"
#include "AnimationSystem.h"
#include "Gizmo.h"
#include "Input.h"
#include "Logger.h"
#include "SceneSerializer.h"
#include "ScriptEngine.h"

#include <glad/glad.h>
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr float kFixedDt = 1.0f / 120.0f;
constexpr int kMaxSubstepsPerFrame = 8;
constexpr std::size_t kMaxUndoDepth = 64;

using PFNGLREADPIXELSPROC_LOCAL = void (KHRONOS_APIENTRY *)(
    GLint x, GLint y, GLsizei width, GLsizei height,
    GLenum format, GLenum type, void* pixels);

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

DemoPreset ParseDemoPreset(const std::string& raw) {
    const std::string v = ToLower(raw);
    if (v == "platformer") return DemoPreset::Platformer;
    if (v == "sandbox" || v == "physics") return DemoPreset::PhysicsSandbox;
    if (v == "particles" || v == "particle") return DemoPreset::ParticleShowcase;
    if (v == "dungeon" || v == "tilemap") return DemoPreset::TilemapDungeon;
    if (v == "blank" || v == "empty") return DemoPreset::Blank;
    return DemoPreset::None;
}

LayoutPreset ParseLayoutPreset(const std::string& raw) {
    const std::string v = ToLower(raw);
    if (v == "dual" || v == "dualviewport" || v == "dual-viewport") return LayoutPreset::DualViewport;
    if (v == "animation" || v == "anim") return LayoutPreset::Animation;
    if (v == "scripting" || v == "script") return LayoutPreset::Scripting;
    return LayoutPreset::Default;
}

std::string MapBottomTabName(const std::string& raw) {
    const std::string v = ToLower(raw);
    if (v == "assets" || v == "asset" || v == "project" || v == "asset browser") return "Project";
    if (v == "console" || v == "log" || v == "logs") return "Console";
    if (v == "animation" || v == "anim" || v == "timeline") return "Animation";
    if (v == "tilemap" || v == "tiles") return "Tilemap";
    if (v == "script" || v == "scripts" || v == "script editor") return "Script Editor";
    if (v == "profiler" || v == "perf") return "Profiler";
    return raw;
}

float ElapsedMs(Uint64 startCounter, Uint64 endCounter, Uint64 freq) {
    if (freq == 0 || endCounter <= startCounter) {
        return 0.0f;
    }
    return static_cast<float>(endCounter - startCounter) * 1000.0f / static_cast<float>(freq);
}

ImU32 FloatColorToU32(const float c[4]) {
    const auto clampByte = [](float v) -> int {
        return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return IM_COL32(clampByte(c[0]), clampByte(c[1]), clampByte(c[2]), clampByte(c[3]));
}

} // namespace

Engine::WindowContextGuard::~WindowContextGuard() {
    if (glContext) {
        SDL_GL_DeleteContext(glContext);
        glContext = nullptr;
    }
    if (window) {
        SDL_DestroyWindow(window);
        window = nullptr;
    }
    if (sdlInitialized) {
        SDL_Quit();
        sdlInitialized = false;
    }
}

Engine::Engine() = default;

Engine::~Engine() {
    audio.Shutdown();
}

void Engine::ConfigureFromArgs(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (!argv[i]) {
            continue;
        }
        const std::string arg = argv[i];
        if (arg == "--capture" && i + 1 < argc) {
            capturePath = argv[++i];
            captureEnabled = !capturePath.empty();
        } else if (arg == "--record-dir" && i + 1 < argc) {
            cliRecordDir = argv[++i];
        } else if (arg == "--record-fps" && i + 1 < argc) {
            cliRecordFps = std::clamp(std::atoi(argv[++i]), 1, 240);
        } else if (arg == "--record-warmup" && i + 1 < argc) {
            cliRecordWarmup = std::max(0, std::atoi(argv[++i]));
        } else if (arg == "--frames" && i + 1 < argc) {
            captureFrames = std::max(1, std::atoi(argv[++i]));
            cliFramesProvided = true;
        } else if (arg == "--demo" && i + 1 < argc) {
            cliDemo = ParseDemoPreset(argv[++i]);
        } else if (arg == "--play") {
            cliStartPlay = true;
        } else if (arg == "--tab" && i + 1 < argc) {
            cliBottomTab = MapBottomTabName(argv[++i]);
        } else if (arg == "--reset-layout") {
            cliResetLayout = true;
        } else if (arg == "--layout" && i + 1 < argc) {
            cliLayoutPreset = ParseLayoutPreset(argv[++i]);
            cliResetLayout = true;
        } else if (arg == "--window" && i + 1 < argc) {
            cliOpenWindows.push_back(ToLower(argv[++i]));
        } else if (arg == "--colliders") {
            cliShowColliders = true;
        } else if (arg == "--fullscreen-game") {
            fullscreenGameMode = true;
        }
    }
    if (!cliRecordDir.empty() && !cliFramesProvided) {
        captureFrames = 90;
    }
}

void Engine::Init() {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        Logger::Error(std::string("SDL_Init failed: ") + SDL_GetError(), "Engine");
        return;
    }
    windowGuard.sdlInitialized = true;

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    windowGuard.window = SDL_CreateWindow(
        fullscreenGameMode ? "Wary Engine — Game" : "Wary Engine",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        1280,
        720,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);

    if (!windowGuard.window) {
        Logger::Error(std::string("SDL_CreateWindow failed: ") + SDL_GetError(), "Engine");
        return;
    }

    windowGuard.glContext = SDL_GL_CreateContext(windowGuard.window);
    if (!windowGuard.glContext) {
        Logger::Error(std::string("SDL_GL_CreateContext failed: ") + SDL_GetError(), "Engine");
        return;
    }

    SDL_GL_MakeCurrent(windowGuard.window, windowGuard.glContext);
    SDL_GL_SetSwapInterval((captureEnabled || !cliRecordDir.empty()) ? 0 : 1);

    if (!cliRecordDir.empty()) {
        std::error_code ec;
        fs::create_directories(fs::path(cliRecordDir), ec);
    }

    audio.Init();
    renderer.Init();
    editorUI.Init(windowGuard.window, windowGuard.glContext);

    Logger::Info("Wary Engine initialized (OpenGL 3.3, 1280x720)", "Engine");

    // Load startup scene: CLI --demo takes priority, else scene.wary, else built-in Platformer demo.
    if (cliDemo != DemoPreset::None) {
        LoadDemoPreset(cliDemo);
    } else if (fs::exists("scene.wary") && SceneSerializer::Load("scene.wary", registry, cam, settings)) {
        selectedEntity = FindPlayerEntity();
        if (selectedEntity == kNullEntity && !registry.Entities().empty()) {
            selectedEntity = registry.Entities().front();
        }
    } else {
        LoadDemoPreset(DemoPreset::Platformer);
    }

    if (cliShowColliders) {
        settings.showColliders = true;
    }
    if (cliResetLayout) {
        editorUI.RequestResetLayout(cliLayoutPreset);
    }
    for (const std::string& winName : cliOpenWindows) {
        editorUI.OpenWindow(winName);
    }
    if (!cliBottomTab.empty()) {
        editorUI.SelectBottomTab(cliBottomTab);
    }
    if (cliStartPlay || fullscreenGameMode) {
        EnterPlayMode();
    }
}

void Engine::Run() {
    if (!windowGuard.window || !windowGuard.glContext) {
        return;
    }

    running = true;
    frameCount = 0;
    recordedFrames = 0;

    const Uint64 perfFreq = SDL_GetPerformanceFrequency();
    Uint64 lastCounter = SDL_GetPerformanceCounter();

    SDL_Event ev;
    while (running) {
        const Uint64 nowCounter = SDL_GetPerformanceCounter();
        float realDt = (perfFreq > 0)
            ? static_cast<float>(nowCounter - lastCounter) / static_cast<float>(perfFreq)
            : (1.0f / 60.0f);
        lastCounter = nowCounter;
        realDt = std::clamp(realDt, 0.0f, 0.05f);

        float dt = realDt;
        if (!cliRecordDir.empty()) {
            dt = 1.0f / static_cast<float>(std::max(1, cliRecordFps));
        } else if (captureEnabled) {
            dt = std::clamp(realDt, 1.0f / 60.0f, 0.05f);
        }

        Input::BeginFrame();

        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL2_ProcessEvent(&ev);
            if (ev.type == SDL_QUIT) {
                running = false;
            }
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                Input::Reset();
                cameraPanning = false;
            }
            Input::Update(ev);

            if (!fullscreenGameMode && ev.type == SDL_MOUSEWHEEL && ev.wheel.y != 0 && editorUI.IsSceneHovered()) {
                HandleMouseWheelZoom(static_cast<float>(ev.wheel.y));
            }
        }

        if (fullscreenGameMode && Input::IsKeyPressed(SDL_SCANCODE_ESCAPE)) {
            running = false;
        }

        // Simulation & input update (timed into physicsMs / scriptMs).
        float physicsMs = 0.0f;
        float scriptMs = 0.0f;
        {
            const Uint64 tUpdate0 = SDL_GetPerformanceCounter();
            // Camera pan & shortcuts first (not timed as physics/script).
            if (selectedEntity != kNullEntity && !registry.Exists(selectedEntity)) {
                selectedEntity = kNullEntity;
            }
            if (!fullscreenGameMode) {
                if ((Input::mouseMiddlePressed || Input::mouseRightPressed) && editorUI.IsSceneHovered()) {
                    cameraPanning = true;
                }
                if (!Input::mouseMiddle && !Input::mouseRight) {
                    cameraPanning = false;
                }
                if (cameraPanning && lastTargets.sceneRect.height > 1.0f && cam.zoom > 0.0001f) {
                    const float worldPerPixel = 2.0f / (lastTargets.sceneRect.height * cam.zoom);
                    cam.x -= static_cast<float>(Input::mouseDeltaX) * worldPerPixel;
                    cam.y += static_cast<float>(Input::mouseDeltaY) * worldPerPixel;
                }
                HandleShortcuts(dt);
            }
            (void)tUpdate0;

            if (mode == EditorMode::Edit) {
                PhysicsSystem::UpdateParticles(registry, particles, dt, true);
            } else if (mode == EditorMode::Play) {
                const bool allowPlayerInput = fullscreenGameMode || !ImGui::GetIO().WantTextInput;
                totalPlayTime += dt;

                const Uint64 tPhys0 = SDL_GetPerformanceCounter();
                simAccumulator += dt;
                int substeps = 0;
                while (simAccumulator >= kFixedDt && substeps < kMaxSubstepsPerFrame) {
                    physicsSystem.Step(registry, particles, settings, playStats, kFixedDt, allowPlayerInput, &audio);
                    simAccumulator -= kFixedDt;
                    ++substeps;
                }
                if (substeps == kMaxSubstepsPerFrame && simAccumulator > kFixedDt) {
                    simAccumulator = 0.0f;
                }
                PhysicsSystem::UpdateParticles(registry, particles, dt, true);
                const Uint64 tPhys1 = SDL_GetPerformanceCounter();
                physicsMs = ElapsedMs(tPhys0, tPhys1, perfFreq);

                const Uint64 tScript0 = SDL_GetPerformanceCounter();
                AnimationSystem::UpdateAll(registry, dt);
                ScriptContext sctx;
                sctx.registry = &registry;
                sctx.particles = &particles;
                sctx.audio = &audio;
                sctx.playStats = &playStats;
                sctx.dt = dt;
                sctx.totalTime = totalPlayTime;
                ScriptEngine::UpdateAll(sctx);
                const Uint64 tScript1 = SDL_GetPerformanceCounter();
                scriptMs = ElapsedMs(tScript0, tScript1, perfFreq);

                UpdateCameraFollow(dt);
            }
        }

        int winW = 1280, winH = 720;
        SDL_GetWindowSize(windowGuard.window, &winW, &winH);
        int fbW = winW, fbH = winH;
        SDL_GL_GetDrawableSize(windowGuard.window, &fbW, &fbH);

        EditorActions actions;
        float renderMs = 0.0f;

        if (fullscreenGameMode) {
            // Standalone fullscreen game mode: render primary Camera2D straight to full backbuffer + HUD.
            const Uint64 tRend0 = SDL_GetPerformanceCounter();
            Camera gameCam = cam;
            float gameBg[3] = {settings.bgColor[0], settings.bgColor[1], settings.bgColor[2]};
            const bool hasGameCam = ResolveGameCamera(gameCam, gameBg);

            SceneSettings gameSettings = settings;
            gameSettings.showGrid = false;
            if (hasGameCam) {
                gameSettings.bgColor[0] = gameBg[0];
                gameSettings.bgColor[1] = gameBg[1];
                gameSettings.bgColor[2] = gameBg[2];
            }

            const ViewportRect fullRect{0.0f, 0.0f, static_cast<float>(winW), static_cast<float>(winH)};
            renderer.Render(registry, particles, gameCam, fullRect, winH, gameSettings);
            renderMs = ElapsedMs(tRend0, SDL_GetPerformanceCounter(), perfFreq);

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            DrawFullscreenGameHUD(winW, winH);
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            RefreshProfilerMetrics(realDt * 1000.0f, physicsMs, renderMs, scriptMs);
        } else if (renderer.SupportsFBO()) {
            // Dual-Viewport FBO path: render Scene & Game offscreen first, then composite cleanly via ImGui.
            const Uint64 tRend0 = SDL_GetPerformanceCounter();

            const int sceneW = (lastTargets.sceneRect.width >= 32.0f)
                ? static_cast<int>(lastTargets.sceneRect.width) : 800;
            const int sceneH = (lastTargets.sceneRect.height >= 32.0f)
                ? static_cast<int>(lastTargets.sceneRect.height) : 500;
            renderer.RenderToTarget(false, std::max(64, sceneW), std::max(64, sceneH),
                                    registry, particles, cam, settings, settings.showGrid, nullptr);

            if (lastTargets.gameVisible) {
                const int gameW = std::max(64, static_cast<int>(lastTargets.gameRect.width));
                const int gameH = std::max(64, static_cast<int>(lastTargets.gameRect.height));
                Camera gameCam = cam;
                float gameBg[3] = {settings.bgColor[0], settings.bgColor[1], settings.bgColor[2]};
                const bool hasGameCam = ResolveGameCamera(gameCam, gameBg);
                renderer.RenderToTarget(true, gameW, gameH,
                                        registry, particles, gameCam, settings,
                                        false, hasGameCam ? gameBg : nullptr);
            }
            renderMs = ElapsedMs(tRend0, SDL_GetPerformanceCounter(), perfFreq);

            RefreshProfilerMetrics(realDt * 1000.0f, physicsMs, renderMs, scriptMs);

            lastTargets = editorUI.Draw(
                windowGuard.window,
                registry,
                cam,
                selectedEntity,
                undoStack,
                redoStack,
                settings,
                mode,
                playStats,
                renderer.GetStats(),
                profilerMetrics,
                renderer.GetTextureList(),
                renderer.GetTextureInfos(),
                audio.GetClipList(),
                audio.GetClipInfos(),
                renderer.GetSceneTextureID(),
                renderer.GetGameTextureID(),
                true,
                actions);

            if (actions.screenshotRequested) {
                pendingManualScreenshot = true;
            }

            glViewport(0, 0, fbW, fbH);
            glClearColor(0.137f, 0.149f, 0.173f, 1.0f); // #23262C Studio Gutter Gray
            glClear(GL_COLOR_BUFFER_BIT);

            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        } else {
            // Direct backbuffer fallback path (when FBOs are unsupported).
            RefreshProfilerMetrics(realDt * 1000.0f, physicsMs, renderMs, scriptMs);

            lastTargets = editorUI.Draw(
                windowGuard.window,
                registry,
                cam,
                selectedEntity,
                undoStack,
                redoStack,
                settings,
                mode,
                playStats,
                renderer.GetStats(),
                profilerMetrics,
                renderer.GetTextureList(),
                renderer.GetTextureInfos(),
                audio.GetClipList(),
                audio.GetClipInfos(),
                0u,
                0u,
                false,
                actions);

            if (actions.screenshotRequested) {
                pendingManualScreenshot = true;
            }

            const Uint64 tRend0 = SDL_GetPerformanceCounter();
            renderer.Render(registry, particles, cam, lastTargets.sceneRect, winH, settings);
            renderMs = ElapsedMs(tRend0, SDL_GetPerformanceCounter(), perfFreq);
            profilerMetrics.renderMs = renderMs;

            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        }

        // Capture framebuffer right before SwapWindow so both 2D OpenGL viewports & ImGui UI are captured.
        if (pendingManualScreenshot) {
            pendingManualScreenshot = false;
            CaptureFramebufferBMP(MakeTimestampScreenshotPath(), fbW, fbH);
        }

        if (!cliRecordDir.empty()) {
            ++frameCount;
            if (frameCount > cliRecordWarmup) {
                char fname[64];
                std::snprintf(fname, sizeof(fname), "frame_%04d.bmp", recordedFrames);
                const std::string outFile = (fs::path(cliRecordDir) / fname).generic_string();
                CaptureFramebufferBMP(outFile, fbW, fbH, false);
                ++recordedFrames;
                if (recordedFrames >= captureFrames) {
                    Logger::Info("Recorded " + std::to_string(recordedFrames) + " frames to " + cliRecordDir, "Engine");
                    running = false;
                }
            }
        } else if (captureEnabled) {
            ++frameCount;
            if (frameCount >= captureFrames) {
                CaptureFramebufferBMP(capturePath, fbW, fbH);
                running = false;
            }
        }

        SDL_GL_SwapWindow(windowGuard.window);

        if (!fullscreenGameMode) {
            ProcessEditorActions(actions);
        }
    }
}

void Engine::Update(float dt) {
    // Retained for internal helper parity; Run() executes timed simulation stages directly.
    UpdateCameraFollow(dt);
}

void Engine::UpdateCameraFollow(float dt) {
    const EntityID player = FindPlayerEntity();
    if (player == kNullEntity || !registry.transforms.Has(player)) {
        return;
    }
    const Transform pt = registry.GetWorldTransform(player);

    // 1. Update active primary Camera2D entity if its followPlayer is enabled.
    Camera tmpCam;
    float tmpBg[3] = {0.0f, 0.0f, 0.0f};
    EntityID camEnt = kNullEntity;
    if (ResolveGameCamera(tmpCam, tmpBg, &camEnt) && camEnt != kNullEntity &&
        registry.cameras.Has(camEnt) && registry.transforms.Has(camEnt)) {
        const Camera2D& c2d = registry.cameras.Get(camEnt);
        if (c2d.followPlayer) {
            Transform cwt = registry.GetWorldTransform(camEnt);
            const float dx = pt.x - cwt.x;
            const float dy = pt.y - cwt.y;
            float targetX = cwt.x;
            float targetY = cwt.y;
            if (std::abs(dx) > c2d.deadzoneX) {
                targetX = pt.x - (dx > 0.0f ? c2d.deadzoneX : -c2d.deadzoneX);
            }
            if (std::abs(dy) > c2d.deadzoneY) {
                targetY = pt.y - (dy > 0.0f ? c2d.deadzoneY : -c2d.deadzoneY);
            }
            const float smooth = std::max(0.1f, c2d.followSmooth);
            const float blend = 1.0f - std::exp(-smooth * dt);
            cwt.x += (targetX - cwt.x) * blend;
            cwt.y += (targetY - cwt.y) * blend;
            registry.SetWorldTransform(camEnt, cwt);
        }
    }

    // 2. Also smoothly follow with editor Scene camera when enabled and user is not panning.
    if (cam.followPlayer && !cameraPanning) {
        const float smooth = std::max(0.1f, cam.followSmooth);
        const float blend = 1.0f - std::exp(-smooth * dt);
        cam.x += (pt.x - cam.x) * blend;
        cam.y += (pt.y - cam.y) * blend;
    }
}

void Engine::HandleShortcuts(float dt) {
    const bool wantText = ImGui::GetIO().WantTextInput;
    if (wantText) {
        wasNudging = false;
        return;
    }

    const bool ctrlDown = Input::IsKeyDown(SDL_SCANCODE_LCTRL) || Input::IsKeyDown(SDL_SCANCODE_RCTRL);
    const bool shiftDown = Input::IsKeyDown(SDL_SCANCODE_LSHIFT) || Input::IsKeyDown(SDL_SCANCODE_RSHIFT);

    // Undo / Redo (Edit mode only).
    if (mode == EditorMode::Edit) {
        if (ctrlDown && !shiftDown && Input::IsKeyPressed(SDL_SCANCODE_Z)) {
            Undo();
        } else if ((ctrlDown && Input::IsKeyPressed(SDL_SCANCODE_Y)) ||
                   (ctrlDown && shiftDown && Input::IsKeyPressed(SDL_SCANCODE_Z))) {
            Redo();
        }
    }

    // Save Scene (Ctrl+S).
    if (ctrlDown && Input::IsKeyPressed(SDL_SCANCODE_S)) {
        SaveScene(settings.currentScenePath);
    }

    // Duplicate (Ctrl+D) & Delete (Delete) in Edit mode.
    if (mode == EditorMode::Edit) {
        if (ctrlDown && Input::IsKeyPressed(SDL_SCANCODE_D)) {
            DuplicateSelected();
        }
        if (Input::IsKeyPressed(SDL_SCANCODE_DELETE)) {
            DeleteSelected();
        }
    }

    // Focus selected entity (F).
    if (!ctrlDown && Input::IsKeyPressed(SDL_SCANCODE_F)) {
        FocusSelected();
    }

    // Unity-style Tool Shortcuts in Edit mode (Q/W/E/R/T/B and 1..6).
    // Strictly gated to Edit mode so W never conflicts with Play mode jump/movement.
    if (mode == EditorMode::Edit && !ctrlDown) {
        if (Input::IsKeyPressed(SDL_SCANCODE_Q) || Input::IsKeyPressed(SDL_SCANCODE_1)) {
            editorUI.SetTool(EditorTool::Select);
        } else if (Input::IsKeyPressed(SDL_SCANCODE_W) || Input::IsKeyPressed(SDL_SCANCODE_2)) {
            editorUI.SetTool(EditorTool::Move);
        } else if (Input::IsKeyPressed(SDL_SCANCODE_E) || Input::IsKeyPressed(SDL_SCANCODE_3)) {
            editorUI.SetTool(EditorTool::Rotate);
        } else if (Input::IsKeyPressed(SDL_SCANCODE_R) || Input::IsKeyPressed(SDL_SCANCODE_4)) {
            editorUI.SetTool(EditorTool::Scale);
        } else if (Input::IsKeyPressed(SDL_SCANCODE_T) || Input::IsKeyPressed(SDL_SCANCODE_5)) {
            editorUI.SetTool(EditorTool::Rect);
        } else if (Input::IsKeyPressed(SDL_SCANCODE_B) || Input::IsKeyPressed(SDL_SCANCODE_6)) {
            editorUI.SetTool(EditorTool::TilePaint);
        }
    }

    // Play / Stop toggle (F5).
    if (Input::IsKeyPressed(SDL_SCANCODE_F5)) {
        if (mode == EditorMode::Edit) {
            EnterPlayMode();
        } else {
            StopPlayMode();
        }
    }

    // Screenshot (F12).
    if (Input::IsKeyPressed(SDL_SCANCODE_F12)) {
        pendingManualScreenshot = true;
    }

    // Edit-mode scene-hovered entity shortcuts (Space burst + Arrow-key dt-based nudge).
    if (mode == EditorMode::Edit && !ctrlDown && editorUI.IsSceneHovered() &&
        selectedEntity != kNullEntity && registry.Exists(selectedEntity) &&
        registry.transforms.Has(selectedEntity)) {
        const Transform wt = registry.GetWorldTransform(selectedEntity);

        if (Input::IsKeyPressed(SDL_SCANCODE_SPACE)) {
            if (registry.emitters.Has(selectedEntity)) {
                const ParticleEmitter& em = registry.emitters.Get(selectedEntity);
                PhysicsSystem::EmitBurst(particles, wt.x, wt.y, 18,
                                         em.colorStart, em.colorEnd,
                                         em.speedMin, em.speedMax,
                                         em.sizeStart, em.lifeMin, em.lifeMax);
            } else {
                const float cStart[3] = {1.00f, 0.90f, 0.25f};
                const float cEnd[3]   = {0.95f, 0.28f, 0.12f};
                PhysicsSystem::EmitBurst(particles, wt.x, wt.y, 18, cStart, cEnd);
            }
        }

        if (!registry.Locked(selectedEntity)) {
            float dx = 0.0f;
            float dy = 0.0f;
            const float nudgeSpeed = 1.8f * dt / std::max(0.08f, cam.zoom);
            if (Input::IsKeyDown(SDL_SCANCODE_UP))    dy += nudgeSpeed;
            if (Input::IsKeyDown(SDL_SCANCODE_DOWN))  dy -= nudgeSpeed;
            if (Input::IsKeyDown(SDL_SCANCODE_LEFT))  dx -= nudgeSpeed;
            if (Input::IsKeyDown(SDL_SCANCODE_RIGHT)) dx += nudgeSpeed;

            if (dx != 0.0f || dy != 0.0f) {
                if (!wasNudging) {
                    PushUndo();
                    wasNudging = true;
                }
                Transform updated = wt;
                updated.x += dx;
                updated.y += dy;
                registry.SetWorldTransform(selectedEntity, updated);
            } else {
                wasNudging = false;
            }
        } else {
            wasNudging = false;
        }
    } else {
        wasNudging = false;
    }
}

void Engine::HandleMouseWheelZoom(float wheelY) {
    const ViewportRect& vp = lastTargets.sceneRect;
    if (vp.width <= 1.0f || vp.height <= 1.0f) {
        cam.zoom = std::clamp(cam.zoom * std::pow(1.12f, wheelY), 0.08f, 12.0f);
        return;
    }

    const float mx = static_cast<float>(Input::mouseX);
    const float my = static_cast<float>(Input::mouseY);

    float beforeX = 0.0f;
    float beforeY = 0.0f;
    ScreenToWorld(mx, my, cam, vp, beforeX, beforeY);

    cam.zoom = std::clamp(cam.zoom * std::pow(1.12f, wheelY), 0.08f, 12.0f);

    float afterX = 0.0f;
    float afterY = 0.0f;
    ScreenToWorld(mx, my, cam, vp, afterX, afterY);

    cam.x += (beforeX - afterX);
    cam.y += (beforeY - afterY);
}

void Engine::ProcessEditorActions(const EditorActions& actions) {
    if (actions.exitRequested) {
        running = false;
        return;
    }

    if (actions.loadPreset != DemoPreset::None) {
        LoadDemoPreset(actions.loadPreset);
    }

    if (actions.loadRequested) {
        const std::string path = !actions.scenePathAction.empty()
            ? actions.scenePathAction
            : (!settings.currentScenePath.empty() ? settings.currentScenePath : std::string("scene.wary"));
        LoadScene(path);
    }

    if (actions.saveRequested) {
        const std::string path = !actions.scenePathAction.empty()
            ? actions.scenePathAction
            : (!settings.currentScenePath.empty() ? settings.currentScenePath : std::string("scene.wary"));
        SaveScene(path);
    }

    if (actions.undoRequested) {
        Undo();
    }
    if (actions.redoRequested) {
        Redo();
    }

    if (actions.playRequested) {
        if (mode == EditorMode::Edit) {
            EnterPlayMode();
        } else if (mode == EditorMode::Paused) {
            PausePlayMode();
        }
    }
    if (actions.pauseRequested) {
        if (mode == EditorMode::Play || mode == EditorMode::Paused) {
            PausePlayMode();
        }
    }
    if (actions.stepRequested) {
        StepPlayMode();
    }
    if (actions.stopRequested) {
        if (mode != EditorMode::Edit) {
            StopPlayMode();
        }
    }

    if (actions.duplicateRequested) {
        DuplicateSelected();
    }
    if (actions.deleteRequested) {
        DeleteSelected();
    }
    if (actions.focusSelectedRequested) {
        FocusSelected();
    }
    if (actions.resetCameraRequested) {
        ResetCamera();
    }
    if (actions.refreshAssetsRequested) {
        renderer.RefreshTextures();
        audio.RefreshClips();
        Logger::Info("Refreshed texture & audio assets", "Engine");
    }
    if (actions.clearParticlesRequested) {
        particles.clear();
        Logger::Info("Cleared particles", "Engine");
    }

    if (actions.emitBurstEntity != kNullEntity &&
        registry.Exists(actions.emitBurstEntity) &&
        registry.transforms.Has(actions.emitBurstEntity)) {
        const Transform wt = registry.GetWorldTransform(actions.emitBurstEntity);
        if (registry.emitters.Has(actions.emitBurstEntity)) {
            const ParticleEmitter& em = registry.emitters.Get(actions.emitBurstEntity);
            PhysicsSystem::EmitBurst(particles, wt.x, wt.y, 28,
                                     em.colorStart, em.colorEnd,
                                     em.speedMin, em.speedMax,
                                     em.sizeStart, em.lifeMin, em.lifeMax);
        } else {
            const float cStart[3] = {1.00f, 0.85f, 0.25f};
            const float cEnd[3]   = {0.95f, 0.22f, 0.14f};
            PhysicsSystem::EmitBurst(particles, wt.x, wt.y, 28, cStart, cEnd);
        }
    }

    // Prefab actions
    if (!actions.savePrefabPath.empty() && actions.savePrefabEntity != kNullEntity &&
        registry.Exists(actions.savePrefabEntity)) {
        if (SceneSerializer::SavePrefab(actions.savePrefabPath, registry, actions.savePrefabEntity)) {
            registry.PrefabSource(actions.savePrefabEntity) = actions.savePrefabPath;
        }
    }
    if (!actions.instantiatePrefabPath.empty() && mode == EditorMode::Edit) {
        PushUndo();
        const EntityID root = SceneSerializer::InstantiatePrefab(actions.instantiatePrefabPath, registry, cam.x, cam.y);
        if (root != kNullEntity) {
            selectedEntity = root;
        }
    }
    if (actions.applyPrefabRequested && mode == EditorMode::Edit &&
        selectedEntity != kNullEntity && registry.Exists(selectedEntity)) {
        const std::string src = registry.PrefabSource(selectedEntity);
        if (!src.empty()) {
            SceneSerializer::SavePrefab(src, registry, selectedEntity);
        }
    }
    if (actions.revertPrefabRequested && mode == EditorMode::Edit &&
        selectedEntity != kNullEntity && registry.Exists(selectedEntity)) {
        const std::string src = registry.PrefabSource(selectedEntity);
        if (!src.empty()) {
            const Transform oldWorld = registry.transforms.Has(selectedEntity)
                ? registry.GetWorldTransform(selectedEntity) : Transform{};
            const EntityID oldParent = registry.GetParent(selectedEntity);
            PushUndo();
            registry.Destroy(selectedEntity);
            const EntityID fresh = SceneSerializer::InstantiatePrefab(src, registry, oldWorld.x, oldWorld.y);
            if (fresh != kNullEntity && oldParent != kNullEntity && registry.Exists(oldParent)) {
                registry.SetParent(fresh, oldParent, true);
            }
            selectedEntity = fresh;
        }
    }

    // Audio actions
    if (!actions.playAudioClip.empty()) {
        audio.PlayClip(actions.playAudioClip, 0.85f);
    }
    if (actions.stopAllAudioRequested) {
        audio.StopAll();
    }
    if (actions.toggleMuteAudioRequested) {
        audio.SetMuted(!audio.IsMuted());
    }
    if (actions.setMasterVolume >= 0.0f) {
        audio.SetMasterVolume(actions.setMasterVolume);
    }

    // Animation Timeline scrubbing in Edit mode
    if (actions.scrubAnimation && mode == EditorMode::Edit &&
        selectedEntity != kNullEntity && registry.Exists(selectedEntity)) {
        AnimationSystem::EvaluateEntity(registry, selectedEntity, actions.scrubAnimationTime);
    }

    // Standalone build export
    if (!actions.exportBuildDir.empty()) {
        SceneSerializer::ExportStandaloneBuild(actions.exportBuildDir, registry, cam, settings);
    }

    // Interactive console commands
    if (!actions.consoleCommand.empty()) {
        ExecuteConsoleCommand(actions.consoleCommand);
    }
}

void Engine::ExecuteConsoleCommand(const std::string& commandLine) {
    std::istringstream iss(commandLine);
    std::string cmd;
    if (!(iss >> cmd)) {
        return;
    }
    const std::string lower = ToLower(cmd);
    Logger::Info("> " + commandLine, "Console");

    if (lower == "help") {
        Logger::Info("Commands: help | clear | demo <platformer|sandbox|particles|dungeon|blank> | play | pause | stop | gravity <val> | spawn <name> | mute | save [path] | export [dir] | raycast", "Console");
    } else if (lower == "clear") {
        Logger::Clear();
    } else if (lower == "demo") {
        std::string presetName;
        if (iss >> presetName) {
            const DemoPreset p = ParseDemoPreset(presetName);
            if (p != DemoPreset::None) {
                LoadDemoPreset(p);
            } else {
                Logger::Warn("Unknown demo preset '" + presetName + "' (try: platformer, sandbox, particles, dungeon, blank)", "Console");
            }
        } else {
            Logger::Warn("Usage: demo <platformer|sandbox|particles|dungeon|blank>", "Console");
        }
    } else if (lower == "play") {
        EnterPlayMode();
    } else if (lower == "pause") {
        PausePlayMode();
    } else if (lower == "stop") {
        StopPlayMode();
    } else if (lower == "gravity") {
        float g = 0.0f;
        if (iss >> g) {
            settings.gravity = g;
            Logger::Info("World gravity set to " + std::to_string(g), "Physics");
        } else {
            Logger::Info("Current gravity: " + std::to_string(settings.gravity), "Physics");
        }
    } else if (lower == "spawn") {
        std::string name;
        std::getline(iss >> std::ws, name);
        if (name.empty()) {
            name = "Entity";
        }
        PushUndo();
        const EntityID id = registry.Create(name);
        registry.transforms.Add(id, {cam.x, cam.y, 0.0f, 0.5f, 0.5f});
        Sprite sp;
        sp.color[0] = 0.85f; sp.color[1] = 0.35f; sp.color[2] = 0.32f;
        sp.shape = SpriteShape::RoundedQuad;
        registry.sprites.Add(id, sp);
        Physics ph;
        ph.hasGravity = true;
        ph.isStatic = false;
        ph.bodyType = BodyType::Dynamic;
        registry.physics.Add(id, ph);
        selectedEntity = id;
        Logger::Info("Spawned '" + name + "' at (" + std::to_string(cam.x) + ", " + std::to_string(cam.y) + ")", "Console");
    } else if (lower == "mute") {
        audio.SetMuted(!audio.IsMuted());
        Logger::Info(std::string("Audio ") + (audio.IsMuted() ? "muted" : "unmuted"), "Audio");
    } else if (lower == "save") {
        std::string path;
        std::getline(iss >> std::ws, path);
        SaveScene(path.empty() ? settings.currentScenePath : path);
    } else if (lower == "export") {
        std::string dir;
        std::getline(iss >> std::ws, dir);
        if (dir.empty()) {
            dir = "exports/MyWaryGame";
        }
        SceneSerializer::ExportStandaloneBuild(dir, registry, cam, settings);
    } else if (lower == "raycast") {
        float ox = cam.x;
        float oy = cam.y;
        EntityID ignore = kNullEntity;
        if (selectedEntity != kNullEntity && registry.Exists(selectedEntity) &&
            registry.transforms.Has(selectedEntity)) {
            const Transform wt = registry.GetWorldTransform(selectedEntity);
            ox = wt.x;
            oy = wt.y;
            ignore = selectedEntity;
        }
        const RaycastHit2D hit = PhysicsSystem::Raycast(registry, settings, ox, oy, 0.0f, -1.0f, 20.0f, 0xFF, ignore);
        if (hit.hit) {
            std::ostringstream oss;
            oss << std::fixed << std::setprecision(2)
                << "Raycast hit '" << registry.Name(hit.entity)
                << "' at (" << hit.x << ", " << hit.y << ") dist=" << hit.distance
                << " normal=(" << hit.normalX << ", " << hit.normalY << ")";
            Logger::Info(oss.str(), "Physics");
        } else {
            Logger::Info("Raycast downward from origin missed (maxDist=20.0)", "Physics");
        }
    } else {
        Logger::Warn("Unknown command '" + cmd + "'. Type 'help' for available commands.", "Console");
    }
}

void Engine::RefreshProfilerMetrics(float frameMs, float physicsMs, float renderMs, float scriptMs) {
    // Ignore sub-millisecond frame-0 init delta when seeding the EMA, then derive FPS directly
    // from smoothed frameMs so FPS and ms always agree mathematically.
    if (!profilerSeeded) {
        if (frameMs >= 1.0f) {
            profilerMetrics.frameMs = frameMs;
            profilerSeeded = true;
        } else {
            profilerMetrics.frameMs = 16.67f;
        }
    } else if (frameMs >= 0.25f) {
        profilerMetrics.frameMs = profilerMetrics.frameMs * 0.85f + frameMs * 0.15f;
    }
    profilerMetrics.fps = 1000.0f / std::max(profilerMetrics.frameMs, 0.1f);
    profilerMetrics.physicsMs = physicsMs;
    profilerMetrics.renderMs = renderMs;
    profilerMetrics.scriptMs = scriptMs;
    profilerMetrics.entityCount = registry.Entities().size();
    profilerMetrics.particleCount = particles.size();

    const AudioStats aStats = audio.GetStats();
    profilerMetrics.activeAudioVoices = aStats.activeVoices;
    profilerMetrics.loadedAudioClips = aStats.loadedClips;

    int activeScripts = 0;
    const auto& scIds = registry.scripts.Ids();
    const auto& scDense = registry.scripts.Dense();
    for (std::size_t i = 0; i < scIds.size(); ++i) {
        if (registry.Exists(scIds[i]) && registry.ActiveInHierarchy(scIds[i]) && scDense[i].enabled) {
            ++activeScripts;
        }
    }
    profilerMetrics.scriptCount = activeScripts;

    int activeLights = 0;
    const auto& ltIds = registry.lights.Ids();
    const auto& ltDense = registry.lights.Dense();
    for (std::size_t i = 0; i < ltIds.size(); ++i) {
        if (registry.Exists(ltIds[i]) && registry.ActiveInHierarchy(ltIds[i]) && ltDense[i].enabled) {
            ++activeLights;
        }
    }
    profilerMetrics.lightCount = activeLights;

    int totalTiles = 0;
    const auto& tmIds = registry.tilemaps.Ids();
    const auto& tmDense = registry.tilemaps.Dense();
    for (std::size_t i = 0; i < tmIds.size(); ++i) {
        if (registry.Exists(tmIds[i]) && registry.ActiveInHierarchy(tmIds[i])) {
            totalTiles += static_cast<int>(tmDense[i].tiles.size());
        }
    }
    profilerMetrics.tileCount = totalTiles;
}

void Engine::DrawFullscreenGameHUD(int winW, int winH) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) {
        return;
    }

    const float fw = static_cast<float>(winW);
    const float fh = static_cast<float>(winH);

    const auto& uiIds = registry.uiElements.Ids();
    const auto& uiDense = registry.uiElements.Dense();
    for (std::size_t i = 0; i < uiIds.size(); ++i) {
        const EntityID id = uiIds[i];
        if (!registry.Exists(id) || !registry.ActiveInHierarchy(id)) {
            continue;
        }
        const UIElement& ui = uiDense[i];

        float x = ui.offsetX;
        float y = ui.offsetY;
        switch (ui.anchor) {
            case UIAnchor::TopLeft:
                x = ui.offsetX;
                y = ui.offsetY;
                break;
            case UIAnchor::TopCenter:
                x = (fw - ui.width) * 0.5f + ui.offsetX;
                y = ui.offsetY;
                break;
            case UIAnchor::TopRight:
                x = fw - ui.width - ui.offsetX;
                y = ui.offsetY;
                break;
            case UIAnchor::Center:
                x = (fw - ui.width) * 0.5f + ui.offsetX;
                y = (fh - ui.height) * 0.5f + ui.offsetY;
                break;
            case UIAnchor::BottomLeft:
                x = ui.offsetX;
                y = fh - ui.height - ui.offsetY;
                break;
            case UIAnchor::BottomCenter:
                x = (fw - ui.width) * 0.5f + ui.offsetX;
                y = fh - ui.height - ui.offsetY;
                break;
            case UIAnchor::BottomRight:
                x = fw - ui.width - ui.offsetX;
                y = fh - ui.height - ui.offsetY;
                break;
        }

        std::string label = ui.text;
        if (ui.bindToScore) {
            label = "SCORE: " + std::to_string(playStats.score);
        } else if (ui.bindToCoins) {
            label = "COINS: " + std::to_string(playStats.collected) + "/" + std::to_string(playStats.totalCollectibles);
        } else if (ui.bindToTimer) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "TIME: %.1fs", playStats.elapsedTime);
            label = buf;
        }

        const ImVec2 pMin(x, y);
        const ImVec2 pMax(x + ui.width, y + ui.height);
        const ImU32 fgCol = FloatColorToU32(ui.color);
        const ImU32 bgCol = FloatColorToU32(ui.bgColor);

        if (ui.kind == UIKind::Panel || ui.kind == UIKind::Text) {
            dl->AddRectFilled(pMin, pMax, bgCol, 6.0f);
            dl->AddRect(pMin, pMax, IM_COL32(255, 255, 255, 32), 6.0f);
            const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
            const ImVec2 textPos(x + (ui.width - ts.x) * 0.5f, y + (ui.height - ts.y) * 0.5f);
            dl->AddText(textPos, fgCol, label.c_str());
        } else if (ui.kind == UIKind::ProgressBar) {
            dl->AddRectFilled(pMin, pMax, bgCol, 6.0f);
            const float frac = std::clamp(ui.value, 0.0f, 1.0f);
            if (frac > 0.001f) {
                dl->AddRectFilled(pMin, ImVec2(x + ui.width * frac, pMax.y), fgCol, 6.0f);
            }
            dl->AddRect(pMin, pMax, IM_COL32(255, 255, 255, 45), 6.0f);
        }
    }

    if (playStats.levelCompleted) {
        const char* banner = "LEVEL COMPLETE!";
        const ImVec2 ts = ImGui::CalcTextSize(banner);
        const ImVec2 pMin((fw - ts.x) * 0.5f - 24.0f, 24.0f);
        const ImVec2 pMax((fw + ts.x) * 0.5f + 24.0f, 24.0f + ts.y + 18.0f);
        dl->AddRectFilled(pMin, pMax, IM_COL32(16, 42, 34, 225), 8.0f);
        dl->AddRect(pMin, pMax, IM_COL32(46, 212, 146, 220), 8.0f, 0, 1.5f);
        dl->AddText(ImVec2(pMin.x + 24.0f, pMin.y + 9.0f), IM_COL32(110, 255, 196, 255), banner);
    }
}

bool Engine::ResolveGameCamera(Camera& outCam, float outBg[3], EntityID* outEntity) const {
    EntityID chosen = kNullEntity;
    const auto& camIds = registry.cameras.Ids();
    const auto& camDense = registry.cameras.Dense();
    for (std::size_t i = 0; i < camIds.size(); ++i) {
        const EntityID id = camIds[i];
        if (!registry.Exists(id) || !registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) {
            continue;
        }
        if (camDense[i].isPrimary) {
            chosen = id;
            break;
        }
        if (chosen == kNullEntity) {
            chosen = id;
        }
    }

    if (outEntity) {
        *outEntity = chosen;
    }

    if (chosen == kNullEntity) {
        outCam = cam;
        outBg[0] = settings.bgColor[0];
        outBg[1] = settings.bgColor[1];
        outBg[2] = settings.bgColor[2];
        return false;
    }

    const Camera2D& c2d = registry.cameras.Get(chosen);
    const Transform wt = registry.GetWorldTransform(chosen);
    outCam.x = wt.x;
    outCam.y = wt.y;
    outCam.zoom = std::max(0.05f, c2d.zoom);
    outCam.followPlayer = c2d.followPlayer;
    outCam.followSmooth = c2d.followSmooth;
    outBg[0] = c2d.bgColor[0];
    outBg[1] = c2d.bgColor[1];
    outBg[2] = c2d.bgColor[2];
    return true;
}

void Engine::EnterPlayMode() {
    if (mode != EditorMode::Edit) {
        return;
    }

    if (settings.clearConsoleOnPlay) {
        Logger::Clear();
    }

    playSnapshot = registry.Snapshot();
    playSavedCam = cam;
    playSavedSelected = selectedEntity;
    playStats = PlayStats{};
    totalPlayTime = 0.0f;

    // Cache originX/originY for every Gameplay entity and count active collectibles.
    const auto& gameIds = registry.gameplay.Ids();
    auto& gameDense = registry.gameplay.Dense();
    for (std::size_t i = 0; i < gameIds.size(); ++i) {
        const EntityID id = gameIds[i];
        if (!registry.Exists(id)) {
            continue;
        }
        Gameplay& g = gameDense[i];
        if (registry.transforms.Has(id)) {
            const Transform wt = registry.GetWorldTransform(id);
            g.originX = wt.x;
            g.originY = wt.y;
        }
        if (registry.ActiveInHierarchy(id) && g.role == EntityRole::Collectible) {
            playStats.totalCollectibles += 1;
        }
    }

    ScriptEngine::ResetAll(registry);

    // Trigger playOnAwake AudioSource components with optional 2D spatial attenuation & panning.
    Camera listenerCam = cam;
    float tmpBg[3] = {0.0f, 0.0f, 0.0f};
    ResolveGameCamera(listenerCam, tmpBg);

    const auto& audIds = registry.audioSources.Ids();
    auto& audDense = registry.audioSources.Dense();
    for (std::size_t i = 0; i < audIds.size(); ++i) {
        const EntityID id = audIds[i];
        AudioSource& src = audDense[i];
        src.runtimeVoiceId = -1;
        if (!registry.Exists(id) || !registry.ActiveInHierarchy(id) || !src.playOnAwake || src.clipName.empty()) {
            continue;
        }
        float vol = src.volume;
        float pan = 0.0f;
        if (src.spatial && registry.transforms.Has(id)) {
            const Transform wt = registry.GetWorldTransform(id);
            const float dx = wt.x - listenerCam.x;
            const float dy = wt.y - listenerCam.y;
            const float dist = std::sqrt(dx * dx + dy * dy);
            const float maxD = std::max(0.1f, src.maxDistance);
            const float atten = std::clamp(1.0f - dist / maxD, 0.0f, 1.0f);
            vol *= atten * atten;
            pan = std::clamp(dx / maxD, -1.0f, 1.0f);
        }
        src.runtimeVoiceId = audio.PlayClip(src.clipName, vol, src.pitch, src.loop, pan);
    }

    particles.clear();
    physicsSystem.Reset();
    simAccumulator = 0.0f;
    mode = EditorMode::Play;
    Logger::Info("Entered Play Mode", "Engine");
}

void Engine::PausePlayMode() {
    if (mode == EditorMode::Play) {
        mode = EditorMode::Paused;
        Logger::Info("Paused Play Mode", "Engine");
    } else if (mode == EditorMode::Paused) {
        mode = EditorMode::Play;
        Logger::Info("Resumed Play Mode", "Engine");
    }
}

void Engine::StepPlayMode() {
    if (mode == EditorMode::Edit) {
        EnterPlayMode();
        mode = EditorMode::Paused;
    } else if (mode == EditorMode::Play) {
        mode = EditorMode::Paused;
    }

    constexpr float kStepDt = 1.0f / 60.0f;
    const bool allowPlayerInput = !ImGui::GetIO().WantTextInput;
    totalPlayTime += kStepDt;

    physicsSystem.Step(registry, particles, settings, playStats, kFixedDt, allowPlayerInput, &audio);
    physicsSystem.Step(registry, particles, settings, playStats, kFixedDt, allowPlayerInput, &audio);
    PhysicsSystem::UpdateParticles(registry, particles, kStepDt, true);
    AnimationSystem::UpdateAll(registry, kStepDt);

    ScriptContext sctx;
    sctx.registry = &registry;
    sctx.particles = &particles;
    sctx.audio = &audio;
    sctx.playStats = &playStats;
    sctx.dt = kStepDt;
    sctx.totalTime = totalPlayTime;
    ScriptEngine::UpdateAll(sctx);

    UpdateCameraFollow(kStepDt);
}

void Engine::StopPlayMode() {
    if (mode == EditorMode::Edit) {
        return;
    }

    audio.StopAll();
    ScriptEngine::ResetAll(registry);

    registry.Restore(playSnapshot);
    playSnapshot.clear();
    cam = playSavedCam;
    particles.clear();
    physicsSystem.Reset();
    simAccumulator = 0.0f;
    totalPlayTime = 0.0f;
    playStats = PlayStats{};

    selectedEntity = FindPlayerEntity();
    mode = EditorMode::Edit;
    Logger::Info("Stopped Play Mode — Scene Restored", "Engine");
}

void Engine::PushUndo() {
    if (undoStack.size() >= kMaxUndoDepth) {
        undoStack.erase(undoStack.begin());
    }
    undoStack.push_back(registry.Snapshot());
    redoStack.clear();
}

void Engine::Undo() {
    if (mode != EditorMode::Edit || undoStack.empty()) {
        return;
    }
    redoStack.push_back(registry.Snapshot());
    registry.Restore(undoStack.back());
    undoStack.pop_back();
    selectedEntity = kNullEntity;
    Logger::Info("Undo (" + std::to_string(undoStack.size()) + " remaining)", "Editor");
}

void Engine::Redo() {
    if (mode != EditorMode::Edit || redoStack.empty()) {
        return;
    }
    undoStack.push_back(registry.Snapshot());
    registry.Restore(redoStack.back());
    redoStack.pop_back();
    selectedEntity = kNullEntity;
    Logger::Info("Redo (" + std::to_string(redoStack.size()) + " remaining)", "Editor");
}

void Engine::DuplicateSelected() {
    if (mode != EditorMode::Edit || selectedEntity == kNullEntity || !registry.Exists(selectedEntity)) {
        return;
    }
    PushUndo();
    const EntityID dup = registry.Duplicate(selectedEntity);
    if (dup != kNullEntity) {
        selectedEntity = dup;
        Logger::Info("Duplicated entity -> '" + registry.Name(dup) + "'", "Editor");
    }
}

void Engine::DeleteSelected() {
    if (mode != EditorMode::Edit || selectedEntity == kNullEntity || !registry.Exists(selectedEntity)) {
        return;
    }
    const std::string name = registry.Name(selectedEntity);
    PushUndo();
    registry.Destroy(selectedEntity);
    selectedEntity = kNullEntity;
    Logger::Info("Deleted entity '" + name + "'", "Editor");
}

void Engine::FocusSelected() {
    if (selectedEntity == kNullEntity || !registry.Exists(selectedEntity) ||
        !registry.transforms.Has(selectedEntity)) {
        return;
    }
    const Transform wt = registry.GetWorldTransform(selectedEntity);
    cam.x = wt.x;
    cam.y = wt.y;
}

void Engine::ResetCamera() {
    cam.x = 0.0f;
    cam.y = 0.0f;
    cam.zoom = 0.65f;
    Logger::Info("Camera reset", "Editor");
}

void Engine::LoadDemoPreset(DemoPreset preset) {
    if (mode != EditorMode::Edit) {
        audio.StopAll();
        ScriptEngine::ResetAll(registry);
        mode = EditorMode::Edit;
        playSnapshot.clear();
    }
    particles.clear();
    undoStack.clear();
    redoStack.clear();
    playStats = PlayStats{};
    physicsSystem.Reset();
    simAccumulator = 0.0f;
    totalPlayTime = 0.0f;

    switch (preset) {
        case DemoPreset::Platformer:
            selectedEntity = SceneSerializer::LoadDemoPlatformer(registry, cam, settings);
            break;
        case DemoPreset::PhysicsSandbox:
            selectedEntity = SceneSerializer::LoadDemoPhysicsSandbox(registry, cam, settings);
            break;
        case DemoPreset::ParticleShowcase:
            selectedEntity = SceneSerializer::LoadDemoParticleShowcase(registry, cam, settings);
            break;
        case DemoPreset::TilemapDungeon:
            selectedEntity = SceneSerializer::LoadDemoTilemapDungeon(registry, cam, settings);
            break;
        case DemoPreset::Blank:
            selectedEntity = SceneSerializer::LoadBlankScene(registry, cam, settings);
            break;
        case DemoPreset::None:
            break;
    }
}

void Engine::SaveScene(const std::string& path) {
    const std::string target = path.empty() ? std::string("scene.wary") : path;
    if (SceneSerializer::Save(target, registry, cam, settings)) {
        settings.currentScenePath = target;
    }
}

void Engine::LoadScene(const std::string& path) {
    const std::string target = path.empty() ? std::string("scene.wary") : path;
    if (mode != EditorMode::Edit) {
        audio.StopAll();
        ScriptEngine::ResetAll(registry);
        mode = EditorMode::Edit;
        playSnapshot.clear();
    }
    if (SceneSerializer::Load(target, registry, cam, settings)) {
        particles.clear();
        undoStack.clear();
        redoStack.clear();
        playStats = PlayStats{};
        physicsSystem.Reset();
        simAccumulator = 0.0f;
        totalPlayTime = 0.0f;
        selectedEntity = FindPlayerEntity();
        if (selectedEntity == kNullEntity && !registry.Entities().empty()) {
            selectedEntity = registry.Entities().front();
        }
    }
}

EntityID Engine::FindPlayerEntity() const {
    const auto& gameIds = registry.gameplay.Ids();
    const auto& gameDense = registry.gameplay.Dense();
    for (std::size_t i = 0; i < gameIds.size(); ++i) {
        const EntityID id = gameIds[i];
        if (gameDense[i].role == EntityRole::Player &&
            registry.Exists(id) && registry.ActiveInHierarchy(id)) {
            return id;
        }
    }
    return kNullEntity;
}

bool Engine::CaptureFramebufferBMP(const std::string& path, int width, int height, bool logResult) {
    if (path.empty() || width <= 0 || height <= 0) {
        Logger::Error("CaptureFramebufferBMP: invalid path or dimensions", "Engine");
        return false;
    }

    static PFNGLREADPIXELSPROC_LOCAL fnReadPixels = nullptr;
    if (!fnReadPixels) {
        fnReadPixels = reinterpret_cast<PFNGLREADPIXELSPROC_LOCAL>(
            SDL_GL_GetProcAddress("glReadPixels"));
    }
    if (!fnReadPixels) {
        Logger::Error("CaptureFramebufferBMP: SDL_GL_GetProcAddress(\"glReadPixels\") failed", "Engine");
        return false;
    }

    const std::size_t rowBytes = static_cast<std::size_t>(width) * 4u;
    const std::size_t totalBytes = rowBytes * static_cast<std::size_t>(height);
    static std::vector<unsigned char> pixels;
    static std::vector<unsigned char> flipped;
    pixels.resize(totalBytes);
    flipped.resize(totalBytes);

    fnReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    for (int y = 0; y < height; ++y) {
        const std::size_t srcRow = static_cast<std::size_t>(height - 1 - y) * rowBytes;
        const std::size_t dstRow = static_cast<std::size_t>(y) * rowBytes;
        std::memcpy(flipped.data() + dstRow, pixels.data() + srcRow, rowBytes);
        for (int x = 0; x < width; ++x) {
            flipped[dstRow + static_cast<std::size_t>(x) * 4u + 3u] = 255u;
        }
    }

#if SDL_BYTEORDER == SDL_BIG_ENDIAN
    const Uint32 rmask = 0xFF000000u;
    const Uint32 gmask = 0x00FF0000u;
    const Uint32 bmask = 0x0000FF00u;
    const Uint32 amask = 0x000000FFu;
#else
    const Uint32 rmask = 0x000000FFu;
    const Uint32 gmask = 0x0000FF00u;
    const Uint32 bmask = 0x00FF0000u;
    const Uint32 amask = 0xFF000000u;
#endif

    SDL_Surface* surface = SDL_CreateRGBSurfaceFrom(
        flipped.data(),
        width,
        height,
        32,
        static_cast<int>(rowBytes),
        rmask,
        gmask,
        bmask,
        amask);

    if (!surface) {
        Logger::Error(std::string("CaptureFramebufferBMP: SDL_CreateRGBSurfaceFrom failed: ") + SDL_GetError(), "Engine");
        return false;
    }

    std::error_code ec;
    const fs::path outPath(path);
    if (outPath.has_parent_path()) {
        fs::create_directories(outPath.parent_path(), ec);
    }

    const int saveResult = SDL_SaveBMP(surface, path.c_str());
    SDL_FreeSurface(surface);

    if (saveResult != 0) {
        Logger::Error("CaptureFramebufferBMP: SDL_SaveBMP failed for '" + path + "': " + SDL_GetError(), "Engine");
        return false;
    }

    if (logResult) {
        Logger::Info("Saved screenshot: " + path + " (" + std::to_string(width) + "x" + std::to_string(height) + ")", "Engine");
    }
    return true;
}

std::string Engine::MakeTimestampScreenshotPath() const {
    const std::time_t now = std::time(nullptr);
    std::tm localTm{};
#ifdef _WIN32
    localtime_s(&localTm, &now);
#else
    localtime_r(&now, &localTm);
#endif
    std::ostringstream oss;
    oss << "screenshots/capture_"
        << std::put_time(&localTm, "%Y%m%d_%H%M%S");
    const std::string base = oss.str();

    std::string candidate = base + ".bmp";
    int suffix = 1;
    std::error_code ec;
    while (fs::exists(candidate, ec)) {
        candidate = base + "_" + std::to_string(suffix++) + ".bmp";
    }
    return candidate;
}
