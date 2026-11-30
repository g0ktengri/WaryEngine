#include "Renderer.h"
#include "Logger.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include <SDL.h>

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace fs = std::filesystem;

// The project's hand-trimmed glad header omits these core OpenGL enums; standard values.
#ifndef GL_DYNAMIC_DRAW
#define GL_DYNAMIC_DRAW 0x88E8
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_ONE
#define GL_ONE 1
#endif
#ifndef GL_ZERO
#define GL_ZERO 0
#endif
#ifndef GL_SCISSOR_TEST
#define GL_SCISSOR_TEST 0x0C11
#endif

namespace {

using PFNGLGENFRAMEBUFFERSPROC_WARY        = void (KHRONOS_APIENTRY*)(GLsizei, GLuint*);
using PFNGLBINDFRAMEBUFFERPROC_WARY        = void (KHRONOS_APIENTRY*)(GLenum, GLuint);
using PFNGLFRAMEBUFFERTEXTURE2DPROC_WARY   = void (KHRONOS_APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint);
using PFNGLCHECKFRAMEBUFFERSTATUSPROC_WARY = GLenum (KHRONOS_APIENTRY*)(GLenum);
using PFNGLDELETEFRAMEBUFFERSPROC_WARY     = void (KHRONOS_APIENTRY*)(GLsizei, const GLuint*);
using PFNGLUNIFORM4FVPROC_WARY             = void (KHRONOS_APIENTRY*)(GLint, GLsizei, const GLfloat*);
using PFNGLBLENDFUNCSEPARATEPROC_WARY      = void (KHRONOS_APIENTRY*)(GLenum, GLenum, GLenum, GLenum);
using PFNGLDISABLEPROC_WARY                = void (KHRONOS_APIENTRY*)(GLenum);

struct ExtraGLFuncs {
    PFNGLGENFRAMEBUFFERSPROC_WARY        genFramebuffers = nullptr;
    PFNGLBINDFRAMEBUFFERPROC_WARY        bindFramebuffer = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC_WARY   framebufferTexture2D = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC_WARY checkFramebufferStatus = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC_WARY     deleteFramebuffers = nullptr;
    PFNGLUNIFORM4FVPROC_WARY             uniform4fv = nullptr;
    PFNGLBLENDFUNCSEPARATEPROC_WARY      blendFuncSeparate = nullptr;
    PFNGLDISABLEPROC_WARY                disable = nullptr;
};

ExtraGLFuncs gGL;

void SetBlendMode(bool additive, bool preserveAlpha) {
    if (preserveAlpha && gGL.blendFuncSeparate) {
        if (additive) {
            gGL.blendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
        } else {
            gGL.blendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        }
    } else {
        if (additive) {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        } else {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
    }
}

const char* vSrc = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;
layout (location = 2) in vec3 aColor;
layout (location = 3) in float aAlpha;
layout (location = 4) in float aShape;
layout (location = 5) in vec2 aShapeCoord;

out vec2 TexCoord;
out vec2 ShapeCoord;
out vec2 WorldPos;
flat out vec3 Color;
flat out float Alpha;
flat out int ShapeId;

uniform mat4 view;

void main() {
    // aPos is already in world space (sprite/tile transform applied on the CPU when batching)
    gl_Position = view * vec4(aPos, 1.0);
    TexCoord = aTexCoord;
    ShapeCoord = aShapeCoord;
    WorldPos = aPos.xy;
    Color = aColor;
    Alpha = aAlpha;
    ShapeId = int(aShape + 0.5);
}
)";

// Color, Alpha, and ShapeId are per-sprite constants passed 'flat' so they reach the fragment
// stage bit-exact with no interpolation rounding. ShapeCoord is always [0, 1] per quad so SDF
// shapes work identically on both full textures and sliced sprite sheets.
const char* fSrc = R"(
#version 330 core
in vec2 TexCoord;
in vec2 ShapeCoord;
in vec2 WorldPos;
flat in vec3 Color;
flat in float Alpha;
flat in int ShapeId;

out vec4 FragColor;

uniform sampler2D tex;

uniform int uLightEnabled;
uniform vec3 uAmbientColor;
uniform float uAmbientIntensity;
uniform int uLightCount;
uniform vec4 uLightPosRad[32];  // (x, y, radius, falloff)
uniform vec4 uLightColInt[32];  // (r, g, b, intensity)

vec3 applyLighting(vec3 baseColor) {
    if (uLightEnabled == 0) {
        return baseColor;
    }
    vec3 lightSum = uAmbientColor * uAmbientIntensity;
    for (int i = 0; i < uLightCount && i < 32; ++i) {
        vec2 lightPos = uLightPosRad[i].xy;
        float radius = max(uLightPosRad[i].z, 0.001);
        float falloff = max(uLightPosRad[i].w, 0.05);
        float dist = length(WorldPos - lightPos);
        if (dist < radius) {
            float t = clamp(1.0 - dist / radius, 0.0, 1.0);
            float atten = pow(t, falloff);
            lightSum += uLightColInt[i].rgb * (uLightColInt[i].w * atten);
        }
    }
    lightSum = clamp(lightSum, vec3(0.32), vec3(2.2));
    return baseColor * lightSum;
}

void main() {
    if (ShapeId == 1) {
        // Circle: anti-aliased SDF disc with subtle crisp shading
        vec2 p = ShapeCoord * 2.0 - 1.0;
        float d = length(p);
        float aa = max(fwidth(d), 0.015);
        float mask = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, d);
        if (mask <= 0.001) discard;
        vec4 c = texture(tex, TexCoord);
        float shade = 0.94 + 0.06 * (1.0 - clamp(d, 0.0, 1.0));
        float rim = smoothstep(0.80, 0.96, d) * 0.10;
        vec3 base = c.rgb * Color * (shade + rim);
        FragColor = vec4(applyLighting(base), c.a * Alpha * mask);
    } else if (ShapeId == 2) {
        // RoundedQuad: anti-aliased SDF rounded rectangle (r = 0.22)
        vec2 p = ShapeCoord * 2.0 - 1.0;
        vec2 q = abs(p) - vec2(1.0 - 0.22);
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - 0.22;
        float aa = max(fwidth(d), 0.015);
        float mask = 1.0 - smoothstep(-aa, aa, d);
        if (mask <= 0.001) discard;
        vec4 c = texture(tex, TexCoord);
        vec3 base = c.rgb * Color;
        FragColor = vec4(applyLighting(base), c.a * Alpha * mask);
    } else if (ShapeId == 3) {
        // SoftGlow: self-illuminated emissive radial falloff (unlit so particles/halos/beacons pop)
        vec2 p = ShapeCoord * 2.0 - 1.0;
        float d = length(p);
        if (d >= 1.0) discard;
        float glow = pow(clamp(1.0 - d, 0.0, 1.0), 1.8);
        if (glow <= 0.005) discard;
        FragColor = vec4(Color, Alpha * glow);
    } else {
        // Quad (ShapeId == 0)
        vec4 c = texture(tex, TexCoord);
        vec3 base = c.rgb * Color;
        FragColor = vec4(applyLighting(base), c.a * Alpha);
    }
}
)";

