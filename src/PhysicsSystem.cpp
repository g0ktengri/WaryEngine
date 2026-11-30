#include "PhysicsSystem.h"
#include "AudioSystem.h"
#include "Input.h"
#include "Logger.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kCoyoteTime = 0.09f;
constexpr float kJumpBufferTime = 0.10f;
constexpr float kFallRespawnY = -8.0f;
constexpr float kMaxVelX = 25.0f;
constexpr float kMaxVelY = 30.0f;

struct AABB {
    float minX = 0.0f;
    float maxX = 0.0f;
    float minY = 0.0f;
    float maxY = 0.0f;
};

struct WorldCollider {
    EntityID id = kNullEntity;
    int layer = 0;
    ColliderShape shape = ColliderShape::Box;
    float cx = 0.0f;
    float cy = 0.0f;
    float hx = 0.5f;
    float hy = 0.5f;
    float radius = 0.5f;
    float friction = 0.88f;
    float restitution = 0.1f;
    bool isTile = false;

    AABB Box() const {
        if (shape == ColliderShape::Circle) {
            return {cx - radius, cx + radius, cy - radius, cy + radius};
        }
        return {cx - hx, cx + hx, cy - hy, cy + hy};
    }
};

inline bool OverlapsAABB(const AABB& a, const AABB& b) {
    return (a.minX < b.maxX) && (a.maxX > b.minX) &&
           (a.minY < b.maxY) && (a.maxY > b.minY);
}

inline WorldCollider MakeWorldCollider(EntityID id, int layer, const Transform& wt, const Physics& p) {
    WorldCollider c;
    c.id = id;
    c.layer = layer;
    c.shape = p.colliderShape;
    c.cx = wt.x + p.colliderOffsetX;
    c.cy = wt.y + p.colliderOffsetY;
    const float sx = std::max(0.01f, std::abs(wt.sx * p.colliderSizeScaleX));
    const float sy = std::max(0.01f, std::abs(wt.sy * p.colliderSizeScaleY));
    c.hx = sx * 0.5f;
    c.hy = sy * 0.5f;
    c.radius = 0.5f * std::max(sx, sy);
    c.friction = p.friction;
    c.restitution = p.restitution;
    c.isTile = false;
    return c;
}

inline WorldCollider MakeTransformBoxCollider(EntityID id, int layer, const Transform& wt) {
    WorldCollider c;
    c.id = id;
    c.layer = layer;
    c.shape = ColliderShape::Box;
    c.cx = wt.x;
    c.cy = wt.y;
    c.hx = std::max(0.005f, std::abs(wt.sx) * 0.5f);
    c.hy = std::max(0.005f, std::abs(wt.sy) * 0.5f);
    c.radius = std::max(c.hx, c.hy);
    return c;
}

// Computes overlap contact between two colliders. Normal (nx, ny) points from A toward B.
bool ComputeContact(const WorldCollider& a, const WorldCollider& b,
                    float& outNx, float& outNy, float& outPen) {
    if (a.shape == ColliderShape::Box && b.shape == ColliderShape::Box) {
        const AABB ba = a.Box();
        const AABB bb = b.Box();
        const float ox = std::min(ba.maxX, bb.maxX) - std::max(ba.minX, bb.minX);
        const float oy = std::min(ba.maxY, bb.maxY) - std::max(ba.minY, bb.minY);
        if (ox <= 0.0f || oy <= 0.0f) {
            return false;
        }
        if (ox < oy) {
            outNx = (b.cx >= a.cx) ? 1.0f : -1.0f;
            outNy = 0.0f;
            outPen = ox;
        } else {
            outNx = 0.0f;
            outNy = (b.cy >= a.cy) ? 1.0f : -1.0f;
            outPen = oy;
        }
        return true;
    }

    if (a.shape == ColliderShape::Circle && b.shape == ColliderShape::Circle) {
        const float dx = b.cx - a.cx;
        const float dy = b.cy - a.cy;
        const float rSum = a.radius + b.radius;
        const float distSq = dx * dx + dy * dy;
        if (distSq >= rSum * rSum) {
            return false;
        }
        if (distSq > 1e-10f) {
            const float dist = std::sqrt(distSq);
            outNx = dx / dist;
            outNy = dy / dist;
            outPen = rSum - dist;
        } else {
            outNx = 0.0f;
            outNy = 1.0f;
            outPen = rSum;
        }
        return true;
    }

    // Circle vs Box (handle both orderings).
    const bool aIsCircle = (a.shape == ColliderShape::Circle);
    const WorldCollider& circ = aIsCircle ? a : b;
    const WorldCollider& boxC = aIsCircle ? b : a;
    const AABB box = boxC.Box();

    const float qx = std::clamp(circ.cx, box.minX, box.maxX);
    const float qy = std::clamp(circ.cy, box.minY, box.maxY);
    const float dx = circ.cx - qx;
    const float dy = circ.cy - qy;
    const float distSq = dx * dx + dy * dy;

    float nx = 0.0f; // from box -> circle
    float ny = 0.0f;
    float pen = 0.0f;

    if (distSq > 1e-10f) {
        if (distSq >= circ.radius * circ.radius) {
            return false;
        }
        const float dist = std::sqrt(distSq);
        nx = dx / dist;
        ny = dy / dist;
        pen = circ.radius - dist;
    } else {
        // Circle center is inside the box: push out toward nearest face.
        const float dLeft   = circ.cx - box.minX;
        const float dRight  = box.maxX - circ.cx;
        const float dBottom = circ.cy - box.minY;
        const float dTop    = box.maxY - circ.cy;
        float minD = dLeft;
        nx = -1.0f; ny = 0.0f;
        if (dRight < minD)  { minD = dRight;  nx = 1.0f;  ny = 0.0f;  }
        if (dBottom < minD) { minD = dBottom; nx = 0.0f;  ny = -1.0f; }
        if (dTop < minD)    { minD = dTop;    nx = 0.0f;  ny = 1.0f;  }
        pen = minD + circ.radius;
    }

    // Orient normal from A -> B.
    if (aIsCircle) {
        outNx = -nx;
        outNy = -ny;
    } else {
        outNx = nx;
        outNy = ny;
    }
    outPen = pen;
    return true;
}

inline bool TestOverlap(const WorldCollider& a, const WorldCollider& b) {
    float nx = 0.0f, ny = 0.0f, pen = 0.0f;
    return ComputeContact(a, b, nx, ny, pen);
}

