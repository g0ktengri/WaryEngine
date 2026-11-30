#include "SceneSerializer.h"
#include "Logger.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string Trim(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string ToLowerExt(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return ext;
}

bool HasWaryExtension(const fs::path& p) {
    return ToLowerExt(p) == ".wary";
}

bool HasPrefabExtension(const fs::path& p) {
    const std::string ext = ToLowerExt(p);
    return ext == ".wprefab" || ext == ".prefab";
}

// Single-line safe string escaping (handles newlines, tabs, backslashes) for script/UI text inside std::quoted.
std::string EscapeForLine(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 8);
    for (char c : raw) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string UnescapeFromLine(const std::string& escaped) {
    std::string out;
    out.reserve(escaped.size());
    for (std::size_t i = 0; i < escaped.size(); ++i) {
        if (escaped[i] == '\\' && i + 1 < escaped.size()) {
            const char next = escaped[++i];
            switch (next) {
                case '\\': out.push_back('\\'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                default:   out.push_back(next); break;
            }
        } else {
            out.push_back(escaped[i]);
        }
    }
    return out;
}

SpriteShape ParseSpriteShape(int v) {
    if (v >= 0 && v <= static_cast<int>(SpriteShape::SoftGlow)) {
        return static_cast<SpriteShape>(v);
    }
    return SpriteShape::Quad;
}

EntityRole ParseEntityRole(int v) {
    if (v >= 0 && v <= static_cast<int>(EntityRole::BouncePad)) {
        return static_cast<EntityRole>(v);
    }
    return EntityRole::None;
}

BodyType ParseBodyType(int v) {
    if (v >= 0 && v <= static_cast<int>(BodyType::Static)) {
        return static_cast<BodyType>(v);
    }
    return BodyType::Dynamic;
}

ColliderShape ParseColliderShape(int v) {
    if (v >= 0 && v <= static_cast<int>(ColliderShape::Circle)) {
        return static_cast<ColliderShape>(v);
    }
    return ColliderShape::Box;
}

AnimProperty ParseAnimProperty(int v) {
    if (v >= 0 && v <= static_cast<int>(AnimProperty::Alpha)) {
        return static_cast<AnimProperty>(v);
    }
    return AnimProperty::PosY;
}

UIKind ParseUIKind(int v) {
    if (v >= 0 && v <= static_cast<int>(UIKind::ProgressBar)) {
        return static_cast<UIKind>(v);
    }
    return UIKind::Text;
}

UIAnchor ParseUIAnchor(int v) {
    if (v >= 0 && v <= static_cast<int>(UIAnchor::BottomRight)) {
        return static_cast<UIAnchor>(v);
    }
    return UIAnchor::TopLeft;
}

ThemeAccent ParseThemeAccent(int v) {
    if (v >= 0 && v <= static_cast<int>(ThemeAccent::Amber)) {
        return static_cast<ThemeAccent>(v);
    }
    return ThemeAccent::Crimson;
}

GameAspect ParseGameAspect(int v) {
    if (v >= 0 && v <= static_cast<int>(GameAspect::Aspect9x16)) {
        return static_cast<GameAspect>(v);
    }
    return GameAspect::Free;
}

struct LegacyV1Record {
    std::string name;
    Transform t;
    Sprite s;
    Physics p;
};

bool ParseLegacyV1(std::istream& in, Registry& registry) {
    std::vector<LegacyV1Record> records;
    std::string line;
    while (std::getline(in, line)) {
        const std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }
        std::istringstream iss(trimmed);
        LegacyV1Record rec;
        int hasGrav = 0;
        int isStat = 0;
        if (iss >> std::quoted(rec.name)
                >> rec.t.x >> rec.t.y >> rec.t.rotation >> rec.t.sx >> rec.t.sy
                >> rec.s.color[0] >> rec.s.color[1] >> rec.s.color[2]
                >> hasGrav >> isStat >> std::quoted(rec.s.textureName)) {
            rec.p.hasGravity = (hasGrav != 0);
            rec.p.isStatic = (isStat != 0);
            rec.p.bodyType = rec.p.isStatic ? BodyType::Static : BodyType::Dynamic;
            rec.p.vy = 0.0f;
            records.push_back(std::move(rec));
        }
    }

    if (records.empty()) {
        return false;
    }

    registry.Clear();
    for (const auto& rec : records) {
        EntityID id = registry.Create(rec.name);
        registry.transforms.Add(id, rec.t);
        registry.sprites.Add(id, rec.s);
        registry.physics.Add(id, rec.p);
    }
    return true;
}

void WriteEntityBlock(std::ostream& f, const Registry& registry, EntityID id, int parentIndex, bool zeroRootPos) {
    f << "ENTITY "
      << std::quoted(registry.Name(id)) << " "
      << (registry.Active(id) ? 1 : 0) << " "
      << parentIndex << " "
      << (registry.Locked(id) ? 1 : 0) << " "
      << std::quoted(registry.Tag(id)) << " "
      << registry.Layer(id) << " "
      << std::quoted(registry.PrefabSource(id)) << "\n";

    if (registry.transforms.Has(id)) {
        Transform t = registry.transforms.Get(id);
        if (zeroRootPos) {
            t.x = 0.0f;
            t.y = 0.0f;
        }
        f << "  TRANSFORM " << t.x << " " << t.y << " " << t.rotation << " " << t.sx << " " << t.sy << "\n";
    }
    if (registry.sprites.Has(id)) {
        const Sprite& s = registry.sprites.Get(id);
        f << "  SPRITE "
          << s.color[0] << " " << s.color[1] << " " << s.color[2] << " "
          << s.alpha << " " << s.layer << " "
          << (s.flipX ? 1 : 0) << " " << (s.flipY ? 1 : 0) << " "
          << static_cast<int>(s.shape) << " "
          << std::quoted(s.textureName) << " "
          << s.gridCols << " " << s.gridRows << " " << s.frameIndex << "\n";
    }
    if (registry.physics.Has(id)) {
        const Physics& p = registry.physics.Get(id);
        const BodyType bt = (p.isStatic && p.bodyType == BodyType::Dynamic) ? BodyType::Static : p.bodyType;
        const bool effStatic = (p.isStatic || bt == BodyType::Static);
        f << "  PHYSICS "
          << (p.hasGravity ? 1 : 0) << " "
          << (effStatic ? 1 : 0) << " "
          << p.vx << " " << p.vy << " "
          << (p.isTrigger ? 1 : 0) << " "
          << p.restitution << " " << p.friction << " " << p.gravityScale << " "
          << static_cast<int>(bt) << " "
          << static_cast<int>(p.colliderShape) << " "
          << p.colliderOffsetX << " " << p.colliderOffsetY << " "
          << p.colliderSizeScaleX << " " << p.colliderSizeScaleY << " "
          << p.mass << " " << p.linearDrag << " " << p.angularVelocity << " "
          << (p.freezeRotation ? 1 : 0) << "\n";
    }
    if (registry.emitters.Has(id)) {
        const ParticleEmitter& em = registry.emitters.Get(id);
        f << "  EMITTER "
          << (em.enabled ? 1 : 0) << " "
          << em.rate << " "
          << em.speedMin << " " << em.speedMax << " "
          << em.angleMin << " " << em.angleMax << " "
          << em.lifeMin << " " << em.lifeMax << " "
          << em.sizeStart << " " << em.sizeEnd << " "
          << em.gravity << " "
          << em.colorStart[0] << " " << em.colorStart[1] << " " << em.colorStart[2] << " "
          << em.colorEnd[0] << " " << em.colorEnd[1] << " " << em.colorEnd[2] << " "
          << em.emitShape << " " << em.shapeRadius << "\n";
    }
    if (registry.gameplay.Has(id)) {
        Gameplay g = registry.gameplay.Get(id);
        if (zeroRootPos) {
            g.originX = 0.0f;
            g.originY = 0.0f;
        }
        f << "  GAMEPLAY "
          << static_cast<int>(g.role) << " "
          << g.moveSpeed << " " << g.jumpForce << " "
          << g.patrolDistance << " " << g.patrolSpeed << " " << g.patrolAxis << " "
          << g.bounceForce << " "
          << g.originX << " " << g.originY << " " << g.phase << "\n";
    }
    if (registry.cameras.Has(id)) {
        const Camera2D& c = registry.cameras.Get(id);
        f << "  CAMERA2D "
          << (c.isPrimary ? 1 : 0) << " "
          << c.orthoSize << " " << c.zoom << " "
          << c.bgColor[0] << " " << c.bgColor[1] << " " << c.bgColor[2] << " "
          << (c.followPlayer ? 1 : 0) << " " << c.followSmooth << " "
          << c.deadzoneX << " " << c.deadzoneY << "\n";
    }
    if (registry.lights.Has(id)) {
        const Light2D& l = registry.lights.Get(id);
        f << "  LIGHT2D "
          << (l.enabled ? 1 : 0) << " "
          << l.color[0] << " " << l.color[1] << " " << l.color[2] << " "
          << l.intensity << " " << l.radius << " " << l.falloff << " "
          << (l.castGlow ? 1 : 0) << "\n";
    }
    if (registry.audioSources.Has(id)) {
        const AudioSource& a = registry.audioSources.Get(id);
        f << "  AUDIO "
          << std::quoted(a.clipName) << " "
          << a.volume << " " << a.pitch << " "
          << (a.loop ? 1 : 0) << " " << (a.playOnAwake ? 1 : 0) << " "
          << (a.spatial ? 1 : 0) << " " << a.maxDistance << "\n";
    }
    if (registry.animators.Has(id)) {
        const Animator2D& an = registry.animators.Get(id);
        f << "  ANIMATOR "
          << (an.playing ? 1 : 0) << " " << (an.loop ? 1 : 0) << " "
          << an.duration << " " << an.speed << " "
          << (an.animateSpriteSheet ? 1 : 0) << " "
          << an.startFrame << " " << an.endFrame << " " << an.spriteFps << "\n";
        for (const AnimKeyframe& kf : an.keyframes) {
            f << "    ANIM_KEY " << kf.time << " " << static_cast<int>(kf.prop) << " "
              << kf.value << " " << (kf.easeInOut ? 1 : 0) << "\n";
        }
    }
    if (registry.tilemaps.Has(id)) {
        const Tilemap2D& tm = registry.tilemaps.Get(id);
        f << "  TILEMAP " << tm.cellWidth << " " << tm.cellHeight << " " << tm.layer << "\n";
        for (const TileCell& tile : tm.tiles) {
            f << "    TILE " << tile.gx << " " << tile.gy << " "
              << tile.color[0] << " " << tile.color[1] << " " << tile.color[2] << " "
              << static_cast<int>(tile.shape) << " "
              << std::quoted(tile.textureName) << " "
              << (tile.solid ? 1 : 0) << "\n";
        }
    }
    if (registry.scripts.Has(id)) {
        const ScriptComponent& sc = registry.scripts.Get(id);
        f << "  SCRIPT "
          << (sc.enabled ? 1 : 0) << " "
          << std::quoted(sc.scriptName) << " "
          << sc.varA << " " << sc.varB << " "
          << std::quoted(EscapeForLine(sc.sourceCode)) << "\n";
    }
    if (registry.uiElements.Has(id)) {
        const UIElement& ui = registry.uiElements.Get(id);
        f << "  UIELEMENT "
          << static_cast<int>(ui.kind) << " " << static_cast<int>(ui.anchor) << " "
          << ui.offsetX << " " << ui.offsetY << " " << ui.width << " " << ui.height << " "
          << std::quoted(EscapeForLine(ui.text)) << " "
          << ui.color[0] << " " << ui.color[1] << " " << ui.color[2] << " " << ui.color[3] << " "
          << ui.bgColor[0] << " " << ui.bgColor[1] << " " << ui.bgColor[2] << " " << ui.bgColor[3] << " "
          << ui.value << " "
          << (ui.bindToScore ? 1 : 0) << " "
          << (ui.bindToCoins ? 1 : 0) << " "
          << (ui.bindToTimer ? 1 : 0) << "\n";
    }
    f << "END_ENTITY\n";
}