const char* gridVSrc = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 view;
uniform mat4 transform;
out vec3 WorldPos;
void main() {
    vec4 world = transform * vec4(aPos, 1.0);
    WorldPos = world.xyz;
    gl_Position = view * world;
}
)";

const char* gridFSrc = R"(
#version 330 core
in vec3 WorldPos;
out vec4 FragColor;

float gridLine(vec2 coord, float spacing, float lineWidth) {
    vec2 derivative = max(fwidth(coord), vec2(1e-5));
    vec2 dist = abs(fract(coord / spacing - 0.5) - 0.5) / derivative * spacing;
    float line = min(dist.x, dist.y) / max(lineWidth, 0.5);
    float pixelSize = length(derivative);

    // Smoothly fade lines before they become dense enough to alias
    float fade = 1.0 - smoothstep(0.06 * spacing, 0.24 * spacing, pixelSize);
    return (1.0 - min(line, 1.0)) * fade;
}

void main() {
    float gSub   = gridLine(WorldPos.xy, 0.25, 1.00); // fine quarter-unit grid when zoomed in
    float gMinor = gridLine(WorldPos.xy, 1.0,  1.00); // 1-unit grid
    float gMajor = gridLine(WorldPos.xy, 5.0,  1.15); // 5-unit major grid

    vec4 subCol   = vec4(0.72, 0.75, 0.80, 0.13); // soft translucent sub-grid
    vec4 minorCol = vec4(0.78, 0.81, 0.86, 0.27); // clean translucent unit grid
    vec4 majorCol = vec4(0.86, 0.89, 0.94, 0.42); // refined non-glaring major grid

    float aSub   = gSub   * subCol.a;
    float aMinor = gMinor * minorCol.a;
    float aMajor = gMajor * majorCol.a;

    float alpha = max(aSub, max(aMinor, aMajor));
    vec3 rgb = subCol.rgb;
    rgb = mix(rgb, minorCol.rgb, clamp(gMinor, 0.0, 1.0));
    rgb = mix(rgb, majorCol.rgb, clamp(gMajor, 0.0, 1.0));

    // Soft anti-aliased world origin axes balanced with the translucent grid
    vec4 yAxisCol = vec4(0.48, 0.76, 0.56, 0.62); // X = 0 (Y axis, muted sage)
    vec4 xAxisCol = vec4(0.80, 0.46, 0.46, 0.62); // Y = 0 (X axis, muted terracotta)

    vec2 axisDeriv = max(fwidth(WorldPos.xy), vec2(1e-5));
    vec2 axisDist = abs(WorldPos.xy) / axisDeriv;
    float yAxis = 1.0 - smoothstep(0.70, 1.65, axisDist.x);
    float xAxis = 1.0 - smoothstep(0.70, 1.65, axisDist.y);

    if (yAxis > 0.001) {
        rgb = mix(rgb, yAxisCol.rgb, yAxis);
        alpha = max(alpha, yAxis * yAxisCol.a);
    }
    if (xAxis > 0.001) {
        rgb = mix(rgb, xAxisCol.rgb, xAxis);
        alpha = max(alpha, xAxis * xAxisCol.a);
    }

    if (alpha < 0.01) discard;
    FragColor = vec4(rgb, alpha);
}
)";

const char* vignetteVSrc = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aUV;
out vec2 vUV;
void main() {
    vUV = aUV;
    gl_Position = vec4(aPos.xy * 2.0, 0.0, 1.0);
}
)";

const char* vignetteFSrc = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;
uniform float uStrength;

void main() {
    vec2 centered = vUV * 2.0 - 1.0;
    float dist = length(centered);
    float vig = smoothstep(0.60, 1.48, dist);
    float alpha = clamp(vig * min(uStrength, 0.45), 0.0, 0.38);
    if (alpha <= 0.001) discard;
    FragColor = vec4(0.06, 0.07, 0.09, alpha);
}
)";

std::string ToLowerExt(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return ext;
}

bool IsSupportedImageExt(const std::string& ext) {
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp";
}

} // namespace

Renderer::Renderer() = default;