inline void TranslateEntityWorld(Registry& registry, EntityID id, float dx, float dy) {
    if (dx == 0.0f && dy == 0.0f) {
        return;
    }
    if (registry.GetParent(id) == kNullEntity) {
        Transform& t = registry.transforms.Get(id);
        t.x += dx;
        t.y += dy;
    } else {
        Transform wt = registry.GetWorldTransform(id);
        wt.x += dx;
        wt.y += dy;
        registry.SetWorldTransform(id, wt);
    }
}

inline bool IsImmovableBody(const Physics& p) {
    return p.isStatic || p.bodyType == BodyType::Static || p.bodyType == BodyType::Kinematic;
}

std::mt19937& Rng() {
    static std::mt19937 rng(0x57415259u); // "WARY"
    return rng;
}

float RandRange(float lo, float hi) {
    if (hi < lo) {
        std::swap(lo, hi);
    }
    if (hi - lo < 1e-6f) {
        return lo;
    }
    std::uniform_real_distribution<float> dist(lo, hi);
    return dist(Rng());
}

void PlayEntityOrDefaultSound(const Registry& registry, EntityID id, AudioSystem* audio,
                              const char* fallbackClip, float fallbackVol) {
    if (!audio) {
        return;
    }
    if (id != kNullEntity && registry.Exists(id) && registry.audioSources.Has(id)) {
        const AudioSource& src = registry.audioSources.Get(id);
        if (!src.clipName.empty()) {
            audio->PlayClip(src.clipName, src.volume, src.pitch, false, 0.0f);
            return;
        }
    }
    audio->PlayClip(fallbackClip, fallbackVol, 1.0f, false, 0.0f);
}

void EmitBouncePadBurst(std::vector<Particle>& particles, float x, float y) {
    const float neonStart[3] = {0.20f, 1.00f, 0.80f};
    const float neonEnd[3]   = {0.10f, 0.55f, 1.00f};
    PhysicsSystem::EmitBurst(particles, x, y, 20, neonStart, neonEnd,
                             0.9f, 2.8f, 0.07f, 0.30f, 0.70f);
}

void EmitRespawnBurst(std::vector<Particle>& particles, float x, float y) {
    const float redStart[3] = {1.00f, 0.32f, 0.16f};
    const float redEnd[3]   = {0.65f, 0.05f, 0.05f};
    PhysicsSystem::EmitBurst(particles, x, y, 28, redStart, redEnd,
                             0.8f, 3.0f, 0.08f, 0.35f, 0.85f);
}

void EmitGoalCelebration(std::vector<Particle>& particles, float x, float y) {
    const float emeraldStart[3] = {0.20f, 1.00f, 0.72f};
    const float emeraldEnd[3]   = {0.10f, 0.60f, 1.00f};
    const float goldStart[3]    = {1.00f, 0.94f, 0.35f};
    const float goldEnd[3]      = {1.00f, 0.45f, 0.10f};
    const float violetStart[3]  = {0.95f, 0.45f, 1.00f};
    const float violetEnd[3]    = {0.35f, 0.25f, 1.00f};

    PhysicsSystem::EmitBurst(particles, x, y, 26, emeraldStart, emeraldEnd,
                             1.0f, 3.4f, 0.09f, 0.50f, 1.15f);
    PhysicsSystem::EmitBurst(particles, x, y, 22, goldStart, goldEnd,
                             0.9f, 3.0f, 0.08f, 0.45f, 1.05f);
    PhysicsSystem::EmitBurst(particles, x, y, 18, violetStart, violetEnd,
                             0.7f, 2.6f, 0.075f, 0.45f, 1.00f);
}

void RespawnPlayer(Registry& registry, EntityID playerId, Physics* pp, const Gameplay& pg,
                   std::vector<Particle>& particles, PlayStats& playStats,
                   float& coyoteTimer, float& jumpBufferTimer,
                   AudioSystem* audio, const std::string& reason) {
    Transform wt = registry.GetWorldTransform(playerId);
    EmitRespawnBurst(particles, wt.x, wt.y);
    if (audio) {
        audio->PlayClip("hit", 0.80f);
    }
    playStats.deaths += 1;
    wt.x = pg.originX;
    wt.y = pg.originY;
    registry.SetWorldTransform(playerId, wt);
    if (pp) {
        pp->vx = 0.0f;
        pp->vy = 0.0f;
        pp->angularVelocity = 0.0f;
        pp->grounded = false;
    }
    coyoteTimer = 0.0f;
    jumpBufferTimer = 0.0f;
    if (!playStats.levelCompleted) {
        playStats.statusMessage = "Respawned!";
    }
    Logger::Warn(reason + " (deaths: " + std::to_string(playStats.deaths) + ")", "Physics");
}

bool RayIntersectsAABB(float ox, float oy, float dx, float dy, float maxDist,
                       const AABB& box, float& outT, float& outNx, float& outNy) {
    float tmin = 0.0f;
    float tmax = maxDist;
    float nx = 0.0f;
    float ny = 0.0f;

    // X slab
    if (std::abs(dx) < 1e-8f) {
        if (ox < box.minX || ox > box.maxX) {
            return false;
        }
    } else {
        const float invD = 1.0f / dx;
        float t1 = (box.minX - ox) * invD;
        float t2 = (box.maxX - ox) * invD;
        float n1 = -1.0f;
        if (t1 > t2) {
            std::swap(t1, t2);
            n1 = 1.0f;
        }
        if (t1 > tmin) {
            tmin = t1;
            nx = n1;
            ny = 0.0f;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) {
            return false;
        }
    }

    // Y slab
    if (std::abs(dy) < 1e-8f) {
        if (oy < box.minY || oy > box.maxY) {
            return false;
        }
    } else {
        const float invD = 1.0f / dy;
        float t1 = (box.minY - oy) * invD;
        float t2 = (box.maxY - oy) * invD;
        float n1 = -1.0f;
        if (t1 > t2) {
            std::swap(t1, t2);
            n1 = 1.0f;
        }
        if (t1 > tmin) {
            tmin = t1;
            nx = 0.0f;
            ny = n1;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) {
            return false;
        }
    }

    if (tmin < 0.0f || tmin > maxDist) {
        return false;
    }

    // If ray started inside the box, approximate outward normal opposite ray direction.
    if (nx == 0.0f && ny == 0.0f) {
        nx = -dx;
        ny = -dy;
    }

    outT = tmin;
    outNx = nx;
    outNy = ny;
    return true;
}

