#ifndef COMPONENTS_H
#define COMPONENTS_H

#include <string>
#include <utility>
#include <vector>

struct Transform {
    float x = 0.0f, y = 0.0f, rotation = 0.0f, sx = 1.0f, sy = 1.0f;
};

enum class SpriteShape : int {
    Quad = 0,
    Circle = 1,
    RoundedQuad = 2,
    SoftGlow = 3
};

enum class EntityRole : int {
    None = 0,
    Player = 1,
    Collectible = 2,
    Hazard = 3,
    Goal = 4,
    MovingPlatform = 5,
    BouncePad = 6
};

enum class BodyType : int {
    Dynamic = 0,
    Kinematic = 1,
    Static = 2
};

enum class ColliderShape : int {
    Box = 0,
    Circle = 1
};

enum class AnimProperty : int {
    PosX = 0,
    PosY = 1,
    Rotation = 2,
    ScaleX = 3,
    ScaleY = 4,
    Alpha = 5
};

enum class UIKind : int {
    Text = 0,
    Panel = 1,
    ProgressBar = 2
};

enum class UIAnchor : int {
    TopLeft = 0,
    TopCenter = 1,
    TopRight = 2,
    Center = 3,
    BottomLeft = 4,
    BottomCenter = 5,
    BottomRight = 6
};

struct Sprite {
    float color[3] = {1.0f, 1.0f, 1.0f};
    std::string textureName = "default";
    float alpha = 1.0f;
    int layer = 0;
    bool flipX = false;
    bool flipY = false;
    SpriteShape shape = SpriteShape::Quad;
    int gridCols = 1;
    int gridRows = 1;
    int frameIndex = 0;
};

struct Physics {
    bool hasGravity = false;
    bool isStatic = false;
    float vy = 0.0f;
    float vx = 0.0f;
    bool isTrigger = false;
    float restitution = 0.2f;
    float friction = 0.88f;
    float gravityScale = 1.0f;
    bool grounded = false;
    BodyType bodyType = BodyType::Dynamic;
    ColliderShape colliderShape = ColliderShape::Box;
    float colliderOffsetX = 0.0f;
    float colliderOffsetY = 0.0f;
    float colliderSizeScaleX = 1.0f;
    float colliderSizeScaleY = 1.0f;
    float mass = 1.0f;
    float linearDrag = 0.02f;
    float angularVelocity = 0.0f;
    bool freezeRotation = true;
};

struct ParticleEmitter {
    bool enabled = true;
    float rate = 24.0f;
    float accumulator = 0.0f;
    float speedMin = 0.4f;
    float speedMax = 1.4f;
    float angleMin = 0.0f;
    float angleMax = 6.2831853f;
    float lifeMin = 0.4f;
    float lifeMax = 1.1f;
    float sizeStart = 0.06f;
    float sizeEnd = 0.01f;
    float gravity = -1.2f;
    float colorStart[3] = {1.0f, 0.85f, 0.2f};
    float colorEnd[3] = {1.0f, 0.25f, 0.05f};
    int emitShape = 0; // 0=Point, 1=Circle, 2=Box
    float shapeRadius = 0.15f;
};

struct Gameplay {
    EntityRole role = EntityRole::None;
    float moveSpeed = 3.2f;
    float jumpForce = 5.4f;
    float patrolDistance = 1.5f;
    float patrolSpeed = 1.2f;
    int patrolAxis = 0; // 0=X, 1=Y
    float bounceForce = 7.4f;
    float originX = 0.0f;
    float originY = 0.0f;
    float phase = 0.0f;
};

struct Camera2D {
    bool isPrimary = true;
    float orthoSize = 2.4f;
    float zoom = 0.42f;
    float bgColor[3] = {0.07f, 0.08f, 0.11f};
    bool followPlayer = true;
    float followSmooth = 8.0f;
    float deadzoneX = 0.0f;
    float deadzoneY = 0.0f;
};

struct Light2D {
    bool enabled = true;
    float color[3] = {1.0f, 0.85f, 0.55f};
    float intensity = 1.2f;
    float radius = 2.5f;
    float falloff = 1.8f;
    bool castGlow = true;
};

struct AudioSource {
    std::string clipName = "coin";
    float volume = 0.8f;
    float pitch = 1.0f;
    bool loop = false;
    bool playOnAwake = false;
    bool spatial = false;
    float maxDistance = 8.0f;
    int runtimeVoiceId = -1;
};

struct AnimKeyframe {
    float time = 0.0f;
    AnimProperty prop = AnimProperty::PosY;
    float value = 0.0f;
    bool easeInOut = true;
};

struct Animator2D {
    bool playing = true;
    bool loop = true;
    float duration = 2.0f;
    float currentTime = 0.0f;
    float speed = 1.0f;
    bool animateSpriteSheet = false;
    int startFrame = 0;
    int endFrame = 0;
    float spriteFps = 8.0f;
    std::vector<AnimKeyframe> keyframes;
};

struct TileCell {
    int gx = 0;
    int gy = 0;
    float color[3] = {0.32f, 0.42f, 0.56f};
    SpriteShape shape = SpriteShape::RoundedQuad;
    std::string textureName = "default";
    bool solid = true;
};

