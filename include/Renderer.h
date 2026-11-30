#ifndef RENDERER_H
#define RENDERER_H

#include <glad/glad.h>
#include <cstddef>
#include <map>
#include <string>
#include <vector>
#include "Entity.h"
#include "Registry.h"

struct TextureInfo {
    unsigned int glId = 0;
    int width = 0;
    int height = 0;
    std::string path;
};

// OpenGL 3.3 Renderer supporting dual offscreen FBOs (Scene/Game), parent-child world transforms,
// Z-layer sorted texture batching for Sprites and Tilemap2D, sprite-sheet UV slicing,
// procedural SDF shapes, real-time 2D dynamic lighting with additive glow halos, vignette post-FX,
// particle glow pass, and infinite anti-aliased grid.
class Renderer {
public:
    Renderer();
    ~Renderer();

    void Init();

    // Renders into offscreen FBO (isGameView=false -> Scene FBO, true -> Game FBO).
    // Automatically resizes FBO texture when targetWidth/targetHeight change.
    void RenderToTarget(bool isGameView,
                        int targetWidth, int targetHeight,
                        const Registry& registry,
                        const std::vector<Particle>& particles,
                        const Camera& cam,
                        const SceneSettings& settings,
                        bool drawGrid,
                        const float* bgColorOverride = nullptr);

    // Direct backbuffer render (used by fallback or --fullscreen-game standalone mode).
    void Render(const Registry& registry,
                const std::vector<Particle>& particles,
                const Camera& cam,
                const ViewportRect& viewport,
                int windowHeight,
                const SceneSettings& settings);

    void RefreshTextures();

    unsigned int GetSceneTextureID() const { return sceneColorTex; }
    unsigned int GetGameTextureID() const { return gameColorTex; }
    bool SupportsFBO() const { return fboSupported; }

    const std::vector<std::string>& GetTextureList() const { return textureList; }
    unsigned int GetTextureID(const std::string& name) const;
    const std::map<std::string, TextureInfo>& GetTextureInfos() const { return textureInfos; }
    const RenderStats& GetStats() const { return stats; }

private:
    static constexpr int kMaxLights = 32;

    // One batched sprite vertex: world-space position, sliced/flipped UV, tint/alpha,
    // SDF shape id, and normalized local shape coordinates in [0, 1].
    struct SpriteVertex {
        float x, y, z;
        float u, v;
        float r, g, b, a;
        float shape;
        float su, sv;
    };

    struct RenderItem {
        int layer = 0;
        unsigned int textureId = 0;
        Transform worldTransform;
        float color[3] = {1.0f, 1.0f, 1.0f};
        float alpha = 1.0f;
        bool flipX = false;
        bool flipY = false;
        float shape = 0.0f;
        int gridCols = 1;
        int gridRows = 1;
        int frameIndex = 0;
        bool isTile = false;
    };

    struct ActiveLight {
        float x = 0.0f;
        float y = 0.0f;
        float radius = 2.5f;
        float falloff = 1.8f;
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float intensity = 1.0f;
        bool castGlow = true;
    };

    bool glInitialized = false;
    bool fboSupported = false;

    // Offscreen render targets for Scene and Game viewports
    unsigned int sceneFBO = 0;
    unsigned int sceneColorTex = 0;
    int sceneWidth = 0;
    int sceneHeight = 0;

    unsigned int gameFBO = 0;
    unsigned int gameColorTex = 0;
    int gameWidth = 0;
    int gameHeight = 0;

    // Shader programs
    unsigned int shaderProgram = 0;
    unsigned int gridProgram = 0;
    unsigned int vignetteProgram = 0;

    // Sprite batching (entities + tiles + light halos + particles)
    unsigned int VAO = 0;
    unsigned int spriteVBO = 0;
    unsigned int spriteEBO = 0;
    size_t spriteIndexCapacityQuads = 0;

    // Reusable per-frame scratch buffers to avoid heap churn
    std::vector<RenderItem> renderItems;
    std::vector<ActiveLight> activeLights;
    std::vector<SpriteVertex> batchScratch;

    // Cached uniform locations
    int viewLoc = -1;
    int lightEnabledLoc = -1;
    int ambientColorLoc = -1;
    int ambientIntensityLoc = -1;
    int lightCountLoc = -1;
    int lightPosRadLoc = -1;
    int lightColIntLoc = -1;

    int gridViewLoc = -1;
    int gridTransformLoc = -1;
    int vignetteStrengthLoc = -1;

    // Shared unit quad VAO (used by Infinite Grid and Vignette fullscreen pass)
    unsigned int gridVAO = 0;
    unsigned int gridVBO = 0;
    unsigned int gridEBO = 0;

    // Textures & metadata
    std::map<std::string, unsigned int> textures;
    std::map<std::string, TextureInfo> textureInfos;
    std::vector<std::string> textureList;

    // Per-frame rendering telemetry
    RenderStats stats;

    void LoadExtraGLFunctions();
    bool EnsureRenderTarget(unsigned int& fbo, unsigned int& colorTex,
                            int& curW, int& curH, int reqW, int reqH);
    void InitFBOs();

    unsigned int CompileShader(GLenum type, const char* src, const char* label);
    unsigned int LinkProgram(unsigned int vs, unsigned int fs, const char* label);
    void InitShader();
    void InitBuffers();
    void InitGridBuffers();
    void InitInfiniteGrid();
    void InitVignetteShader();

    unsigned int LoadTexture(const char* path, int& outWidth, int& outHeight);
    void DeleteLoadedTextures();

    void RenderSceneInternal(int vpX, int vpY, int vpW, int vpH,
                             const Registry& registry,
                             const std::vector<Particle>& particles,
                             const Camera& cam,
                             const SceneSettings& settings,
                             bool drawGrid,
                             const float* bgColorOverride,
                             bool preserveAlpha);

    // Batching helpers
    void EnsureIndexCapacity(size_t quadCount);
    void DrawBatch(unsigned int textureId, const std::vector<SpriteVertex>& verts);
    static void TransformPoint(const float* m, float lx, float ly, float& ox, float& oy);
    static void AppendQuad(std::vector<SpriteVertex>& out,
                           const float* m,
                           const float* color,
                           float alpha,
                           bool flipX,
                           bool flipY,
                           float shape,
                           int gridCols = 1,
                           int gridRows = 1,
                           int frameIndex = 0);

    // Math helpers
    static void CreateTransform(float* m, float x, float y, float r, float sx, float sy);
    static void CreateView(float* m, const Camera& c, float aspect);
};

#endif