bool RayIntersectsCircle(float ox, float oy, float dx, float dy, float maxDist,
                         float cx, float cy, float radius,
                         float& outT, float& outNx, float& outNy) {
    const float fx = ox - cx;
    const float fy = oy - cy;
    const float b = 2.0f * (fx * dx + fy * dy);
    const float c = fx * fx + fy * fy - radius * radius;
    const float disc = b * b - 4.0f * c; // a == 1 since (dx, dy) is normalized
    if (disc < 0.0f) {
        return false;
    }
    const float sqrtDisc = std::sqrt(disc);
    float t = (-b - sqrtDisc) * 0.5f;
    if (t < 0.0f) {
        t = (-b + sqrtDisc) * 0.5f;
    }
    if (t < 0.0f || t > maxDist) {
        return false;
    }

    const float hx = ox + dx * t;
    const float hy = oy + dy * t;
    const float rdx = hx - cx;
    const float rdy = hy - cy;
    const float len = std::sqrt(rdx * rdx + rdy * rdy);
    outT = t;
    if (len > 1e-6f) {
        outNx = rdx / len;
        outNy = rdy / len;
    } else {
        outNx = -dx;
        outNy = -dy;
    }
    return true;
}

} // namespace

void PhysicsSystem::Reset() {
    coyoteTimer = 0.0f;
    jumpBufferTimer = 0.0f;
    prevJumpHeld = false;
}

RaycastHit2D PhysicsSystem::Raycast(const Registry& registry,
                                    const SceneSettings& settings,
                                    float ox, float oy,
                                    float dx, float dy,
                                    float maxDist,
                                    int layerMask,
                                    EntityID ignoreEntity) {
    (void)settings;
    RaycastHit2D best;
    if (maxDist <= 0.0f) {
        return best;
    }

    const float lenSq = dx * dx + dy * dy;
    if (lenSq < 1e-12f) {
        return best;
    }
    const float invLen = 1.0f / std::sqrt(lenSq);
    const float ndx = dx * invLen;
    const float ndy = dy * invLen;

    float bestDist = maxDist;

    // 1. Test active non-trigger physics colliders (Box and Circle).
    const auto& physIds = registry.physics.Ids();
    const auto& physDense = registry.physics.Dense();
    for (std::size_t i = 0; i < physIds.size(); ++i) {
        const EntityID id = physIds[i];
        if (id == ignoreEntity || !registry.Exists(id) ||
            !registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) {
            continue;
        }
        const Physics& p = physDense[i];
        if (p.isTrigger) {
            continue;
        }
        const int layer = registry.Layer(id);
        if (layer < 0 || layer >= LayerMatrix::kLayerCount) {
            continue;
        }
        if ((layerMask & (1 << layer)) == 0) {
            continue;
        }
        if (layer == 7 && layerMask == 0xFF) {
            continue; // Default mask skips IgnoreRaycast layer
        }

        const WorldCollider col = MakeWorldCollider(id, layer, registry.GetWorldTransform(id), p);
        float t = 0.0f, nx = 0.0f, ny = 0.0f;
        bool hit = false;
        if (col.shape == ColliderShape::Circle) {
            hit = RayIntersectsCircle(ox, oy, ndx, ndy, bestDist, col.cx, col.cy, col.radius, t, nx, ny);
        } else {
            hit = RayIntersectsAABB(ox, oy, ndx, ndy, bestDist, col.Box(), t, nx, ny);
        }

        if (hit && t < bestDist) {
            bestDist = t;
            best.hit = true;
            best.entity = id;
            best.distance = t;
            best.x = ox + ndx * t;
            best.y = oy + ndy * t;
            best.normalX = nx;
            best.normalY = ny;
        }
    }

    // 2. Test active solid Tilemap2D cells.
    const auto& tmIds = registry.tilemaps.Ids();
    const auto& tmDense = registry.tilemaps.Dense();
    for (std::size_t i = 0; i < tmIds.size(); ++i) {
        const EntityID tmId = tmIds[i];
        if (tmId == ignoreEntity || !registry.Exists(tmId) ||
            !registry.ActiveInHierarchy(tmId) || !registry.transforms.Has(tmId)) {
            continue;
        }
        const int layer = registry.Layer(tmId);
        if (layer < 0 || layer >= LayerMatrix::kLayerCount) {
            continue;
        }
        if ((layerMask & (1 << layer)) == 0) {
            continue;
        }
        if (layer == 7 && layerMask == 0xFF) {
            continue;
        }

        const Tilemap2D& tm = tmDense[i];
        const Transform tmWorld = registry.GetWorldTransform(tmId);
        const float halfW = std::max(0.005f, std::abs(tm.cellWidth * tmWorld.sx) * 0.5f);
        const float halfH = std::max(0.005f, std::abs(tm.cellHeight * tmWorld.sy) * 0.5f);

        for (const TileCell& cell : tm.tiles) {
            if (!cell.solid) {
                continue;
            }
            const float wx = tmWorld.x + tm.CellCenterX(cell.gx) * tmWorld.sx;
            const float wy = tmWorld.y + tm.CellCenterY(cell.gy) * tmWorld.sy;
            const AABB cellBox{wx - halfW, wx + halfW, wy - halfH, wy + halfH};

            float t = 0.0f, nx = 0.0f, ny = 0.0f;
            if (RayIntersectsAABB(ox, oy, ndx, ndy, bestDist, cellBox, t, nx, ny) && t < bestDist) {
                bestDist = t;
                best.hit = true;
                best.entity = tmId;
                best.distance = t;
                best.x = ox + ndx * t;
                best.y = oy + ndy * t;
                best.normalX = nx;
                best.normalY = ny;
            }
        }
    }

    return best;
}

void PhysicsSystem::EmitBurst(std::vector<Particle>& particles,
                              float x, float y, int count,
                              const float colorStart[3], const float colorEnd[3],
                              float speedMin, float speedMax,
                              float sizeStart,
                              float lifeMin, float lifeMax) {
    if (count <= 0 || particles.size() >= kMaxParticles) {
        return;
    }

    const std::size_t room = kMaxParticles - particles.size();
    const int emitCount = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(count), room));
    const float safeLifeMin = std::max(0.05f, std::min(lifeMin, lifeMax));
    const float safeLifeMax = std::max(safeLifeMin, std::max(lifeMin, lifeMax));

    for (int i = 0; i < emitCount; ++i) {
        const float angle = RandRange(0.0f, kTwoPi);
        const float speed = RandRange(speedMin, speedMax);
        const float life = RandRange(safeLifeMin, safeLifeMax);

        Particle p;
        p.x = x;
        p.y = y;
        p.vx = std::cos(angle) * speed;
        p.vy = std::sin(angle) * speed;
        p.life = life;
        p.maxLife = life;
        p.sizeStart = sizeStart;
        p.sizeEnd = sizeStart * 0.15f;
        p.size = sizeStart;
        p.gravity = -2.2f;
        for (int c = 0; c < 3; ++c) {
            p.colorStart[c] = colorStart[c];
            p.colorEnd[c] = colorEnd[c];
            p.color[c] = colorStart[c];
        }
        particles.push_back(p);
    }
}