// Parses V2/V3/Prefab entity + optional scene header records from stream into registry.
// Appends entities to registry without clearing; returns newly created EntityIDs in order.
std::vector<EntityID> ParseStructuredStream(std::istream& in, Registry& registry, Camera* cam, SceneSettings* settings) {
    std::vector<EntityID> createdIds;
    std::vector<int> parentIndices;

    EntityID current = kNullEntity;
    std::string line;

    while (std::getline(in, line)) {
        const std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }

        std::istringstream iss(trimmed);
        std::string tag;
        iss >> tag;

        if (tag == "CAMERA" && cam != nullptr) {
            float x = cam->x, y = cam->y, zoom = cam->zoom, smooth = cam->followSmooth;
            int follow = cam->followPlayer ? 1 : 0;
            if (iss >> x >> y >> zoom >> follow >> smooth) {
                cam->x = x;
                cam->y = y;
                cam->zoom = std::max(0.05f, zoom);
                cam->followPlayer = (follow != 0);
                cam->followSmooth = std::max(0.1f, smooth);
            }
        } else if (tag == "SETTINGS" && settings != nullptr) {
            int showGrid = 1, snapEnabled = 0, showColliders = 0, showVelocities = 0;
            float snapSize = 0.25f, rotateSnapDeg = 15.0f, gravity = -12.0f;
            float bgR = 0.09f, bgG = 0.095f, bgB = 0.115f;
            if (iss >> showGrid >> snapEnabled >> snapSize >> rotateSnapDeg
                    >> showColliders >> showVelocities >> gravity >> bgR >> bgG >> bgB) {
                settings->showGrid = (showGrid != 0);
                settings->snapEnabled = (snapEnabled != 0);
                settings->snapSize = std::max(0.01f, snapSize);
                settings->rotateSnapDeg = std::max(1.0f, rotateSnapDeg);
                settings->showColliders = (showColliders != 0);
                settings->showVelocities = (showVelocities != 0);
                settings->gravity = gravity;
                settings->bgColor[0] = bgR;
                settings->bgColor[1] = bgG;
                settings->bgColor[2] = bgB;

                int showLights = 1, showFrustums = 1, localGizmo = 0;
                int accentInt = 0, aspectInt = 0, maxPlay = 0, clearCon = 0;
                if (iss >> showLights >> showFrustums >> localGizmo
                        >> accentInt >> aspectInt >> maxPlay >> clearCon) {
                    settings->showLights = (showLights != 0);
                    settings->showCameraFrustums = (showFrustums != 0);
                    settings->localGizmoSpace = (localGizmo != 0);
                    settings->themeAccent = ParseThemeAccent(accentInt);
                    settings->gameAspect = ParseGameAspect(aspectInt);
                    settings->maximizeOnPlay = (maxPlay != 0);
                    settings->clearConsoleOnPlay = (clearCon != 0);
                }
            }
        } else if (tag == "LIGHTING" && settings != nullptr) {
            int enabled = 1, vignette = 1;
            float r = 0.42f, g = 0.45f, b = 0.56f, intensity = 0.65f, vigStr = 0.25f;
            if (iss >> enabled >> r >> g >> b >> intensity >> vignette >> vigStr) {
                settings->lighting.enabled = (enabled != 0);
                settings->lighting.ambientColor[0] = r;
                settings->lighting.ambientColor[1] = g;
                settings->lighting.ambientColor[2] = b;
                settings->lighting.ambientIntensity = intensity;
                settings->lighting.vignette = (vignette != 0);
                settings->lighting.vignetteStrength = vigStr;
            }
        } else if (tag == "LAYER_NAMES" && settings != nullptr) {
            for (int i = 0; i < LayerMatrix::kLayerCount; ++i) {
                std::string lname;
                if (iss >> std::quoted(lname)) {
                    settings->layerMatrix.names[i] = lname;
                }
            }
        } else if (tag == "LAYER_ROW" && settings != nullptr) {
            int row = -1;
            if (iss >> row && row >= 0 && row < LayerMatrix::kLayerCount) {
                for (int col = 0; col < LayerMatrix::kLayerCount; ++col) {
                    int val = 1;
                    if (iss >> val) {
                        settings->layerMatrix.matrix[row][col] = (val != 0);
                    }
                }
            }
        } else if (tag == "TAGS" && settings != nullptr) {
            int count = 0;
            if (iss >> count && count > 0) {
                std::vector<std::string> loadedTags;
                loadedTags.reserve(static_cast<std::size_t>(count));
                for (int i = 0; i < count; ++i) {
                    std::string tname;
                    if (iss >> std::quoted(tname)) {
                        loadedTags.push_back(tname);
                    }
                }
                if (!loadedTags.empty()) {
                    settings->tags = std::move(loadedTags);
                }
            }
        } else if (tag == "ENTITY") {
            std::string name;
            int activeInt = 1;
            int parentIdx = -1;
            int lockedInt = 0;
            std::string entityTag = "Untagged";
            int layer = 0;
            std::string prefabSrc;
            if (iss >> std::quoted(name)) {
                iss >> activeInt;
                if (iss >> parentIdx >> lockedInt >> std::quoted(entityTag) >> layer >> std::quoted(prefabSrc)) {
                    // V3 extended entity metadata
                }
                current = registry.Create(name);
                registry.Active(current) = (activeInt != 0);
                registry.Locked(current) = (lockedInt != 0);
                registry.Tag(current) = entityTag.empty() ? "Untagged" : entityTag;
                registry.Layer(current) = std::clamp(layer, 0, LayerMatrix::kLayerCount - 1);
                registry.PrefabSource(current) = prefabSrc;

                createdIds.push_back(current);
                parentIndices.push_back(parentIdx);
            }
        } else if (tag == "END_ENTITY") {
            current = kNullEntity;
        } else if (tag == "TRANSFORM" && current != kNullEntity) {
            Transform t;
            if (iss >> t.x >> t.y >> t.rotation >> t.sx >> t.sy) {
                registry.transforms.Add(current, t);
            }
        } else if (tag == "SPRITE" && current != kNullEntity) {
            Sprite s;
            int flipX = 0, flipY = 0, shapeInt = 0;
            if (iss >> s.color[0] >> s.color[1] >> s.color[2]
                    >> s.alpha >> s.layer >> flipX >> flipY >> shapeInt
                    >> std::quoted(s.textureName)) {
                s.flipX = (flipX != 0);
                s.flipY = (flipY != 0);
                s.shape = ParseSpriteShape(shapeInt);
                int cols = 1, rows = 1, frame = 0;
                if (iss >> cols >> rows >> frame) {
                    s.gridCols = std::max(1, cols);
                    s.gridRows = std::max(1, rows);
                    s.frameIndex = std::max(0, frame);
                }
                registry.sprites.Add(current, s);
            }
        } else if (tag == "PHYSICS" && current != kNullEntity) {
            Physics p;
            int hasGrav = 0, isStat = 0, isTrig = 0;
            if (iss >> hasGrav >> isStat >> p.vx >> p.vy >> isTrig
                    >> p.restitution >> p.friction >> p.gravityScale) {
                p.hasGravity = (hasGrav != 0);
                p.isStatic = (isStat != 0);
                p.isTrigger = (isTrig != 0);
                p.bodyType = p.isStatic ? BodyType::Static : BodyType::Dynamic;

                int btInt = static_cast<int>(p.bodyType);
                int colShapeInt = 0;
                int freezeRotInt = 1;
                if (iss >> btInt >> colShapeInt
                        >> p.colliderOffsetX >> p.colliderOffsetY
                        >> p.colliderSizeScaleX >> p.colliderSizeScaleY
                        >> p.mass >> p.linearDrag >> p.angularVelocity >> freezeRotInt) {
                    p.bodyType = ParseBodyType(btInt);
                    p.colliderShape = ParseColliderShape(colShapeInt);
                    p.freezeRotation = (freezeRotInt != 0);
                    if (p.bodyType == BodyType::Static) {
                        p.isStatic = true;
                    } else if (p.isStatic && p.bodyType == BodyType::Dynamic) {
                        p.bodyType = BodyType::Static;
                    }
                }
                registry.physics.Add(current, p);
            }
        } else if (tag == "EMITTER" && current != kNullEntity) {
            ParticleEmitter em;
            int enabledInt = 1;
            if (iss >> enabledInt >> em.rate
                    >> em.speedMin >> em.speedMax
                    >> em.angleMin >> em.angleMax
                    >> em.lifeMin >> em.lifeMax
                    >> em.sizeStart >> em.sizeEnd >> em.gravity
                    >> em.colorStart[0] >> em.colorStart[1] >> em.colorStart[2]
                    >> em.colorEnd[0] >> em.colorEnd[1] >> em.colorEnd[2]) {
                em.enabled = (enabledInt != 0);
                int shape = 0;
                float radius = 0.15f;
                if (iss >> shape >> radius) {
                    em.emitShape = std::clamp(shape, 0, 2);
                    em.shapeRadius = std::max(0.0f, radius);
                }
                registry.emitters.Add(current, em);
            }
        } else if (tag == "GAMEPLAY" && current != kNullEntity) {
            Gameplay g;
            int roleInt = 0;
            if (iss >> roleInt >> g.moveSpeed >> g.jumpForce
                    >> g.patrolDistance >> g.patrolSpeed >> g.patrolAxis
                    >> g.bounceForce >> g.originX >> g.originY >> g.phase) {
                g.role = ParseEntityRole(roleInt);
                registry.gameplay.Add(current, g);
            }
        } else if (tag == "CAMERA2D" && current != kNullEntity) {
            Camera2D c;
            int isPrim = 1, follow = 1;
            if (iss >> isPrim >> c.orthoSize >> c.zoom
                    >> c.bgColor[0] >> c.bgColor[1] >> c.bgColor[2]
                    >> follow >> c.followSmooth >> c.deadzoneX >> c.deadzoneY) {
                c.isPrimary = (isPrim != 0);
                c.zoom = std::max(0.05f, c.zoom);
                c.followPlayer = (follow != 0);
                c.followSmooth = std::max(0.1f, c.followSmooth);
                registry.cameras.Add(current, c);
            }
        } else if (tag == "LIGHT2D" && current != kNullEntity) {
            Light2D l;
            int enabledInt = 1, glowInt = 1;
            if (iss >> enabledInt >> l.color[0] >> l.color[1] >> l.color[2]
                    >> l.intensity >> l.radius >> l.falloff >> glowInt) {
                l.enabled = (enabledInt != 0);
                l.castGlow = (glowInt != 0);
                registry.lights.Add(current, l);
            }
        } else if (tag == "AUDIO" && current != kNullEntity) {
            AudioSource a;
            int loopInt = 0, awakeInt = 0, spatialInt = 0;
            if (iss >> std::quoted(a.clipName) >> a.volume >> a.pitch
                    >> loopInt >> awakeInt >> spatialInt >> a.maxDistance) {
                a.loop = (loopInt != 0);
                a.playOnAwake = (awakeInt != 0);
                a.spatial = (spatialInt != 0);
                registry.audioSources.Add(current, a);
            }
        } else if (tag == "ANIMATOR" && current != kNullEntity) {
            Animator2D an;
            int playInt = 1, loopInt = 1, sheetInt = 0;
            if (iss >> playInt >> loopInt >> an.duration >> an.speed
                    >> sheetInt >> an.startFrame >> an.endFrame >> an.spriteFps) {
                an.playing = (playInt != 0);
                an.loop = (loopInt != 0);
                an.animateSpriteSheet = (sheetInt != 0);
                registry.animators.Add(current, an);
            }
        } else if (tag == "ANIM_KEY" && current != kNullEntity) {
            if (!registry.animators.Has(current)) {
                registry.animators.Add(current, Animator2D{});
            }
            AnimKeyframe kf;
            int propInt = 1, easeInt = 1;
            if (iss >> kf.time >> propInt >> kf.value >> easeInt) {
                kf.prop = ParseAnimProperty(propInt);
                kf.easeInOut = (easeInt != 0);
                registry.animators.Get(current).keyframes.push_back(kf);
            }
        } else if (tag == "TILEMAP" && current != kNullEntity) {
            Tilemap2D tm;
            if (iss >> tm.cellWidth >> tm.cellHeight >> tm.layer) {
                tm.cellWidth = std::max(0.05f, tm.cellWidth);
                tm.cellHeight = std::max(0.05f, tm.cellHeight);
                registry.tilemaps.Add(current, tm);
            }
        } else if (tag == "TILE" && current != kNullEntity) {
            if (!registry.tilemaps.Has(current)) {
                registry.tilemaps.Add(current, Tilemap2D{});
            }
            TileCell tile;
            int shapeInt = 2, solidInt = 1;
            if (iss >> tile.gx >> tile.gy
                    >> tile.color[0] >> tile.color[1] >> tile.color[2]
                    >> shapeInt >> std::quoted(tile.textureName) >> solidInt) {
                tile.shape = ParseSpriteShape(shapeInt);
                tile.solid = (solidInt != 0);
                registry.tilemaps.Get(current).SetTile(tile.gx, tile.gy, tile);
            }
        } else if (tag == "SCRIPT" && current != kNullEntity) {
            ScriptComponent sc;
            int enabledInt = 1;
            std::string escapedCode;
            if (iss >> enabledInt >> std::quoted(sc.scriptName) >> sc.varA >> sc.varB >> std::quoted(escapedCode)) {
                sc.enabled = (enabledInt != 0);
                sc.sourceCode = UnescapeFromLine(escapedCode);
                registry.scripts.Add(current, sc);
            }
        } else if (tag == "UIELEMENT" && current != kNullEntity) {
            UIElement ui;
            int kindInt = 0, anchorInt = 0, bScore = 0, bCoins = 0, bTimer = 0;
            std::string escapedText;
            if (iss >> kindInt >> anchorInt
                    >> ui.offsetX >> ui.offsetY >> ui.width >> ui.height
                    >> std::quoted(escapedText)
                    >> ui.color[0] >> ui.color[1] >> ui.color[2] >> ui.color[3]
                    >> ui.bgColor[0] >> ui.bgColor[1] >> ui.bgColor[2] >> ui.bgColor[3]
                    >> ui.value >> bScore >> bCoins >> bTimer) {
                ui.kind = ParseUIKind(kindInt);
                ui.anchor = ParseUIAnchor(anchorInt);
                ui.text = UnescapeFromLine(escapedText);
                ui.bindToScore = (bScore != 0);
                ui.bindToCoins = (bCoins != 0);
                ui.bindToTimer = (bTimer != 0);
                registry.uiElements.Add(current, ui);
            }
        }
    }

    // Reconnect parent-child links without altering stored local transforms.
    for (std::size_t i = 0; i < createdIds.size(); ++i) {
        const int pIdx = parentIndices[i];
        if (pIdx >= 0 && static_cast<std::size_t>(pIdx) < createdIds.size() && static_cast<std::size_t>(pIdx) != i) {
            registry.SetParent(createdIds[i], createdIds[static_cast<std::size_t>(pIdx)], false);
        }
    }

    return createdIds;
}

