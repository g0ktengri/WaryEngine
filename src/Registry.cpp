#include "Registry.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace {

constexpr int kMaxHierarchyDepth = 256;

Transform ComposeTransform(const Transform& parent, const Transform& local) {
    const float c = std::cos(parent.rotation);
    const float s = std::sin(parent.rotation);
    const float scaledX = local.x * parent.sx;
    const float scaledY = local.y * parent.sy;
    Transform world;
    world.x = parent.x + (c * scaledX - s * scaledY);
    world.y = parent.y + (s * scaledX + c * scaledY);
    world.rotation = parent.rotation + local.rotation;
    world.sx = parent.sx * local.sx;
    world.sy = parent.sy * local.sy;
    return world;
}

float SafeNonZero(float v) {
    if (std::fabs(v) > 1e-5f) {
        return v;
    }
    return (v < 0.0f) ? -1e-5f : 1e-5f;
}

Transform InverseComposeTransform(const Transform& parent, const Transform& world) {
    const float dx = world.x - parent.x;
    const float dy = world.y - parent.y;
    const float c = std::cos(-parent.rotation);
    const float s = std::sin(-parent.rotation);
    const float unrotX = c * dx - s * dy;
    const float unrotY = s * dx + c * dy;
    const float safeSx = SafeNonZero(parent.sx);
    const float safeSy = SafeNonZero(parent.sy);

    Transform local;
    local.x = unrotX / safeSx;
    local.y = unrotY / safeSy;
    local.rotation = world.rotation - parent.rotation;
    local.sx = world.sx / safeSx;
    local.sy = world.sy / safeSy;
    return local;
}

} // namespace

EntityID Registry::Create(const std::string& name) {
    EntityID id = nextId++;
    if (id >= names.size()) {
        const std::size_t newSize = static_cast<std::size_t>(id) + 1;
        names.resize(newSize);
        actives.resize(newSize, false);
        alive.resize(newSize, false);
        parents.resize(newSize, kNullEntity);
        lockedFlags.resize(newSize, false);
        tags.resize(newSize, "Untagged");
        layers.resize(newSize, 0);
        prefabSources.resize(newSize);
    }
    names[id] = name;
    actives[id] = true;
    alive[id] = true;
    parents[id] = kNullEntity;
    lockedFlags[id] = false;
    tags[id] = "Untagged";
    layers[id] = 0;
    prefabSources[id].clear();
    liveEntities.push_back(id);
    return id;
}

bool Registry::Exists(EntityID e) const {
    return e != kNullEntity && e < alive.size() && alive[e];
}

void Registry::Destroy(EntityID e) {
    if (!Exists(e)) {
        return;
    }

    // Recursively destroy all children first.
    const std::vector<EntityID> children = GetChildren(e);
    for (EntityID child : children) {
        Destroy(child);
    }

    alive[e] = false;
    actives[e] = false;
    parents[e] = kNullEntity;
    lockedFlags[e] = false;
    tags[e].clear();
    layers[e] = 0;
    prefabSources[e].clear();

    auto it = std::find(liveEntities.begin(), liveEntities.end(), e);
    if (it != liveEntities.end()) {
        liveEntities.erase(it);
    }

    if (transforms.Has(e))   transforms.Remove(e);
    if (sprites.Has(e))      sprites.Remove(e);
    if (physics.Has(e))      physics.Remove(e);
    if (emitters.Has(e))     emitters.Remove(e);
    if (gameplay.Has(e))     gameplay.Remove(e);
    if (cameras.Has(e))      cameras.Remove(e);
    if (lights.Has(e))       lights.Remove(e);
    if (audioSources.Has(e)) audioSources.Remove(e);
    if (animators.Has(e))    animators.Remove(e);
    if (tilemaps.Has(e))     tilemaps.Remove(e);
    if (scripts.Has(e))      scripts.Remove(e);
    if (uiElements.Has(e))   uiElements.Remove(e);
}

