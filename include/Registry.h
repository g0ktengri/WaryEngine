#ifndef REGISTRY_H
#define REGISTRY_H

#include <deque>
#include <string>
#include <vector>
#include "SparseSet.h"
#include "Components.h"

struct EntitySnapshot {
    std::string name;
    bool active = true;
    int parentIndex = -1;
    bool locked = false;
    std::string tag = "Untagged";
    int layer = 0;
    std::string prefabSource;

    bool hasTransform = false;
    bool hasSprite = false;
    bool hasPhysics = false;
    bool hasEmitter = false;
    bool hasGameplay = false;
    bool hasCamera2D = false;
    bool hasLight2D = false;
    bool hasAudioSource = false;
    bool hasAnimator2D = false;
    bool hasTilemap2D = false;
    bool hasScript = false;
    bool hasUIElement = false;

    Transform transform;
    Sprite sprite;
    Physics physics;
    ParticleEmitter emitter;
    Gameplay gameplay;
    Camera2D camera2D;
    Light2D light2D;
    AudioSource audioSource;
    Animator2D animator2D;
    Tilemap2D tilemap2D;
    ScriptComponent script;
    UIElement uiElement;
};

class Registry {
public:
    EntityID Create(const std::string& name);
    void Destroy(EntityID e);
    bool Exists(EntityID e) const;
    EntityID Duplicate(EntityID source, float offsetX = 0.25f, float offsetY = -0.15f);
    void Clear();

    const std::vector<EntityID>& Entities() const { return liveEntities; }

    std::string& Name(EntityID e) { return names[e]; }
    bool& Active(EntityID e) { return actives[e]; }
    const std::string& Name(EntityID e) const { return names[e]; }
    bool Active(EntityID e) const { return actives[e]; }

    bool& Locked(EntityID e) { return lockedFlags[e]; }
    bool Locked(EntityID e) const { return lockedFlags[e]; }
    std::string& Tag(EntityID e) { return tags[e]; }
    const std::string& Tag(EntityID e) const { return tags[e]; }
    int& Layer(EntityID e) { return layers[e]; }
    int Layer(EntityID e) const { return layers[e]; }
    std::string& PrefabSource(EntityID e) { return prefabSources[e]; }
    const std::string& PrefabSource(EntityID e) const { return prefabSources[e]; }

    // Parent-child scene graph
    bool SetParent(EntityID child, EntityID newParent, bool keepWorldTransform = true);
    EntityID GetParent(EntityID e) const;
    std::vector<EntityID> GetChildren(EntityID e) const;
    bool IsDescendantOf(EntityID candidate, EntityID ancestor) const;
    bool ActiveInHierarchy(EntityID e) const;
    Transform GetWorldTransform(EntityID e) const;
    void SetWorldTransform(EntityID e, const Transform& world);

    std::vector<EntitySnapshot> Snapshot() const;
    void Restore(const std::vector<EntitySnapshot>& snapshot);

    SparseSet<Transform> transforms;
    SparseSet<Sprite> sprites;
    SparseSet<Physics> physics;
    SparseSet<ParticleEmitter> emitters;
    SparseSet<Gameplay> gameplay;
    SparseSet<Camera2D> cameras;
    SparseSet<Light2D> lights;
    SparseSet<AudioSource> audioSources;
    SparseSet<Animator2D> animators;
    SparseSet<Tilemap2D> tilemaps;
    SparseSet<ScriptComponent> scripts;
    SparseSet<UIElement> uiElements;

private:
    EntityID DuplicateSubtree(EntityID source, EntityID newParent, bool isRoot, float offsetX, float offsetY);

    std::vector<EntityID> liveEntities;     // insertion order
    std::vector<std::string> names;         // parallel-indexed by EntityID, grown as needed
    std::deque<bool> actives;               // deque for real bool&
    std::deque<bool> alive;                 // parallel-indexed by EntityID, true while live
    std::vector<EntityID> parents;          // parallel-indexed by EntityID, kNullEntity if root
    std::deque<bool> lockedFlags;           // deque for real bool&
    std::vector<std::string> tags;          // parallel-indexed by EntityID
    std::vector<int> layers;                // parallel-indexed by EntityID (0..7)
    std::vector<std::string> prefabSources; // parallel-indexed by EntityID
    EntityID nextId = 0;
};

#endif