void CollectSubtree(const Registry& registry, EntityID node, std::vector<EntityID>& out) {
    if (!registry.Exists(node)) {
        return;
    }
    out.push_back(node);
    const std::vector<EntityID> children = registry.GetChildren(node);
    for (EntityID child : children) {
        CollectSubtree(registry, child, out);
    }
}

Sprite MakeSprite(float r, float g, float b,
                  SpriteShape shape = SpriteShape::RoundedQuad,
                  int layer = 0,
                  float alpha = 1.0f,
                  const std::string& texture = "default") {
    Sprite s;
    s.color[0] = r;
    s.color[1] = g;
    s.color[2] = b;
    s.textureName = texture;
    s.alpha = alpha;
    s.layer = layer;
    s.shape = shape;
    return s;
}

Light2D MakeLight(float r, float g, float b, float intensity, float radius, float falloff = 1.8f, bool castGlow = true) {
    Light2D l;
    l.enabled = true;
    l.color[0] = r;
    l.color[1] = g;
    l.color[2] = b;
    l.intensity = intensity;
    l.radius = radius;
    l.falloff = falloff;
    l.castGlow = castGlow;
    return l;
}

EntityID AddGroup(Registry& reg, const std::string& name) {
    EntityID grp = reg.Create(name);
    reg.transforms.Add(grp, {0.0f, 0.0f, 0.0f, 1.0f, 1.0f});
    return grp;
}

EntityID AddMainCamera(Registry& reg, float x, float y, float zoom, const float bg[3], bool followPlayer) {
    EntityID camEnt = reg.Create("Main Camera");
    reg.Tag(camEnt) = "MainCamera";
    reg.Layer(camEnt) = 7; // IgnoreRaycast
    reg.transforms.Add(camEnt, {x, y, 0.0f, 0.45f, 0.45f});

    Camera2D c;
    c.isPrimary = true;
    c.zoom = zoom;
    c.orthoSize = (zoom > 0.01f) ? (1.0f / zoom) : 2.4f;
    c.bgColor[0] = bg[0];
    c.bgColor[1] = bg[1];
    c.bgColor[2] = bg[2];
    c.followPlayer = followPlayer;
    c.followSmooth = 8.0f;
    reg.cameras.Add(camEnt, c);
    return camEnt;
}

EntityID AddStaticPlatform(Registry& reg, const std::string& name,
                           float x, float y, float sx, float sy,
                           float r, float g, float b,
                           SpriteShape shape = SpriteShape::RoundedQuad,
                           int layer = 0) {
    EntityID id = reg.Create(name);
    reg.Tag(id) = "Ground";
    reg.Layer(id) = 2; // Ground
    reg.transforms.Add(id, {x, y, 0.0f, sx, sy});
    reg.sprites.Add(id, MakeSprite(r, g, b, shape, layer));
    Physics p;
    p.hasGravity = false;
    p.isStatic = true;
    p.bodyType = BodyType::Static;
    p.restitution = 0.1f;
    p.friction = 0.9f;
    reg.physics.Add(id, p);
    return id;
}

EntityID AddCollectible(Registry& reg, const std::string& name,
                        float x, float y, float phase, bool withLight = true) {
    EntityID id = reg.Create(name);
    reg.Tag(id) = "Collectible";
    reg.Layer(id) = 4; // Collectible
    reg.transforms.Add(id, {x, y, 0.0f, 0.32f, 0.32f});
    reg.sprites.Add(id, MakeSprite(0.84f, 0.69f, 0.34f, SpriteShape::Circle, 1));

    Physics p;
    p.hasGravity = false;
    p.isStatic = true;
    p.bodyType = BodyType::Static;
    p.isTrigger = true;
    p.colliderShape = ColliderShape::Circle;
    reg.physics.Add(id, p);

    Gameplay g;
    g.role = EntityRole::Collectible;
    g.originX = x;
    g.originY = y;
    g.phase = phase;
    reg.gameplay.Add(id, g);

    ParticleEmitter em;
    em.enabled = true;
    em.rate = 6.0f;
    em.speedMin = 0.15f;
    em.speedMax = 0.55f;
    em.angleMin = 0.0f;
    em.angleMax = 6.2831853f;
    em.lifeMin = 0.35f;
    em.lifeMax = 0.75f;
    em.sizeStart = 0.045f;
    em.sizeEnd = 0.008f;
    em.gravity = 0.25f;
    em.colorStart[0] = 0.90f; em.colorStart[1] = 0.78f; em.colorStart[2] = 0.44f;
    em.colorEnd[0] = 0.72f;   em.colorEnd[1] = 0.54f;   em.colorEnd[2] = 0.24f;
    em.emitShape = 1; // Circle
    em.shapeRadius = 0.14f;
    reg.emitters.Add(id, em);

    if (withLight) {
        reg.lights.Add(id, MakeLight(0.88f, 0.74f, 0.40f, 0.75f, 1.65f, 2.0f, true));
    }

    return id;
}

bool IsSubpathOf(const fs::path& candidate, const fs::path& root) {
    std::error_code ec;
    const fs::path absCand = fs::weakly_canonical(candidate, ec);
    const fs::path absRoot = fs::weakly_canonical(root, ec);
    if (ec) {
        return false;
    }
    auto cIt = absCand.begin();
    auto rIt = absRoot.begin();
    for (; rIt != absRoot.end(); ++rIt, ++cIt) {
        if (cIt == absCand.end() || *cIt != *rIt) {
            return false;
        }
    }
    return true;
}

} // namespace

namespace SceneSerializer {

bool Save(const std::string& path, const Registry& registry, const Camera& cam, const SceneSettings& settings) {
    if (path.empty()) {
        Logger::Error("SceneSerializer::Save: empty file path", "Serializer");
        return false;
    }

    std::error_code ec;
    const fs::path filePath(path);
    if (filePath.has_parent_path()) {
        fs::create_directories(filePath.parent_path(), ec);
        if (ec) {
            Logger::Error("SceneSerializer::Save: failed to create directory for '" + path + "': " + ec.message(), "Serializer");
            return false;
        }
    }

    std::ofstream f(path);
    if (!f.is_open()) {
        Logger::Error("SceneSerializer::Save: could not open '" + path + "' for writing", "Serializer");
        return false;
    }

    f << std::setprecision(7);
    f << "WARY_SCENE_V3\n";
    f << "CAMERA "
      << cam.x << " " << cam.y << " " << cam.zoom << " "
      << (cam.followPlayer ? 1 : 0) << " " << cam.followSmooth << "\n";
    f << "SETTINGS "
      << (settings.showGrid ? 1 : 0) << " "
      << (settings.snapEnabled ? 1 : 0) << " "
      << settings.snapSize << " "
      << settings.rotateSnapDeg << " "
      << (settings.showColliders ? 1 : 0) << " "
      << (settings.showVelocities ? 1 : 0) << " "
      << settings.gravity << " "
      << settings.bgColor[0] << " " << settings.bgColor[1] << " " << settings.bgColor[2] << " "
      << (settings.showLights ? 1 : 0) << " "
      << (settings.showCameraFrustums ? 1 : 0) << " "
      << (settings.localGizmoSpace ? 1 : 0) << " "
      << static_cast<int>(settings.themeAccent) << " "
      << static_cast<int>(settings.gameAspect) << " "
      << (settings.maximizeOnPlay ? 1 : 0) << " "
      << (settings.clearConsoleOnPlay ? 1 : 0) << "\n";

    f << "LIGHTING "
      << (settings.lighting.enabled ? 1 : 0) << " "
      << settings.lighting.ambientColor[0] << " "
      << settings.lighting.ambientColor[1] << " "
      << settings.lighting.ambientColor[2] << " "
      << settings.lighting.ambientIntensity << " "
      << (settings.lighting.vignette ? 1 : 0) << " "
      << settings.lighting.vignetteStrength << "\n";

    f << "LAYER_NAMES";
    for (int i = 0; i < LayerMatrix::kLayerCount; ++i) {
        f << " " << std::quoted(settings.layerMatrix.names[i]);
    }
    f << "\n";
    for (int row = 0; row < LayerMatrix::kLayerCount; ++row) {
        f << "LAYER_ROW " << row;
        for (int col = 0; col < LayerMatrix::kLayerCount; ++col) {
            f << " " << (settings.layerMatrix.matrix[row][col] ? 1 : 0);
        }
        f << "\n";
    }

    f << "TAGS " << settings.tags.size();
    for (const std::string& t : settings.tags) {
        f << " " << std::quoted(t);
    }
    f << "\n";

    // Build entity index table so parent links serialize by stable 0-based index.
    std::vector<EntityID> validIds;
    std::unordered_map<EntityID, int> idToIndex;
    validIds.reserve(registry.Entities().size());
    idToIndex.reserve(registry.Entities().size());
    for (EntityID id : registry.Entities()) {
        if (!registry.Exists(id)) {
            continue;
        }
        idToIndex[id] = static_cast<int>(validIds.size());
        validIds.push_back(id);
    }

    for (EntityID id : validIds) {
        int parentIdx = -1;
        const EntityID parent = registry.GetParent(id);
        if (parent != kNullEntity) {
            auto it = idToIndex.find(parent);
            if (it != idToIndex.end()) {
                parentIdx = it->second;
            }
        }
        WriteEntityBlock(f, registry, id, parentIdx, false);
    }

    if (!f.good()) {
        Logger::Error("SceneSerializer::Save: I/O error while writing '" + path + "'", "Serializer");
        return false;
    }

    Logger::Info("Saved scene '" + path + "' (" + std::to_string(validIds.size()) + " entities)", "Serializer");
    return true;
}

bool Load(const std::string& path, Registry& registry, Camera& cam, SceneSettings& settings) {
    if (path.empty()) {
        Logger::Error("SceneSerializer::Load: empty file path", "Serializer");
        return false;
    }

    std::ifstream f(path);
    if (!f.is_open()) {
        Logger::Warn("SceneSerializer::Load: could not open '" + path + "'", "Serializer");
        return false;
    }

    std::string firstLine;
    bool foundLine = false;
    while (std::getline(f, firstLine)) {
        firstLine = Trim(firstLine);
        if (!firstLine.empty() && firstLine[0] != '#') {
            foundLine = true;
            break;
        }
    }

    if (!foundLine) {
        Logger::Warn("SceneSerializer::Load: file '" + path + "' is empty", "Serializer");
        return false;
    }

    if (firstLine != "WARY_SCENE_V3" && firstLine != "WARY_SCENE_V2") {
        f.clear();
        f.seekg(0);
        if (!ParseLegacyV1(f, registry)) {
            Logger::Error("SceneSerializer::Load: failed to parse legacy V1 scene '" + path + "'", "Serializer");
            return false;
        }
        settings.currentScenePath = path;
        Logger::Info("Loaded legacy V1 scene '" + path + "' (" +
                     std::to_string(registry.Entities().size()) + " entities)", "Serializer");
        return true;
    }

    registry.Clear();
    ParseStructuredStream(f, registry, &cam, &settings);

    settings.currentScenePath = path;
    Logger::Info("Loaded scene '" + path + "' (" +
                 std::to_string(registry.Entities().size()) + " entities)", "Serializer");
    return true;
}

std::vector<std::string> ListScenes(const std::string& dir) {
    std::vector<std::string> scenes;
    std::error_code ec;

    if (fs::exists("scene.wary", ec) && fs::is_regular_file("scene.wary", ec)) {
        scenes.push_back("scene.wary");
    }

    ec.clear();
    if (!dir.empty() && fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        std::vector<std::string> dirScenes;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (ec) {
                break;
            }
            if (entry.is_regular_file(ec) && HasWaryExtension(entry.path())) {
                std::string p = entry.path().generic_string();
                if (p != "scene.wary" && p != "./scene.wary") {
                    dirScenes.push_back(std::move(p));
                }
            }
        }
        std::sort(dirScenes.begin(), dirScenes.end());
        for (auto& s : dirScenes) {
            scenes.push_back(std::move(s));
        }
    }

