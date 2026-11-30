#ifndef EDITOR_UI_H
#define EDITOR_UI_H

#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0601
#endif

#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>
#include "Registry.h"
#include "Entity.h"
#include "Gizmo.h"
#include "Renderer.h"
#include "SceneSerializer.h"
#include "Logger.h"
#include "AudioSystem.h"
#include "ScriptEngine.h"
#include <SDL.h>

enum class DemoPreset { None, Platformer, PhysicsSandbox, ParticleShowcase, TilemapDungeon, Blank };
enum class LayoutPreset { Default = 0, DualViewport = 1, Animation = 2, Scripting = 3 };

struct ProfilerMetrics {
    float fps = 0.0f;
    float frameMs = 0.0f;
    float physicsMs = 0.0f;
    float renderMs = 0.0f;
    float scriptMs = 0.0f;
    size_t entityCount = 0;
    size_t particleCount = 0;
    int activeAudioVoices = 0;
    int loadedAudioClips = 0;
    int scriptCount = 0;
    int lightCount = 0;
    int tileCount = 0;
};

struct ViewportTargets {
    ViewportRect sceneRect;
    ViewportRect gameRect;
    bool sceneVisible = true;
    bool gameVisible = false;
};

struct EditorActions {
    bool saveRequested = false;
    bool loadRequested = false;
    std::string scenePathAction;
    bool undoRequested = false;
    bool redoRequested = false;
    bool playRequested = false;
    bool pauseRequested = false;
    bool stepRequested = false;
    bool stopRequested = false;
    bool duplicateRequested = false;
    bool deleteRequested = false;
    bool focusSelectedRequested = false;
    bool resetCameraRequested = false;
    bool refreshAssetsRequested = false;
    bool clearParticlesRequested = false;
    bool screenshotRequested = false;
    bool exitRequested = false;
    EntityID emitBurstEntity = kNullEntity;
    DemoPreset loadPreset = DemoPreset::None;

    std::string savePrefabPath;
    EntityID savePrefabEntity = kNullEntity;
    std::string instantiatePrefabPath;
    bool applyPrefabRequested = false;
    bool revertPrefabRequested = false;
    std::string playAudioClip;
    bool stopAllAudioRequested = false;
    bool toggleMuteAudioRequested = false;
    float setMasterVolume = -1.0f;
    std::string consoleCommand;
    std::string exportBuildDir;
    bool scrubAnimation = false;
    float scrubAnimationTime = 0.0f;
};

class EditorUI {
public:
    EditorUI();
    ~EditorUI();

    void Init(SDL_Window* window, SDL_GLContext ctx);
    ViewportTargets Draw(SDL_Window* window,
                         Registry& registry,
                         Camera& cam,
                         EntityID& selected,
                         std::vector<std::vector<EntitySnapshot>>& undoStack,
                         std::vector<std::vector<EntitySnapshot>>& redoStack,
                         SceneSettings& settings,
                         EditorMode mode,
                         const PlayStats& playStats,
                         const RenderStats& renderStats,
                         const ProfilerMetrics& profiler,
                         const std::vector<std::string>& textureList,
                         const std::map<std::string, TextureInfo>& textureInfos,
                         const std::vector<std::string>& audioClipList,
                         const std::map<std::string, AudioClipInfo>& audioClipInfos,
                         unsigned int sceneTexId,
                         unsigned int gameTexId,
                         bool useFBO,
                         EditorActions& actions);

    bool IsSceneHovered() const { return lastSceneHovered; }
    bool IsGameHovered() const { return lastGameHovered; }
    void SetTool(EditorTool tool);
    EditorTool GetTool() const { return currentTool; }
    void SetGizmoMode(GizmoMode m);
    GizmoMode GetGizmoMode() const { return gizmo.mode; }
    void RequestResetLayout(LayoutPreset preset = LayoutPreset::Default);
    void SelectBottomTab(const std::string& tabName);
    void OpenWindow(const std::string& winName);

private:
    struct ComponentClipboard {
        std::optional<Transform> transform;
        std::optional<Sprite> sprite;
        std::optional<Physics> physics;
        std::optional<Camera2D> camera2D;
        std::optional<Light2D> light2D;
        std::optional<AudioSource> audioSource;
        std::optional<ParticleEmitter> emitter;
        std::optional<UIElement> uiElement;
    };

    void SetupUIStyle(ThemeAccent accent);
    void ApplyAccentColors(ThemeAccent accent);

