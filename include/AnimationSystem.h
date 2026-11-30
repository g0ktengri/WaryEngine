#pragma once

#include "Registry.h"

namespace AnimationSystem {
    void UpdateAll(Registry& registry, float dt);
    void EvaluateEntity(Registry& registry, EntityID id, float timeSec);
    float SampleProperty(const Animator2D& anim, AnimProperty prop, float timeSec, bool& outFound);
}