    return scenes;
}

bool SavePrefab(const std::string& path, const Registry& registry, EntityID root) {
    if (path.empty() || !registry.Exists(root)) {
        Logger::Error("SceneSerializer::SavePrefab: invalid path or entity", "Prefab");
        return false;
    }

    std::error_code ec;
    const fs::path filePath(path);
    if (filePath.has_parent_path()) {
        fs::create_directories(filePath.parent_path(), ec);
        if (ec) {
            Logger::Error("SceneSerializer::SavePrefab: could not create dir for '" + path + "'", "Prefab");
            return false;
        }
    }

    std::ofstream f(path);
    if (!f.is_open()) {
        Logger::Error("SceneSerializer::SavePrefab: could not open '" + path + "' for writing", "Prefab");
        return false;
    }

    std::vector<EntityID> subtree;
    CollectSubtree(registry, root, subtree);
    std::unordered_map<EntityID, int> idToIndex;
    for (std::size_t i = 0; i < subtree.size(); ++i) {
        idToIndex[subtree[i]] = static_cast<int>(i);
    }

    f << std::setprecision(7);
    f << "WARY_PREFAB_V1\n";
    for (std::size_t i = 0; i < subtree.size(); ++i) {
        const EntityID id = subtree[i];
        int parentIdx = -1;
        if (i > 0) {
            const EntityID p = registry.GetParent(id);
            auto it = idToIndex.find(p);
            if (it != idToIndex.end()) {
                parentIdx = it->second;
            }
        }
        WriteEntityBlock(f, registry, id, parentIdx, i == 0);
    }

    if (!f.good()) {
        Logger::Error("SceneSerializer::SavePrefab: I/O error writing '" + path + "'", "Prefab");
        return false;
    }

    Logger::Info("Saved prefab '" + path + "' (" + std::to_string(subtree.size()) + " entities)", "Prefab");
    return true;
}

EntityID InstantiatePrefab(const std::string& path, Registry& registry, float x, float y) {
    if (path.empty()) {
        Logger::Error("SceneSerializer::InstantiatePrefab: empty path", "Prefab");
        return kNullEntity;
    }

    std::ifstream f(path);
    if (!f.is_open()) {
        Logger::Warn("SceneSerializer::InstantiatePrefab: could not open '" + path + "'", "Prefab");
        return kNullEntity;
    }

    std::string firstLine;
    bool foundLine = false;
    while (std::getline(f, firstLine)) {
        firstLine = Trim(firstLine);
        if (!firstLine.empty() && firstLine[0] != '#') {
            foundLine = true;
            break;
        }
    }

    if (!foundLine || (firstLine != "WARY_PREFAB_V1" && firstLine != "WARY_SCENE_V3" && firstLine != "WARY_SCENE_V2")) {
        Logger::Error("SceneSerializer::InstantiatePrefab: invalid prefab header in '" + path + "'", "Prefab");
        return kNullEntity;
    }

    const std::vector<EntityID> spawned = ParseStructuredStream(f, registry, nullptr, nullptr);
    if (spawned.empty()) {
        Logger::Warn("SceneSerializer::InstantiatePrefab: prefab '" + path + "' contained no entities", "Prefab");
        return kNullEntity;
    }

    const EntityID root = spawned.front();
    if (registry.transforms.Has(root)) {
        Transform& t = registry.transforms.Get(root);
        t.x += x;
        t.y += y;
    } else {
        registry.transforms.Add(root, {x, y, 0.0f, 1.0f, 1.0f});
    }
    if (registry.gameplay.Has(root)) {
        Gameplay& g = registry.gameplay.Get(root);
        g.originX += x;
        g.originY += y;
    }
    registry.PrefabSource(root) = path;

    Logger::Info("Instantiated prefab '" + path + "' (" + std::to_string(spawned.size()) + " entities)", "Prefab");
    return root;
}

std::vector<std::string> ListPrefabs(const std::string& dir) {
    std::vector<std::string> prefabs;
    std::error_code ec;
    if (dir.empty() || !fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return prefabs;
    }
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) {
            break;
        }
        if (entry.is_regular_file(ec) && HasPrefabExtension(entry.path())) {
            prefabs.push_back(entry.path().generic_string());
        }
    }
    std::sort(prefabs.begin(), prefabs.end());
    return prefabs;
}

