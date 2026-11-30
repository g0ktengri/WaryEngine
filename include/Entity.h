#ifndef ENTITY_H
#define ENTITY_H

#include <string>
#include <vector>

struct Particle {
    float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f;
    float life = 1.0f, maxLife = 1.0f;
    float size = 0.04f, sizeStart = 0.05f, sizeEnd = 0.01f;
    float gravity = 0.0f;
    float color[3] = {1.0f, 1.0f, 1.0f};
    float colorStart[3] = {1.0f, 1.0f, 1.0f};
    float colorEnd[3] = {1.0f, 1.0f, 1.0f};
};

struct Camera {
    float x = 0.0f, y = 0.0f, zoom = 1.0f;
    bool followPlayer = true;
    float followSmooth = 8.0f;
};

struct ViewportRect {
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
};

enum class EditorMode {
    Edit,
    Play,
    Paused
};

enum class EditorTool : int {
    Select = 0,
    Move = 1,
    Rotate = 2,
    Scale = 3,
    Rect = 4,
    TilePaint = 5
};

enum class GameAspect : int {
    Free = 0,
    Aspect16x9 = 1,
    Aspect16x10 = 2,
    Aspect4x3 = 3,
    Aspect9x16 = 4
};

enum class ThemeAccent : int {
    Crimson = 0,
    Cobalt = 1,
    Emerald = 2,
    Violet = 3,
    Amber = 4
};

struct LightingSettings {
    bool enabled = true;
    float ambientColor[3] = {0.74f, 0.77f, 0.84f};
    float ambientIntensity = 0.88f;
    bool vignette = false;
    float vignetteStrength = 0.12f;
};

struct LayerMatrix {
    static constexpr int kLayerCount = 8;

    std::string names[kLayerCount] = {
        "Default",
        "Player",
        "Ground",
        "Enemy",
        "Collectible",
        "Projectile",
        "Trigger",
        "IgnoreRaycast"
    };
    bool matrix[kLayerCount][kLayerCount] = {};

    LayerMatrix() {
        for (int i = 0; i < kLayerCount; ++i) {
            for (int j = 0; j < kLayerCount; ++j) {
                matrix[i][j] = (i != 7 && j != 7);
            }
        }
    }

    bool CanCollide(int a, int b) const {
        if (a < 0 || a >= kLayerCount || b < 0 || b >= kLayerCount) {
            return true;
        }
        return matrix[a][b];
    }

    void SetCollide(int a, int b, bool v) {
        if (a < 0 || a >= kLayerCount || b < 0 || b >= kLayerCount) {
            return;
        }
        matrix[a][b] = v;
        matrix[b][a] = v;
    }
};

struct SceneSettings {
    bool showGrid = true;
    bool snapEnabled = false;
    float snapSize = 0.25f;
    float rotateSnapDeg = 15.0f;
    bool showColliders = false;
    bool showVelocities = false;
    float gravity = -12.0f;
    float bgColor[3] = {0.21f, 0.23f, 0.27f};
    std::string currentScenePath = "scene.wary";
    bool showLights = true;
    bool showCameraFrustums = true;
    bool localGizmoSpace = false;
    LightingSettings lighting;
    LayerMatrix layerMatrix;
    std::vector<std::string> tags = {
        "Untagged",
        "Player",
        "Ground",
        "Enemy",
        "Collectible",
        "Hazard",
        "Goal",
        "MainCamera"
    };
    ThemeAccent themeAccent = ThemeAccent::Cobalt;
    GameAspect gameAspect = GameAspect::Free;
    bool maximizeOnPlay = false;
    bool clearConsoleOnPlay = false;
};

struct RenderStats {
    int drawCalls = 0;
    int entityQuads = 0;
    int particleQuads = 0;
    int textureBatches = 0;
    int visibleEntities = 0;
    int lightCount = 0;
    int tileQuads = 0;
};

struct PlayStats {
    int score = 0;
    int totalCollectibles = 0;
    int collected = 0;
    float elapsedTime = 0.0f;
    bool levelCompleted = false;
    int deaths = 0;
    std::string statusMessage;
};

inline const char* EditorToolName(EditorTool tool) {
    switch (tool) {
        case EditorTool::Select:    return "Select";
        case EditorTool::Move:      return "Move";
        case EditorTool::Rotate:    return "Rotate";
        case EditorTool::Scale:     return "Scale";
        case EditorTool::Rect:      return "Rect";
        case EditorTool::TilePaint: return "Tile Paint";
    }
    return "Select";
}

inline const char* GameAspectName(GameAspect aspect) {
    switch (aspect) {
        case GameAspect::Free:        return "Free Aspect";
        case GameAspect::Aspect16x9:  return "16:9";
        case GameAspect::Aspect16x10: return "16:10";
        case GameAspect::Aspect4x3:   return "4:3";
        case GameAspect::Aspect9x16:  return "9:16";
    }
    return "Free Aspect";
}

inline const char* ThemeAccentName(ThemeAccent accent) {
    switch (accent) {
        case ThemeAccent::Crimson: return "Crimson";
        case ThemeAccent::Cobalt:  return "Cobalt";
        case ThemeAccent::Emerald: return "Emerald";
        case ThemeAccent::Violet:  return "Violet";
        case ThemeAccent::Amber:   return "Amber";
    }
    return "Crimson";
}

#endif