Renderer::~Renderer() {
    if (!glInitialized) {
        return;
    }
    // Only invoke GL deletion calls if an OpenGL context is still current.
    if (SDL_GL_GetCurrentContext() == nullptr) {
        return;
    }

    DeleteLoadedTextures();

    if (gGL.deleteFramebuffers) {
        if (sceneFBO != 0) gGL.deleteFramebuffers(1, &sceneFBO);
        if (gameFBO != 0)  gGL.deleteFramebuffers(1, &gameFBO);
    }
    if (glad_glDeleteTextures) {
        if (sceneColorTex != 0) glDeleteTextures(1, &sceneColorTex);
        if (gameColorTex != 0)  glDeleteTextures(1, &gameColorTex);
    }
    if (glad_glDeleteProgram) {
        if (shaderProgram != 0)   glDeleteProgram(shaderProgram);
        if (gridProgram != 0)     glDeleteProgram(gridProgram);
        if (vignetteProgram != 0) glDeleteProgram(vignetteProgram);
    }
    if (glad_glDeleteBuffers) {
        if (spriteVBO != 0) glDeleteBuffers(1, &spriteVBO);
        if (spriteEBO != 0) glDeleteBuffers(1, &spriteEBO);
        if (gridVBO != 0)   glDeleteBuffers(1, &gridVBO);
        if (gridEBO != 0)   glDeleteBuffers(1, &gridEBO);
    }
    if (glad_glDeleteVertexArrays) {
        if (VAO != 0)     glDeleteVertexArrays(1, &VAO);
        if (gridVAO != 0) glDeleteVertexArrays(1, &gridVAO);
    }
}

void Renderer::LoadExtraGLFunctions() {
    gGL.genFramebuffers        = reinterpret_cast<PFNGLGENFRAMEBUFFERSPROC_WARY>(SDL_GL_GetProcAddress("glGenFramebuffers"));
    gGL.bindFramebuffer        = reinterpret_cast<PFNGLBINDFRAMEBUFFERPROC_WARY>(SDL_GL_GetProcAddress("glBindFramebuffer"));
    gGL.framebufferTexture2D   = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DPROC_WARY>(SDL_GL_GetProcAddress("glFramebufferTexture2D"));
    gGL.checkFramebufferStatus = reinterpret_cast<PFNGLCHECKFRAMEBUFFERSTATUSPROC_WARY>(SDL_GL_GetProcAddress("glCheckFramebufferStatus"));
    gGL.deleteFramebuffers     = reinterpret_cast<PFNGLDELETEFRAMEBUFFERSPROC_WARY>(SDL_GL_GetProcAddress("glDeleteFramebuffers"));
    gGL.uniform4fv             = reinterpret_cast<PFNGLUNIFORM4FVPROC_WARY>(SDL_GL_GetProcAddress("glUniform4fv"));
    gGL.blendFuncSeparate      = reinterpret_cast<PFNGLBLENDFUNCSEPARATEPROC_WARY>(SDL_GL_GetProcAddress("glBlendFuncSeparate"));
    gGL.disable                = reinterpret_cast<PFNGLDISABLEPROC_WARY>(SDL_GL_GetProcAddress("glDisable"));
}

bool Renderer::EnsureRenderTarget(unsigned int& fbo, unsigned int& colorTex,
                                  int& curW, int& curH, int reqW, int reqH) {
    if (!gGL.genFramebuffers || !gGL.bindFramebuffer || !gGL.framebufferTexture2D ||
        !gGL.checkFramebufferStatus || !gGL.deleteFramebuffers) {
        return false;
    }

    const int clampedW = std::clamp(reqW, 1, 8192);
    const int clampedH = std::clamp(reqH, 1, 8192);

    if (fbo != 0 && colorTex != 0 && curW == clampedW && curH == clampedH) {
        return true;
    }

    if (fbo == 0) {
        gGL.genFramebuffers(1, &fbo);
    }
    if (colorTex == 0) {
        glGenTextures(1, &colorTex);
    }

    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, clampedW, clampedH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    gGL.bindFramebuffer(GL_FRAMEBUFFER, fbo);
    gGL.framebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    const GLenum status = gGL.checkFramebufferStatus(GL_FRAMEBUFFER);
    gGL.bindFramebuffer(GL_FRAMEBUFFER, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        Logger::Error("Framebuffer incomplete (status=" + std::to_string(static_cast<unsigned int>(status)) + ").", "Renderer");
        if (fbo != 0) {
            gGL.deleteFramebuffers(1, &fbo);
            fbo = 0;
        }
        if (colorTex != 0 && glad_glDeleteTextures) {
            glDeleteTextures(1, &colorTex);
            colorTex = 0;
        }
        curW = 0;
        curH = 0;
        return false;
    }

    curW = clampedW;
    curH = clampedH;
    return true;
}

void Renderer::InitFBOs() {
    fboSupported = false;
    if (!gGL.genFramebuffers || !gGL.bindFramebuffer || !gGL.framebufferTexture2D ||
        !gGL.checkFramebufferStatus || !gGL.deleteFramebuffers) {
        Logger::Warn("OpenGL FBO functions unavailable; falling back to direct backbuffer rendering.", "Renderer");
        return;
    }

    const bool sceneOk = EnsureRenderTarget(sceneFBO, sceneColorTex, sceneWidth, sceneHeight, 64, 64);
    const bool gameOk  = EnsureRenderTarget(gameFBO,  gameColorTex,  gameWidth,  gameHeight,  64, 64);
    if (sceneOk && gameOk) {
        fboSupported = true;
        Logger::Info("Dual Scene/Game FBO render targets initialized.", "Renderer");
    } else {
        Logger::Warn("FBO completeness probe failed; falling back to direct backbuffer rendering.", "Renderer");
    }
}

void Renderer::Init() {
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(SDL_GL_GetProcAddress)) ||
        !glad_glClear || !glad_glCreateShader || !glad_glGenVertexArrays) {
        Logger::Error("Failed to initialize OpenGL function pointers via GLAD.", "Renderer");
        return;
    }

    LoadExtraGLFunctions();
    glInitialized = true;

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    InitShader();
    InitBuffers();
    InitGridBuffers();
    InitInfiniteGrid();
    InitVignetteShader();
    InitFBOs();
    RefreshTextures();

    if (!gGL.uniform4fv) {
        Logger::Warn("glUniform4fv unavailable; dynamic 2D point lights will use ambient lighting only.", "Renderer");
    }

    Logger::Info("OpenGL 3.3 Renderer initialized.", "Renderer");
}