EntityID Registry::DuplicateSubtree(EntityID source, EntityID newParent, bool isRoot, float offsetX, float offsetY) {
    if (!Exists(source)) {
        return kNullEntity;
    }

    // Snapshot children list & all data before mutating containers (Create/Add may reallocate).
    const std::vector<EntityID> sourceChildren = GetChildren(source);

    const std::string copyName = isRoot ? (names[source] + " (Copy)") : names[source];
    const bool sourceActive = actives[source];
    const bool sourceLocked = lockedFlags[source];
    const std::string sourceTag = tags[source];
    const int sourceLayer = layers[source];
    const std::string sourcePrefab = prefabSources[source];

    const bool hasT   = transforms.Has(source);
    const bool hasS   = sprites.Has(source);
    const bool hasP   = physics.Has(source);
    const bool hasE   = emitters.Has(source);
    const bool hasG   = gameplay.Has(source);
    const bool hasCam = cameras.Has(source);
    const bool hasL   = lights.Has(source);
    const bool hasAu  = audioSources.Has(source);
    const bool hasAn  = animators.Has(source);
    const bool hasTm  = tilemaps.Has(source);
    const bool hasSc  = scripts.Has(source);
    const bool hasUi  = uiElements.Has(source);

    Transform       tCopy   = hasT   ? transforms.Get(source)   : Transform{};
    Sprite          sCopy   = hasS   ? sprites.Get(source)      : Sprite{};
    Physics         pCopy   = hasP   ? physics.Get(source)      : Physics{};
    ParticleEmitter eCopy   = hasE   ? emitters.Get(source)     : ParticleEmitter{};
    Gameplay        gCopy   = hasG   ? gameplay.Get(source)     : Gameplay{};
    Camera2D        camCopy = hasCam ? cameras.Get(source)      : Camera2D{};
    Light2D         lCopy   = hasL   ? lights.Get(source)       : Light2D{};
    AudioSource     auCopy  = hasAu  ? audioSources.Get(source) : AudioSource{};
    Animator2D      anCopy  = hasAn  ? animators.Get(source)    : Animator2D{};
    Tilemap2D       tmCopy  = hasTm  ? tilemaps.Get(source)     : Tilemap2D{};
    ScriptComponent scCopy  = hasSc  ? scripts.Get(source)      : ScriptComponent{};
    UIElement       uiCopy  = hasUi  ? uiElements.Get(source)   : UIElement{};

    EntityID id = Create(copyName);
    actives[id] = sourceActive;
    lockedFlags[id] = sourceLocked;
    tags[id] = sourceTag;
    layers[id] = sourceLayer;
    prefabSources[id] = sourcePrefab;
    parents[id] = (newParent != kNullEntity && Exists(newParent)) ? newParent : kNullEntity;

    if (hasT) {
        if (isRoot) {
            tCopy.x += offsetX;
            tCopy.y += offsetY;
        }
        transforms.Add(id, std::move(tCopy));
    }
    if (hasS) {
        sprites.Add(id, std::move(sCopy));
    }
    if (hasP) {
        pCopy.grounded = false;
        physics.Add(id, std::move(pCopy));
    }
    if (hasE) {
        eCopy.accumulator = 0.0f;
        emitters.Add(id, std::move(eCopy));
    }
    if (hasG) {
        if (isRoot) {
            gCopy.originX += offsetX;
            gCopy.originY += offsetY;
        }
        gameplay.Add(id, std::move(gCopy));
    }
    if (hasCam) {
        cameras.Add(id, std::move(camCopy));
    }
    if (hasL) {
        lights.Add(id, std::move(lCopy));
    }
    if (hasAu) {
        auCopy.runtimeVoiceId = -1;
        audioSources.Add(id, std::move(auCopy));
    }
    if (hasAn) {
        animators.Add(id, std::move(anCopy));
    }
    if (hasTm) {
        tilemaps.Add(id, std::move(tmCopy));
    }
    if (hasSc) {
        scCopy.started = false;
        scCopy.timer = 0.0f;
        scripts.Add(id, std::move(scCopy));
    }
    if (hasUi) {
        uiElements.Add(id, std::move(uiCopy));
    }

    for (EntityID child : sourceChildren) {
        DuplicateSubtree(child, id, false, 0.0f, 0.0f);
    }

    return id;
}

EntityID Registry::Duplicate(EntityID source, float offsetX, float offsetY) {
    if (!Exists(source)) {
        return kNullEntity;
    }
    return DuplicateSubtree(source, GetParent(source), true, offsetX, offsetY);
}

