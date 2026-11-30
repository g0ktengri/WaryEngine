#include "AnimationSystem.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace AnimationSystem {

float SampleProperty(const Animator2D& anim, AnimProperty prop, float timeSec, bool& outFound) {
    std::vector<const AnimKeyframe*> track;
    track.reserve(anim.keyframes.size());
    for (const AnimKeyframe& kf : anim.keyframes) {
        if (kf.prop == prop) {
            track.push_back(&kf);
        }
    }

    if (track.empty()) {
        outFound = false;
        return 0.0f;
    }

    outFound = true;
    if (track.size() == 1u) {
        return track[0]->value;
    }

    std::stable_sort(track.begin(), track.end(), [](const AnimKeyframe* a, const AnimKeyframe* b) {
        return a->time < b->time;
    });

    const float tQuery = std::isfinite(timeSec) ? timeSec : 0.0f;

    if (tQuery <= track.front()->time) {
        return track.front()->value;
    }
    if (tQuery >= track.back()->time) {
        return track.back()->value;
    }

    for (std::size_t i = 0; i + 1u < track.size(); ++i) {
        const AnimKeyframe& k0 = *track[i];
        const AnimKeyframe& k1 = *track[i + 1u];
        if (tQuery >= k0.time && tQuery <= k1.time) {
            const float span = k1.time - k0.time;
            if (span <= 1e-6f) {
                return k1.value;
            }
            float u = std::clamp((tQuery - k0.time) / span, 0.0f, 1.0f);
            if (k0.easeInOut) {
                u = u * u * (3.0f - 2.0f * u);
            }
            return k0.value + (k1.value - k0.value) * u;
        }
    }

    return track.back()->value;
}

void EvaluateEntity(Registry& registry, EntityID id, float timeSec) {
    if (!registry.Exists(id) || !registry.animators.Has(id)) {
        return;
    }

    const Animator2D& anim = registry.animators.Get(id);
    const float safeTime = std::isfinite(timeSec) ? timeSec : 0.0f;

    // Sprite sheet frame evaluation
    if (anim.animateSpriteSheet && registry.sprites.Has(id)) {
        Sprite& sp = registry.sprites.Get(id);
        const int lo = std::max(0, anim.startFrame);
        const int hi = std::max(lo, anim.endFrame);
        const int count = std::max(1, hi - lo + 1);
        const float fps = std::max(0.0f, anim.spriteFps);
        const float nonNegTime = std::max(0.0f, safeTime);
        const int rawFrame = static_cast<int>(std::floor(nonNegTime * fps));
        int offset = 0;
        if (anim.loop) {
            offset = ((rawFrame % count) + count) % count;
        } else {
            offset = std::clamp(rawFrame, 0, count - 1);
        }
        sp.frameIndex = std::clamp(lo + offset, lo, hi);
    }

    // Transform keyframe tracks
    if (registry.transforms.Has(id)) {
        Transform& tr = registry.transforms.Get(id);
        bool found = false;

        const float px = SampleProperty(anim, AnimProperty::PosX, safeTime, found);
        if (found) tr.x = px;

        const float py = SampleProperty(anim, AnimProperty::PosY, safeTime, found);
        if (found) tr.y = py;

        const float rot = SampleProperty(anim, AnimProperty::Rotation, safeTime, found);
        if (found) tr.rotation = rot;

        const float sx = SampleProperty(anim, AnimProperty::ScaleX, safeTime, found);
        if (found) tr.sx = sx;

        const float sy = SampleProperty(anim, AnimProperty::ScaleY, safeTime, found);
        if (found) tr.sy = sy;
    }

    // Sprite alpha keyframe track
    if (registry.sprites.Has(id)) {
        bool found = false;
        const float alpha = SampleProperty(anim, AnimProperty::Alpha, safeTime, found);
        if (found) {
            registry.sprites.Get(id).alpha = std::clamp(alpha, 0.0f, 1.0f);
        }
    }
}

void UpdateAll(Registry& registry, float dt) {
    const float safeDt = std::isfinite(dt) ? dt : 0.0f;
    const auto& ids = registry.animators.Ids();
    auto& dense = registry.animators.Dense();

    for (std::size_t i = 0; i < ids.size(); ++i) {
        const EntityID id = ids[i];
        if (!registry.Exists(id) || !registry.ActiveInHierarchy(id)) {
            continue;
        }

        Animator2D& anim = dense[i];
        if (!anim.playing) {
            continue;
        }

        anim.currentTime += safeDt * anim.speed;
        if (anim.duration > 0.0001f) {
            if (anim.loop) {
                anim.currentTime = std::fmod(anim.currentTime, anim.duration);
                if (anim.currentTime < 0.0f) {
                    anim.currentTime += anim.duration;
                }
            } else {
                anim.currentTime = std::clamp(anim.currentTime, 0.0f, anim.duration);
            }
        } else {
            anim.currentTime = std::max(0.0f, anim.currentTime);
        }

        EvaluateEntity(registry, id, anim.currentTime);
    }
}

} // namespace AnimationSystem