    float DrawMainMenuBar(Registry& registry,
                          const Camera& cam,
                          EntityID& selected,
                          std::vector<std::vector<EntitySnapshot>>& undoStack,
                          std::vector<std::vector<EntitySnapshot>>& redoStack,
                          SceneSettings& settings,
                          EditorMode mode,
                          EditorActions& actions);
    void DrawTopToolbar(float menuBarHeight,
                        float winWidth,
                        SceneSettings& settings,
                        EditorMode mode,
                        const PlayStats& playStats,
                        const ProfilerMetrics& profiler,
                        EditorActions& actions);
    void DrawSaveAsModal(SceneSettings& settings, EditorActions& actions);
    void DrawSavePrefabModal(Registry& registry, EditorActions& actions);
    void DrawExportBuildModal(const SceneSettings& settings, EditorActions& actions);
    void DrawProjectSettingsWindow(float dockTopY,
                                   SceneSettings& settings,
                                   const ProfilerMetrics& profiler,
                                   EditorActions& actions);

    void DrawSceneWindow(Registry& registry,
                         const Camera& cam,
                         EntityID& selected,
                         std::vector<std::vector<EntitySnapshot>>& undoStack,
                         std::vector<std::vector<EntitySnapshot>>& redoStack,
                         SceneSettings& settings,
                         EditorMode mode,
                         const RenderStats& renderStats,
                         const ProfilerMetrics& profiler,
                         unsigned int sceneTexId,
                         bool useFBO,
                         float mouseScreenX,
                         float mouseScreenY,
                         ViewportTargets& targets,
                         EditorActions& actions,
                         bool& gizmoActiveOut);
    void DrawGameWindow(const Registry& registry,
                        SceneSettings& settings,
                        EditorMode mode,
                        const PlayStats& playStats,
                        const RenderStats& renderStats,
                        const ProfilerMetrics& profiler,
                        unsigned int gameTexId,
                        bool useFBO,
                        bool maximizedOverlay,
                        float dockTopY,
                        float dockW,
                        float dockH,
                        ViewportTargets& targets,
                        EditorActions& actions);

    void DrawHierarchyPanel(Registry& registry,
                            const Camera& cam,
                            EntityID& selected,
                            std::vector<std::vector<EntitySnapshot>>& undoStack,
                            std::vector<std::vector<EntitySnapshot>>& redoStack,
                            const SceneSettings& settings,
                            EditorMode mode,
                            EditorActions& actions);
    void DrawHierarchyNode(EntityID id,
                           int depth,
                           Registry& registry,
                           const Camera& cam,
                           EntityID& selected,
                           std::vector<std::vector<EntitySnapshot>>& undoStack,
                           std::vector<std::vector<EntitySnapshot>>& redoStack,
                           EditorMode mode,
                           EditorActions& actions);

    void DrawInspectorPanel(Registry& registry,
                            Camera& cam,
                            EntityID& selected,
                            std::vector<std::vector<EntitySnapshot>>& undoStack,
                            std::vector<std::vector<EntitySnapshot>>& redoStack,
                            SceneSettings& settings,
                            EditorMode mode,
                            const std::vector<std::string>& textureList,
                            const std::map<std::string, TextureInfo>& textureInfos,
                            const std::vector<std::string>& audioClipList,
                            EditorActions& actions,
                            bool& anyEditActiveThisFrame);

    void DrawAssetsPanel(Registry& registry,
                         EntityID selected,
                         std::vector<std::vector<EntitySnapshot>>& undoStack,
                         std::vector<std::vector<EntitySnapshot>>& redoStack,
                         const SceneSettings& settings,
                         EditorMode mode,
                         const std::vector<std::string>& textureList,
                         const std::map<std::string, TextureInfo>& textureInfos,
                         const std::vector<std::string>& audioClipList,
                         const std::map<std::string, AudioClipInfo>& audioClipInfos,
                         EditorActions& actions);
    void DrawConsolePanel(SceneSettings& settings, EditorActions& actions);
    void DrawAnimationWindow(Registry& registry,
                             EntityID selected,
                             std::vector<std::vector<EntitySnapshot>>& undoStack,
                             std::vector<std::vector<EntitySnapshot>>& redoStack,
                             EditorMode mode,
                             EditorActions& actions);
    void DrawTilemapWindow(Registry& registry,
                           const Camera& cam,
                           EntityID& selected,
                           std::vector<std::vector<EntitySnapshot>>& undoStack,
                           std::vector<std::vector<EntitySnapshot>>& redoStack,
                           EditorMode mode,
                           const std::vector<std::string>& textureList);
    void DrawScriptEditorWindow(Registry& registry,
                                EntityID selected,
                                std::vector<std::vector<EntitySnapshot>>& undoStack,
                                std::vector<std::vector<EntitySnapshot>>& redoStack,
                                EditorMode mode);
    void DrawProfilerPanel(const RenderStats& renderStats,
                           const ProfilerMetrics& profiler,
                           EditorMode mode);

    // Fonts
    ImFont* fontRegular = nullptr;
    ImFont* fontSemibold = nullptr;
    ImFont* fontMono = nullptr;