bool ExportStandaloneBuild(const std::string& outDir, const Registry& registry, const Camera& cam, const SceneSettings& settings) {
    if (outDir.empty()) {
        Logger::Error("ExportStandaloneBuild: empty output directory", "Build");
        return false;
    }

    std::error_code ec;
    const fs::path dst(outDir);
    fs::create_directories(dst, ec);
    if (ec) {
        Logger::Error("ExportStandaloneBuild: failed to create '" + outDir + "': " + ec.message(), "Build");
        return false;
    }

    // 1. Save active scene as standalone startup scene.wary.
    const fs::path dstScene = dst / "scene.wary";
    if (!Save(dstScene.generic_string(), registry, cam, settings)) {
        return false;
    }

    // 2. Copy engine executable & SDL2 runtime if available.
    const fs::path exeCandidates[] = {
        fs::path("build") / "bin" / "WaryEngine.exe",
        fs::path("WaryEngine.exe")
    };
    bool copiedExe = false;
    for (const auto& cand : exeCandidates) {
        ec.clear();
        if (fs::exists(cand, ec) && fs::is_regular_file(cand, ec)) {
            fs::copy_file(cand, dst / "WaryEngine.exe", fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                copiedExe = true;
                break;
            }
        }
    }
    if (!copiedExe) {
        Logger::Warn("ExportStandaloneBuild: WaryEngine.exe not found in build/bin/ or cwd (copied scene & launcher only)", "Build");
    }

    const fs::path dllCandidates[] = {
        fs::path("build") / "bin" / "SDL2.dll",
        fs::path("SDL2.dll"),
        fs::path("SDL2-2.30.10") / "x86_64-w64-mingw32" / "bin" / "SDL2.dll"
    };
    for (const auto& cand : dllCandidates) {
        ec.clear();
        if (fs::exists(cand, ec) && fs::is_regular_file(cand, ec)) {
            fs::copy_file(cand, dst / "SDL2.dll", fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                break;
            }
        }
    }

    // 3. Copy optional project asset folders if present and not ancestors of outDir.
    const char* assetDirs[] = {"assets", "prefabs", "scripts", "scenes"};
    for (const char* dirName : assetDirs) {
        const fs::path srcDir(dirName);
        ec.clear();
        if (fs::exists(srcDir, ec) && fs::is_directory(srcDir, ec) && !IsSubpathOf(dst, srcDir)) {
            fs::create_directories(dst / dirName, ec);
            fs::copy(srcDir, dst / dirName,
                     fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        }
    }

    // 4. Write one-click standalone game launcher script.
    const fs::path batPath = dst / "LaunchGame.bat";
    std::ofstream bat(batPath);
    if (!bat.is_open()) {
        Logger::Error("ExportStandaloneBuild: failed to write '" + batPath.generic_string() + "'", "Build");
        return false;
    }
    bat << "@echo off\r\n"
        << "cd /d \"%~dp0\"\r\n"
        << "WaryEngine.exe --play --fullscreen-game\r\n";
    bat.close();

    Logger::Info("Exported standalone build to '" + dst.generic_string() + "'", "Build");
    return true;
}

EntityID LoadDemoPlatformer(Registry& registry, Camera& cam, SceneSettings& settings) {
    registry.Clear();

    cam.x = 0.5f;
    cam.y = 0.35f;
    cam.zoom = 0.42f;
    cam.followPlayer = true;
    cam.followSmooth = 8.0f;

    settings = SceneSettings{};
    settings.showGrid = true;
    settings.snapEnabled = false;
    settings.showColliders = false;
    settings.showVelocities = false;
    settings.gravity = -12.0f;
    settings.bgColor[0] = 0.21f;
    settings.bgColor[1] = 0.23f;
    settings.bgColor[2] = 0.27f;
    settings.currentScenePath = "scenes/demo_platformer.wary";
    settings.lighting.enabled = true;
    settings.lighting.ambientColor[0] = 0.75f;
    settings.lighting.ambientColor[1] = 0.78f;
    settings.lighting.ambientColor[2] = 0.85f;
    settings.lighting.ambientIntensity = 0.88f;
    settings.lighting.vignette = false;
    settings.lighting.vignetteStrength = 0.12f;

    // --- Main Camera2D (top-level) ---
    AddMainCamera(registry, -0.20f, 0.35f, 0.42f, settings.bgColor, true);

    // --- Player (top-level) + Warm Lantern Light2D + AudioSource + Child Visor ---
    EntityID player = registry.Create("Player");
    registry.Tag(player) = "Player";
    registry.Layer(player) = 1; // Player
    registry.transforms.Add(player, {-0.80f, -0.43f, 0.0f, 0.42f, 0.52f});
    registry.sprites.Add(player, MakeSprite(0.76f, 0.44f, 0.36f, SpriteShape::RoundedQuad, 2));

    Physics playerPhys;
    playerPhys.hasGravity = true;
    playerPhys.isStatic = false;
    playerPhys.bodyType = BodyType::Dynamic;
    playerPhys.restitution = 0.0f;
    playerPhys.friction = 0.85f;
    playerPhys.gravityScale = 1.0f;
    registry.physics.Add(player, playerPhys);

    Gameplay playerGame;
    playerGame.role = EntityRole::Player;
    playerGame.moveSpeed = 3.4f;
    playerGame.jumpForce = 5.8f;
    playerGame.originX = -0.80f;
    playerGame.originY = -0.43f;
    registry.gameplay.Add(player, playerGame);

    registry.lights.Add(player, MakeLight(0.88f, 0.74f, 0.54f, 1.00f, 3.0f, 1.8f, true));

    AudioSource playerAudio;
    playerAudio.clipName = "jump";
    playerAudio.volume = 0.75f;
    playerAudio.playOnAwake = false;
    registry.audioSources.Add(player, playerAudio);

    EntityID visor = registry.Create("Player Visor");
    registry.Tag(visor) = "Player";
    registry.Layer(visor) = 1;
    registry.transforms.Add(visor, {0.18f, 0.16f, 0.0f, 0.46f, 0.24f});
    registry.sprites.Add(visor, MakeSprite(0.74f, 0.82f, 0.88f, SpriteShape::RoundedQuad, 3));
    registry.SetParent(visor, player, false);

    // --- Level group (platforms, moving platform, bounce pad, hazard, goal) ---
    EntityID levelGroup = AddGroup(registry, "Level");
    registry.SetParent(AddStaticPlatform(registry, "Start Ground",    -0.20f, -1.00f, 3.60f, 0.60f, 0.42f, 0.48f, 0.56f), levelGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Step Platform 1",  2.60f, -0.35f, 1.50f, 0.35f, 0.45f, 0.51f, 0.60f), levelGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Mid Island",       8.60f, -0.75f, 2.40f, 0.50f, 0.43f, 0.49f, 0.58f), levelGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "High Ledge",      11.10f,  1.15f, 2.10f, 0.40f, 0.46f, 0.52f, 0.62f), levelGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Goal Platform",   14.20f,  1.50f, 2.60f, 0.45f, 0.42f, 0.51f, 0.56f), levelGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Left Boundary",   -2.20f,  0.50f, 0.40f, 3.60f, 0.36f, 0.41f, 0.49f), levelGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Pit Bed",          4.60f, -2.10f, 6.40f, 0.50f, 0.29f, 0.30f, 0.35f, SpriteShape::Quad, -1), levelGroup, false);

    // Moving Platform patrolling horizontally over the lava pit
    {
        EntityID mover = registry.Create("Moving Platform");
        registry.Tag(mover) = "Ground";
        registry.Layer(mover) = 2;
        registry.transforms.Add(mover, {5.40f, -0.15f, 0.0f, 1.50f, 0.32f});
        registry.sprites.Add(mover, MakeSprite(0.46f, 0.62f, 0.74f, SpriteShape::RoundedQuad, 0));

        Physics p;
        p.hasGravity = false;
        p.isStatic = true;
        p.bodyType = BodyType::Kinematic;
        p.friction = 0.92f;
        registry.physics.Add(mover, p);

        Gameplay g;
        g.role = EntityRole::MovingPlatform;
        g.patrolDistance = 1.05f;
        g.patrolSpeed = 1.25f;
        g.patrolAxis = 0;
        g.originX = 5.40f;
        g.originY = -0.15f;
        g.phase = 0.0f;
        registry.gameplay.Add(mover, g);
        registry.SetParent(mover, levelGroup, false);
    }

    // Muted Sage-Teal Bounce Pad launching player up onto the High Ledge
    {
        EntityID pad = registry.Create("Bounce Pad");
        registry.Tag(pad) = "Ground";
        registry.Layer(pad) = 2;
        registry.transforms.Add(pad, {9.25f, -0.38f, 0.0f, 0.85f, 0.24f});
        registry.sprites.Add(pad, MakeSprite(0.34f, 0.62f, 0.54f, SpriteShape::RoundedQuad, 1));

        Physics p;
        p.hasGravity = false;
        p.isStatic = true;
        p.bodyType = BodyType::Static;
        p.restitution = 0.90f;
        registry.physics.Add(pad, p);

        Gameplay g;
        g.role = EntityRole::BouncePad;
        g.bounceForce = 7.8f;
        g.originX = 9.25f;
        g.originY = -0.38f;
        registry.gameplay.Add(pad, g);

        ParticleEmitter em;
        em.enabled = true;
        em.rate = 10.0f;
        em.speedMin = 0.45f;
        em.speedMax = 1.10f;
        em.angleMin = 1.25f;
        em.angleMax = 1.89f;
        em.lifeMin = 0.35f;
        em.lifeMax = 0.75f;
        em.sizeStart = 0.055f;
        em.sizeEnd = 0.01f;
        em.gravity = 0.35f;
        em.colorStart[0] = 0.46f; em.colorStart[1] = 0.74f; em.colorStart[2] = 0.66f;
        em.colorEnd[0] = 0.30f;   em.colorEnd[1] = 0.52f;   em.colorEnd[2] = 0.58f;
        registry.emitters.Add(pad, em);

        registry.lights.Add(pad, MakeLight(0.42f, 0.70f, 0.62f, 0.85f, 2.2f, 1.8f, true));
        registry.SetParent(pad, levelGroup, false);
    }

    // Muted Ember-Rust Lava Hazard strip across the central pit
    {
        EntityID lava = registry.Create("Lava Hazard");
        registry.Tag(lava) = "Hazard";
        registry.Layer(lava) = 6; // Trigger
        registry.transforms.Add(lava, {4.60f, -1.65f, 0.0f, 6.00f, 0.45f});
        registry.sprites.Add(lava, MakeSprite(0.68f, 0.28f, 0.24f, SpriteShape::RoundedQuad, 1));

        Physics p;
        p.hasGravity = false;
        p.isStatic = true;
        p.bodyType = BodyType::Static;
        p.isTrigger = true;
        registry.physics.Add(lava, p);

        Gameplay g;
        g.role = EntityRole::Hazard;
        g.originX = 4.60f;
        g.originY = -1.65f;
        registry.gameplay.Add(lava, g);

        ParticleEmitter em;
        em.enabled = true;
        em.rate = 14.0f;
        em.speedMin = 0.50f;
        em.speedMax = 1.25f;
        em.angleMin = 1.15f;
        em.angleMax = 1.99f;
        em.lifeMin = 0.45f;
        em.lifeMax = 1.00f;
        em.sizeStart = 0.07f;
        em.sizeEnd = 0.015f;
        em.gravity = -0.50f;
        em.colorStart[0] = 0.82f; em.colorStart[1] = 0.48f; em.colorStart[2] = 0.28f;
        em.colorEnd[0] = 0.58f;   em.colorEnd[1] = 0.22f;   em.colorEnd[2] = 0.18f;
        em.emitShape = 2; // Box
        em.shapeRadius = 2.6f;
        registry.emitters.Add(lava, em);

        registry.lights.Add(lava, MakeLight(0.80f, 0.38f, 0.26f, 1.05f, 3.8f, 1.6f, true));
        registry.SetParent(lava, levelGroup, false);
    }

    // Muted Teal Goal Beacon + Animated Pulsing Goal Aura + Light2D + AudioSource
    {
        EntityID goal = registry.Create("Goal Beacon");
        registry.Tag(goal) = "Goal";
        registry.Layer(goal) = 6;
        registry.transforms.Add(goal, {14.70f, 2.275f, 0.0f, 0.55f, 1.10f});
        registry.sprites.Add(goal, MakeSprite(0.36f, 0.68f, 0.64f, SpriteShape::RoundedQuad, 1));

        Physics p;
        p.hasGravity = false;
        p.isStatic = true;
        p.bodyType = BodyType::Static;
        p.isTrigger = true;
        registry.physics.Add(goal, p);

        Gameplay g;
        g.role = EntityRole::Goal;
        g.originX = 14.70f;
        g.originY = 2.275f;
        registry.gameplay.Add(goal, g);

        ParticleEmitter em;
        em.enabled = true;
        em.rate = 28.0f;
        em.speedMin = 0.55f;
        em.speedMax = 1.75f;
        em.angleMin = 0.70f;
        em.angleMax = 2.44f;
        em.lifeMin = 0.50f;
        em.lifeMax = 1.20f;
        em.sizeStart = 0.08f;
        em.sizeEnd = 0.015f;
        em.gravity = 0.55f;
        em.colorStart[0] = 0.48f; em.colorStart[1] = 0.78f; em.colorStart[2] = 0.72f;
        em.colorEnd[0] = 0.32f;   em.colorEnd[1] = 0.52f;   em.colorEnd[2] = 0.66f;
        registry.emitters.Add(goal, em);

        registry.lights.Add(goal, MakeLight(0.42f, 0.74f, 0.68f, 1.25f, 3.8f, 1.7f, true));

        AudioSource audio;
        audio.clipName = "victory";
        audio.volume = 0.85f;
        audio.playOnAwake = false;
        registry.audioSources.Add(goal, audio);
        registry.SetParent(goal, levelGroup, false);

        EntityID aura = registry.Create("Goal Aura");
        registry.Layer(aura) = 7;
        registry.transforms.Add(aura, {14.70f, 2.35f, 0.0f, 2.20f, 2.20f});
        registry.sprites.Add(aura, MakeSprite(0.36f, 0.68f, 0.64f, SpriteShape::SoftGlow, 0, 0.30f));

        Animator2D anim;
        anim.playing = true;
        anim.loop = true;
        anim.duration = 2.0f;
        anim.speed = 1.0f;
        anim.keyframes = {
            {0.0f, AnimProperty::ScaleX, 2.05f, true},
            {1.0f, AnimProperty::ScaleX, 2.55f, true},
            {2.0f, AnimProperty::ScaleX, 2.05f, true},
            {0.0f, AnimProperty::ScaleY, 2.05f, true},
            {1.0f, AnimProperty::ScaleY, 2.55f, true},
            {2.0f, AnimProperty::ScaleY, 2.05f, true},
            {0.0f, AnimProperty::Alpha,  0.22f, true},
            {1.0f, AnimProperty::Alpha,  0.38f, true},
            {2.0f, AnimProperty::Alpha,  0.22f, true},
        };
        registry.animators.Add(aura, anim);
        registry.SetParent(aura, levelGroup, false);
    }

    // --- Collectibles group (6 Antique Gold Collectibles) ---
    EntityID collectiblesGroup = AddGroup(registry, "Collectibles");
    registry.SetParent(AddCollectible(registry, "Star Coin 1",  2.60f,  0.35f, 0.0f, true), collectiblesGroup, false);
    registry.SetParent(AddCollectible(registry, "Star Coin 2",  5.40f,  0.70f, 1.0f, true), collectiblesGroup, false);
    registry.SetParent(AddCollectible(registry, "Star Coin 3",  8.10f, -0.05f, 2.0f, true), collectiblesGroup, false);
    registry.SetParent(AddCollectible(registry, "Star Coin 4",  9.65f,  1.25f, 3.0f, true), collectiblesGroup, false);
    registry.SetParent(AddCollectible(registry, "Star Coin 5", 11.10f,  1.85f, 4.0f, true), collectiblesGroup, false);
    registry.SetParent(AddCollectible(registry, "Star Coin 6", 12.55f,  2.25f, 5.0f, true), collectiblesGroup, false);

    // --- Environment group (atmospheric background scenery) ---
    EntityID envGroup = AddGroup(registry, "Environment");
    {
        EntityID skyGlow = registry.Create("Sky Horizon Glow");
        registry.Layer(skyGlow) = 7;
        registry.transforms.Add(skyGlow, {6.5f, 2.2f, 0.0f, 22.0f, 8.5f});
        registry.sprites.Add(skyGlow, MakeSprite(0.32f, 0.37f, 0.46f, SpriteShape::SoftGlow, -3, 0.24f));
        registry.SetParent(skyGlow, envGroup, false);

        EntityID moonHalo = registry.Create("Moon Halo");
        registry.Layer(moonHalo) = 7;
        registry.transforms.Add(moonHalo, {10.2f, 3.3f, 0.0f, 3.8f, 3.8f});
        registry.sprites.Add(moonHalo, MakeSprite(0.58f, 0.64f, 0.74f, SpriteShape::SoftGlow, -3, 0.22f));
        registry.SetParent(moonHalo, envGroup, false);

        EntityID moon = registry.Create("Moon");
        registry.Layer(moon) = 7;
        registry.transforms.Add(moon, {10.2f, 3.3f, 0.0f, 1.35f, 1.35f});
        registry.sprites.Add(moon, MakeSprite(0.88f, 0.90f, 0.94f, SpriteShape::Circle, -2, 0.80f));
        registry.SetParent(moon, envGroup, false);

        struct PillarSpec { const char* name; float x, y, sx, sy, shade; };
        const PillarSpec pillars[] = {
            {"BG Pillar 1", -1.2f, 0.7f, 1.15f, 5.4f, 0.27f},
            {"BG Pillar 2",  2.5f, 1.0f, 1.45f, 5.9f, 0.29f},
            {"BG Pillar 3",  6.3f, 0.8f, 1.25f, 5.5f, 0.26f},
            {"BG Pillar 4", 10.0f, 1.4f, 1.55f, 6.4f, 0.28f},
            {"BG Pillar 5", 13.8f, 1.8f, 1.40f, 6.8f, 0.27f},
        };
        for (const auto& p : pillars) {
            EntityID bg = registry.Create(p.name);
            registry.Layer(bg) = 7;
            registry.transforms.Add(bg, {p.x, p.y, 0.0f, p.sx, p.sy});
            registry.sprites.Add(bg, MakeSprite(p.shade, p.shade + 0.03f, p.shade + 0.09f,
                                                SpriteShape::RoundedQuad, -2, 0.84f));
            registry.SetParent(bg, envGroup, false);
        }
    }

    // --- HUD group (2 Unity Canvas HUD UIElements: Score + Coins) ---
    EntityID hudGroup = AddGroup(registry, "HUD");
    {
        EntityID hudScore = registry.Create("HUD Score");
        registry.Layer(hudScore) = 7;
        registry.transforms.Add(hudScore, {0.0f, 0.0f, 0.0f, 0.1f, 0.1f});
        UIElement ui;
        ui.kind = UIKind::Text;
        ui.anchor = UIAnchor::TopLeft;
        ui.offsetX = 16.0f;
        ui.offsetY = 58.0f;
        ui.width = 160.0f;
        ui.height = 30.0f;
        ui.text = "SCORE: 0";
        ui.bindToScore = true;
        registry.uiElements.Add(hudScore, ui);
        registry.SetParent(hudScore, hudGroup, false);
    }
    {
        EntityID hudCoins = registry.Create("HUD Coins");
        registry.Layer(hudCoins) = 7;
        registry.transforms.Add(hudCoins, {0.0f, 0.0f, 0.0f, 0.1f, 0.1f});
        UIElement ui;
        ui.kind = UIKind::Text;
        ui.anchor = UIAnchor::TopRight;
        ui.offsetX = 16.0f;
        ui.offsetY = 58.0f;
        ui.width = 150.0f;
        ui.height = 30.0f;
        ui.text = "COINS: 0/6";
        ui.color[0] = 0.88f; ui.color[1] = 0.76f; ui.color[2] = 0.46f; ui.color[3] = 1.0f;
        ui.bindToCoins = true;
        registry.uiElements.Add(hudCoins, ui);
        registry.SetParent(hudCoins, hudGroup, false);
    }

    Logger::Info("Loaded built-in demo: Platformer Course", "Scene");
    return player;
}

