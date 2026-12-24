#pragma once
#include <cstdint>
#include <vector>
#include "GameSim.h"
#include "AssetLoader.h"

namespace ob {

enum class AssetSlot : uint8_t {
    Player = 0,
    Goblin,
    Skeleton,
    Baneling,
    Elite,
    MiniBoss,
    StageBoss,
    Shrine,
    Chest,
    Pot,
    Portal,
    Tree,
    Rock,
    Log,
    ShrineGold,
    ShrineChallenge,
    ShrineSucc,
    ShrineCurse,
    ShrineMoai,
    ShrineGreed,
    PotSilver,
    ChestFree,
    BossChadbark,
    BossAnubis,
    BossBarkVader,
    XpOrb,
    GoldOrb,
    PowerUp,
    COUNT
};

struct TerrainVert {
    float x, y, z;
    uint8_t r, g, b, a;
};

struct Vert2D {
    float x, y;
    uint8_t r, g, b, a;
};

struct BatchBoxVert {
    float x, y, z;
    uint8_t r, g, b, a;
};

class RendererGL {
public:
    bool init();
    void shutdown();
    void render(const GameSim& sim);

private:
    void loadOptionalAssets();
    unsigned int loadOptionalTexture(const char* relativePath, uint16_t* outW = nullptr, uint16_t* outH = nullptr);
    void createMeshVbo(const MeshData& mesh, unsigned int& outVbo);
    void createUnitCubeVbo();
    bool tryLoadPair(const char* baseName, MeshData& outMesh, unsigned int& outTexId, unsigned int& outVbo);
    void rebuildTerrainCache(const GameSim& sim, float cx, float cz, float step, float range);
    bool isBehindCamera(const Vec3& pos, float pad) const;
    bool projectWorldToScreen(const Vec3& world, float& outX, float& outY) const;
    void drawMeshBound(const MeshData& mesh, unsigned int vbo, unsigned int texId, const Vec3& center, const Vec3& halfExtents, Color4 col, float yawDeg = 0.0f, float rollDeg = 0.0f, float pitchDeg = 0.0f, float squashX = 1.0f, float squashY = 1.0f, float squashZ = 1.0f);
    void drawMeshOrBox(const MeshData& mesh, unsigned int vbo, unsigned int texId, const Vec3& center, const Vec3& halfExtents, Color4 col, float yawDeg = 0.0f, float rollDeg = 0.0f, float pitchDeg = 0.0f, float squashX = 1.0f, float squashY = 1.0f, float squashZ = 1.0f);
    void pushBox(std::vector<BatchBoxVert>& batch, const Vec3& c, const Vec3& h, Color4 col);
    void pushShadow(const Vec3& pos, float r, uint8_t alpha);
    void pushTranslucentDome(const Vec3& center, float radius, Color4 col);
    void flushBoxes(const std::vector<BatchBoxVert>& batch);
    void drawTerrain(const GameSim& sim);
    void drawEnvironmentProps(const GameSim& sim);
    void drawStructures(const GameSim& sim);
    void drawEntities(const GameSim& sim);
    void drawHud2D(const GameSim& sim);
    void drawInventoryPanel(const GameSim& sim, float x, float y, float w, float h);
    void drawStatsPanel(const GameSim& sim, float x, float y, float w, float h);
    void drawQuad2D(float x, float y, float w, float h, Color4 col);
    void drawTri2D(float x0, float y0, float x1, float y1, float x2, float y2, Color4 col);
    void drawCircle2D(float cx, float cy, float r, int segs, Color4 col);
    void drawRing2D(float cx, float cy, float rInner, float rOuter, int segs, Color4 col);
    void drawTexturedQuad2D(unsigned int texId, float x, float y, float w, float h, Color4 tint);
    void drawPanel(float x, float y, float w, float h, Color4 fill, Color4 border, float borderPx = 2.0f);
    void drawBevelPanel(float x, float y, float w, float h, Color4 fill, Color4 outerBorder, Color4 innerBorder);
    void drawText(float x, float y, float scale, const char* text, Color4 col);
    void drawTextOutlined(float x, float y, float scale, const char* text, Color4 col, Color4 outline = {8, 12, 14, 240});
    void flush2D();
    void drawMinimap(const GameSim& sim);

    MeshData meshes_[static_cast<int>(AssetSlot::COUNT)];
    unsigned int texIds_[static_cast<int>(AssetSlot::COUNT)] = {};
    unsigned int meshVbos_[static_cast<int>(AssetSlot::COUNT)] = {};

    MeshData charMeshes_[static_cast<int>(CharId::COUNT)];
    unsigned int charTexIds_[static_cast<int>(CharId::COUNT)] = {};
    unsigned int charVbos_[static_cast<int>(CharId::COUNT)] = {};

    // Optional BYOA 2D UI icon & portrait textures (.obt from ux0:/data/openbonk/assets/textures/)
    unsigned int charPortraitTexIds_[static_cast<int>(CharId::COUNT)] = {};
    unsigned int weaponIconTexIds_[static_cast<int>(WeaponId::COUNT)] = {};
    unsigned int tomeIconTexIds_[static_cast<int>(TomeId::COUNT)] = {};
    unsigned int itemIconTexIds_[static_cast<int>(ItemId::COUNT)] = {};
    unsigned int logoTexId_ = 0;
    uint16_t logoW_ = 0;
    uint16_t logoH_ = 0;

    unsigned int cubeVbo_ = 0;

    // Camera state for cheap dot-product behind-camera frustum culling & world-to-screen projection
    Vec3 camPos_{0.0f, 0.0f, 0.0f};
    Vec3 camFwd_{0.0f, 0.0f, 1.0f};
    float lastProj_[16] = {};
    float lastView_[16] = {};

    // Cached terrain vertex array (only rebuilt when crossing grid cells or changing stage/perf mode)
    std::vector<TerrainVert> terrainVerts_;
    float previewTime_ = 0.0f;
    float terrainCacheX_ = 1e9f;
    float terrainCacheZ_ = 1e9f;
    StageId terrainCacheStage_ = StageId::Forest;
    bool terrainCacheLowPerf_ = false;
    uint32_t terrainCacheSeed_ = 0u;

    // Dynamic batching buffers (reserved once in init(), zero hot-loop heap churn)
    std::vector<Vert2D> batch2D_;
    std::vector<BatchBoxVert> boxBatch_;
    std::vector<BatchBoxVert> shadowBatch_;
    std::vector<BatchBoxVert> domeBatch_;
    std::vector<int> enemySlotLists_[static_cast<int>(AssetSlot::COUNT)];
};

} // namespace ob
