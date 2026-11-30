#ifndef ENGINE_H
#define ENGINE_H

#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0601
#endif
#include <SDL.h>
#include <string>
#include <vector>
#include "AudioSystem.h"
#include "EditorUI.h"
#include "Entity.h"
#include "PhysicsSystem.h"
#include "Registry.h"
#include "Renderer.h"

class Engine {
public:
    Engine();
    ~Engine();

    void ConfigureFromArgs(int argc, char* argv[]);
    void Init();
    void Run();

private:
    // Declared before audio/renderer/editorUI so SDL & OpenGL outlive their destructors.
    struct WindowContextGuard {
        SDL_Window* window = nullptr;
        SDL_GLContext glContext = nullptr;
        bool sdlInitialized = false;
        ~WindowContextGuard();
    };

    WindowContextGuard windowGuard;
    AudioSystem audio;
    Renderer renderer;
    EditorUI editorUI;
    PhysicsSystem physicsSystem;
    bool running = false;

    Registry registry;
    std::vector<Particle> particles;
    Camera cam;
    SceneSettings settings;
    EditorMode mode = EditorMode::Edit;
    PlayStats playStats;
    EntityID selectedEntity = kNullEntity;
    ViewportTargets lastTargets;
    ProfilerMetrics profilerMetrics;
    bool profilerSeeded = false;

    // Undo / Redo
    std::vector<std::vector<EntitySnapshot>> undoStack;
    std::vector<std::vector<EntitySnapshot>> redoStack;
    bool wasNudging = false;

    // Play-mode snapshot & restoration
    std::vector<EntitySnapshot> playSnapshot;
    Camera playSavedCam;
    EntityID playSavedSelected = kNullEntity;
    float simAccumulator = 0.0f;
    float totalPlayTime = 0.0f;

    // Camera pan state
    bool cameraPanning = false;

    // CLI & Screenshot / Video Recording configuration
    bool captureEnabled = false;
    std::string capturePath;
    int captureFrames = 12;
    bool cliFramesProvided = false;
    int frameCount = 0;
    std::string cliRecordDir;
    int cliRecordFps = 30;
    int cliRecordWarmup = 8;
    int recordedFrames = 0;
    DemoPreset cliDemo = DemoPreset::None;
    bool cliStartPlay = false;
    bool cliResetLayout = false;
    LayoutPreset cliLayoutPreset = LayoutPreset::Default;
    bool cliShowColliders = false;
    bool fullscreenGameMode = false;
    std::string cliBottomTab;
    std::vector<std::string> cliOpenWindows;
    bool pendingManualScreenshot = false;

    // Frame helpers
    void Update(float dt);
    void UpdateCameraFollow(float dt);
    void HandleShortcuts(float dt);
    void HandleMouseWheelZoom(float wheelY);
    void ProcessEditorActions(const EditorActions& actions);
    void ExecuteConsoleCommand(const std::string& commandLine);
    void RefreshProfilerMetrics(float frameMs, float physicsMs, float renderMs, float scriptMs);

    // Fullscreen standalone game mode HUD
    void DrawFullscreenGameHUD(int winW, int winH);

    // Camera2D resolution
    bool ResolveGameCamera(Camera& outCam, float outBg[3], EntityID* outEntity = nullptr) const;

    // Play / Pause / Step / Stop
    void EnterPlayMode();
    void PausePlayMode();
    void StepPlayMode();
    void StopPlayMode();

    // Editing & Undo/Redo
    void PushUndo();
    void Undo();
    void Redo();
    void DuplicateSelected();
    void DeleteSelected();
    void FocusSelected();
    void ResetCamera();

    // Scene helpers
    void LoadDemoPreset(DemoPreset preset);
    void SaveScene(const std::string& path);
    void LoadScene(const std::string& path);
    EntityID FindPlayerEntity() const;

    // Framebuffer capture
    bool CaptureFramebufferBMP(const std::string& path, int width, int height, bool logResult = true);
    std::string MakeTimestampScreenshotPath() const;
};

#endif