unsigned int Renderer::CompileShader(GLenum type, const char* src, const char* label) {
    unsigned int shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    if (glad_glGetShaderiv) {
        GLint success = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            std::string logText;
            if (glad_glGetShaderInfoLog) {
                GLint logLen = 0;
                glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLen);
                if (logLen > 1) {
                    logText.resize(static_cast<size_t>(logLen));
                    GLsizei written = 0;
                    glGetShaderInfoLog(shader, logLen, &written, logText.data());
                    logText.resize(static_cast<size_t>(written));
                }
            }
            Logger::Error(std::string("Shader compile error (") + label + "): " +
                          (logText.empty() ? "unknown error" : logText), "Renderer");
            glDeleteShader(shader);
            return 0;
        }
    }
    return shader;
}

unsigned int Renderer::LinkProgram(unsigned int vs, unsigned int fs, const char* label) {
    if (vs == 0 || fs == 0) {
        if (vs != 0) glDeleteShader(vs);
        if (fs != 0) glDeleteShader(fs);
        return 0;
    }

    unsigned int program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    glDeleteShader(vs);
    glDeleteShader(fs);

    if (glad_glGetProgramiv) {
        GLint success = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &success);
        if (!success) {
            std::string logText;
            if (glad_glGetProgramInfoLog) {
                GLint logLen = 0;
                glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLen);
                if (logLen > 1) {
                    logText.resize(static_cast<size_t>(logLen));
                    GLsizei written = 0;
                    glGetProgramInfoLog(program, logLen, &written, logText.data());
                    logText.resize(static_cast<size_t>(written));
                }
            }
            Logger::Error(std::string("Program link error (") + label + "): " +
                          (logText.empty() ? "unknown error" : logText), "Renderer");
            if (glad_glDeleteProgram) {
                glDeleteProgram(program);
            }
            return 0;
        }
    }
    return program;
}

void Renderer::InitShader() {
    unsigned int vs = CompileShader(GL_VERTEX_SHADER, vSrc, "SpriteVS");
    unsigned int fs = CompileShader(GL_FRAGMENT_SHADER, fSrc, "SpriteFS");
    shaderProgram = LinkProgram(vs, fs, "SpriteProgram");
    if (shaderProgram != 0) {
        viewLoc             = glGetUniformLocation(shaderProgram, "view");
        lightEnabledLoc     = glGetUniformLocation(shaderProgram, "uLightEnabled");
        ambientColorLoc     = glGetUniformLocation(shaderProgram, "uAmbientColor");
        ambientIntensityLoc = glGetUniformLocation(shaderProgram, "uAmbientIntensity");
        lightCountLoc       = glGetUniformLocation(shaderProgram, "uLightCount");
        lightPosRadLoc      = glGetUniformLocation(shaderProgram, "uLightPosRad");
        if (lightPosRadLoc < 0) {
            lightPosRadLoc = glGetUniformLocation(shaderProgram, "uLightPosRad[0]");
        }
        lightColIntLoc      = glGetUniformLocation(shaderProgram, "uLightColInt");
        if (lightColIntLoc < 0) {
            lightColIntLoc = glGetUniformLocation(shaderProgram, "uLightColInt[0]");
        }

        glUseProgram(shaderProgram);
        const int texLoc = glGetUniformLocation(shaderProgram, "tex");
        if (texLoc >= 0) {
            glUniform1i(texLoc, 0);
        }
        glUseProgram(0);
    }
}

void Renderer::InitBuffers() {
    static_assert(sizeof(SpriteVertex) == 12 * sizeof(float), "SpriteVertex must be tightly packed");

    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &spriteVBO);
    glGenBuffers(1, &spriteEBO);
    glBindVertexArray(VAO);

    // Dynamic vertex buffer, empty until the first DrawBatch uploads a batch's vertices.
    glBindBuffer(GL_ARRAY_BUFFER, spriteVBO);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);

    // Index buffer starts empty; EnsureIndexCapacity fills it on demand. Bound here so it is
    // recorded as VAO's element buffer.
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, spriteEBO);
    spriteIndexCapacityQuads = 0;

    const GLsizei stride = static_cast<GLsizei>(sizeof(SpriteVertex));
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteVertex, x)));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteVertex, u)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteVertex, r)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteVertex, a)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteVertex, shape)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(5, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(SpriteVertex, su)));
    glEnableVertexAttribArray(5);

    glBindVertexArray(0);
}

void Renderer::EnsureIndexCapacity(size_t quadCount) {
    if (quadCount <= spriteIndexCapacityQuads) {
        return;
    }

    const size_t newCapacity = std::max(quadCount, std::max<size_t>(64, spriteIndexCapacityQuads * 2));
    std::vector<unsigned int> indices(newCapacity * 6);
    for (size_t q = 0; q < newCapacity; ++q) {
        const unsigned int base = static_cast<unsigned int>(q * 4);
        indices[q * 6 + 0] = base + 0;
        indices[q * 6 + 1] = base + 1;
        indices[q * 6 + 2] = base + 2;
        indices[q * 6 + 3] = base + 2;
        indices[q * 6 + 4] = base + 3;
        indices[q * 6 + 5] = base + 0;
    }

    // The element-array binding is VAO state: bind VAO first so this never alters gridVAO.
    glBindVertexArray(VAO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, spriteEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)),
                 indices.data(),
                 GL_STATIC_DRAW);
    spriteIndexCapacityQuads = newCapacity;
}

// Column-major 4x4 (CreateTransform's layout) times (lx, ly, 0, 1).
void Renderer::TransformPoint(const float* m, float lx, float ly, float& ox, float& oy) {
    ox = m[0] * lx + m[4] * ly + m[12];
    oy = m[1] * lx + m[5] * ly + m[13];
}