EntityID LoadDemoPhysicsSandbox(Registry& registry, Camera& cam, SceneSettings& settings) {
    registry.Clear();

    cam.x = 0.0f;
    cam.y = 0.35f;
    cam.zoom = 0.36f;
    cam.followPlayer = false;
    cam.followSmooth = 8.0f;

    settings = SceneSettings{};
    settings.showGrid = true;
    settings.snapEnabled = false;
    settings.showColliders = false;
    settings.showVelocities = false;
    settings.gravity = -12.0f;
    settings.bgColor[0] = 0.22f;
    settings.bgColor[1] = 0.24f;
    settings.bgColor[2] = 0.28f;
    settings.currentScenePath = "scenes/demo_physics.wary";
    settings.lighting.enabled = true;
    settings.lighting.ambientColor[0] = 0.78f;
    settings.lighting.ambientColor[1] = 0.80f;
    settings.lighting.ambientColor[2] = 0.86f;
    settings.lighting.ambientIntensity = 0.92f;
    settings.lighting.vignette = false;
    settings.lighting.vignetteStrength = 0.12f;

    AddMainCamera(registry, 0.0f, 0.35f, 0.36f, settings.bgColor, false);

    // --- Arena group (walls, floor, ledges, bounce pad, spinner, particle fountain) ---
    EntityID arenaGroup = AddGroup(registry, "Arena");
    registry.SetParent(AddStaticPlatform(registry, "Floor",         0.00f, -1.90f, 7.20f, 0.40f, 0.42f, 0.47f, 0.54f), arenaGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Left Wall",    -3.40f,  0.50f, 0.40f, 5.20f, 0.38f, 0.42f, 0.49f), arenaGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Right Wall",    3.40f,  0.50f, 0.40f, 5.20f, 0.38f, 0.42f, 0.49f), arenaGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Left Ledge",   -2.10f,  0.30f, 1.80f, 0.28f, 0.45f, 0.50f, 0.58f), arenaGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Center Ledge",  0.00f, -0.45f, 1.60f, 0.28f, 0.45f, 0.50f, 0.58f), arenaGroup, false);
    registry.SetParent(AddStaticPlatform(registry, "Right Ledge",   1.95f,  0.55f, 1.75f, 0.28f, 0.45f, 0.50f, 0.58f), arenaGroup, false);

    // Muted Sage Bounce Pad on floor
    {
        EntityID pad = registry.Create("Sandbox Bounce Pad");
        registry.Tag(pad) = "Ground";
        registry.Layer(pad) = 2;
        registry.transforms.Add(pad, {-0.15f, -1.58f, 0.0f, 1.15f, 0.24f});
        registry.sprites.Add(pad, MakeSprite(0.34f, 0.62f, 0.54f, SpriteShape::RoundedQuad, 1));

        Physics p;
        p.hasGravity = false;
        p.isStatic = true;
        p.bodyType = BodyType::Static;
        p.restitution = 0.95f;
        registry.physics.Add(pad, p);

        Gameplay g;
        g.role = EntityRole::BouncePad;
        g.bounceForce = 8.0f;
        g.originX = -0.15f;
        g.originY = -1.58f;
        registry.gameplay.Add(pad, g);
        registry.SetParent(pad, arenaGroup, false);
    }

    // Scripted rotating floating spinner obstacle (dusty violet-slate)
    {
        EntityID spinner = registry.Create("Spinner Obstacle");
        registry.Tag(spinner) = "Ground";
        registry.Layer(spinner) = 2;
        registry.transforms.Add(spinner, {0.00f, 0.95f, 0.0f, 1.35f, 0.22f});
        registry.sprites.Add(spinner, MakeSprite(0.58f, 0.46f, 0.68f, SpriteShape::RoundedQuad, 1));

        Physics p;
        p.hasGravity = false;
        p.isStatic = true;
        p.bodyType = BodyType::Kinematic;
        p.restitution = 0.85f;
        p.freezeRotation = false;
        registry.physics.Add(spinner, p);

        ScriptComponent sc;
        sc.enabled = true;
        sc.scriptName = "SpinnerBehaviour";
        sc.sourceCode = "// Rotate spinner obstacle continuously\nrotate(2.2 * dt)";
        registry.scripts.Add(spinner, sc);

        registry.lights.Add(spinner, MakeLight(0.64f, 0.52f, 0.74f, 0.80f, 2.4f, 1.8f, true));
        registry.SetParent(spinner, arenaGroup, false);
    }

    // Particle Emitter Fountain + Calm Steel-Blue Light2D
    {
        EntityID fountain = registry.Create("Particle Fountain");
        registry.transforms.Add(fountain, {0.00f, -0.22f, 0.0f, 0.30f, 0.30f});
        registry.sprites.Add(fountain, MakeSprite(0.46f, 0.66f, 0.78f, SpriteShape::SoftGlow, 1));

        ParticleEmitter em;
        em.enabled = true;
        em.rate = 42.0f;
        em.speedMin = 1.40f;
        em.speedMax = 2.60f;
        em.angleMin = 1.15f;
        em.angleMax = 1.99f;
        em.lifeMin = 0.70f;
        em.lifeMax = 1.40f;
        em.sizeStart = 0.075f;
        em.sizeEnd = 0.015f;
        em.gravity = -3.60f;
        em.colorStart[0] = 0.56f; em.colorStart[1] = 0.76f; em.colorStart[2] = 0.86f;
        em.colorEnd[0] = 0.34f;   em.colorEnd[1] = 0.46f;   em.colorEnd[2] = 0.66f;
        registry.emitters.Add(fountain, em);

        registry.lights.Add(fountain, MakeLight(0.50f, 0.70f, 0.82f, 1.15f, 4.0f, 1.6f, true));
        registry.SetParent(fountain, arenaGroup, false);
    }

    // --- Balls group (8 Harmonious Desaturated Mid-Tone Bouncing Balls) ---
    EntityID ballsGroup = AddGroup(registry, "Balls");
    struct BallSpec {
        const char* name;
        float x, y, size, vx, restitution;
        float r, g, b;
    };
    const BallSpec balls[] = {
        {"Rose Ball",       -2.55f, 1.85f, 0.36f,  1.20f, 0.88f, 0.74f, 0.44f, 0.46f},
        {"Ochre Ball",      -1.85f, 2.35f, 0.32f,  0.90f, 0.78f, 0.78f, 0.60f, 0.34f},
        {"Sand Ball",       -1.05f, 1.65f, 0.38f,  1.45f, 0.92f, 0.80f, 0.72f, 0.46f},
        {"Sage Ball",       -0.25f, 2.20f, 0.34f, -0.75f, 0.84f, 0.44f, 0.66f, 0.50f},
        {"Steel Ball",       0.45f, 1.50f, 0.36f, -1.10f, 0.90f, 0.42f, 0.58f, 0.74f},
        {"Teal Ball",        1.20f, 2.15f, 0.32f, -0.95f, 0.72f, 0.38f, 0.62f, 0.62f},
        {"Lavender Ball",    1.90f, 1.70f, 0.38f, -1.30f, 0.66f, 0.58f, 0.48f, 0.72f},
        {"Terracotta Ball",  2.55f, 2.30f, 0.34f, -0.80f, 0.60f, 0.72f, 0.46f, 0.36f},
    };

    EntityID primary = kNullEntity;
    for (const auto& b : balls) {
        EntityID id = registry.Create(b.name);
        if (primary == kNullEntity) {
            primary = id;
        }
        registry.transforms.Add(id, {b.x, b.y, 0.0f, b.size, b.size});
        registry.sprites.Add(id, MakeSprite(b.r, b.g, b.b, SpriteShape::Circle, 2));

        Physics p;
        p.hasGravity = true;
        p.isStatic = false;
        p.bodyType = BodyType::Dynamic;
        p.colliderShape = ColliderShape::Circle;
        p.vx = b.vx;
        p.vy = 0.0f;
        p.restitution = b.restitution;
        p.friction = 0.96f;
        p.gravityScale = 1.0f;
        registry.physics.Add(id, p);
        registry.SetParent(id, ballsGroup, false);
    }

    // --- Crates group (warm oak 3-2-1 pyramid resting on floor) ---
    EntityID cratesGroup = AddGroup(registry, "Crates");
    struct CrateSpec { const char* name; float x, y; };
    const CrateSpec crates[] = {
        {"Crate 1", 1.55f, -1.48f},
        {"Crate 2", 2.00f, -1.48f},
        {"Crate 3", 2.45f, -1.48f},
        {"Crate 4", 1.775f, -1.05f},
        {"Crate 5", 2.225f, -1.05f},
        {"Crate 6", 2.00f, -0.62f},
    };
    for (const auto& c : crates) {
        EntityID id = registry.Create(c.name);
        registry.transforms.Add(id, {c.x, c.y, 0.0f, 0.42f, 0.42f});
        registry.sprites.Add(id, MakeSprite(0.68f, 0.52f, 0.34f, SpriteShape::RoundedQuad, 1));

        Physics p;
        p.hasGravity = true;
        p.isStatic = false;
        p.bodyType = BodyType::Dynamic;
        p.colliderShape = ColliderShape::Box;
        p.restitution = 0.15f;
        p.friction = 0.85f;
        p.gravityScale = 1.0f;
        registry.physics.Add(id, p);
        registry.SetParent(id, cratesGroup, false);
    }

    Logger::Info("Loaded built-in demo: Physics Sandbox", "Scene");
    return primary;
}

