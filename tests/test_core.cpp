#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "Components.h"
#include "Entity.h"
#include "Logger.h"
#include "Registry.h"
#include "SceneSerializer.h"
#include "SparseSet.h"

namespace fs = std::filesystem;

namespace {

int gPassed = 0;
int gFailed = 0;

void Check(bool cond, const char* expr, int line) {
    if (cond) {
        ++gPassed;
    } else {
        ++gFailed;
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
    }
}

bool Approx(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}

#define EXPECT(expr) Check((expr), #expr, __LINE__)
#define EXPECT_APPROX(a, b) Check(Approx((a), (b)), #a " ~= " #b, __LINE__)

struct TempDirGuard {
    fs::path dir;
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

void TestSparseSet() {
    SparseSet<int> set;
    EXPECT(!set.Has(0));
    EXPECT(!set.Has(kNullEntity));
    EXPECT(set.Ids().empty());
    EXPECT(set.Dense().empty());

    set.Add(0, 100);
    set.Add(5, 500);
    set.Add(2, 200);
    set.Add(10, 1000);

    EXPECT(set.Ids().size() == 4);
    EXPECT(set.Dense().size() == 4);
    EXPECT(set.Has(0) && set.Get(0) == 100);
    EXPECT(set.Has(5) && set.Get(5) == 500);
    EXPECT(set.Has(2) && set.Get(2) == 200);
    EXPECT(set.Has(10) && set.Get(10) == 1000);

    set.Add(5, 555);
    EXPECT(set.Ids().size() == 4);
    EXPECT(set.Get(5) == 555);

    auto verifyInvariant = [&]() {
        EXPECT(set.Ids().size() == set.Dense().size());
        for (size_t i = 0; i < set.Ids().size(); ++i) {
            EntityID id = set.Ids()[i];
            EXPECT(set.Has(id));
            EXPECT(set.Get(id) == set.Dense()[i]);
        }
    };
    verifyInvariant();

    set.Remove(5);
    EXPECT(!set.Has(5));
    EXPECT(set.Ids().size() == 3);
    verifyInvariant();

    set.Remove(5);
    set.Remove(999);
    set.Remove(kNullEntity);
    EXPECT(set.Ids().size() == 3);

    set.Remove(0);
    set.Remove(10);
    EXPECT(set.Ids().size() == 1 && set.Get(2) == 200);
    verifyInvariant();

    set.Add(5, 505);
    EXPECT(set.Has(5) && set.Get(5) == 505);
    verifyInvariant();
}

void TestComponentsAndLayerMatrix() {
    // Legacy aggregate initializers remain valid
    Transform t{1.0f, 2.0f, 0.5f, 3.0f, 4.0f};
    EXPECT_APPROX(t.x, 1.0f);
    EXPECT_APPROX(t.sy, 4.0f);

    Sprite s{{1, 1, 1}, "default"};
    EXPECT(s.textureName == "default");
    EXPECT(s.gridCols == 1 && s.gridRows == 1 && s.frameIndex == 0);
    EXPECT(s.shape == SpriteShape::Quad);

    Physics p{false, false, 0};
    EXPECT(!p.hasGravity && !p.isStatic && !p.isTrigger);
    EXPECT(p.bodyType == BodyType::Dynamic);
    EXPECT(p.colliderShape == ColliderShape::Box);
    EXPECT_APPROX(p.mass, 1.0f);
    EXPECT(p.freezeRotation == true);

    ParticleEmitter em;
    EXPECT(em.emitShape == 0);
    EXPECT_APPROX(em.shapeRadius, 0.15f);

    // Tilemap2D helpers (SetTile, FindTile, RemoveTile, CellCenterX/Y)
    Tilemap2D tm;
    tm.cellWidth = 0.5f;
    tm.cellHeight = 0.5f;
    EXPECT_APPROX(tm.CellCenterX(0), 0.25f);
    EXPECT_APPROX(tm.CellCenterY(-2), -0.75f);
    EXPECT(tm.FindTile(2, -1) == nullptr);

    TileCell c1;
    c1.color[0] = 0.9f; c1.solid = true; c1.shape = SpriteShape::Circle;
    tm.SetTile(2, -1, c1);
    EXPECT(tm.tiles.size() == 1);
    EXPECT(tm.FindTile(2, -1) != nullptr);
    EXPECT_APPROX(tm.FindTile(2, -1)->color[0], 0.9f);
    EXPECT(tm.FindTile(2, -1)->shape == SpriteShape::Circle);

    // Overwrite existing cell
    c1.color[0] = 0.4f;
    tm.SetTile(2, -1, c1);
    EXPECT(tm.tiles.size() == 1);
    EXPECT_APPROX(tm.FindTile(2, -1)->color[0], 0.4f);

    EXPECT(tm.RemoveTile(2, -1) == true);
    EXPECT(tm.RemoveTile(2, -1) == false);
    EXPECT(tm.FindTile(2, -1) == nullptr);
    EXPECT(tm.tiles.empty());

    // Name helpers
    EXPECT(std::string(SpriteShapeName(SpriteShape::SoftGlow)) == "Soft Glow");
    EXPECT(std::string(EntityRoleName(EntityRole::BouncePad)) == "Bounce Pad");
    EXPECT(std::string(BodyTypeName(BodyType::Kinematic)) == "Kinematic");
    EXPECT(std::string(ColliderShapeName(ColliderShape::Circle)) == "Circle");
    EXPECT(std::string(AnimPropertyName(AnimProperty::Rotation)) == "Rotation");
    EXPECT(std::string(UIKindName(UIKind::ProgressBar)) == "Progress Bar");
    EXPECT(std::string(UIAnchorName(UIAnchor::BottomRight)) == "Bottom Right");
    EXPECT(std::string(EditorToolName(EditorTool::TilePaint)) == "Tile Paint");
    EXPECT(std::string(GameAspectName(GameAspect::Aspect16x9)) == "16:9");
    EXPECT(std::string(ThemeAccentName(ThemeAccent::Cobalt)) == "Cobalt");

    // LayerMatrix defaults, symmetry, and bounds safety
    LayerMatrix lm;
    EXPECT(lm.names[0] == "Default");
    EXPECT(lm.names[7] == "IgnoreRaycast");
    EXPECT(lm.CanCollide(0, 1) == true);
    EXPECT(lm.CanCollide(1, 2) == true);
    EXPECT(lm.CanCollide(0, 7) == false);
    EXPECT(lm.CanCollide(7, 7) == false);

    lm.SetCollide(1, 3, false);
    EXPECT(lm.CanCollide(1, 3) == false);
    EXPECT(lm.CanCollide(3, 1) == false);
    lm.SetCollide(3, 1, true);
    EXPECT(lm.CanCollide(1, 3) == true);
    EXPECT(lm.CanCollide(3, 1) == true);

    // Out-of-bounds safety
    EXPECT(lm.CanCollide(-1, 2) == true);
    EXPECT(lm.CanCollide(2, 99) == true);
    lm.SetCollide(-1, 2, false);
    lm.SetCollide(2, 99, false);

    // Default SceneSettings lifted medium-dark studio palette & Cobalt accent
    SceneSettings defSettings;
    EXPECT(defSettings.themeAccent == ThemeAccent::Cobalt);
    EXPECT_APPROX(defSettings.bgColor[0], 0.21f);
    EXPECT_APPROX(defSettings.bgColor[1], 0.23f);
    EXPECT_APPROX(defSettings.bgColor[2], 0.27f);
    EXPECT_APPROX(defSettings.lighting.ambientIntensity, 0.88f);
    EXPECT(defSettings.lighting.vignette == false);
}

void TestSceneGraphAndAllPools() {
    Registry reg;

    EntityID root = reg.Create("Root");
    EntityID mid  = reg.Create("Mid");
    EntityID leaf = reg.Create("Leaf");

    reg.Tag(root) = "Player";
    reg.Layer(root) = 1;
    reg.Locked(root) = true;
    reg.PrefabSource(root) = "prefabs/hero.wprefab";

    EXPECT(reg.Tag(root) == "Player");
    EXPECT(reg.Layer(root) == 1);
    EXPECT(reg.Locked(root) == true);
    EXPECT(reg.PrefabSource(root) == "prefabs/hero.wprefab");
    EXPECT(reg.Tag(mid) == "Untagged");
    EXPECT(reg.Layer(mid) == 0);
    EXPECT(reg.Locked(mid) == false);

    // Transforms: rotate root 90 deg (pi/2), scale (2, 3), translate (10, 5)
    constexpr float kHalfPi = 1.57079632679f;
    reg.transforms.Add(root, {10.0f, 5.0f, kHalfPi, 2.0f, 3.0f});
    reg.transforms.Add(mid,  {1.0f, 0.5f, 0.0f, 0.5f, 0.5f});
    reg.transforms.Add(leaf, {0.0f, 2.0f, 0.25f, 1.0f, 1.0f});

    // Self-parenting must fail
    EXPECT(!reg.SetParent(root, root, false));
    // Valid parenting
    EXPECT(reg.SetParent(mid, root, false));
    EXPECT(reg.SetParent(leaf, mid, false));
    // Cycle prevention: root cannot become child of mid or leaf
    EXPECT(!reg.SetParent(root, mid, false));
    EXPECT(!reg.SetParent(root, leaf, false));
    EXPECT(!reg.SetParent(mid, leaf, false));

    EXPECT(reg.GetParent(root) == kNullEntity);
    EXPECT(reg.GetParent(mid) == root);
    EXPECT(reg.GetParent(leaf) == mid);
    EXPECT(reg.IsDescendantOf(leaf, root));
    EXPECT(reg.IsDescendantOf(leaf, mid));
    EXPECT(!reg.IsDescendantOf(root, leaf));
    EXPECT(!reg.IsDescendantOf(root, root));

    auto rootChildren = reg.GetChildren(root);
    EXPECT(rootChildren.size() == 1 && rootChildren[0] == mid);

    // Verify GetWorldTransform(mid):
    // local (1, 0.5) * parentScale (2, 3) = (2, 1.5); rotated +90 deg -> (-1.5, 2.0); + (10, 5) = (8.5, 7.0)
    Transform midW = reg.GetWorldTransform(mid);
    EXPECT_APPROX(midW.x, 8.5f);
    EXPECT_APPROX(midW.y, 7.0f);
    EXPECT_APPROX(midW.rotation, kHalfPi);
    EXPECT_APPROX(midW.sx, 1.0f);
    EXPECT_APPROX(midW.sy, 1.5f);

    // Verify SetWorldTransform round-trip on nested leaf!
    Transform desiredLeafWorld{14.25f, -3.5f, 1.2f, 0.8f, 1.4f};
    reg.SetWorldTransform(leaf, desiredLeafWorld);
    Transform actualLeafWorld = reg.GetWorldTransform(leaf);
    EXPECT_APPROX(actualLeafWorld.x, desiredLeafWorld.x);
    EXPECT_APPROX(actualLeafWorld.y, desiredLeafWorld.y);
    EXPECT_APPROX(actualLeafWorld.rotation, desiredLeafWorld.rotation);
    EXPECT_APPROX(actualLeafWorld.sx, desiredLeafWorld.sx);
    EXPECT_APPROX(actualLeafWorld.sy, desiredLeafWorld.sy);

    // Reparent leaf directly to root with keepWorldTransform=true -> world transform must remain identical!
    EXPECT(reg.SetParent(leaf, root, true));
    EXPECT(reg.GetParent(leaf) == root);
    Transform afterReparent = reg.GetWorldTransform(leaf);
    EXPECT_APPROX(afterReparent.x, desiredLeafWorld.x);
    EXPECT_APPROX(afterReparent.y, desiredLeafWorld.y);
    EXPECT_APPROX(afterReparent.rotation, desiredLeafWorld.rotation);
    EXPECT_APPROX(afterReparent.sx, desiredLeafWorld.sx);
    EXPECT_APPROX(afterReparent.sy, desiredLeafWorld.sy);

    // Restore leaf under mid for subtree tests
    EXPECT(reg.SetParent(leaf, mid, true));

    // ActiveInHierarchy propagation
    EXPECT(reg.ActiveInHierarchy(leaf) == true);
    reg.Active(root) = false;
    EXPECT(reg.ActiveInHierarchy(root) == false);
    EXPECT(reg.ActiveInHierarchy(mid) == false);
    EXPECT(reg.ActiveInHierarchy(leaf) == false);
    reg.Active(root) = true;
    reg.Active(mid) = false;
    EXPECT(reg.ActiveInHierarchy(root) == true);
    EXPECT(reg.ActiveInHierarchy(mid) == false);
    EXPECT(reg.ActiveInHierarchy(leaf) == false);
    reg.Active(mid) = true;
    EXPECT(reg.ActiveInHierarchy(leaf) == true);

    // Attach all remaining 11 component pools across root/mid/leaf
    Sprite spr; spr.gridCols = 4; spr.gridRows = 2; spr.frameIndex = 3; spr.shape = SpriteShape::Circle;
    reg.sprites.Add(root, spr);

    Physics phys; phys.bodyType = BodyType::Kinematic; phys.colliderShape = ColliderShape::Circle; phys.mass = 2.5f;
    reg.physics.Add(root, phys);

    ParticleEmitter pem; pem.emitShape = 2; pem.shapeRadius = 0.45f; pem.rate = 30.0f;
    reg.emitters.Add(root, pem);

    Gameplay gp; gp.role = EntityRole::Player; gp.moveSpeed = 4.0f;
    reg.gameplay.Add(root, gp);

    Camera2D c2d; c2d.isPrimary = true; c2d.zoom = 0.55f; c2d.deadzoneX = 0.3f;
    reg.cameras.Add(root, c2d);

    Light2D l2d; l2d.intensity = 1.9f; l2d.radius = 4.5f; l2d.color[0] = 0.2f;
    reg.lights.Add(mid, l2d);

    AudioSource aud; aud.clipName = "laser"; aud.pitch = 1.25f; aud.spatial = true;
    reg.audioSources.Add(mid, aud);

    Animator2D anim; anim.duration = 1.5f; anim.animateSpriteSheet = true; anim.startFrame = 1; anim.endFrame = 6;
    anim.keyframes.push_back({0.0f, AnimProperty::Alpha, 0.2f, true});
    anim.keyframes.push_back({1.5f, AnimProperty::Alpha, 1.0f, false});
    reg.animators.Add(mid, anim);

    Tilemap2D tmap; tmap.cellWidth = 0.5f; tmap.cellHeight = 0.5f; tmap.layer = -2;
    TileCell tc; tc.color[1] = 0.8f; tc.solid = true;
    tmap.SetTile(1, 2, tc);
    reg.tilemaps.Add(leaf, tmap);

    ScriptComponent sc; sc.scriptName = "Orbit"; sc.sourceCode = "varA = varA + dt\nrotate(dt)"; sc.varA = 1.5f;
    reg.scripts.Add(leaf, sc);

    UIElement ui; ui.kind = UIKind::ProgressBar; ui.anchor = UIAnchor::BottomLeft; ui.value = 0.65f; ui.bindToTimer = true;
    reg.uiElements.Add(leaf, ui);

    // Recursive Duplicate of subtree (root -> mid -> leaf)
    EntityID dupRoot = reg.Duplicate(root, 2.0f, -1.0f);
    EXPECT(reg.Exists(dupRoot));
    EXPECT(reg.Name(dupRoot) == "Root (Copy)");
    EXPECT(reg.Tag(dupRoot) == "Player");
    EXPECT(reg.Layer(dupRoot) == 1);
    EXPECT(reg.Locked(dupRoot) == true);
    EXPECT_APPROX(reg.transforms.Get(dupRoot).x, 12.0f);
    EXPECT_APPROX(reg.transforms.Get(dupRoot).y, 4.0f);
    EXPECT(reg.cameras.Has(dupRoot) && Approx(reg.cameras.Get(dupRoot).zoom, 0.55f));

    auto dupChildren = reg.GetChildren(dupRoot);
    EXPECT(dupChildren.size() == 1);
    EntityID dupMid = dupChildren[0];
    EXPECT(reg.Name(dupMid) == "Mid"); // child name preserved, not double-suffixed
    EXPECT(reg.GetParent(dupMid) == dupRoot);
    EXPECT(reg.lights.Has(dupMid) && Approx(reg.lights.Get(dupMid).intensity, 1.9f));
    EXPECT(reg.audioSources.Has(dupMid) && reg.audioSources.Get(dupMid).clipName == "laser");
    EXPECT(reg.animators.Has(dupMid) && reg.animators.Get(dupMid).keyframes.size() == 2);

    auto dupGrand = reg.GetChildren(dupMid);
    EXPECT(dupGrand.size() == 1);
    EntityID dupLeaf = dupGrand[0];
    EXPECT(reg.Name(dupLeaf) == "Leaf");
    EXPECT(reg.GetParent(dupLeaf) == dupMid);
    EXPECT(reg.tilemaps.Has(dupLeaf) && reg.tilemaps.Get(dupLeaf).FindTile(1, 2) != nullptr);
    EXPECT(reg.scripts.Has(dupLeaf) && reg.scripts.Get(dupLeaf).scriptName == "Orbit");
    EXPECT(reg.uiElements.Has(dupLeaf) && reg.uiElements.Get(dupLeaf).kind == UIKind::ProgressBar);

    // Snapshot & Restore preserves entire hierarchy + all 12 pools + monotonic nextId
    std::vector<EntitySnapshot> snap = reg.Snapshot();
    EXPECT(snap.size() == 6);
    EXPECT(snap[0].parentIndex == -1);
    EXPECT(snap[1].parentIndex == 0);
    EXPECT(snap[2].parentIndex == 1);

    // Recursive Destroy of dupRoot removes dupRoot, dupMid, dupLeaf!
    reg.Destroy(dupRoot);
    EXPECT(!reg.Exists(dupRoot));
    EXPECT(!reg.Exists(dupMid));
    EXPECT(!reg.Exists(dupLeaf));
    EXPECT(reg.Entities().size() == 3);

    EntityID highestBeforeRestore = dupLeaf;
    reg.Restore(snap);
    EXPECT(reg.Entities().size() == 6);
    EXPECT(!reg.Exists(root));
    for (EntityID id : reg.Entities()) {
        EXPECT(id > highestBeforeRestore);
    }
    EntityID rRoot = reg.Entities()[0];
    EntityID rMid  = reg.Entities()[1];
    EntityID rLeaf = reg.Entities()[2];
    EXPECT(reg.GetParent(rRoot) == kNullEntity);
    EXPECT(reg.GetParent(rMid) == rRoot);
    EXPECT(reg.GetParent(rLeaf) == rMid);
    EXPECT(reg.Tag(rRoot) == "Player" && reg.Layer(rRoot) == 1 && reg.Locked(rRoot) == true);
    EXPECT(reg.PrefabSource(rRoot) == "prefabs/hero.wprefab");
    EXPECT(reg.cameras.Has(rRoot) && reg.lights.Has(rMid) && reg.audioSources.Has(rMid));
    EXPECT(reg.animators.Has(rMid) && reg.animators.Get(rMid).keyframes.size() == 2);
    EXPECT(reg.tilemaps.Has(rLeaf) && reg.tilemaps.Get(rLeaf).FindTile(1, 2) != nullptr);
    EXPECT(reg.scripts.Has(rLeaf) && reg.scripts.Get(rLeaf).sourceCode == "varA = varA + dt\nrotate(dt)");
    EXPECT(reg.uiElements.Has(rLeaf) && reg.uiElements.Get(rLeaf).bindToTimer == true);
}

void TestSerializerV3V2V1PrefabsAndExport() {
    TempDirGuard guard{"test_tmp_unity"};
    const std::string v3Path = (guard.dir / "scene_v3.wary").generic_string();
    const std::string v2Path = (guard.dir / "scene_v2.wary").generic_string();
    const std::string v1Path = (guard.dir / "scene_v1.wary").generic_string();
    const std::string prefabPath = (guard.dir / "prefabs" / "sentry.wprefab").generic_string();
    const std::string exportDir = (guard.dir / "export_game").generic_string();

    // --- Build rich V3 scene with all 12 pools, hierarchy, lighting, layer matrix, multi-line script ---
    Registry srcReg;
    Camera srcCam;
    srcCam.x = 2.5f; srcCam.y = -1.0f; srcCam.zoom = 0.48f; srcCam.followPlayer = false; srcCam.followSmooth = 9.5f;

    SceneSettings srcSet;
    srcSet.showGrid = false;
    srcSet.snapEnabled = true;
    srcSet.snapSize = 0.5f;
    srcSet.rotateSnapDeg = 30.0f;
    srcSet.showColliders = true;
    srcSet.showVelocities = true;
    srcSet.gravity = -9.81f;
    srcSet.bgColor[0] = 0.11f; srcSet.bgColor[1] = 0.12f; srcSet.bgColor[2] = 0.19f;
    srcSet.showLights = false;
    srcSet.showCameraFrustums = false;
    srcSet.localGizmoSpace = true;
    srcSet.themeAccent = ThemeAccent::Emerald;
    srcSet.gameAspect = GameAspect::Aspect16x9;
    srcSet.maximizeOnPlay = true;
    srcSet.clearConsoleOnPlay = true;
    srcSet.lighting.enabled = true;
    srcSet.lighting.ambientColor[0] = 0.30f; srcSet.lighting.ambientColor[1] = 0.35f; srcSet.lighting.ambientColor[2] = 0.45f;
    srcSet.lighting.ambientIntensity = 0.55f;
    srcSet.lighting.vignette = false;
    srcSet.lighting.vignetteStrength = 0.40f;
    srcSet.layerMatrix.SetCollide(1, 3, false);
    srcSet.layerMatrix.names[5] = "CustomProj";
    srcSet.tags.push_back("Boss");

    EntityID parent = srcReg.Create("Hero \"V3\" Parent");
    srcReg.Tag(parent) = "Boss";
    srcReg.Layer(parent) = 3;
    srcReg.Locked(parent) = true;
    srcReg.PrefabSource(parent) = "prefabs/boss.wprefab";
    srcReg.transforms.Add(parent, {3.0f, 1.25f, 0.5f, 0.8f, 0.9f});

    Sprite s;
    s.color[0] = 0.8f; s.color[1] = 0.2f; s.color[2] = 0.5f;
    s.textureName = "boss sheet.png"; s.alpha = 0.85f; s.layer = 2; s.flipX = true;
    s.shape = SpriteShape::RoundedQuad; s.gridCols = 4; s.gridRows = 2; s.frameIndex = 5;
    srcReg.sprites.Add(parent, s);

    Physics p;
    p.hasGravity = true; p.isStatic = false; p.vx = 1.2f; p.vy = -0.8f;
    p.bodyType = BodyType::Kinematic; p.colliderShape = ColliderShape::Circle;
    p.colliderOffsetX = 0.1f; p.colliderOffsetY = -0.05f;
    p.colliderSizeScaleX = 0.9f; p.colliderSizeScaleY = 0.85f;
    p.mass = 3.5f; p.linearDrag = 0.08f; p.angularVelocity = 0.4f; p.freezeRotation = false;
    srcReg.physics.Add(parent, p);

    ParticleEmitter em;
    em.rate = 25.0f; em.emitShape = 1; em.shapeRadius = 0.35f;
    srcReg.emitters.Add(parent, em);

    Gameplay gp; gp.role = EntityRole::Player; gp.moveSpeed = 5.0f; gp.jumpForce = 6.5f;
    srcReg.gameplay.Add(parent, gp);

    Camera2D cam2d; cam2d.isPrimary = true; cam2d.orthoSize = 3.0f; cam2d.zoom = 0.45f; cam2d.deadzoneX = 0.25f; cam2d.deadzoneY = 0.15f;
    srcReg.cameras.Add(parent, cam2d);

    Light2D light; light.enabled = true; light.color[0] = 0.9f; light.color[1] = 0.6f; light.color[2] = 0.2f; light.intensity = 1.7f; light.radius = 4.2f; light.falloff = 2.1f; light.castGlow = false;
    srcReg.lights.Add(parent, light);

    AudioSource aud; aud.clipName = "explosion"; aud.volume = 0.65f; aud.pitch = 1.15f; aud.loop = true; aud.playOnAwake = true; aud.spatial = true; aud.maxDistance = 12.0f;
    srcReg.audioSources.Add(parent, aud);

    Animator2D anim; anim.playing = false; anim.loop = false; anim.duration = 3.0f; anim.speed = 1.5f;
    anim.animateSpriteSheet = true; anim.startFrame = 0; anim.endFrame = 7; anim.spriteFps = 12.0f;
    anim.keyframes = {
        {0.0f, AnimProperty::PosY, 1.0f, true},
        {1.5f, AnimProperty::Rotation, 3.14f, false},
    };
    srcReg.animators.Add(parent, anim);

    Tilemap2D tmap; tmap.cellWidth = 0.6f; tmap.cellHeight = 0.4f; tmap.layer = -3;
    TileCell cellA; cellA.color[0] = 0.2f; cellA.color[1] = 0.7f; cellA.color[2] = 0.9f; cellA.shape = SpriteShape::Quad; cellA.textureName = "stone tile.png"; cellA.solid = true;
    TileCell cellB; cellB.color[0] = 0.5f; cellB.solid = false;
    tmap.SetTile(-2, 3, cellA);
    tmap.SetTile(4, -1, cellB);
    srcReg.tilemaps.Add(parent, tmap);

    ScriptComponent sc;
    sc.enabled = true;
    sc.scriptName = "BossAI";
    sc.varA = 2.5f; sc.varB = -1.25f;
    sc.sourceCode = "on_start:\n\tlog(\"ready\")\non_update:\n\tvarA = varA + dt\n\tx = originX + sin(varA) * 2.0";
    srcReg.scripts.Add(parent, sc);

    UIElement ui;
    ui.kind = UIKind::ProgressBar; ui.anchor = UIAnchor::TopRight;
    ui.offsetX = 20.0f; ui.offsetY = 48.0f; ui.width = 210.0f; ui.height = 28.0f;
    ui.text = "HP\nBAR"; ui.value = 0.42f; ui.bindToScore = true;
    srcReg.uiElements.Add(parent, ui);

    // Child entity linked to parent
    EntityID child = srcReg.Create("Child Turret");
    srcReg.transforms.Add(child, {0.25f, 0.35f, 0.0f, 0.3f, 0.3f});
    srcReg.sprites.Add(child, {{0.1f, 0.9f, 0.8f}, "default"});
    srcReg.SetParent(child, parent, false);

    // Save & Load V3
    EXPECT(SceneSerializer::Save(v3Path, srcReg, srcCam, srcSet));

    Registry dstReg;
    Camera dstCam;
    SceneSettings dstSet;
    EXPECT(SceneSerializer::Load(v3Path, dstReg, dstCam, dstSet));

    // Verify Settings, Lighting, LayerMatrix, Tags
    EXPECT(dstSet.showGrid == false && dstSet.snapEnabled == true && dstSet.localGizmoSpace == true);
    EXPECT(dstSet.showLights == false && dstSet.showCameraFrustums == false);
    EXPECT(dstSet.themeAccent == ThemeAccent::Emerald && dstSet.gameAspect == GameAspect::Aspect16x9);
    EXPECT(dstSet.maximizeOnPlay == true && dstSet.clearConsoleOnPlay == true);
    EXPECT_APPROX(dstSet.lighting.ambientIntensity, 0.55f);
    EXPECT(dstSet.lighting.vignette == false);
    EXPECT_APPROX(dstSet.lighting.vignetteStrength, 0.40f);
    EXPECT(dstSet.layerMatrix.CanCollide(1, 3) == false);
    EXPECT(dstSet.layerMatrix.CanCollide(3, 1) == false);
    EXPECT(dstSet.layerMatrix.names[5] == "CustomProj");
    EXPECT(dstSet.tags.back() == "Boss");

    // Verify entities, parent-child link, and all 12 pools
    EXPECT(dstReg.Entities().size() == 2);
    EntityID dp = dstReg.Entities()[0];
    EntityID dc = dstReg.Entities()[1];
    EXPECT(dstReg.Name(dp) == "Hero \"V3\" Parent");
    EXPECT(dstReg.Tag(dp) == "Boss" && dstReg.Layer(dp) == 3 && dstReg.Locked(dp) == true);
    EXPECT(dstReg.PrefabSource(dp) == "prefabs/boss.wprefab");
    EXPECT(dstReg.GetParent(dc) == dp);

    EXPECT(dstReg.sprites.Get(dp).gridCols == 4 && dstReg.sprites.Get(dp).gridRows == 2 && dstReg.sprites.Get(dp).frameIndex == 5);
    EXPECT(dstReg.physics.Get(dp).bodyType == BodyType::Kinematic && dstReg.physics.Get(dp).colliderShape == ColliderShape::Circle);
    EXPECT_APPROX(dstReg.physics.Get(dp).mass, 3.5f);
    EXPECT(dstReg.physics.Get(dp).freezeRotation == false);
    EXPECT(dstReg.emitters.Get(dp).emitShape == 1 && Approx(dstReg.emitters.Get(dp).shapeRadius, 0.35f));
    EXPECT(dstReg.cameras.Has(dp) && Approx(dstReg.cameras.Get(dp).deadzoneX, 0.25f));
    EXPECT(dstReg.lights.Has(dp) && Approx(dstReg.lights.Get(dp).radius, 4.2f) && dstReg.lights.Get(dp).castGlow == false);
    EXPECT(dstReg.audioSources.Has(dp) && dstReg.audioSources.Get(dp).clipName == "explosion" && dstReg.audioSources.Get(dp).spatial == true);
    EXPECT(dstReg.animators.Has(dp) && dstReg.animators.Get(dp).keyframes.size() == 2 && dstReg.animators.Get(dp).endFrame == 7);
    EXPECT(dstReg.tilemaps.Has(dp) && dstReg.tilemaps.Get(dp).tiles.size() == 2);
    EXPECT(dstReg.tilemaps.Get(dp).FindTile(-2, 3) != nullptr && dstReg.tilemaps.Get(dp).FindTile(-2, 3)->textureName == "stone tile.png");
    EXPECT(dstReg.tilemaps.Get(dp).FindTile(4, -1) != nullptr && dstReg.tilemaps.Get(dp).FindTile(4, -1)->solid == false);
    EXPECT(dstReg.scripts.Has(dp) && dstReg.scripts.Get(dp).sourceCode == sc.sourceCode);
    EXPECT(dstReg.uiElements.Has(dp) && dstReg.uiElements.Get(dp).text == "HP\nBAR" && Approx(dstReg.uiElements.Get(dp).value, 0.42f));

    // --- V2 Backward Compatibility ---
    {
        std::ofstream f(v2Path);
        f << "WARY_SCENE_V2\n";
        f << "CAMERA 1.5 -0.5 0.6 1 7.0\n";
        f << "SETTINGS 1 0 0.25 15 0 0 -12 0.1 0.1 0.1\n";
        f << "ENTITY \"V2 Floor\" 1\n";
        f << "  TRANSFORM 0 -1 0 5 0.4\n";
        f << "  SPRITE 0.2 0.3 0.4 1 0 0 0 2 \"default\"\n";
        f << "  PHYSICS 0 1 0 0 0 0.2 0.9 1\n";
        f << "END_ENTITY\n";
    }
    Registry v2Reg; Camera v2Cam; SceneSettings v2Set;
    EXPECT(SceneSerializer::Load(v2Path, v2Reg, v2Cam, v2Set));
    EXPECT(v2Reg.Entities().size() == 1);
    EXPECT(v2Reg.Name(v2Reg.Entities()[0]) == "V2 Floor");
    EXPECT(v2Reg.physics.Get(v2Reg.Entities()[0]).isStatic == true);
    EXPECT(v2Reg.physics.Get(v2Reg.Entities()[0]).bodyType == BodyType::Static);
    EXPECT_APPROX(v2Cam.x, 1.5f);

    // --- Legacy V1 Backward Compatibility ---
    {
        std::ofstream f(v1Path);
        f << "\"V1 Hero\" 1.0 2.0 0.0 0.5 0.5 1 0 0 1 0 \"default\"\n";
        f << "\"V1 Wall\" 0.0 -1.0 0.0 4.0 0.5 0.3 0.3 0.3 0 1 \"default\"\n";
    }
    Registry v1Reg; Camera v1Cam; SceneSettings v1Set;
    EXPECT(SceneSerializer::Load(v1Path, v1Reg, v1Cam, v1Set));
    EXPECT(v1Reg.Entities().size() == 2);
    EXPECT(v1Reg.Name(v1Reg.Entities()[0]) == "V1 Hero");
    EXPECT(v1Reg.physics.Get(v1Reg.Entities()[1]).bodyType == BodyType::Static);

    // --- Prefab System (SavePrefab, InstantiatePrefab, ListPrefabs) ---
    EXPECT(SceneSerializer::SavePrefab(prefabPath, srcReg, parent));
    auto prefabs = SceneSerializer::ListPrefabs((guard.dir / "prefabs").generic_string());
    EXPECT(prefabs.size() == 1 && prefabs[0] == prefabPath);

    Registry pReg;
    EntityID existing = pReg.Create("Preexisting");
    pReg.transforms.Add(existing, {-5.0f, 0.0f, 0.0f, 1.0f, 1.0f});

    EntityID inst = SceneSerializer::InstantiatePrefab(prefabPath, pReg, 7.5f, -2.5f);
    EXPECT(pReg.Exists(inst));
    EXPECT(pReg.Entities().size() == 3); // Preexisting + root + child!
    EXPECT(pReg.PrefabSource(inst) == prefabPath);
    EXPECT_APPROX(pReg.transforms.Get(inst).x, 7.5f);
    EXPECT_APPROX(pReg.transforms.Get(inst).y, -2.5f);
    auto instChildren = pReg.GetChildren(inst);
    EXPECT(instChildren.size() == 1 && pReg.Name(instChildren[0]) == "Child Turret");
    EXPECT(pReg.scripts.Has(inst) && pReg.scripts.Get(inst).sourceCode == sc.sourceCode);

    // --- Offline Standalone Build Exporter ---
    EXPECT(SceneSerializer::ExportStandaloneBuild(exportDir, srcReg, srcCam, srcSet));
    EXPECT(fs::exists(fs::path(exportDir) / "scene.wary"));
    EXPECT(fs::exists(fs::path(exportDir) / "LaunchGame.bat"));
}

void TestAllFiveDemoPresets() {
    Registry reg;
    Camera cam;
    SceneSettings settings;

    auto countRoots = [](const Registry& r) {
        int roots = 0;
        for (EntityID id : r.Entities()) {
            if (r.GetParent(id) == kNullEntity) {
                ++roots;
            }
        }
        return roots;
    };

    auto findByName = [](const Registry& r, const std::string& name) -> EntityID {
        for (EntityID id : r.Entities()) {
            if (r.Name(id) == name) {
                return id;
            }
        }
        return kNullEntity;
    };

    // 1. Platformer Demo (6 compact top-level items: Main Camera, Player, Level, Collectibles, Environment, HUD)
    EntityID player = SceneSerializer::LoadDemoPlatformer(reg, cam, settings);
    EXPECT(reg.Exists(player));
    EXPECT(countRoots(reg) == 6);
    EXPECT(reg.GetParent(player) == kNullEntity);
    EXPECT(reg.Tag(player) == "Player");
    EXPECT(reg.lights.Has(player) && reg.audioSources.Has(player));
    EXPECT(reg.GetChildren(player).size() == 1); // Player Visor!
    EXPECT(reg.Name(reg.GetChildren(player)[0]) == "Player Visor");
    EXPECT(settings.lighting.enabled == true);
    EXPECT_APPROX(settings.lighting.ambientIntensity, 0.88f);
    EXPECT(settings.lighting.vignette == false);

    EntityID levelGrp = findByName(reg, "Level");
    EntityID coinGrp  = findByName(reg, "Collectibles");
    EntityID envGrp   = findByName(reg, "Environment");
    EntityID hudGrp   = findByName(reg, "HUD");
    EXPECT(reg.Exists(levelGrp) && !reg.sprites.Has(levelGrp) && !reg.physics.Has(levelGrp));
    EXPECT(reg.GetChildren(levelGrp).size() == 12);
    EXPECT(reg.Exists(coinGrp) && reg.GetChildren(coinGrp).size() == 6);
    EXPECT(reg.Exists(envGrp)  && reg.GetChildren(envGrp).size() == 8);
    EXPECT(reg.Exists(hudGrp)  && reg.GetChildren(hudGrp).size() == 2);

    // Verify child world transforms stay exact under identity group parent
    EntityID startGround = findByName(reg, "Start Ground");
    EXPECT(reg.Exists(startGround) && reg.GetParent(startGround) == levelGrp);
    Transform sgWorld = reg.GetWorldTransform(startGround);
    EXPECT_APPROX(sgWorld.x, -0.20f);
    EXPECT_APPROX(sgWorld.y, -1.00f);
    EXPECT_APPROX(sgWorld.sx, 3.60f);

    EntityID coin1 = findByName(reg, "Star Coin 1");
    EXPECT(reg.Exists(coin1) && reg.GetParent(coin1) == coinGrp);
    Transform c1World = reg.GetWorldTransform(coin1);
    EXPECT_APPROX(c1World.x, 2.60f);
    EXPECT_APPROX(c1World.y, 0.35f);

    int platCams = 0, platLights = 0, platAnims = 0, platUIs = 0, platCoins = 0, platAudios = 0;
    for (EntityID id : reg.Entities()) {
        EXPECT(reg.transforms.Has(id));
        if (reg.cameras.Has(id))      ++platCams;
        if (reg.lights.Has(id))       ++platLights;
        if (reg.animators.Has(id))    ++platAnims;
        if (reg.uiElements.Has(id))   ++platUIs;
        if (reg.audioSources.Has(id)) ++platAudios;
        if (reg.gameplay.Has(id) && reg.gameplay.Get(id).role == EntityRole::Collectible) ++platCoins;
    }
    EXPECT(platCams == 1);
    EXPECT(platLights >= 9); // Player + Lava + BouncePad + 6 Coins + Goal
    EXPECT(platAnims >= 1);  // Goal Aura pulse
    EXPECT(platUIs == 2);    // Score + Coins HUD
    EXPECT(platAudios >= 2);
    EXPECT(platCoins == 6);

    // 2. Physics Sandbox Demo (4 compact top-level items: Main Camera, Arena, Balls, Crates)
    EntityID sbPrimary = SceneSerializer::LoadDemoPhysicsSandbox(reg, cam, settings);
    EXPECT(reg.Exists(sbPrimary));
    EXPECT(countRoots(reg) == 4);
    EntityID arenaGrp  = findByName(reg, "Arena");
    EntityID ballsGrp  = findByName(reg, "Balls");
    EntityID cratesGrp = findByName(reg, "Crates");
    EXPECT(reg.Exists(arenaGrp)  && reg.GetChildren(arenaGrp).size() == 9);
    EXPECT(reg.Exists(ballsGrp)  && reg.GetChildren(ballsGrp).size() == 8);
    EXPECT(reg.Exists(cratesGrp) && reg.GetChildren(cratesGrp).size() == 6);
    EXPECT(reg.GetParent(sbPrimary) == ballsGrp);
    EXPECT_APPROX(reg.GetWorldTransform(sbPrimary).x, -2.55f);
    EXPECT_APPROX(reg.GetWorldTransform(sbPrimary).y,  1.85f);

    int sbCams = 0, circleBalls = 0, sbScripts = 0, sbLights = 0;
    for (EntityID id : reg.Entities()) {
        if (reg.cameras.Has(id)) ++sbCams;
        if (reg.lights.Has(id))  ++sbLights;
        if (reg.scripts.Has(id) && !reg.scripts.Get(id).sourceCode.empty()) ++sbScripts;
        if (reg.physics.Has(id) && reg.physics.Get(id).colliderShape == ColliderShape::Circle) ++circleBalls;
    }
    EXPECT(sbCams == 1);
    EXPECT(circleBalls == 8);
    EXPECT(sbScripts >= 1);
    EXPECT(sbLights >= 1);

    // 3. Particle Showcase Demo (4 compact top-level items: Main Camera, Emitters, Ambient Orbs, HUD)
    EntityID ptPrimary = SceneSerializer::LoadDemoParticleShowcase(reg, cam, settings);
    EXPECT(reg.Exists(ptPrimary));
    EXPECT(countRoots(reg) == 4);
    EntityID emGrp   = findByName(reg, "Emitters");
    EntityID orbsGrp = findByName(reg, "Ambient Orbs");
    EntityID pHudGrp = findByName(reg, "HUD");
    EXPECT(reg.Exists(emGrp)   && reg.GetChildren(emGrp).size() == 4);
    EXPECT(reg.Exists(orbsGrp) && reg.GetChildren(orbsGrp).size() == 9);
    EXPECT(reg.Exists(pHudGrp) && reg.GetChildren(pHudGrp).size() == 1);
    EXPECT(reg.GetParent(ptPrimary) == emGrp);
    EXPECT_APPROX(reg.GetWorldTransform(ptPrimary).x, -1.45f);
    EXPECT(settings.lighting.enabled && Approx(settings.lighting.ambientIntensity, 0.72f));
    EXPECT(settings.lighting.vignette == false);

    int ptCams = 0, ptEmitters = 0, ptLights = 0, ptUIs = 0;
    for (EntityID id : reg.Entities()) {
        if (reg.cameras.Has(id))    ++ptCams;
        if (reg.emitters.Has(id))   ++ptEmitters;
        if (reg.lights.Has(id))     ++ptLights;
        if (reg.uiElements.Has(id)) ++ptUIs;
    }
    EXPECT(ptCams == 1);
    EXPECT(ptEmitters == 4);
    EXPECT(ptLights == 4);
    EXPECT(ptUIs == 1);

    // 4. Tilemap Dungeon Demo (5 compact top-level items: Main Camera, Dungeon Hero, Dungeon Tilemap, Torches, World Objects)
    EntityID dPlayer = SceneSerializer::LoadDemoTilemapDungeon(reg, cam, settings);
    EXPECT(reg.Exists(dPlayer));
    EXPECT(countRoots(reg) == 5);
    EXPECT(reg.GetParent(dPlayer) == kNullEntity);
    EXPECT(reg.Tag(dPlayer) == "Player");
    EXPECT(reg.GetChildren(dPlayer).size() == 1); // Hero Lantern!
    EXPECT(reg.audioSources.Has(dPlayer));

    EntityID torchesGrp = findByName(reg, "Torches");
    EntityID worldGrp   = findByName(reg, "World Objects");
    EXPECT(reg.Exists(torchesGrp) && reg.GetChildren(torchesGrp).size() == 3);
    EXPECT(reg.Exists(worldGrp)   && reg.GetChildren(worldGrp).size() == 5);
    EntityID sentry = findByName(reg, "Patrol Sentry");
    EXPECT(reg.Exists(sentry) && reg.GetParent(sentry) == worldGrp);
    EXPECT_APPROX(reg.GetWorldTransform(sentry).x,  0.25f);
    EXPECT_APPROX(reg.GetWorldTransform(sentry).y, -1.27f);

    int dCams = 0, dTilemaps = 0, dTileCount = 0, dLights = 0, dAnims = 0, dScripts = 0, dAudios = 0;
    for (EntityID id : reg.Entities()) {
        EXPECT(reg.transforms.Has(id));
        if (reg.cameras.Has(id))      ++dCams;
        if (reg.lights.Has(id))       ++dLights;
        if (reg.animators.Has(id) && !reg.animators.Get(id).keyframes.empty()) ++dAnims;
        if (reg.scripts.Has(id) && !reg.scripts.Get(id).sourceCode.empty()) ++dScripts;
        if (reg.audioSources.Has(id)) ++dAudios;
        if (reg.tilemaps.Has(id)) {
            ++dTilemaps;
            dTileCount += static_cast<int>(reg.tilemaps.Get(id).tiles.size());
        }
    }
    EXPECT(dCams == 1);
    EXPECT(dTilemaps == 1);
    EXPECT(dTileCount >= 120); // 14x9 room = 126 cells!
    EXPECT(dLights >= 8);      // 3 torches + sentry + 3 relics + exit + hero lantern
    EXPECT(dAnims == 3);       // 3 flickering torches
    EXPECT(dScripts == 1);     // Patrol Sentry
    EXPECT(dAudios >= 2);      // Hero + Exit

    // 5. Blank Scene
    EntityID bPlayer = SceneSerializer::LoadBlankScene(reg, cam, settings);
    EXPECT(reg.Exists(bPlayer));
    EXPECT(countRoots(reg) == 3);
    EXPECT(reg.Entities().size() == 3); // Main Camera + Ground Floor + Player
    EXPECT(reg.cameras.Ids().size() == 1);
}

void TestLogger() {
    Logger::Clear();
    EXPECT(Logger::Entries().empty());

    Logger::Info("default source");
    Logger::Warn("audio warning", "Audio");
    Logger::Error("script error", "Script");

    EXPECT(Logger::Entries().size() == 3);
    EXPECT(Logger::Entries()[0].source == "Engine");
    EXPECT(Logger::Entries()[1].source == "Audio" && Logger::Entries()[1].level == LogLevel::Warn);
    EXPECT(Logger::Entries()[2].source == "Script" && Logger::Entries()[2].level == LogLevel::Error);

    Logger::Clear();
    for (int i = 0; i < 650; ++i) {
        Logger::Info("msg " + std::to_string(i), "Test");
    }
    EXPECT(Logger::Entries().size() == Logger::kMaxEntries);
    EXPECT(Logger::Entries().front().message == "msg 150");
    EXPECT(Logger::Entries().back().message == "msg 649");

    Logger::Clear();
    EXPECT(Logger::Entries().empty());
}

} // namespace

int main() {
    TestSparseSet();
    TestComponentsAndLayerMatrix();
    TestSceneGraphAndAllPools();
    TestSerializerV3V2V1PrefabsAndExport();
    TestAllFiveDemoPresets();
    TestLogger();

    std::cout << "test_core: " << gPassed << " passed, " << gFailed << " failed.\n";
    return (gFailed == 0) ? 0 : 1;
}