void Renderer::AppendQuad(std::vector<SpriteVertex>& out,
                          const float* m,
                          const float* color,
                          float alpha,
                          bool flipX,
                          bool flipY,
                          float shape,
                          int gridCols,
                          int gridRows,
                          int frameIndex) {
    const int cols = std::max(1, gridCols);
    const int rows = std::max(1, gridRows);
    const int totalFrames = cols * rows;

    int idx = frameIndex % totalFrames;
    if (idx < 0) {
        idx += totalFrames;
    }
    const int col = idx % cols;
    const int row = idx / cols; // row 0 = top row of image (V = 1 due to vertical flip on load)

    const float cellU0 = static_cast<float>(col) / static_cast<float>(cols);
    const float cellU1 = static_cast<float>(col + 1) / static_cast<float>(cols);
    const float cellV1 = 1.0f - static_cast<float>(row) / static_cast<float>(rows);
    const float cellV0 = 1.0f - static_cast<float>(row + 1) / static_cast<float>(rows);

    const float u0 = flipX ? cellU1 : cellU0;
    const float u1 = flipX ? cellU0 : cellU1;
    const float v0 = flipY ? cellV1 : cellV0;
    const float v1 = flipY ? cellV0 : cellV1;

    const float corners[4][6] = {
        {-0.5f, -0.5f, u0, v0, 0.0f, 0.0f},
        { 0.5f, -0.5f, u1, v0, 1.0f, 0.0f},
        { 0.5f,  0.5f, u1, v1, 1.0f, 1.0f},
        {-0.5f,  0.5f, u0, v1, 0.0f, 1.0f},
    };

    for (const auto& c : corners) {
        SpriteVertex sv{};
        TransformPoint(m, c[0], c[1], sv.x, sv.y);
        sv.z = 0.0f;
        sv.u = c[2];
        sv.v = c[3];
        sv.r = color[0];
        sv.g = color[1];
        sv.b = color[2];
        sv.a = alpha;
        sv.shape = shape;
        sv.su = c[4];
        sv.sv = c[5];
        out.push_back(sv);
    }
}

void Renderer::DrawBatch(unsigned int textureId, const std::vector<SpriteVertex>& verts) {
    if (verts.empty()) {
        return;
    }

    const size_t quadCount = verts.size() / 4;
    EnsureIndexCapacity(quadCount);

    // Full re-specification per batch orphans the previous buffer store instead of stalling
    // on an in-flight draw. (Also our trimmed glad loader does not expose glBufferSubData.)
    glBindBuffer(GL_ARRAY_BUFFER, spriteVBO);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(verts.size() * sizeof(SpriteVertex)),
                 verts.data(),
                 GL_DYNAMIC_DRAW);

    glBindTexture(GL_TEXTURE_2D, textureId);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(quadCount * 6), GL_UNSIGNED_INT, nullptr);
}

void Renderer::InitGridBuffers() {
    const float v[] = {
        -0.5f, -0.5f, 0.0f, 0.0f, 0.0f,
         0.5f, -0.5f, 0.0f, 1.0f, 0.0f,
         0.5f,  0.5f, 0.0f, 1.0f, 1.0f,
        -0.5f,  0.5f, 0.0f, 0.0f, 1.0f
    };
    const unsigned int i[] = {0, 1, 2, 2, 3, 0};

    glGenVertexArrays(1, &gridVAO);
    glGenBuffers(1, &gridVBO);
    glGenBuffers(1, &gridEBO);
    glBindVertexArray(gridVAO);
    glBindBuffer(GL_ARRAY_BUFFER, gridVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gridEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(i), i, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);
}

void Renderer::InitInfiniteGrid() {
    unsigned int vs = CompileShader(GL_VERTEX_SHADER, gridVSrc, "GridVS");
    unsigned int fs = CompileShader(GL_FRAGMENT_SHADER, gridFSrc, "GridFS");
    gridProgram = LinkProgram(vs, fs, "GridProgram");
    if (gridProgram != 0) {
        gridViewLoc = glGetUniformLocation(gridProgram, "view");
        gridTransformLoc = glGetUniformLocation(gridProgram, "transform");
    }
}

void Renderer::InitVignetteShader() {
    unsigned int vs = CompileShader(GL_VERTEX_SHADER, vignetteVSrc, "VignetteVS");
    unsigned int fs = CompileShader(GL_FRAGMENT_SHADER, vignetteFSrc, "VignetteFS");
    vignetteProgram = LinkProgram(vs, fs, "VignetteProgram");
    if (vignetteProgram != 0) {
        vignetteStrengthLoc = glGetUniformLocation(vignetteProgram, "uStrength");
    }
}

void Renderer::DeleteLoadedTextures() {
    if (glad_glDeleteTextures && !textures.empty()) {
        std::vector<GLuint> ids;
        ids.reserve(textures.size());
        for (const auto& kv : textures) {
            if (kv.second != 0) {
                ids.push_back(kv.second);
            }
        }
        if (!ids.empty()) {
            glDeleteTextures(static_cast<GLsizei>(ids.size()), ids.data());
        }
    }
    textures.clear();
    textureInfos.clear();
    textureList.clear();
}

void Renderer::RefreshTextures() {
    if (!glInitialized) {
        return;
    }

    DeleteLoadedTextures();

    std::error_code ec;
    if (!fs::exists("assets", ec)) {
        fs::create_directory("assets", ec);
    }

    int loadedFromDisk = 0;
    std::vector<std::string> diskNames;

    if (fs::exists("assets", ec) && fs::is_directory("assets", ec)) {
        for (const auto& entry : fs::directory_iterator("assets", ec)) {
            if (ec) {
                break;
            }
            std::error_code entryEc;
            if (!entry.is_regular_file(entryEc)) {
                continue;
            }
            const std::string ext = ToLowerExt(entry.path());
            if (!IsSupportedImageExt(ext)) {
                continue;
            }

            const std::string path = entry.path().string();
            const std::string filename = entry.path().filename().string();
            int w = 0;
            int h = 0;
            unsigned int id = LoadTexture(path.c_str(), w, h);
            if (id != 0) {
                textures[filename] = id;
                textureInfos[filename] = TextureInfo{id, w, h, path};
                diskNames.push_back(filename);
                ++loadedFromDisk;
            }
        }
    }

    std::sort(diskNames.begin(), diskNames.end());

    // Default 1x1 white texture
    if (textures.find("default") == textures.end()) {
        unsigned int id = 0;
        glGenTextures(1, &id);
        const unsigned char white[4] = {255, 255, 255, 255};
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures["default"] = id;
        textureInfos["default"] = TextureInfo{id, 1, 1, ""};
    }

    textureList.reserve(diskNames.size() + 1);
    textureList.push_back("default");
    for (const auto& name : diskNames) {
        if (name != "default") {
            textureList.push_back(name);
        }
    }

    Logger::Info("Loaded " + std::to_string(loadedFromDisk) +
                 " texture(s) from assets/ (+ default white).", "Renderer");
}

