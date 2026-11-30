#ifndef PHYSICS_SYSTEM_H
#define PHYSICS_SYSTEM_H

#include <cstddef>
#include <vector>
#include "Entity.h"
#include "Registry.h"

class AudioSystem;

struct RaycastHit2D {
    bool hit = false;
    EntityID entity = kNullEntity;
    float x = 0.0f;
    float y = 0.0f;
    float normalX = 0.0f;
    float normalY = 0.0f;
    float distance = 0.0f;
};

class PhysicsSystem {
public:
    static constexpr std::size_t kMaxParticles = 4000;

    void Reset();

    void Step(Registry& registry,
              std::vector<Particle>& particles,
              const SceneSettings& settings,
              PlayStats& playStats,
              float dt,
              bool allowPlayerInput,
              AudioSystem* audio = nullptr);

    static RaycastHit2D Raycast(const Registry& registry,
                                const SceneSettings& settings,
                                float ox, float oy,
                                float dx, float dy,
                                float maxDist,
                                int layerMask = 0xFF,
                                EntityID ignoreEntity = kNullEntity);

    static void EmitBurst(std::vector<Particle>& particles,
                          float x, float y, int count,
                          const float colorStart[3], const float colorEnd[3],
                          float speedMin = 0.6f, float speedMax = 2.4f,
                          float sizeStart = 0.07f,
                          float lifeMin = 0.35f, float lifeMax = 0.85f);

    static void UpdateParticles(Registry& registry,
                                std::vector<Particle>& particles,
                                float dt,
                                bool emitFromEmitters);

private:
    float coyoteTimer = 0.0f;
    float jumpBufferTimer = 0.0f;
    bool prevJumpHeld = false;
};

#endif