void Registry::Clear() {
    transforms   = SparseSet<Transform>();
    sprites      = SparseSet<Sprite>();
    physics      = SparseSet<Physics>();
    emitters     = SparseSet<ParticleEmitter>();
    gameplay     = SparseSet<Gameplay>();
    cameras      = SparseSet<Camera2D>();
    lights       = SparseSet<Light2D>();
    audioSources = SparseSet<AudioSource>();
    animators    = SparseSet<Animator2D>();
    tilemaps     = SparseSet<Tilemap2D>();
    scripts      = SparseSet<ScriptComponent>();
    uiElements   = SparseSet<UIElement>();

    liveEntities.clear();
    names.clear();
    actives.clear();
    alive.clear();
    parents.clear();
    lockedFlags.clear();
    tags.clear();
    layers.clear();
    prefabSources.clear();
    // nextId is intentionally NOT reset so stale EntityIDs never alias new entities.
}

bool Registry::SetParent(EntityID child, EntityID newParent, bool keepWorldTransform) {
    if (!Exists(child)) {
        return false;
    }
    if (newParent != kNullEntity) {
        if (!Exists(newParent) || newParent == child || IsDescendantOf(newParent, child)) {
            return false;
        }
    }

    if (parents[child] == newParent) {
        return true;
    }

    if (keepWorldTransform && transforms.Has(child)) {
        const Transform world = GetWorldTransform(child);
        parents[child] = newParent;
        SetWorldTransform(child, world);
    } else {
        parents[child] = newParent;
    }
    return true;
}

EntityID Registry::GetParent(EntityID e) const {
    if (!Exists(e) || e >= parents.size()) {
        return kNullEntity;
    }
    const EntityID p = parents[e];
    return Exists(p) ? p : kNullEntity;
}

std::vector<EntityID> Registry::GetChildren(EntityID e) const {
    std::vector<EntityID> children;
    if (!Exists(e)) {
        return children;
    }
    for (EntityID id : liveEntities) {
        if (Exists(id) && id < parents.size() && parents[id] == e) {
            children.push_back(id);
        }
    }
    return children;
}

bool Registry::IsDescendantOf(EntityID candidate, EntityID ancestor) const {
    if (!Exists(candidate) || !Exists(ancestor) || candidate == ancestor) {
        return false;
    }
    EntityID cur = GetParent(candidate);
    int depth = 0;
    while (cur != kNullEntity && depth < kMaxHierarchyDepth) {
        if (cur == ancestor) {
            return true;
        }
        cur = GetParent(cur);
        ++depth;
    }
    return false;
}

bool Registry::ActiveInHierarchy(EntityID e) const {
    if (!Exists(e)) {
        return false;
    }
    EntityID cur = e;
    int depth = 0;
    while (cur != kNullEntity && depth < kMaxHierarchyDepth) {
        if (!actives[cur]) {
            return false;
        }
        cur = GetParent(cur);
        ++depth;
    }
    return true;
}

Transform Registry::GetWorldTransform(EntityID e) const {
    if (!Exists(e)) {
        return Transform{};
    }

    std::vector<EntityID> chain;
    EntityID cur = e;
    int depth = 0;
    while (cur != kNullEntity && depth < kMaxHierarchyDepth) {
        chain.push_back(cur);
        cur = GetParent(cur);
        ++depth;
    }

    Transform world{0.0f, 0.0f, 0.0f, 1.0f, 1.0f};
    bool hasAny = false;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        const Transform local = transforms.Has(*it) ? transforms.Get(*it) : Transform{0.0f, 0.0f, 0.0f, 1.0f, 1.0f};
        if (!hasAny) {
            world = local;
            hasAny = true;
        } else {
            world = ComposeTransform(world, local);
        }
    }
    return world;
}

void Registry::SetWorldTransform(EntityID e, const Transform& world) {
    if (!Exists(e)) {
        return;
    }
    const EntityID parent = GetParent(e);
    Transform local = (parent != kNullEntity)
        ? InverseComposeTransform(GetWorldTransform(parent), world)
        : world;

    if (transforms.Has(e)) {
        transforms.Get(e) = local;
    } else {
        transforms.Add(e, local);
    }
}