unsigned int Renderer::LoadTexture(const char* path, int& outWidth, int& outHeight) {
    outWidth = 0;
    outHeight = 0;

    int w = 0;
    int h = 0;
    int channels = 0;
    stbi_set_flip_vertically_on_load(true);
    // Request 4 channels (RGBA) so every image (RGB/RGBA/grayscale, any width) is 4-byte row-aligned
    // and uploads cleanly with default GL_UNPACK_ALIGNMENT = 4.
    unsigned char* data = stbi_load(path, &w, &h, &channels, 4);
    if (!data) {
        Logger::Warn(std::string("Failed to load texture: ") + path, "Renderer");
        return 0;
    }

    unsigned int id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    stbi_image_free(data);

    outWidth = w;
    outHeight = h;
    return id;
}

unsigned int Renderer::GetTextureID(const std::string& name) const {
    auto it = textures.find(name);
    if (it != textures.end()) {
        return it->second;
    }
    auto defIt = textures.find("default");
    return (defIt != textures.end()) ? defIt->second : 0;
}

void Renderer::CreateTransform(float* m, float x, float y, float r, float sx, float sy) {
    const float c = std::cos(r);
    const float sn = std::sin(r);
    m[0] = c * sx;   m[4] = -sn * sy; m[8] = 0.0f;  m[12] = x;
    m[1] = sn * sx;  m[5] = c * sy;   m[9] = 0.0f;  m[13] = y;
    m[2] = 0.0f;     m[6] = 0.0f;     m[10] = 1.0f; m[14] = 0.0f;
    m[3] = 0.0f;     m[7] = 0.0f;     m[11] = 0.0f; m[15] = 1.0f;
}

void Renderer::CreateView(float* m, const Camera& c, float aspect) {
    const float safeZoom = std::max(c.zoom, 0.001f);
    m[0] = safeZoom / aspect; m[4] = 0.0f;     m[8] = 0.0f;  m[12] = -c.x * safeZoom / aspect;
    m[1] = 0.0f;              m[5] = safeZoom; m[9] = 0.0f;  m[13] = -c.y * safeZoom;
    m[2] = 0.0f;              m[6] = 0.0f;     m[10] = 1.0f; m[14] = 0.0f;
    m[3] = 0.0f;              m[7] = 0.0f;     m[11] = 0.0f; m[15] = 1.0f;
}