void PhysicsSystem::UpdateParticles(Registry& registry,
                                    std::vector<Particle>& particles,
                                    float dt,
                                    bool emitFromEmitters) {
    if (dt <= 0.0f) {
        return;
    }

    if (emitFromEmitters) {
        const auto& emIds = registry.emitters.Ids();
        auto& emDense = registry.emitters.Dense();
        for (std::size_t i = 0; i < emIds.size(); ++i) {
            const EntityID id = emIds[i];
            if (!registry.Exists(id) || !registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) {
                continue;
            }
            ParticleEmitter& em = emDense[i];
            if (!em.enabled || em.rate <= 0.0f) {
                continue;
            }

            em.accumulator = std::min(em.accumulator + em.rate * dt, 64.0f);
            const int toEmit = static_cast<int>(em.accumulator);
            em.accumulator -= static_cast<float>(toEmit);

            if (toEmit <= 0 || particles.size() >= kMaxParticles) {
                continue;
            }

            const Transform wt = registry.GetWorldTransform(id);
            const float radius = std::max(0.0f, em.shapeRadius);
            const float safeLifeMin = std::max(0.05f, std::min(em.lifeMin, em.lifeMax));
            const float safeLifeMax = std::max(safeLifeMin, std::max(em.lifeMin, em.lifeMax));

            for (int k = 0; k < toEmit && particles.size() < kMaxParticles; ++k) {
                const float angle = RandRange(em.angleMin, em.angleMax);
                const float speed = RandRange(em.speedMin, em.speedMax);
                const float life = RandRange(safeLifeMin, safeLifeMax);

                float spawnX = wt.x;
                float spawnY = wt.y;
                if (em.emitShape == 1) {
                    // Circle emit shape (uniform disk of shapeRadius)
                    const float r = radius * std::sqrt(RandRange(0.0f, 1.0f));
                    const float theta = RandRange(0.0f, kTwoPi);
                    spawnX += std::cos(theta) * r;
                    spawnY += std::sin(theta) * r;
                } else if (em.emitShape == 2) {
                    // Box emit shape (respects thin strip geometry like Lava Hazard cleanly)
                    const float halfX = radius;
                    const float halfY = std::min(radius, std::max(0.15f, std::abs(wt.sy) * 0.5f));
                    spawnX += RandRange(-halfX, halfX);
                    spawnY += RandRange(-halfY, halfY);
                } else {
                    // Point emit shape (exact world origin)
                }

                Particle p;
                p.x = spawnX;
                p.y = spawnY;
                p.vx = std::cos(angle) * speed;
                p.vy = std::sin(angle) * speed;
                p.life = life;
                p.maxLife = life;
                p.sizeStart = em.sizeStart;
                p.sizeEnd = em.sizeEnd;
                p.size = em.sizeStart;
                p.gravity = em.gravity;
                for (int c = 0; c < 3; ++c) {
                    p.colorStart[c] = em.colorStart[c];
                    p.colorEnd[c] = em.colorEnd[c];
                    p.color[c] = em.colorStart[c];
                }
                particles.push_back(p);
            }
        }
    }

    // Integrate and age particles using swap-and-pop for O(1) removal.
    std::size_t idx = 0;
    while (idx < particles.size()) {
        Particle& p = particles[idx];
        p.life -= dt;
        if (p.life <= 0.0f) {
            particles[idx] = particles.back();
            particles.pop_back();
            continue;
        }
        p.vy += p.gravity * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;

        const float denom = (p.maxLife > 1e-5f) ? p.maxLife : 1.0f;
        const float u = std::clamp(1.0f - (p.life / denom), 0.0f, 1.0f);
        p.size = p.sizeStart + (p.sizeEnd - p.sizeStart) * u;
        for (int c = 0; c < 3; ++c) {
            p.color[c] = p.colorStart[c] + (p.colorEnd[c] - p.colorStart[c]) * u;
        }
        ++idx;
    }
}