    // Theme & dynamic accent (Default: calm Steel Blue, never red!)
    ThemeAccent appliedAccent = ThemeAccent::Cobalt;
    ImVec4 accentColor  = ImVec4(0.282f, 0.463f, 0.639f, 1.0f); // #4876A3
    ImVec4 accentHover  = ImVec4(0.337f, 0.533f, 0.722f, 1.0f); // #5688B8
    ImVec4 accentDark   = ImVec4(0.235f, 0.400f, 0.561f, 1.0f); // #3C668F
    ImVec4 accentBorder = ImVec4(0.451f, 0.635f, 0.812f, 1.0f); // #73A2CF
    ImVec4 accentBright = ImVec4(0.392f, 0.584f, 0.769f, 1.0f); // #6495C4

    // Active tool & gizmo
    EditorTool currentTool = EditorTool::Move;
    Gizmo gizmo;
    bool showAllGizmos = false;

    // Undo / continuous-edit state
    bool wasActive = false;
    bool editCommittedChange = false;
    bool gizmoDidDrag = false;
    bool tileStrokeActive = false;
    bool tileStrokeModified = false;
    std::vector<EntitySnapshot> preEditState;
    std::vector<EntitySnapshot> preTileStrokeState;

    // Timing & profiler history
    Uint64 lastPerfCounter = 0;
    double perfFrequency = 0.0;
    float fpsSmoothed = 0.0f;
    float lastFrameMs = 0.0f;
    static constexpr int kFrameHistorySize = 120;
    std::array<float, kFrameHistorySize> frameTimeHistory{};
    int frameTimeIndex = 0;
    int frameTimeCount = 0;

    // Docking & viewport state
    bool lastSceneHovered = false;
    bool lastGameHovered = false;
    bool layoutInitialized = false;
    bool pendingResetLayout = false;
    LayoutPreset currentLayoutPreset = LayoutPreset::Default;
    LayoutPreset pendingLayoutPreset = LayoutPreset::Default;
    std::string pendingBottomTab;
    std::string trackedBottomTabRequest;
    int bottomTabFocusTicks = 0;
    std::string pendingTopTab;
    int topTabFocusTicks = 0;

    // Panel visibility (Progressive Disclosure: 4 specialized tools hidden by default!)
    bool showHierarchy = true;
    bool showInspector = true;
    bool showGameView = true;
    bool showAssets = true;
    bool showConsole = true;
    bool showAnimation = false;
    bool showTilemap = false;
    bool showScriptEditor = false;
    bool showProfiler = false;
    bool showProjectSettings = false;
    bool showGameStats = false;

    // Modals & settings state
    bool openSaveAsPopup = false;
    char saveAsFilename[128] = "my_scene.wary";
    bool openSavePrefabPopup = false;
    EntityID prefabModalEntity = kNullEntity;
    char prefabFilename[128] = "my_prefab.wprefab";
    bool openExportModal = false;
    char exportDirBuf[192] = "exports/MyWaryGame";
    char newTagBuf[64] = "";
    float uiMasterVolume = 0.8f;
    bool uiAudioMuted = false;

    // Hierarchy & Inspector state
    char hierarchySearch[128] = "";
    std::unordered_set<EntityID> collapsedNodes;
    std::unordered_set<EntityID> seenGroupEntities;
    std::string lastTreeScenePath;
    std::string lastTreeFirstEntityName;
    bool inspectorLocked = false;
    EntityID lockedInspectEntity = kNullEntity;
    bool inspectorUniformScale = false;
    char addCompSearch[64] = "";
    ComponentClipboard clipboard;

    // Assets Browser state
    int assetsCategory = 0; // 0=All, 1=Textures, 2=Audio, 3=Prefabs, 4=Scenes, 5=Scripts
    char assetsSearch[128] = "";
    std::vector<std::string> cachedScenes;
    std::vector<std::string> cachedPrefabs;
    std::vector<std::string> cachedScripts;
    Uint32 lastAssetRefreshTicks = 0;
    bool forceAssetRefresh = true;

    // Console state
    char consoleSearch[128] = "";
    char consoleCmdBuf[256] = "";
    int consoleLevelFilter = 0; // 0=All, 1=Info, 2=Warn, 3=Error
    bool consoleCollapse = false;
    bool consoleAutoScroll = true;
    size_t lastConsoleEntryCount = 0;

    // Animation timeline state
    EntityID animTargetEntity = kNullEntity;
    int selectedKeyframeIndex = -1;
    int draggingKeyframeIndex = -1;
    bool scrubbingTimeline = false;
    AnimProperty addKeyProp = AnimProperty::PosY;

    // Tilemap palette brush state
    bool tileEraseMode = false;
    int selectedTilePreset = 0;
    TileCell tileBrush{};

    // Script Editor state
    EntityID scriptTargetEntity = kNullEntity;
    EntityID scriptEditorEntity = kNullEntity;
    std::string scriptEditorSyncedSource;
    std::array<char, 8192> scriptCodeBuf{};
    std::string scriptValidationMsg;
    bool scriptValidationOk = true;
};

#endif