std::vector<EntitySnapshot> Registry::Snapshot() const {
    std::vector<EntitySnapshot> result;
    result.reserve(liveEntities.size());

    std::unordered_map<EntityID, int> idToIndex;
    idToIndex.reserve(liveEntities.size());

    std::vector<EntityID> validIds;
    validIds.reserve(liveEntities.size());
    for (EntityID id : liveEntities) {
        if (!Exists(id)) {
            continue;
        }
        idToIndex[id] = static_cast<int>(validIds.size());
        validIds.push_back(id);
    }

    for (EntityID id : validIds) {
        EntitySnapshot snap;
        snap.name = names[id];
        snap.active = actives[id];
        snap.locked = lockedFlags[id];
        snap.tag = tags[id];
        snap.layer = layers[id];
        snap.prefabSource = prefabSources[id];

        const EntityID parent = GetParent(id);
        if (parent != kNullEntity) {
            auto pit = idToIndex.find(parent);
            if (pit != idToIndex.end()) {
                snap.parentIndex = pit->second;
            }
        }

        if (transforms.Has(id))   { snap.hasTransform = true;   snap.transform = transforms.Get(id); }
        if (sprites.Has(id))      { snap.hasSprite = true;      snap.sprite = sprites.Get(id); }
        if (physics.Has(id))      { snap.hasPhysics = true;     snap.physics = physics.Get(id); }
        if (emitters.Has(id))     { snap.hasEmitter = true;     snap.emitter = emitters.Get(id); }
        if (gameplay.Has(id))     { snap.hasGameplay = true;    snap.gameplay = gameplay.Get(id); }
        if (cameras.Has(id))      { snap.hasCamera2D = true;    snap.camera2D = cameras.Get(id); }
        if (lights.Has(id))       { snap.hasLight2D = true;     snap.light2D = lights.Get(id); }
        if (audioSources.Has(id)) { snap.hasAudioSource = true; snap.audioSource = audioSources.Get(id); }
        if (animators.Has(id))    { snap.hasAnimator2D = true;  snap.animator2D = animators.Get(id); }
        if (tilemaps.Has(id))     { snap.hasTilemap2D = true;   snap.tilemap2D = tilemaps.Get(id); }
        if (scripts.Has(id))      { snap.hasScript = true;      snap.script = scripts.Get(id); }
        if (uiElements.Has(id))   { snap.hasUIElement = true;   snap.uiElement = uiElements.Get(id); }

        result.push_back(std::move(snap));
    }

    return result;
}

void Registry::Restore(const std::vector<EntitySnapshot>& snapshot) {
    Clear();

    std::vector<EntityID> createdIds;
    createdIds.reserve(snapshot.size());

    for (const EntitySnapshot& snap : snapshot) {
        EntityID id = Create(snap.name);
        createdIds.push_back(id);

        Active(id) = snap.active;
        Locked(id) = snap.locked;
        Tag(id) = snap.tag.empty() ? "Untagged" : snap.tag;
        Layer(id) = snap.layer;
        PrefabSource(id) = snap.prefabSource;

        if (snap.hasTransform)   transforms.Add(id, snap.transform);
        if (snap.hasSprite)      sprites.Add(id, snap.sprite);
        if (snap.hasPhysics)     physics.Add(id, snap.physics);
        if (snap.hasEmitter)     emitters.Add(id, snap.emitter);
        if (snap.hasGameplay)    gameplay.Add(id, snap.gameplay);
        if (snap.hasCamera2D)    cameras.Add(id, snap.camera2D);
        if (snap.hasLight2D)     lights.Add(id, snap.light2D);
        if (snap.hasAudioSource) audioSources.Add(id, snap.audioSource);
        if (snap.hasAnimator2D)  animators.Add(id, snap.animator2D);
        if (snap.hasTilemap2D)   tilemaps.Add(id, snap.tilemap2D);
        if (snap.hasScript)      scripts.Add(id, snap.script);
        if (snap.hasUIElement)   uiElements.Add(id, snap.uiElement);
    }

    // Reconnect parent-child hierarchy directly (local transforms are already stored).
    for (std::size_t i = 0; i < snapshot.size(); ++i) {
        const int pIdx = snapshot[i].parentIndex;
        if (pIdx >= 0 && static_cast<std::size_t>(pIdx) < createdIds.size() && static_cast<std::size_t>(pIdx) != i) {
            SetParent(createdIds[i], createdIds[static_cast<std::size_t>(pIdx)], false);
        }
    }
}