void PhysicsSystem::Step(Registry& registry,
                         std::vector<Particle>& particles,
                         const SceneSettings& settings,
                         PlayStats& playStats,
                         float dt,
                         bool allowPlayerInput,
                         AudioSystem* audio) {
    if (dt <= 0.0f) {
        return;
    }

    if (!playStats.levelCompleted) {
        playStats.elapsedTime += dt;
    }

    // 1. Update MovingPlatforms (carrying entities standing on top) and gentle Collectible bobbing.
    {
        const auto& gameIds = registry.gameplay.Ids();
        auto& gameDense = registry.gameplay.Dense();
        for (std::size_t i = 0; i < gameIds.size(); ++i) {
            const EntityID id = gameIds[i];
            if (!registry.Exists(id) || !registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) {
                continue;
            }
            Gameplay& g = gameDense[i];
            Transform wt = registry.GetWorldTransform(id);

            if (g.role == EntityRole::Collectible) {
                g.phase += dt * 3.0f;
                wt.y = g.originY + std::sin(g.phase) * 0.07f;
                registry.SetWorldTransform(id, wt);
            } else if (g.role == EntityRole::MovingPlatform) {
                const int platLayer = registry.Layer(id);
                const AABB prevBox = registry.physics.Has(id)
                    ? MakeWorldCollider(id, platLayer, wt, registry.physics.Get(id)).Box()
                    : MakeTransformBoxCollider(id, platLayer, wt).Box();

                g.phase += g.patrolSpeed * dt;
                const float offset = std::sin(g.phase) * g.patrolDistance;
                const float newX = (g.patrolAxis == 0) ? (g.originX + offset) : g.originX;
                const float newY = (g.patrolAxis == 1) ? (g.originY + offset) : g.originY;
                const float dx = newX - wt.x;
                const float dy = newY - wt.y;

                // Carry active dynamic solid entities standing on top of the platform.
                const auto& physIds = registry.physics.Ids();
                const auto& physDense = registry.physics.Dense();
                for (std::size_t j = 0; j < physIds.size(); ++j) {
                    const EntityID dynId = physIds[j];
                    if (dynId == id || !registry.Exists(dynId) ||
                        !registry.ActiveInHierarchy(dynId) || !registry.transforms.Has(dynId)) {
                        continue;
                    }
                    const Physics& dp = physDense[j];
                    if (IsImmovableBody(dp) || dp.isTrigger) {
                        continue;
                    }
                    if (!settings.layerMatrix.CanCollide(platLayer, registry.Layer(dynId))) {
                        continue;
                    }
                    const AABB dynBox = MakeWorldCollider(dynId, registry.Layer(dynId),
                                                          registry.GetWorldTransform(dynId), dp).Box();
                    const bool horizOverlap = (dynBox.maxX > prevBox.minX + 0.005f) &&
                                              (dynBox.minX < prevBox.maxX - 0.005f);
                    const bool standingOnTop = (std::abs(dynBox.minY - prevBox.maxY) <= 0.045f) &&
                                               (dp.vy <= 0.15f);
                    if (horizOverlap && standingOnTop) {
                        TranslateEntityWorld(registry, dynId, dx, dy);
                    }
                }

                wt.x = newX;
                wt.y = newY;
                registry.SetWorldTransform(id, wt);
            }
        }
    }

    // 2. Player Controls (horizontal movement + jump with coyote time & jump buffer).
    bool playerMovingHoriz = false;
    {
        float moveDir = 0.0f;
        bool jumpHeld = false;
        if (allowPlayerInput) {
            if (Input::IsKeyDown(SDL_SCANCODE_A) || Input::IsKeyDown(SDL_SCANCODE_LEFT)) {
                moveDir -= 1.0f;
            }
            if (Input::IsKeyDown(SDL_SCANCODE_D) || Input::IsKeyDown(SDL_SCANCODE_RIGHT)) {
                moveDir += 1.0f;
            }
            jumpHeld = Input::IsKeyDown(SDL_SCANCODE_SPACE) ||
                       Input::IsKeyDown(SDL_SCANCODE_W) ||
                       Input::IsKeyDown(SDL_SCANCODE_UP);
        }
        const bool jumpJustPressed = jumpHeld && !prevJumpHeld;
        prevJumpHeld = jumpHeld;

        if (jumpJustPressed) {
            jumpBufferTimer = kJumpBufferTime;
        } else {
            jumpBufferTimer = std::max(0.0f, jumpBufferTimer - dt);
        }

        playerMovingHoriz = (moveDir != 0.0f);

        const auto& gameIds = registry.gameplay.Ids();
        const auto& gameDense = registry.gameplay.Dense();
        for (std::size_t i = 0; i < gameIds.size(); ++i) {
            const EntityID id = gameIds[i];
            if (gameDense[i].role != EntityRole::Player) {
                continue;
            }
            if (!registry.Exists(id) || !registry.ActiveInHierarchy(id) ||
                !registry.transforms.Has(id) || !registry.physics.Has(id)) {
                continue;
            }

            const Gameplay& g = gameDense[i];
            const Transform wt = registry.GetWorldTransform(id);
            Physics& p = registry.physics.Get(id);

            if (p.grounded) {
                coyoteTimer = kCoyoteTime;
            } else {
                coyoteTimer = std::max(0.0f, coyoteTimer - dt);
            }

            if (allowPlayerInput) {
                const float targetVx = moveDir * g.moveSpeed;
                if (moveDir != 0.0f) {
                    const float accel = p.grounded ? 34.0f : 22.0f;
                    const float step = accel * dt;
                    if (p.vx < targetVx) {
                        p.vx = std::min(targetVx, p.vx + step);
                    } else if (p.vx > targetVx) {
                        p.vx = std::max(targetVx, p.vx - step);
                    }
                    if (registry.sprites.Has(id)) {
                        registry.sprites.Get(id).flipX = (moveDir < 0.0f);
                    }
                } else if (!p.grounded) {
                    p.vx *= std::max(0.0f, 1.0f - 1.5f * dt);
                }

                if (jumpBufferTimer > 0.0f && coyoteTimer > 0.0f) {
                    p.vy = g.jumpForce;
                    p.grounded = false;
                    coyoteTimer = 0.0f;
                    jumpBufferTimer = 0.0f;

                    const float dustStart[3] = {0.88f, 0.90f, 0.96f};
                    const float dustEnd[3]   = {0.42f, 0.48f, 0.60f};
                    EmitBurst(particles, wt.x, wt.y - std::abs(wt.sy) * 0.5f, 10,
                              dustStart, dustEnd, 0.35f, 1.35f, 0.055f, 0.20f, 0.45f);
                    PlayEntityOrDefaultSound(registry, id, audio, "jump", 0.65f);
                }
            }
        }
    }

    // 3. Gather active immovable colliders (Static + Kinematic non-triggers + solid Tilemap2D cells)
    //    and dynamic solid bodies.
    std::vector<WorldCollider> statics;
    std::vector<EntityID> dynamics;
    {
        const auto& physIds = registry.physics.Ids();
        const auto& physDense = registry.physics.Dense();
        statics.reserve(physIds.size() + 64);
        dynamics.reserve(physIds.size());
        for (std::size_t i = 0; i < physIds.size(); ++i) {
            const EntityID id = physIds[i];
            if (!registry.Exists(id) || !registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) {
                continue;
            }
            const Physics& p = physDense[i];
            if (p.isTrigger) {
                continue;
            }
            if (IsImmovableBody(p)) {
                statics.push_back(MakeWorldCollider(id, registry.Layer(id), registry.GetWorldTransform(id), p));
            } else {
                dynamics.push_back(id);
            }
        }

        // Add all solid Tilemap2D cells as world-space static box colliders.
        const auto& tmIds = registry.tilemaps.Ids();
        const auto& tmDense = registry.tilemaps.Dense();
        for (std::size_t i = 0; i < tmIds.size(); ++i) {
            const EntityID tmId = tmIds[i];
            if (!registry.Exists(tmId) || !registry.ActiveInHierarchy(tmId) || !registry.transforms.Has(tmId)) {
                continue;
            }
            const Tilemap2D& tm = tmDense[i];
            const Transform tmWorld = registry.GetWorldTransform(tmId);
            const int tmLayer = registry.Layer(tmId);
            const float halfW = std::max(0.005f, std::abs(tm.cellWidth * tmWorld.sx) * 0.5f);
            const float halfH = std::max(0.005f, std::abs(tm.cellHeight * tmWorld.sy) * 0.5f);

            for (const TileCell& cell : tm.tiles) {
                if (!cell.solid) {
                    continue;
                }
                WorldCollider c;
                c.id = tmId;
                c.layer = tmLayer;
                c.shape = ColliderShape::Box;
                c.cx = tmWorld.x + tm.CellCenterX(cell.gx) * tmWorld.sx;
                c.cy = tmWorld.y + tm.CellCenterY(cell.gy) * tmWorld.sy;
                c.hx = halfW;
                c.hy = halfH;
                c.radius = std::max(halfW, halfH);
                c.friction = 0.88f;
                c.restitution = 0.10f;
                c.isTile = true;
                statics.push_back(c);
            }
        }
    }

    // 4. Gravity, linearDrag, angularVelocity, integration + static/kinematic/tilemap collision resolution.
    for (EntityID id : dynamics) {
        Transform wt = registry.GetWorldTransform(id);
        Physics& p = registry.physics.Get(id);
        const int dynLayer = registry.Layer(id);
        const bool isPlayer = registry.gameplay.Has(id) &&
                              registry.gameplay.Get(id).role == EntityRole::Player;

        p.grounded = false;

        if (p.hasGravity) {
            p.vy += settings.gravity * p.gravityScale * dt;
        }
        if (p.linearDrag > 0.0f) {
            const float dragFactor = std::exp(-p.linearDrag * dt);
            if (!isPlayer || !playerMovingHoriz) {
                p.vx *= dragFactor;
            }
            p.vy *= dragFactor;
        }
        p.vx = std::clamp(p.vx, -kMaxVelX, kMaxVelX);
        p.vy = std::clamp(p.vy, -kMaxVelY, kMaxVelY);

        if (!p.freezeRotation && std::abs(p.angularVelocity) > 1e-5f) {
            wt.rotation += p.angularVelocity * dt;
        }

        if (p.colliderShape == ColliderShape::Box) {
            // Swept-sign Box vs Static/Tilemap resolution (X then Y).
            const WorldCollider initCol = MakeWorldCollider(id, dynLayer, wt, p);
            const float hx = initCol.hx;
            const float hy = initCol.hy;

            // Integrate X
            const float prevCx = wt.x + p.colliderOffsetX;
            wt.x += p.vx * dt;
            for (const auto& s : statics) {
                if (s.id == id || !settings.layerMatrix.CanCollide(dynLayer, s.layer)) {
                    continue;
                }
                const WorldCollider cur = MakeWorldCollider(id, dynLayer, wt, p);
                if (s.shape == ColliderShape::Box) {
                    const AABB a = cur.Box();
                    const AABB sb = s.Box();
                    if (!OverlapsAABB(a, sb)) {
                        continue;
                    }
                    const float pushLeft = a.maxX - sb.minX;
                    const float pushRight = sb.maxX - a.minX;
                    const float overlapX = std::min(pushLeft, pushRight);
                    const float overlapY = std::min(a.maxY - sb.minY, sb.maxY - a.minY);
                    const bool cameFromLeft = (prevCx + hx) <= (sb.minX + 0.02f);
                    const bool cameFromRight = (prevCx - hx) >= (sb.maxX - 0.02f);

                    // Ignore grazing floor seams (e.g. adjacent Tilemap cells) and defer to Y-resolution.
                    if (overlapY < 0.025f) {
                        continue;
                    }
                    if (!cameFromLeft && !cameFromRight && overlapY <= overlapX) {
                        continue;
                    }

                    if (cameFromLeft || (!cameFromRight && pushLeft <= pushRight)) {
                        wt.x = sb.minX - hx - p.colliderOffsetX;
                    } else {
                        wt.x = sb.maxX + hx - p.colliderOffsetX;
                    }
                    if (p.restitution > 0.05f && std::abs(p.vx) > 0.45f) {
                        p.vx = -p.vx * p.restitution;
                    } else {
                        p.vx = 0.0f;
                    }
                } else {
                    float nx = 0.0f, ny = 0.0f, pen = 0.0f;
                    if (ComputeContact(cur, s, nx, ny, pen)) {
                        wt.x -= nx * pen;
                        wt.y -= ny * pen;
                        const float vn = p.vx * nx + p.vy * ny;
                        if (vn > 0.0f) {
                            const float bounce = (p.restitution > 0.05f && vn > 0.6f) ? p.restitution : 0.0f;
                            p.vx -= (1.0f + bounce) * vn * nx;
                            p.vy -= (1.0f + bounce) * vn * ny;
                        }
                    }
                }
            }

            // Integrate Y
            const float prevCy = wt.y + p.colliderOffsetY;
            wt.y += p.vy * dt;
            for (const auto& s : statics) {
                if (s.id == id || !settings.layerMatrix.CanCollide(dynLayer, s.layer)) {
                    continue;
                }
                const WorldCollider cur = MakeWorldCollider(id, dynLayer, wt, p);
                if (s.shape == ColliderShape::Box) {
                    const AABB a = cur.Box();
                    const AABB sb = s.Box();
                    if (!OverlapsAABB(a, sb)) {
                        continue;
                    }
                    const float pushUp = sb.maxY - a.minY;
                    const float pushDown = a.maxY - sb.minY;
                    const bool cameFromAbove = (prevCy - hy) >= (sb.maxY - 0.025f);
                    const bool cameFromBelow = (prevCy + hy) <= (sb.minY + 0.025f);
                    const bool resolveTop = cameFromAbove || (!cameFromBelow && pushUp <= pushDown);

                    if (resolveTop) {
                        wt.y = sb.maxY + hy - p.colliderOffsetY;

                        if (!s.isTile && registry.gameplay.Has(s.id) &&
                            registry.gameplay.Get(s.id).role == EntityRole::BouncePad) {
                            const Gameplay& padG = registry.gameplay.Get(s.id);
                            p.vy = std::max(std::abs(p.vy) * p.restitution, padG.bounceForce);
                            p.grounded = false;
                            EmitBouncePadBurst(particles, wt.x, sb.maxY);
                            PlayEntityOrDefaultSound(registry, s.id, audio, "bounce", 0.75f);
                        } else if (p.vy <= 0.0f) {
                            if (p.restitution > 0.05f && std::abs(p.vy) > 0.8f) {
                                p.vy = -p.vy * p.restitution;
                                p.grounded = false;
                            } else {
                                p.vy = 0.0f;
                                p.grounded = true;
                            }

                            if (!isPlayer || !playerMovingHoriz) {
                                const float fric = std::clamp(p.friction, 0.0f, 1.0f);
                                p.vx *= std::pow(fric, dt * 60.0f);
                                if (std::abs(p.vx) < 0.01f) {
                                    p.vx = 0.0f;
                                }
                            }
                        }
                    } else {
                        wt.y = sb.minY - hy - p.colliderOffsetY;
                        if (p.vy > 0.0f) {
                            if (p.restitution > 0.05f && std::abs(p.vy) > 0.8f) {
                                p.vy = -p.vy * p.restitution;
                            } else {
                                p.vy = 0.0f;
                            }
                        }
                    }
                } else {
                    float nx = 0.0f, ny = 0.0f, pen = 0.0f;
                    if (ComputeContact(cur, s, nx, ny, pen)) {
                        wt.x -= nx * pen;
                        wt.y -= ny * pen;
                        const float vn = p.vx * nx + p.vy * ny;
                        if (vn > 0.0f) {
                            const float bounce = (p.restitution > 0.05f && vn > 0.6f) ? p.restitution : 0.0f;
                            p.vx -= (1.0f + bounce) * vn * nx;
                            p.vy -= (1.0f + bounce) * vn * ny;
                        }
                        if (ny < -0.5f && p.vy <= 0.1f) {
                            p.grounded = true;
                        }
                    }
                }
            }
        } else {
            // Circle dynamic collider vs Static/Kinematic/Tilemap colliders.
            wt.x += p.vx * dt;
            wt.y += p.vy * dt;

            for (const auto& s : statics) {
                if (s.id == id || !settings.layerMatrix.CanCollide(dynLayer, s.layer)) {
                    continue;
                }
                const WorldCollider cur = MakeWorldCollider(id, dynLayer, wt, p);
                float nx = 0.0f, ny = 0.0f, pen = 0.0f; // from cur -> s
                if (!ComputeContact(cur, s, nx, ny, pen)) {
                    continue;
                }

                // Outward normal from s -> cur is (-nx, -ny).
                const float onx = -nx;
                const float ony = -ny;
                wt.x += onx * pen;
                wt.y += ony * pen;

                const float vn = p.vx * onx + p.vy * ony;
                if (ony > 0.5f && !s.isTile && registry.gameplay.Has(s.id) &&
                    registry.gameplay.Get(s.id).role == EntityRole::BouncePad) {
                    const Gameplay& padG = registry.gameplay.Get(s.id);
                    p.vy = std::max(std::abs(p.vy) * p.restitution, padG.bounceForce);
                    p.grounded = false;
                    EmitBouncePadBurst(particles, wt.x, s.Box().maxY);
                    PlayEntityOrDefaultSound(registry, s.id, audio, "bounce", 0.75f);
                } else if (vn < 0.0f) {
                    if (p.restitution > 0.05f && -vn > 0.7f) {
                        p.vx -= (1.0f + p.restitution) * vn * onx;
                        p.vy -= (1.0f + p.restitution) * vn * ony;
                        if (ony > 0.5f) {
                            p.grounded = false;
                        }
                    } else {
                        p.vx -= vn * onx;
                        p.vy -= vn * ony;
                        if (ony > 0.5f) {
                            p.grounded = true;
                            if (!isPlayer || !playerMovingHoriz) {
                                const float fric = std::clamp(p.friction, 0.0f, 1.0f);
                                p.vx *= std::pow(fric, dt * 60.0f);
                                if (std::abs(p.vx) < 0.01f) {
                                    p.vx = 0.0f;
                                }
                            }
                        }
                    }
                    if (!p.freezeRotation && ony > 0.5f) {
                        p.angularVelocity = -p.vx / std::max(0.05f, cur.radius);
                    }
                }
            }
        }

        registry.SetWorldTransform(id, wt);
    }

    // 5. Dynamic-vs-Dynamic collision resolution (Box-Box, Circle-Circle, Circle-Box) with Layer Matrix.
    for (std::size_t i = 0; i < dynamics.size(); ++i) {
        const EntityID idA = dynamics[i];
        const int layerA = registry.Layer(idA);
        Physics& pa = registry.physics.Get(idA);

        for (std::size_t j = i + 1; j < dynamics.size(); ++j) {
            const EntityID idB = dynamics[j];
            const int layerB = registry.Layer(idB);
            if (!settings.layerMatrix.CanCollide(layerA, layerB)) {
                continue;
            }
            Physics& pb = registry.physics.Get(idB);

            Transform wta = registry.GetWorldTransform(idA);
            Transform wtb = registry.GetWorldTransform(idB);
            const WorldCollider ca = MakeWorldCollider(idA, layerA, wta, pa);
            const WorldCollider cb = MakeWorldCollider(idB, layerB, wtb, pb);

            float nx = 0.0f, ny = 0.0f, pen = 0.0f; // from A -> B
            if (!ComputeContact(ca, cb, nx, ny, pen)) {
                continue;
            }

            const float areaA = std::max(0.05f, std::abs(wta.sx * wta.sy));
            const float areaB = std::max(0.05f, std::abs(wtb.sx * wtb.sy));
            const float massA = (pa.mass > 0.01f) ? (pa.mass * areaA) : areaA;
            const float massB = (pb.mass > 0.01f) ? (pb.mass * areaB) : areaB;
            const float invMassA = 1.0f / massA;
            const float invMassB = 1.0f / massB;
            const float invSum = invMassA + invMassB;

            // Positional separation (grounded-aware vertically so crate stacks stay rock-solid).
            if (std::abs(ny) > 0.7f) {
                if (ny > 0.0f && pa.grounded && !pb.grounded) {
                    wtb.x += nx * pen;
                    wtb.y += ny * pen;
                    if (pb.vy <= 0.15f) pb.grounded = true;
                } else if (ny < 0.0f && pb.grounded && !pa.grounded) {
                    wta.x -= nx * pen;
                    wta.y -= ny * pen;
                    if (pa.vy <= 0.15f) pa.grounded = true;
                } else {
                    const float corrA = pen * (invMassA / invSum);
                    const float corrB = pen * (invMassB / invSum);
                    wta.x -= nx * corrA;
                    wta.y -= ny * corrA;
                    wtb.x += nx * corrB;
                    wtb.y += ny * corrB;
                    if (ny > 0.0f && pb.vy <= 0.15f) pb.grounded = true;
                    if (ny < 0.0f && pa.vy <= 0.15f) pa.grounded = true;
                }
            } else {
                const float corrA = pen * (invMassA / invSum);
                const float corrB = pen * (invMassB / invSum);
                wta.x -= nx * corrA;
                wta.y -= ny * corrA;
                wtb.x += nx * corrB;
                wtb.y += ny * corrB;
            }

            registry.SetWorldTransform(idA, wta);
            registry.SetWorldTransform(idB, wtb);

            const float rvx = pb.vx - pa.vx;
            const float rvy = pb.vy - pa.vy;
            const float velAlongNormal = rvx * nx + rvy * ny;
            if (velAlongNormal < 0.0f) {
                float e = 0.5f * (pa.restitution + pb.restitution);
                if (std::abs(velAlongNormal) < 0.6f) {
                    e = 0.0f;
                }
                const float impulse = -(1.0f + e) * velAlongNormal / invSum;
                pa.vx -= impulse * invMassA * nx;
                pa.vy -= impulse * invMassA * ny;
                pb.vx += impulse * invMassB * nx;
                pb.vy += impulse * invMassB * ny;

                // Tangential friction
                const float tx = -ny;
                const float ty = nx;
                const float tangVel = (pb.vx - pa.vx) * tx + (pb.vy - pa.vy) * ty;
                const float fricImpulse = -tangVel * 0.15f / invSum;
                pa.vx -= fricImpulse * invMassA * tx;
                pa.vy -= fricImpulse * invMassA * ty;
                pb.vx += fricImpulse * invMassB * tx;
                pb.vy += fricImpulse * invMassB * ty;
            }
        }
    }

    // 6. Lightweight static re-clamp pass so dynamic-vs-dynamic separation never pushes into walls/floors.
    for (EntityID id : dynamics) {
        Transform wt = registry.GetWorldTransform(id);
        Physics& p = registry.physics.Get(id);
        const int dynLayer = registry.Layer(id);
        bool moved = false;

        for (const auto& s : statics) {
            if (s.id == id || !settings.layerMatrix.CanCollide(dynLayer, s.layer)) {
                continue;
            }
            const WorldCollider cur = MakeWorldCollider(id, dynLayer, wt, p);
            float nx = 0.0f, ny = 0.0f, pen = 0.0f;
            if (!ComputeContact(cur, s, nx, ny, pen)) {
                continue;
            }
            wt.x -= nx * pen;
            wt.y -= ny * pen;
            moved = true;
            if (ny < -0.5f) {
                if (p.vy < 0.0f) p.vy = 0.0f;
                p.grounded = true;
            } else if (ny > 0.5f) {
                if (p.vy > 0.0f) p.vy = 0.0f;
            }
        }

        if (moved) {
            registry.SetWorldTransform(id, wt);
        }
    }

    // 7. Trigger & Gameplay Interactions (Player vs Collectibles, BouncePads, Hazards, Goal, Fall Bounds).
    {
        std::vector<EntityID> players;
        const auto& gameIds = registry.gameplay.Ids();
        const auto& gameDense = registry.gameplay.Dense();
        for (std::size_t i = 0; i < gameIds.size(); ++i) {
            const EntityID id = gameIds[i];
            if (gameDense[i].role == EntityRole::Player &&
                registry.Exists(id) && registry.ActiveInHierarchy(id) && registry.transforms.Has(id)) {
                players.push_back(id);
            }
        }

        for (EntityID playerId : players) {
            const Transform pwt = registry.GetWorldTransform(playerId);
            Physics* pp = registry.physics.Has(playerId) ? &registry.physics.Get(playerId) : nullptr;
            const Gameplay& pg = registry.gameplay.Get(playerId);
            const int playerLayer = registry.Layer(playerId);

            if (pwt.y < kFallRespawnY) {
                RespawnPlayer(registry, playerId, pp, pg, particles, playStats,
                              coyoteTimer, jumpBufferTimer, audio,
                              "Player fell out of bounds — respawned");
                continue;
            }

            const WorldCollider playerCol = pp
                ? MakeWorldCollider(playerId, playerLayer, pwt, *pp)
                : MakeTransformBoxCollider(playerId, playerLayer, pwt);

            bool respawned = false;
            for (std::size_t j = 0; j < gameIds.size(); ++j) {
                const EntityID otherId = gameIds[j];
                if (otherId == playerId || !registry.Exists(otherId) ||
                    !registry.ActiveInHierarchy(otherId) || !registry.transforms.Has(otherId)) {
                    continue;
                }
                const Gameplay& og = gameDense[j];
                if (og.role == EntityRole::None || og.role == EntityRole::Player ||
                    og.role == EntityRole::MovingPlatform) {
                    continue;
                }
                const int otherLayer = registry.Layer(otherId);
                if (!settings.layerMatrix.CanCollide(playerLayer, otherLayer)) {
                    continue;
                }

                const Transform owt = registry.GetWorldTransform(otherId);
                const WorldCollider otherCol = registry.physics.Has(otherId)
                    ? MakeWorldCollider(otherId, otherLayer, owt, registry.physics.Get(otherId))
                    : MakeTransformBoxCollider(otherId, otherLayer, owt);

                if (!TestOverlap(playerCol, otherCol)) {
                    continue;
                }

                switch (og.role) {
                    case EntityRole::Collectible: {
                        registry.Active(otherId) = false;
                        playStats.collected += 1;
                        playStats.score += 100;

                        const float goldStart[3] = {1.00f, 0.96f, 0.45f};
                        const float goldEnd[3]   = {1.00f, 0.55f, 0.05f};
                        EmitBurst(particles, owt.x, owt.y, 24, goldStart, goldEnd,
                                  0.8f, 2.8f, 0.075f, 0.35f, 0.85f);
                        PlayEntityOrDefaultSound(registry, otherId, audio, "coin", 0.75f);

                        Logger::Info("Collected '" + registry.Name(otherId) + "' (+100) [" +
                                     std::to_string(playStats.collected) + "/" +
                                     std::to_string(playStats.totalCollectibles) + "]", "Gameplay");
                        break;
                    }
                    case EntityRole::BouncePad: {
                        if (pp && pp->vy < og.bounceForce * 0.9f) {
                            pp->vy = std::max(pp->vy, og.bounceForce);
                            pp->grounded = false;
                            EmitBouncePadBurst(particles, owt.x, owt.y + std::abs(owt.sy) * 0.5f);
                            PlayEntityOrDefaultSound(registry, otherId, audio, "bounce", 0.75f);
                        }
                        break;
                    }
                    case EntityRole::Hazard: {
                        RespawnPlayer(registry, playerId, pp, pg, particles, playStats,
                                      coyoteTimer, jumpBufferTimer, audio,
                                      "Player hit hazard '" + registry.Name(otherId) + "' — respawned");
                        respawned = true;
                        break;
                    }
                    case EntityRole::Goal: {
                        if (!playStats.levelCompleted) {
                            playStats.levelCompleted = true;
                            playStats.statusMessage = "LEVEL COMPLETE!";
                            EmitGoalCelebration(particles, owt.x, owt.y);
                            PlayEntityOrDefaultSound(registry, otherId, audio, "victory", 0.85f);
                            Logger::Info("LEVEL COMPLETE! Score: " + std::to_string(playStats.score) +
                                         " (" + std::to_string(playStats.collected) + "/" +
                                         std::to_string(playStats.totalCollectibles) + " collectibles)", "Gameplay");
                        }
                        break;
                    }
                    default:
                        break;
                }

                if (respawned) {
                    break;
                }
            }
        }
    }
}
