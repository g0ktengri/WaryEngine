#ifndef SCENE_SERIALIZER_H
#define SCENE_SERIALIZER_H

#include <string>
#include <vector>
#include "Entity.h"
#include "Registry.h"

namespace SceneSerializer {

bool Save(const std::string& path, const Registry& registry, const Camera& cam, const SceneSettings& settings);
bool Load(const std::string& path, Registry& registry, Camera& cam, SceneSettings& settings);
std::vector<std::string> ListScenes(const std::string& dir = "scenes");

// Prefab system
bool SavePrefab(const std::string& path, const Registry& registry, EntityID root);
EntityID InstantiatePrefab(const std::string& path, Registry& registry, float x = 0.0f, float y = 0.0f);
std::vector<std::string> ListPrefabs(const std::string& dir = "prefabs");

// Offline standalone game build exporter
bool ExportStandaloneBuild(const std::string& outDir, const Registry& registry, const Camera& cam, const SceneSettings& settings);

// Built-in demo presets; return primary/player EntityID (or kNullEntity).
EntityID LoadDemoPlatformer(Registry& registry, Camera& cam, SceneSettings& settings);
EntityID LoadDemoPhysicsSandbox(Registry& registry, Camera& cam, SceneSettings& settings);
EntityID LoadDemoParticleShowcase(Registry& registry, Camera& cam, SceneSettings& settings);
EntityID LoadDemoTilemapDungeon(Registry& registry, Camera& cam, SceneSettings& settings);
EntityID LoadBlankScene(Registry& registry, Camera& cam, SceneSettings& settings);

} // namespace SceneSerializer

#endif