struct Tilemap2D {
    float cellWidth = 0.5f;
    float cellHeight = 0.5f;
    int layer = -1;
    std::vector<TileCell> tiles;

    // Cell (gx, gy) spans [gx*cellW, (gx+1)*cellW] x [gy*cellH, (gy+1)*cellH] in local space.
    float CellCenterX(int gx) const { return (static_cast<float>(gx) + 0.5f) * cellWidth; }
    float CellCenterY(int gy) const { return (static_cast<float>(gy) + 0.5f) * cellHeight; }

    TileCell* FindTile(int gx, int gy) {
        for (auto& tile : tiles) {
            if (tile.gx == gx && tile.gy == gy) {
                return &tile;
            }
        }
        return nullptr;
    }

    const TileCell* FindTile(int gx, int gy) const {
        for (const auto& tile : tiles) {
            if (tile.gx == gx && tile.gy == gy) {
                return &tile;
            }
        }
        return nullptr;
    }

    void SetTile(int gx, int gy, const TileCell& cell) {
        TileCell copy = cell;
        copy.gx = gx;
        copy.gy = gy;
        if (TileCell* existing = FindTile(gx, gy)) {
            *existing = std::move(copy);
        } else {
            tiles.push_back(std::move(copy));
        }
    }

    bool RemoveTile(int gx, int gy) {
        for (auto it = tiles.begin(); it != tiles.end(); ++it) {
            if (it->gx == gx && it->gy == gy) {
                tiles.erase(it);
                return true;
            }
        }
        return false;
    }
};

struct ScriptComponent {
    bool enabled = true;
    std::string scriptName = "CustomBehaviour";
    std::string sourceCode;
    std::string lastError;
    float timer = 0.0f;
    float varA = 0.0f;
    float varB = 0.0f;
    bool started = false;
};

struct UIElement {
    UIKind kind = UIKind::Text;
    UIAnchor anchor = UIAnchor::TopLeft;
    float offsetX = 16.0f;
    float offsetY = 16.0f;
    float width = 180.0f;
    float height = 34.0f;
    std::string text = "HUD Text";
    float color[4] = {0.95f, 0.96f, 0.98f, 1.0f};
    float bgColor[4] = {0.08f, 0.10f, 0.14f, 0.72f};
    float value = 0.75f; // for ProgressBar
    bool bindToScore = false;
    bool bindToCoins = false;
    bool bindToTimer = false;
};

inline const char* SpriteShapeName(SpriteShape shape) {
    switch (shape) {
        case SpriteShape::Quad:        return "Quad";
        case SpriteShape::Circle:      return "Circle";
        case SpriteShape::RoundedQuad: return "Rounded Quad";
        case SpriteShape::SoftGlow:    return "Soft Glow";
    }
    return "Quad";
}

inline const char* EntityRoleName(EntityRole role) {
    switch (role) {
        case EntityRole::None:           return "None";
        case EntityRole::Player:         return "Player";
        case EntityRole::Collectible:    return "Collectible";
        case EntityRole::Hazard:         return "Hazard";
        case EntityRole::Goal:           return "Goal";
        case EntityRole::MovingPlatform: return "Moving Platform";
        case EntityRole::BouncePad:      return "Bounce Pad";
    }
    return "None";
}

inline const char* BodyTypeName(BodyType type) {
    switch (type) {
        case BodyType::Dynamic:   return "Dynamic";
        case BodyType::Kinematic: return "Kinematic";
        case BodyType::Static:    return "Static";
    }
    return "Dynamic";
}

inline const char* ColliderShapeName(ColliderShape shape) {
    switch (shape) {
        case ColliderShape::Box:    return "Box";
        case ColliderShape::Circle: return "Circle";
    }
    return "Box";
}

inline const char* AnimPropertyName(AnimProperty prop) {
    switch (prop) {
        case AnimProperty::PosX:     return "Pos X";
        case AnimProperty::PosY:     return "Pos Y";
        case AnimProperty::Rotation: return "Rotation";
        case AnimProperty::ScaleX:   return "Scale X";
        case AnimProperty::ScaleY:   return "Scale Y";
        case AnimProperty::Alpha:    return "Alpha";
    }
    return "Pos Y";
}

inline const char* UIKindName(UIKind kind) {
    switch (kind) {
        case UIKind::Text:        return "Text";
        case UIKind::Panel:       return "Panel";
        case UIKind::ProgressBar: return "Progress Bar";
    }
    return "Text";
}

inline const char* UIAnchorName(UIAnchor anchor) {
    switch (anchor) {
        case UIAnchor::TopLeft:      return "Top Left";
        case UIAnchor::TopCenter:    return "Top Center";
        case UIAnchor::TopRight:     return "Top Right";
        case UIAnchor::Center:       return "Center";
        case UIAnchor::BottomLeft:   return "Bottom Left";
        case UIAnchor::BottomCenter: return "Bottom Center";
        case UIAnchor::BottomRight:  return "Bottom Right";
    }
    return "Top Left";
}

#endif