EntityID LoadDemoParticleShowcase(Registry& registry, Camera& cam, SceneSettings& settings) {
    registry.Clear();

    cam.x = 0.0f;
    cam.y = 0.0f;
    cam.zoom = 0.42f;
    cam.followPlayer = false;
    cam.followSmooth = 8.0f;

    settings = SceneSettings{};
    settings.showGrid = false;
    settings.snapEnabled = false;
    settings.showColliders = false;
    settings.showVelocities = false;
    settings.gravity = -12.0f;
    settings.bgColor[0] = 0.15f;
    settings.bgColor[1] = 0.17f;
    settings.bgColor[2] = 0.21f;
    settings.currentScenePath = "scenes/demo_particles.wary";
    settings.lighting.enabled = true;
    settings.lighting.ambientColor[0] = 0.62f;
    settings.lighting.ambientColor[1] = 0.66f;
    settings.lighting.ambientColor[2] = 0.74f;
    settings.lighting.ambientIntensity = 0.72f;
    settings.lighting.vignette = false;
    settings.lighting.vignetteStrength = 0.12f;

    AddMainCamera(registry, 0.0f, 0.0f, 0.42f, settings.bgColor, false);

    // --- Emitters group (4 tasteful luminous painterly emitters + Light2Ds) ---
    EntityID emittersGroup = AddGroup(registry, "Emitters");

    // 1. Flame Hearth + Warm Amber Light2D
    EntityID flame = registry.Create("Flame Hearth");
    registry.transforms.Add(flame, {-1.45f, -0.95f, 0.0f, 0.42f, 0.42f});
    registry.sprites.Add(flame, MakeSprite(0.86f, 0.60f, 0.32f, SpriteShape::SoftGlow, 1));
    {
        ParticleEmitter em;
        em.enabled = true;
        em.rate = 55.0f;
        em.speedMin = 0.55f;
        em.speedMax = 1.55f;
        em.angleMin = 1.20f;
        em.angleMax = 1.94f;
        em.lifeMin = 0.50f;
        em.lifeMax = 1.20f;
        em.sizeStart = 0.11f;
        em.sizeEnd = 0.015f;
        em.gravity = 0.90f;
        em.colorStart[0] = 0.88f; em.colorStart[1] = 0.68f; em.colorStart[2] = 0.36f;
        em.colorEnd[0]   = 0.68f; em.colorEnd[1]   = 0.30f; em.colorEnd[2]   = 0.18f;
        em.emitShape = 1;
        em.shapeRadius = 0.16f;
        registry.emitters.Add(flame, em);
        registry.lights.Add(flame, MakeLight(0.86f, 0.58f, 0.32f, 1.35f, 3.5f, 1.7f, true));
    }
    registry.SetParent(flame, emittersGroup, false);

    // 2. Steel-Blue Fountain + Light2D
    EntityID cyan = registry.Create("Cyan Fountain");
    registry.transforms.Add(cyan, {1.45f, -0.95f, 0.0f, 0.42f, 0.42f});
    registry.sprites.Add(cyan, MakeSprite(0.46f, 0.70f, 0.82f, SpriteShape::SoftGlow, 1));
    {
        ParticleEmitter em;
        em.enabled = true;
        em.rate = 52.0f;
        em.speedMin = 1.55f;
        em.speedMax = 2.55f;
        em.angleMin = 1.25f;
        em.angleMax = 1.89f;
        em.lifeMin = 0.70f;
        em.lifeMax = 1.35f;
        em.sizeStart = 0.08f;
        em.sizeEnd = 0.012f;
        em.gravity = -3.40f;
        em.colorStart[0] = 0.54f; em.colorStart[1] = 0.76f; em.colorStart[2] = 0.86f;
        em.colorEnd[0]   = 0.28f; em.colorEnd[1]   = 0.42f; em.colorEnd[2]   = 0.64f;
        registry.emitters.Add(cyan, em);
        registry.lights.Add(cyan, MakeLight(0.46f, 0.68f, 0.82f, 1.35f, 3.5f, 1.7f, true));
    }
    registry.SetParent(cyan, emittersGroup, false);

    // 3. Dusty Violet Nebula + Light2D
    EntityID nebula = registry.Create("Violet Nebula");
    registry.transforms.Add(nebula, {-1.45f, 0.85f, 0.0f, 0.46f, 0.46f});
    registry.sprites.Add(nebula, MakeSprite(0.64f, 0.50f, 0.76f, SpriteShape::SoftGlow, 1));
    {
        ParticleEmitter em;
        em.enabled = true;
        em.rate = 44.0f;
        em.speedMin = 0.25f;
        em.speedMax = 0.85f;
        em.angleMin = 0.0f;
        em.angleMax = 6.2831853f;
        em.lifeMin = 0.90f;
        em.lifeMax = 1.80f;
        em.sizeStart = 0.10f;
        em.sizeEnd = 0.02f;
        em.gravity = 0.0f;
        em.colorStart[0] = 0.68f; em.colorStart[1] = 0.54f; em.colorStart[2] = 0.80f;
        em.colorEnd[0]   = 0.36f; em.colorEnd[1]   = 0.28f; em.colorEnd[2]   = 0.54f;
        em.emitShape = 1;
        em.shapeRadius = 0.22f;
        registry.emitters.Add(nebula, em);
        registry.lights.Add(nebula, MakeLight(0.62f, 0.48f, 0.74f, 1.35f, 3.6f, 1.6f, true));
    }
    registry.SetParent(nebula, emittersGroup, false);

    // 4. Soft Gold Sparks + Light2D
    EntityID sparks = registry.Create("Golden Sparks");
    registry.transforms.Add(sparks, {1.45f, 0.85f, 0.0f, 0.42f, 0.42f});
    registry.sprites.Add(sparks, MakeSprite(0.86f, 0.76f, 0.46f, SpriteShape::SoftGlow, 1));
    {
        ParticleEmitter em;
        em.enabled = true;
        em.rate = 48.0f;
        em.speedMin = 0.80f;
        em.speedMax = 2.10f;
        em.angleMin = 0.0f;
        em.angleMax = 6.2831853f;
        em.lifeMin = 0.45f;
        em.lifeMax = 1.05f;
        em.sizeStart = 0.065f;
        em.sizeEnd = 0.008f;
        em.gravity = -1.80f;
        em.colorStart[0] = 0.88f; em.colorStart[1] = 0.78f; em.colorStart[2] = 0.48f;
        em.colorEnd[0]   = 0.70f; em.colorEnd[1]   = 0.48f; em.colorEnd[2]   = 0.24f;
        registry.emitters.Add(sparks, em);
        registry.lights.Add(sparks, MakeLight(0.86f, 0.74f, 0.42f, 1.35f, 3.5f, 1.7f, true));
    }
    registry.SetParent(sparks, emittersGroup, false);

    // --- Ambient Orbs group (subtle painterly halos & muted orbs) ---
    EntityID orbsGroup = AddGroup(registry, "Ambient Orbs");
    struct OrbSpec { const char* name; float x, y, size, r, g, b, alpha; SpriteShape shape; int layer; };
    const OrbSpec orbs[] = {
        {"Flame Halo",     -1.45f, -0.85f, 1.85f, 0.78f, 0.50f, 0.28f, 0.20f, SpriteShape::SoftGlow, -1},
        {"Cyan Halo",       1.45f, -0.85f, 1.85f, 0.38f, 0.58f, 0.72f, 0.20f, SpriteShape::SoftGlow, -1},
        {"Nebula Halo",    -1.45f,  0.85f, 2.10f, 0.56f, 0.42f, 0.68f, 0.20f, SpriteShape::SoftGlow, -1},
        {"Sparks Halo",     1.45f,  0.85f, 1.85f, 0.78f, 0.66f, 0.38f, 0.20f, SpriteShape::SoftGlow, -1},
        {"Orb Accent NW",  -2.55f,  1.65f, 0.22f, 0.58f, 0.66f, 0.78f, 0.62f, SpriteShape::Circle,   -2},
        {"Orb Accent NE",   2.50f,  1.70f, 0.18f, 0.80f, 0.74f, 0.56f, 0.66f, SpriteShape::Circle,   -2},
        {"Orb Accent Mid",  0.00f,  0.05f, 0.34f, 0.52f, 0.62f, 0.74f, 0.42f, SpriteShape::SoftGlow, -2},
        {"Orb Accent SW",  -2.45f, -1.65f, 0.20f, 0.76f, 0.56f, 0.44f, 0.58f, SpriteShape::Circle,   -2},
        {"Orb Accent SE",   2.45f, -1.60f, 0.24f, 0.46f, 0.68f, 0.72f, 0.58f, SpriteShape::Circle,   -2},
    };
    for (const auto& o : orbs) {
        EntityID id = registry.Create(o.name);
        registry.Layer(id) = 7;
        registry.transforms.Add(id, {o.x, o.y, 0.0f, o.size, o.size});
        registry.sprites.Add(id, MakeSprite(o.r, o.g, o.b, o.shape, o.layer, o.alpha));
        registry.SetParent(id, orbsGroup, false);
    }

    // --- HUD group (UI Title Banner) ---
    EntityID hudGroup = AddGroup(registry, "HUD");
    {
        EntityID banner = registry.Create("HUD Gallery Banner");
        registry.Layer(banner) = 7;
        registry.transforms.Add(banner, {0.0f, 0.0f, 0.0f, 0.1f, 0.1f});
        UIElement ui;
        ui.kind = UIKind::Panel;
        ui.anchor = UIAnchor::BottomCenter;
        ui.offsetX = 0.0f;
        ui.offsetY = 38.0f;
        ui.width = 270.0f;
        ui.height = 32.0f;
        ui.text = "2D LIGHTING & PARTICLE SHOWCASE";
        registry.uiElements.Add(banner, ui);
        registry.SetParent(banner, hudGroup, false);
    }

    Logger::Info("Loaded built-in demo: Particle Showcase", "Scene");
    return flame;
}