void Renderer::RenderToTarget(bool isGameView,
                              int targetWidth, int targetHeight,
                              const Registry& registry,
                              const std::vector<Particle>& particles,
                              const Camera& cam,
                              const SceneSettings& settings,
                              bool drawGrid,
                              const float* bgColorOverride) {
    if (!glInitialized || !fboSupported || targetWidth < 1 || targetHeight < 1) {
        return;
    }

    unsigned int& fbo      = isGameView ? gameFBO      : sceneFBO;
    unsigned int& colorTex = isGameView ? gameColorTex : sceneColorTex;
    int& curW              = isGameView ? gameWidth    : sceneWidth;
    int& curH              = isGameView ? gameHeight   : sceneHeight;

    if (!EnsureRenderTarget(fbo, colorTex, curW, curH, targetWidth, targetHeight)) {
        return;
    }

    gGL.bindFramebuffer(GL_FRAMEBUFFER, fbo);
    RenderSceneInternal(0, 0, curW, curH,
                        registry, particles, cam, settings,
                        drawGrid, bgColorOverride, /*preserveAlpha=*/true);
    gGL.bindFramebuffer(GL_FRAMEBUFFER, 0);
    // Restore standard blend state for Dear ImGui and subsequent backbuffer draws.
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::Render(const Registry& registry,
                      const std::vector<Particle>& particles,
                      const Camera& cam,
                      const ViewportRect& viewport,
                      int windowHeight,
                      const SceneSettings& settings) {
    if (!glInitialized) {
        return;
    }

    if (fboSupported && gGL.bindFramebuffer) {
        gGL.bindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    if (viewport.width < 1.0f || viewport.height < 1.0f) {
        stats = RenderStats{};
        if (gGL.disable) {
            gGL.disable(GL_SCISSOR_TEST);
        }
        glClearColor(settings.bgColor[0], settings.bgColor[1], settings.bgColor[2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }

    const int glX = static_cast<int>(viewport.x);
    const int glY = static_cast<int>(windowHeight - viewport.y - viewport.height);
    const int glW = static_cast<int>(viewport.width);
    const int glH = static_cast<int>(viewport.height);

    RenderSceneInternal(glX, glY, glW, glH,
                        registry, particles, cam, settings,
                        settings.showGrid, nullptr, /*preserveAlpha=*/false);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::RenderSceneInternal(int vpX, int vpY, int vpW, int vpH,
                                   const Registry& registry,
                                   const std::vector<Particle>& particles,
                                   const Camera& cam,
                                   const SceneSettings& settings,
                                   bool drawGrid,
                                   const float* bgColorOverride,
                                   bool preserveAlpha) {
    stats = RenderStats{};
    if (vpW < 1 || vpH < 1) {
        return;
    }

    if (gGL.disable) {
        gGL.disable(GL_SCISSOR_TEST);
    }

    const float bgR = bgColorOverride ? bgColorOverride[0] : settings.bgColor[0];
    const float bgG = bgColorOverride ? bgColorOverride[1] : settings.bgColor[1];
    const float bgB = bgColorOverride ? bgColorOverride[2] : settings.bgColor[2];

    glClearColor(bgR, bgG, bgB, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(vpX, vpY, vpW, vpH);

    glEnable(GL_BLEND);
    SetBlendMode(/*additive=*/false, preserveAlpha);
    if (glad_glActiveTexture) {
        glActiveTexture(GL_TEXTURE0);
    }

    const float aspect = static_cast<float>(vpW) / static_cast<float>(vpH);
    const float safeZoom = std::max(cam.zoom, 0.001f);
    float vm[16];
    CreateView(vm, cam, aspect);

    // 1. Infinite Grid Pass
    if (drawGrid && gridProgram != 0) {
        glUseProgram(gridProgram);
        glUniformMatrix4fv(gridViewLoc, 1, GL_FALSE, vm);
        float gridTransform[16];
        const float gridW = std::max(4.0f, 4.0f * aspect) / safeZoom;
        const float gridH = 4.0f / safeZoom;
        CreateTransform(gridTransform, cam.x, cam.y, 0.0f, gridW, gridH);
        glUniformMatrix4fv(gridTransformLoc, 1, GL_FALSE, gridTransform);

        glBindVertexArray(gridVAO);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
        stats.drawCalls++;
    }

    if (shaderProgram == 0) {
        return;
    }

    // 2. Gather up to 32 active Light2D components using parent-child world transforms
    activeLights.clear();
    const auto& lightIds = registry.lights.Ids();
    for (EntityID id : lightIds) {
        if (static_cast<int>(activeLights.size()) >= kMaxLights) {
            break;
        }
        if (!registry.ActiveInHierarchy(id)) {
            continue;
        }
        const Light2D& light = registry.lights.Get(id);
        if (!light.enabled) {
            continue;
        }
        const Transform wt = registry.GetWorldTransform(id);
        ActiveLight al;
        al.x = wt.x;
        al.y = wt.y;
        al.radius = std::max(light.radius, 0.001f);
        al.falloff = std::max(light.falloff, 0.05f);
        al.r = light.color[0];
        al.g = light.color[1];
        al.b = light.color[2];
        al.intensity = std::max(light.intensity, 0.0f);
        al.castGlow = light.castGlow;
        activeLights.push_back(al);
    }
    stats.lightCount = static_cast<int>(activeLights.size());

    // 3. Collect renderable Sprites and Tilemap2D cells using ActiveInHierarchy + GetWorldTransform
    const unsigned int defaultTid = GetTextureID("default");
    renderItems.clear();

    const auto& allEntities = registry.Entities();
    for (EntityID id : allEntities) {
        if (!registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) {
            continue;
        }

        const bool hasSprite = registry.sprites.Has(id);
        const bool hasTilemap = registry.tilemaps.Has(id);
        if (!hasSprite && !hasTilemap) {
            continue;
        }

        const Transform worldT = registry.GetWorldTransform(id);
        bool contributed = false;

        if (hasSprite) {
            const Sprite& s = registry.sprites.Get(id);
            auto texIt = textures.find(s.textureName);
            const unsigned int tid = (texIt != textures.end()) ? texIt->second : defaultTid;

            RenderItem item;
            item.layer = s.layer;
            item.textureId = tid;
            item.worldTransform = worldT;
            item.color[0] = s.color[0];
            item.color[1] = s.color[1];
            item.color[2] = s.color[2];
            item.alpha = std::clamp(s.alpha, 0.0f, 1.0f);
            item.flipX = s.flipX;
            item.flipY = s.flipY;
            item.shape = static_cast<float>(static_cast<int>(s.shape));
            item.gridCols = std::max(1, s.gridCols);
            item.gridRows = std::max(1, s.gridRows);
            item.frameIndex = s.frameIndex;
            item.isTile = false;
            renderItems.push_back(item);
            contributed = true;
        }

        if (hasTilemap) {
            const Tilemap2D& tm = registry.tilemaps.Get(id);
            if (!tm.tiles.empty()) {
                const float cosR = std::cos(worldT.rotation);
                const float sinR = std::sin(worldT.rotation);

                for (const TileCell& cell : tm.tiles) {
                    const float lx = tm.CellCenterX(cell.gx) * worldT.sx;
                    const float ly = tm.CellCenterY(cell.gy) * worldT.sy;

                    Transform tileWorld;
                    tileWorld.x = worldT.x + (cosR * lx - sinR * ly);
                    tileWorld.y = worldT.y + (sinR * lx + cosR * ly);
                    tileWorld.rotation = worldT.rotation;
                    tileWorld.sx = worldT.sx * tm.cellWidth;
                    tileWorld.sy = worldT.sy * tm.cellHeight;

                    auto texIt = textures.find(cell.textureName);
                    const unsigned int tid = (texIt != textures.end()) ? texIt->second : defaultTid;

                    RenderItem item;
                    item.layer = tm.layer;
                    item.textureId = tid;
                    item.worldTransform = tileWorld;
                    item.color[0] = cell.color[0];
                    item.color[1] = cell.color[1];
                    item.color[2] = cell.color[2];
                    item.alpha = 1.0f;
                    item.flipX = false;
                    item.flipY = false;
                    item.shape = static_cast<float>(static_cast<int>(cell.shape));
                    item.gridCols = 1;
                    item.gridRows = 1;
                    item.frameIndex = 0;
                    item.isTile = true;
                    renderItems.push_back(item);
                }
                contributed = true;
            }
        }

        if (contributed) {
            stats.visibleEntities++;
        }
    }

    // Stable-sort all sprite + tile items by Z-layer ascending (preserves creation order within layer)
    std::stable_sort(renderItems.begin(), renderItems.end(),
                     [](const RenderItem& a, const RenderItem& b) {
                         return a.layer < b.layer;
                     });

    // 4. Bind sprite pipeline and upload view + 2D dynamic lighting uniforms
    glUseProgram(shaderProgram);
    glUniformMatrix4fv(viewLoc, 1, GL_FALSE, vm);

    const bool lightingOn = settings.lighting.enabled;
    if (lightEnabledLoc >= 0) {
        glUniform1i(lightEnabledLoc, lightingOn ? 1 : 0);
    }
    if (ambientColorLoc >= 0) {
        glUniform3f(ambientColorLoc,
                    settings.lighting.ambientColor[0],
                    settings.lighting.ambientColor[1],
                    settings.lighting.ambientColor[2]);
    }
    if (ambientIntensityLoc >= 0) {
        glUniform1f(ambientIntensityLoc, settings.lighting.ambientIntensity);
    }

    const int uploadLightCount = (lightingOn && gGL.uniform4fv) ? static_cast<int>(activeLights.size()) : 0;
    if (lightCountLoc >= 0) {
        glUniform1i(lightCountLoc, uploadLightCount);
    }
    if (uploadLightCount > 0) {
        float posRadData[kMaxLights * 4];
        float colIntData[kMaxLights * 4];
        for (int i = 0; i < uploadLightCount; ++i) {
            const ActiveLight& l = activeLights[static_cast<size_t>(i)];
            posRadData[i * 4 + 0] = l.x;
            posRadData[i * 4 + 1] = l.y;
            posRadData[i * 4 + 2] = l.radius;
            posRadData[i * 4 + 3] = l.falloff;

            colIntData[i * 4 + 0] = l.r;
            colIntData[i * 4 + 1] = l.g;
            colIntData[i * 4 + 2] = l.b;
            colIntData[i * 4 + 3] = l.intensity;
        }
        if (lightPosRadLoc >= 0) {
            gGL.uniform4fv(lightPosRadLoc, uploadLightCount, posRadData);
        }
        if (lightColIntLoc >= 0) {
            gGL.uniform4fv(lightColIntLoc, uploadLightCount, colIntData);
        }
    }

    glBindVertexArray(VAO);

    // 5. Z-Layer Sorted Consecutive Texture Batching (Sprites + Tilemaps)
    batchScratch.clear();
    unsigned int currentTid = 0;
    bool hasActiveBatch = false;

    for (const RenderItem& item : renderItems) {
        if (hasActiveBatch && item.textureId != currentTid) {
            DrawBatch(currentTid, batchScratch);
            stats.drawCalls++;
            stats.textureBatches++;
            batchScratch.clear();
        }

        currentTid = item.textureId;
        hasActiveBatch = true;

        float tm[16];
        CreateTransform(tm,
                        item.worldTransform.x,
                        item.worldTransform.y,
                        item.worldTransform.rotation,
                        item.worldTransform.sx,
                        item.worldTransform.sy);
        AppendQuad(batchScratch,
                   tm,
                   item.color,
                   item.alpha,
                   item.flipX,
                   item.flipY,
                   item.shape,
                   item.gridCols,
                   item.gridRows,
                   item.frameIndex);

        if (item.isTile) {
            stats.tileQuads++;
        } else {
            stats.entityQuads++;
        }
    }

    if (hasActiveBatch && !batchScratch.empty()) {
        DrawBatch(currentTid, batchScratch);
        stats.drawCalls++;
        stats.textureBatches++;
        batchScratch.clear();
    }

    // 6. Additive Light Halo Pass (after entities, before particles)
    if (lightingOn && !activeLights.empty()) {
        batchScratch.clear();
        const float glowShape = static_cast<float>(static_cast<int>(SpriteShape::SoftGlow));
        for (const ActiveLight& l : activeLights) {
            if (!l.castGlow || l.radius <= 0.001f || l.intensity <= 0.001f) {
                continue;
            }
            const float haloSize = l.radius * 1.15f;
            const float haloAlpha = std::clamp(0.18f * l.intensity, 0.0f, 0.45f);
            const float col[3] = {l.r, l.g, l.b};
            float tm[16];
            CreateTransform(tm, l.x, l.y, 0.0f, haloSize, haloSize);
            AppendQuad(batchScratch, tm, col, haloAlpha, false, false, glowShape);
        }
        if (!batchScratch.empty()) {
            SetBlendMode(/*additive=*/true, preserveAlpha);
            DrawBatch(defaultTid, batchScratch);
            SetBlendMode(/*additive=*/false, preserveAlpha);
            stats.drawCalls++;
            stats.textureBatches++;
            batchScratch.clear();
        }
    }

    // 7. Particles Pass (always uses default white texture + self-illuminated SoftGlow SDF)
    if (!particles.empty()) {
        batchScratch.clear();
        batchScratch.reserve(particles.size() * 4);
        const float glowShape = static_cast<float>(static_cast<int>(SpriteShape::SoftGlow));

        for (const auto& p : particles) {
            const float sz = (p.size > 0.0f) ? p.size : 0.04f;
            const float alpha = std::clamp(
                p.maxLife > 0.0001f ? (p.life / p.maxLife) : p.life,
                0.0f,
                1.0f);
            float tm[16];
            CreateTransform(tm, p.x, p.y, 0.0f, sz, sz);
            AppendQuad(batchScratch, tm, p.color, alpha, false, false, glowShape);
            stats.particleQuads++;
        }

        if (!batchScratch.empty()) {
            DrawBatch(defaultTid, batchScratch);
            stats.drawCalls++;
            stats.textureBatches++;
        }
    }

    // 8. Optional Post-FX Vignette Pass
    if (settings.lighting.vignette &&
        settings.lighting.vignetteStrength > 0.001f &&
        vignetteProgram != 0) {
        glUseProgram(vignetteProgram);
        if (vignetteStrengthLoc >= 0) {
            glUniform1f(vignetteStrengthLoc, settings.lighting.vignetteStrength);
        }
        glBindVertexArray(gridVAO);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
        stats.drawCalls++;
    }

    glBindVertexArray(0);
}