EntityID LoadDemoTilemapDungeon(Registry& registry, Camera& cam, SceneSettings& settings) {
    registry.Clear();

    cam.x = 0.0f;
    cam.y = 0.0f;
    cam.zoom = 0.40f;
    cam.followPlayer = true;
    cam.followSmooth = 8.0f;

    settings = SceneSettings{};
    settings.showGrid = true;
    settings.snapEnabled = false;
    settings.showColliders = false;
    settings.showVelocities = false;
    settings.gravity = -12.0f;
    settings.bgColor[0] = 0.17f;
    settings.bgColor[1] = 0.19f;
    settings.bgColor[2] = 0.23f;
    settings.currentScenePath = "scenes/demo_dungeon.wary";
    settings.lighting.enabled = true;
    settings.lighting.ambientColor[0] = 0.66f;
    settings.lighting.ambientColor[1] = 0.69f;
    settings.lighting.ambientColor[2] = 0.76f;
    settings.lighting.ambientIntensity = 0.76f;
    settings.lighting.vignette = false;
    settings.lighting.vignetteStrength = 0.12f;

    // --- Main Camera (top-level) ---
    AddMainCamera(registry, 0.0f, 0.0f, 0.40f, settings.bgColor, true);

    // --- Player (top-level, muted terracotta) + Child Lantern ---
    EntityID player = registry.Create("Dungeon Hero");
    registry.Tag(player) = "Player";
    registry.Layer(player) = 1;
    registry.transforms.Add(player, {-2.50f, -1.25f, 0.0f, 0.40f, 0.48f});
    registry.sprites.Add(player, MakeSprite(0.76f, 0.44f, 0.36f, SpriteShape::RoundedQuad, 2));

    Physics playerPhys;
    playerPhys.hasGravity = true;
    playerPhys.isStatic = false;
    playerPhys.bodyType = BodyType::Dynamic;
    playerPhys.restitution = 0.0f;
    playerPhys.friction = 0.85f;
    registry.physics.Add(player, playerPhys);

    Gameplay playerGame;
    playerGame.role = EntityRole::Player;
    playerGame.moveSpeed = 3.4f;
    playerGame.jumpForce = 5.8f;
    playerGame.originX = -2.50f;
    playerGame.originY = -1.25f;
    registry.gameplay.Add(player, playerGame);

    AudioSource playerAudio;
    playerAudio.clipName = "jump";
    playerAudio.volume = 0.75f;
    playerAudio.playOnAwake = false;
    registry.audioSources.Add(player, playerAudio);

    EntityID lantern = registry.Create("Hero Lantern");
    registry.Tag(lantern) = "Player";
    registry.Layer(lantern) = 7;
    registry.transforms.Add(lantern, {0.42f, 0.12f, 0.0f, 0.32f, 0.28f});
    registry.sprites.Add(lantern, MakeSprite(0.88f, 0.74f, 0.46f, SpriteShape::Circle, 3));
    registry.lights.Add(lantern, MakeLight(0.88f, 0.72f, 0.46f, 1.15f, 3.1f, 1.7f, true));
    registry.SetParent(lantern, player, false);

    // --- Tilemap2D Dungeon Room (top-level; 14x9 cells, cell = 0.5 x 0.5 -> X [-3.5, 3.5], Y [-2.25, 2.25]) ---
    {
        EntityID mapEnt = registry.Create("Dungeon Tilemap");
        registry.Tag(mapEnt) = "Ground";
        registry.Layer(mapEnt) = 2; // Ground
        registry.transforms.Add(mapEnt, {0.0f, 0.0f, 0.0f, 1.0f, 1.0f});

        Tilemap2D tm;
        tm.cellWidth = 0.5f;
        tm.cellHeight = 0.5f;
        tm.layer = -1;

        TileCell wallTile;
        wallTile.color[0] = 0.38f; wallTile.color[1] = 0.41f; wallTile.color[2] = 0.48f;
        wallTile.shape = SpriteShape::RoundedQuad;
        wallTile.solid = true;

        TileCell ledgeTile;
        ledgeTile.color[0] = 0.45f; ledgeTile.color[1] = 0.50f; ledgeTile.color[2] = 0.58f;
        ledgeTile.shape = SpriteShape::RoundedQuad;
        ledgeTile.solid = true;

        TileCell floorBgTile;
        floorBgTile.color[0] = 0.24f; floorBgTile.color[1] = 0.27f; floorBgTile.color[2] = 0.33f;
        floorBgTile.shape = SpriteShape::Quad;
        floorBgTile.solid = false;

        for (int gy = -4; gy <= 4; ++gy) {
            for (int gx = -7; gx <= 6; ++gx) {
                const bool isBorder = (gx == -7 || gx == 6 || gy == -4 || gy == 4);
                if (isBorder) {
                    tm.SetTile(gx, gy, wallTile);
                } else {
                    tm.SetTile(gx, gy, floorBgTile);
                }
            }
        }

        // Interior dungeon stone ledges (jump height ~1.40u = 2.8 cells!)
        for (int gx = -5; gx <= -3; ++gx) tm.SetTile(gx, -1, ledgeTile);
        for (int gx = -1; gx <=  1; ++gx) tm.SetTile(gx,  0, ledgeTile);
        for (int gx =  3; gx <=  5; ++gx) tm.SetTile(gx,  1, ledgeTile);

        registry.tilemaps.Add(mapEnt, std::move(tm));
    }

    // --- Torches group (3 Animated Warm Candlelight Dungeon Torches) ---
    EntityID torchesGroup = AddGroup(registry, "Torches");
    struct TorchSpec { const char* name; float x, y, phaseOffset; };
    const TorchSpec torches[] = {
        {"Torch West",   -2.25f,  0.70f, 0.0f},
        {"Torch Center",  0.00f,  1.45f, 0.45f},
        {"Torch East",    1.35f,  1.45f, 0.90f},
    };
    for (const auto& ts : torches) {
        EntityID torch = registry.Create(ts.name);
        registry.Layer(torch) = 7;
        registry.transforms.Add(torch, {ts.x, ts.y, 0.0f, 0.34f, 0.34f});
        registry.sprites.Add(torch, MakeSprite(0.88f, 0.66f, 0.40f, SpriteShape::SoftGlow, 1, 0.88f));
        registry.lights.Add(torch, MakeLight(0.88f, 0.66f, 0.40f, 1.35f, 3.3f, 1.7f, true));

        Animator2D anim;
        anim.playing = true;
        anim.loop = true;
        anim.duration = 1.2f;
        anim.currentTime = ts.phaseOffset;
        anim.keyframes = {
            {0.00f, AnimProperty::ScaleX, 0.30f, true},
            {0.35f, AnimProperty::ScaleX, 0.40f, true},
            {0.75f, AnimProperty::ScaleX, 0.32f, true},
            {1.20f, AnimProperty::ScaleX, 0.30f, true},
            {0.00f, AnimProperty::ScaleY, 0.32f, true},
            {0.40f, AnimProperty::ScaleY, 0.44f, true},
            {0.80f, AnimProperty::ScaleY, 0.33f, true},
            {1.20f, AnimProperty::ScaleY, 0.32f, true},
            {0.00f, AnimProperty::Alpha,  0.76f, true},
            {0.45f, AnimProperty::Alpha,  0.94f, true},
            {0.90f, AnimProperty::Alpha,  0.80f, true},
            {1.20f, AnimProperty::Alpha,  0.76f, true},
        };
        registry.animators.Add(torch, anim);

        ParticleEmitter em;
        em.enabled = true;
        em.rate = 16.0f;
        em.speedMin = 0.25f;
        em.speedMax = 0.75f;
        em.angleMin = 1.25f;
        em.angleMax = 1.89f;
        em.lifeMin = 0.35f;
        em.lifeMax = 0.80f;
        em.sizeStart = 0.055f;
        em.sizeEnd = 0.01f;
        em.gravity = 0.55f;
        em.colorStart[0] = 0.90f; em.colorStart[1] = 0.74f; em.colorStart[2] = 0.42f;
        em.colorEnd[0]   = 0.70f; em.colorEnd[1]   = 0.36f; em.colorEnd[2]   = 0.20f;
        registry.emitters.Add(torch, em);
        registry.SetParent(torch, torchesGroup, false);
    }

    // --- World Objects group (Patrol Sentry, 3 Antique Gold Relics, Dungeon Exit) ---
    EntityID worldGroup = AddGroup(registry, "World Objects");
    {
        EntityID sentry = registry.Create("Patrol Sentry");
        registry.Tag(sentry) = "Enemy";
        registry.Layer(sentry) = 3; // Enemy
        registry.transforms.Add(sentry, {0.25f, -1.27f, 0.0f, 0.44f, 0.44f});
        registry.sprites.Add(sentry, MakeSprite(0.68f, 0.32f, 0.34f, SpriteShape::RoundedQuad, 2));

        Physics p;
        p.hasGravity = false;
        p.isStatic = false;
        p.bodyType = BodyType::Kinematic;
        p.isTrigger = true;
        registry.physics.Add(sentry, p);

        Gameplay g;
        g.role = EntityRole::Hazard;
        g.originX = 0.25f;
        g.originY = -1.27f;
        registry.gameplay.Add(sentry, g);

        ScriptComponent sc;
        sc.enabled = true;
        sc.scriptName = "PatrolSentry";
        sc.sourceCode = "// Oscillate sentry along the dungeon floor\nvarA = varA + dt * 1.8\nx = originX + sin(varA) * 1.5";
        registry.scripts.Add(sentry, sc);

        registry.lights.Add(sentry, MakeLight(0.74f, 0.36f, 0.36f, 0.90f, 2.2f, 1.8f, true));
        registry.SetParent(sentry, worldGroup, false);
    }

    registry.SetParent(AddCollectible(registry, "Dungeon Relic 1", -1.75f,  0.35f, 0.0f, true), worldGroup, false);
    registry.SetParent(AddCollectible(registry, "Dungeon Relic 2",  0.25f,  0.90f, 1.5f, true), worldGroup, false);
    registry.SetParent(AddCollectible(registry, "Dungeon Relic 3",  1.50f, -1.15f, 3.0f, true), worldGroup, false);

    {
        EntityID exitPortal = registry.Create("Dungeon Exit");
        registry.Tag(exitPortal) = "Goal";
        registry.Layer(exitPortal) = 6;
        registry.transforms.Add(exitPortal, {2.25f, 1.46f, 0.0f, 0.50f, 0.90f});
        registry.sprites.Add(exitPortal, MakeSprite(0.36f, 0.64f, 0.60f, SpriteShape::RoundedQuad, 1));

        Physics p;
        p.hasGravity = false;
        p.isStatic = true;
        p.bodyType = BodyType::Static;
        p.isTrigger = true;
        registry.physics.Add(exitPortal, p);

        Gameplay g;
        g.role = EntityRole::Goal;
        g.originX = 2.25f;
        g.originY = 1.46f;
        registry.gameplay.Add(exitPortal, g);

        registry.lights.Add(exitPortal, MakeLight(0.40f, 0.70f, 0.66f, 1.25f, 3.2f, 1.7f, true));

        AudioSource audio;
        audio.clipName = "victory";
        audio.volume = 0.85f;
        audio.playOnAwake = false;
        registry.audioSources.Add(exitPortal, audio);
        registry.SetParent(exitPortal, worldGroup, false);
    }

    Logger::Info("Loaded built-in demo: Tilemap Dungeon", "Scene");
    return player;
}

EntityID LoadBlankScene(Registry& registry, Camera& cam, SceneSettings& settings) {
    registry.Clear();

    cam.x = 0.0f;
    cam.y = 0.0f;
    cam.zoom = 0.65f;
    cam.followPlayer = true;
    cam.followSmooth = 8.0f;

    settings = SceneSettings{};
    settings.bgColor[0] = 0.21f;
    settings.bgColor[1] = 0.23f;
    settings.bgColor[2] = 0.27f;
    settings.lighting.enabled = true;
    settings.lighting.ambientColor[0] = 0.78f;
    settings.lighting.ambientColor[1] = 0.80f;
    settings.lighting.ambientColor[2] = 0.86f;
    settings.lighting.ambientIntensity = 0.90f;
    settings.lighting.vignette = false;

    AddMainCamera(registry, 0.0f, 0.0f, 0.65f, settings.bgColor, true);
    AddStaticPlatform(registry, "Ground Floor", 0.0f, -0.90f, 5.0f, 0.40f, 0.42f, 0.48f, 0.56f);

    EntityID player = registry.Create("Player");
    registry.Tag(player) = "Player";
    registry.Layer(player) = 1;
    registry.transforms.Add(player, {0.0f, -0.44f, 0.0f, 0.45f, 0.50f});
    registry.sprites.Add(player, MakeSprite(0.76f, 0.44f, 0.36f, SpriteShape::RoundedQuad, 1));

    Physics phys;
    phys.hasGravity = true;
    phys.isStatic = false;
    phys.bodyType = BodyType::Dynamic;
    phys.restitution = 0.0f;
    phys.friction = 0.85f;
    phys.gravityScale = 1.0f;
    registry.physics.Add(player, phys);

    Gameplay game;
    game.role = EntityRole::Player;
    game.moveSpeed = 3.4f;
    game.jumpForce = 5.6f;
    game.originX = 0.0f;
    game.originY = -0.44f;
    registry.gameplay.Add(player, game);

    Logger::Info("Loaded blank scene", "Scene");
    return player;
}

} // namespace SceneSerializer
