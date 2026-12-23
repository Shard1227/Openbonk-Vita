#include "Renderer.h"
#include "Font8x8.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vitaGL.h>

namespace ob {

static constexpr int kScreenW = 960;
static constexpr int kScreenH = 544;
static constexpr const char* kAssetsRoot = "ux0:/data/openbonk/assets";
static constexpr float kCullDistSq = 68.0f * 68.0f;
static constexpr float kCullDistSqLow = 50.0f * 50.0f;
static constexpr float kLodDistSq = 28.0f * 28.0f;
static constexpr float kLodDistSqLow = 20.0f * 20.0f;

static const char* kCharAssetNames[static_cast<int>(CharId::COUNT)] = {
    "player_fox", "player_sir_oofie", "player_calcium", "player_megachad", "player_ogre",
    "player_cl4nk", "player_athena", "player_robinette", "player_monke", "player_tony_mczoom",
    "player_bush", "player_birdo", "player_noelle", "player_amog", "player_spaceman",
    "player_bandit", "player_ninja", "player_vlad", "player_sir_chadwell", "player_dicehead"
};

// Shared Megabonk UI Palette (RGBA)
static constexpr Color4 COL_BG_DIM       = {8, 12, 20, 190};
static constexpr Color4 COL_PANEL        = {24, 32, 48, 240};
static constexpr Color4 COL_PANEL_DARK   = {16, 22, 34, 225};
static constexpr Color4 COL_BORDER_MUTED = {90, 105, 125, 220};
static constexpr Color4 COL_ACCENT_GOLD  = {255, 215, 55, 255};
static constexpr Color4 COL_HP           = {225, 58, 58, 255};
static constexpr Color4 COL_SHIELD       = {95, 195, 255, 255};
static constexpr Color4 COL_XP           = {75, 215, 255, 255};
static constexpr Color4 COL_SHRINE       = {65, 235, 130, 255};
static constexpr Color4 COL_SHRINE_GOLD  = {255, 215, 45, 255};
static constexpr Color4 COL_PORTAL       = {255, 50, 65, 255};

// Megabonk Wiki 4-tier rarity color mapping (Green / Blue / Magenta / Yellow)
static Color4 rarityColor(Rarity rar) {
    switch (rar) {
        case Rarity::Uncommon:  return {70, 165, 255, 255};   // Blue
        case Rarity::Rare:      return {215, 75, 235, 255};   // Magenta
        case Rarity::Legendary: return {255, 215, 55, 255};   // Yellow / Gold
        default:                return {85, 205, 95, 255};    // Green (Common)
    }
}

static const char* rarityName(Rarity rar) {
    switch (rar) {
        case Rarity::Uncommon:  return "UNCOMMON";
        case Rarity::Rare:      return "RARE";
        case Rarity::Legendary: return "LEGENDARY!";
        default:                return "COMMON";
    }
}

static const char* bossName(BossArchetype bt) {
    switch (bt) {
        case BossArchetype::Anubis:    return "ANUBIS";
        case BossArchetype::BarkVader: return "BARK VADER";
        default:                       return "CHADBARK";
    }
}

static void shortTag(const char* name, char out[4]) {
    int n = 0;
    for (int i = 0; name && name[i] && n < 3; ++i) {
        char c = name[i];
        if (c == ' ' || c == '_') continue;
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        out[n++] = c;
    }
    while (n < 3) out[n++] = ' ';
    out[3] = '\0';
}

static Color4 tintColor(Color4 c, float factor) {
    auto clampU8 = [](float v) -> uint8_t {
        if (v < 0.0f) return 0;
        if (v > 255.0f) return 255;
        return static_cast<uint8_t>(v);
    };
    return {clampU8(c.r * factor), clampU8(c.g * factor), clampU8(c.b * factor), c.a};
}

bool RendererGL::init() {
    vglInit(0x1000000);
    vglWaitVblankStart(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Reserve batch buffers once at startup to eliminate per-frame allocations
    batch2D_.reserve(16384);
    boxBatch_.reserve(4096 * 36);
    shadowBatch_.reserve(1024 * 6);
    for (int i = 0; i < static_cast<int>(AssetSlot::COUNT); ++i) {
        enemySlotLists_[i].reserve(256);
    }

    // Lightweight hardware directional sun light for 3D depth on Megabonk .obm meshes
    const GLfloat ambient[] = {0.42f, 0.42f, 0.46f, 1.0f};
    const GLfloat diffuse[] = {0.88f, 0.86f, 0.80f, 1.0f};
    const GLfloat lightPos[] = {0.45f, 0.85f, 0.35f, 0.0f};
    glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glFogi(GL_FOG_MODE, GL_LINEAR);

    createUnitCubeVbo();
    loadOptionalAssets();
    return true;
}

void RendererGL::createUnitCubeVbo() {
    static const MeshVertex kCubeVerts[36] = {
        // +Z front
        {-1,-1, 1,  0,0,1, 0,0}, { 1,-1, 1,  0,0,1, 1,0}, { 1, 1, 1,  0,0,1, 1,1},
        {-1,-1, 1,  0,0,1, 0,0}, { 1, 1, 1,  0,0,1, 1,1}, {-1, 1, 1,  0,0,1, 0,1},
        // -Z back
        { 1,-1,-1,  0,0,-1, 0,0}, {-1,-1,-1,  0,0,-1, 1,0}, {-1, 1,-1,  0,0,-1, 1,1},
        { 1,-1,-1,  0,0,-1, 0,0}, {-1, 1,-1,  0,0,-1, 1,1}, { 1, 1,-1,  0,0,-1, 0,1},
        // +Y top
        {-1, 1, 1,  0,1,0, 0,0}, { 1, 1, 1,  0,1,0, 1,0}, { 1, 1,-1,  0,1,0, 1,1},
        {-1, 1, 1,  0,1,0, 0,0}, { 1, 1,-1,  0,1,0, 1,1}, {-1, 1,-1,  0,1,0, 0,1},
        // -Y bottom
        {-1,-1,-1,  0,-1,0, 0,0}, { 1,-1,-1,  0,-1,0, 1,0}, { 1,-1, 1,  0,-1,0, 1,1},
        {-1,-1,-1,  0,-1,0, 0,0}, { 1,-1, 1,  0,-1,0, 1,1}, {-1,-1, 1,  0,-1,0, 0,1},
        // +X right
        { 1,-1, 1,  1,0,0, 0,0}, { 1,-1,-1,  1,0,0, 1,0}, { 1, 1,-1,  1,0,0, 1,1},
        { 1,-1, 1,  1,0,0, 0,0}, { 1, 1,-1,  1,0,0, 1,1}, { 1, 1, 1,  1,0,0, 0,1},
        // -X left
        {-1,-1,-1, -1,0,0, 0,0}, {-1,-1, 1, -1,0,0, 1,0}, {-1, 1, 1, -1,0,0, 1,1},
        {-1,-1,-1, -1,0,0, 0,0}, {-1, 1, 1, -1,0,0, 1,1}, {-1, 1,-1, -1,0,0, 0,1}
    };
    GLuint vbo = 0;
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kCubeVerts), kCubeVerts, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    cubeVbo_ = vbo;
}

void RendererGL::createMeshVbo(const MeshData& mesh, unsigned int& outVbo) {
    if (!mesh.loaded || mesh.vertices.empty()) return;
    GLuint vbo = 0;
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(MeshVertex)),
                 mesh.vertices.data(),
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    outVbo = vbo;
}

bool RendererGL::tryLoadPair(const char* baseName, MeshData& outMesh, unsigned int& outTexId, unsigned int& outVbo) {
    char path[160];
    std::snprintf(path, sizeof(path), "%s/models/%s.obm", kAssetsRoot, baseName);
    if (!AssetLoader::loadOBM(path, outMesh)) {
        std::snprintf(path, sizeof(path), "%s/models/%s.obj", kAssetsRoot, baseName);
        AssetLoader::loadOBJ(path, outMesh);
    }

    if (!outMesh.loaded) return false;
    createMeshVbo(outMesh, outVbo);

    std::snprintf(path, sizeof(path), "%s/textures/%s.obt", kAssetsRoot, baseName);
    TextureData tex;
    if (AssetLoader::loadOBT(path, tex)) {
        GLuint id = 0;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex.width, tex.height, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, tex.rgba.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        outTexId = id;
    }
    return outMesh.loaded;
}

void RendererGL::loadOptionalAssets() {
    static const char* kSlotNames[static_cast<int>(AssetSlot::COUNT)] = {
        "player", "goblin", "skeleton", "baneling", "elite",
        "miniboss", "boss", "shrine", "chest", "pot", "portal"
    };
    for (int i = 0; i < static_cast<int>(AssetSlot::COUNT); ++i) {
        tryLoadPair(kSlotNames[i], meshes_[i], texIds_[i], meshVbos_[i]);
    }
    for (int c = 0; c < static_cast<int>(CharId::COUNT); ++c) {
        tryLoadPair(kCharAssetNames[c], charMeshes_[c], charTexIds_[c], charVbos_[c]);
    }
}

void RendererGL::shutdown() {
    if (cubeVbo_ != 0) { GLuint b = cubeVbo_; glDeleteBuffers(1, &b); cubeVbo_ = 0; }
    for (int i = 0; i < static_cast<int>(AssetSlot::COUNT); ++i) {
        if (meshVbos_[i] != 0) { GLuint b = meshVbos_[i]; glDeleteBuffers(1, &b); meshVbos_[i] = 0; }
        if (texIds_[i] != 0) { GLuint id = texIds_[i]; glDeleteTextures(1, &id); texIds_[i] = 0; }
    }
    for (int c = 0; c < static_cast<int>(CharId::COUNT); ++c) {
        if (charVbos_[c] != 0) { GLuint b = charVbos_[c]; glDeleteBuffers(1, &b); charVbos_[c] = 0; }
        if (charTexIds_[c] != 0) { GLuint id = charTexIds_[c]; glDeleteTextures(1, &id); charTexIds_[c] = 0; }
    }
    vglEnd();
}

static void setPerspective(float fovDeg, float aspect, float zNear, float zFar) {
    float f = 1.0f / std::tan(fovDeg * 0.5f * 3.14159265f / 180.0f);
    float m[16] = {
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, (zFar + zNear) / (zNear - zFar), -1,
        0, 0, (2 * zFar * zNear) / (zNear - zFar), 0
    };
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(m);
}

bool RendererGL::isBehindCamera(const Vec3& pos, float pad) const {
    float vx = pos.x - camPos_.x;
    float vy = pos.y - camPos_.y;
    float vz = pos.z - camPos_.z;
    return (vx * camFwd_.x + vy * camFwd_.y + vz * camFwd_.z) < -pad;
}

void RendererGL::rebuildTerrainCache(const GameSim& sim, float cx, float cz, float step, float range) {
    terrainVerts_.clear();
    int cells = static_cast<int>((range * 2.0f) / step);
    terrainVerts_.reserve(static_cast<size_t>(cells * cells * 6));

    for (float z = cz - range; z < cz + range; z += step) {
        for (float x = cx - range; x < cx + range; x += step) {
            float h00 = sim.sampleHeight(x, z);
            float h10 = sim.sampleHeight(x + step, z);
            float h01 = sim.sampleHeight(x, z + step);
            float h11 = sim.sampleHeight(x + step, z + step);

            int shade = 180 + static_cast<int>(h00 * 18.0f);
            if (shade < 80) shade = 80;
            if (shade > 240) shade = 240;

            uint8_t r = 90, g = 140, b = 80;
            if (sim.stage() == StageId::Forest) {
                if (sim.isWaterOrMud(x, z)) { r = 52; g = 92; b = 130; }
                else { r = static_cast<uint8_t>(shade * 0.35f); g = static_cast<uint8_t>(shade * 0.72f); b = static_cast<uint8_t>(shade * 0.30f); }
            } else if (sim.stage() == StageId::Desert) {
                r = static_cast<uint8_t>(shade); g = static_cast<uint8_t>(shade * 0.78f); b = static_cast<uint8_t>(shade * 0.42f);
            } else {
                r = static_cast<uint8_t>(shade * 0.48f); g = static_cast<uint8_t>(shade * 0.46f); b = static_cast<uint8_t>(shade * 0.54f);
            }

            terrainVerts_.push_back({x, h00, z, r, g, b, 255});
            terrainVerts_.push_back({x, h01, z + step, r, g, b, 255});
            terrainVerts_.push_back({x + step, h10, z, r, g, b, 255});

            terrainVerts_.push_back({x + step, h10, z, r, g, b, 255});
            terrainVerts_.push_back({x, h01, z + step, r, g, b, 255});
            terrainVerts_.push_back({x + step, h11, z + step, r, g, b, 255});
        }
    }

    terrainCacheX_ = cx;
    terrainCacheZ_ = cz;
    terrainCacheStage_ = sim.stage();
    terrainCacheLowPerf_ = sim.lowPerfMode();
    terrainCacheSeed_ = sim.terrainSeed();
}

void RendererGL::drawTerrain(const GameSim& sim) {
    float step = sim.lowPerfMode() ? 8.0f : 6.0f;
    float cx = std::floor(sim.player().pos.x / step) * step;
    float cz = std::floor(sim.player().pos.z / step) * step;
    float range = sim.lowPerfMode() ? 48.0f : 66.0f;

    if (terrainVerts_.empty() ||
        terrainCacheX_ != cx || terrainCacheZ_ != cz ||
        terrainCacheStage_ != sim.stage() || terrainCacheLowPerf_ != sim.lowPerfMode() || terrainCacheSeed_ != sim.terrainSeed()) {
        rebuildTerrainCache(sim, cx, cz, step, range);
    }

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(TerrainVert), &terrainVerts_[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(TerrainVert), &terrainVerts_[0].r);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(terrainVerts_.size()));
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

void RendererGL::drawMeshBound(const MeshData& mesh, unsigned int vbo, unsigned int texId, const Vec3& center, const Vec3& halfExtents, Color4 col, float yawDeg, float rollDeg) {
    glPushMatrix();
    glTranslatef(center.x, center.y - halfExtents.y, center.z);
    if (yawDeg != 0.0f) glRotatef(yawDeg, 0.0f, 1.0f, 0.0f);
    if (rollDeg != 0.0f) glRotatef(rollDeg, 0.0f, 0.0f, 1.0f);
    glScalef(halfExtents.x, halfExtents.y, halfExtents.z);
    glColor4ub(col.r, col.g, col.b, col.a);
    (void)vbo;
    (void)texId;
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(mesh.vertices.size()));
    glPopMatrix();
}

void RendererGL::drawMeshOrBox(const MeshData& mesh, unsigned int vbo, unsigned int texId, const Vec3& center, const Vec3& halfExtents, Color4 col, float yawDeg, float rollDeg) {
    if (!mesh.loaded || mesh.vertices.empty()) {
        pushBox(boxBatch_, center, halfExtents, col);
        return;
    }

    if (texId != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, texId);
    }

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    if (texId != 0) glEnableClientState(GL_TEXTURE_COORD_ARRAY);

    if (vbo != 0) {
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glVertexPointer(3, GL_FLOAT, sizeof(MeshVertex), reinterpret_cast<const void*>(offsetof(MeshVertex, x)));
        glNormalPointer(GL_FLOAT, sizeof(MeshVertex), reinterpret_cast<const void*>(offsetof(MeshVertex, nx)));
        if (texId != 0) glTexCoordPointer(2, GL_FLOAT, sizeof(MeshVertex), reinterpret_cast<const void*>(offsetof(MeshVertex, u)));
    } else {
        const MeshVertex* base = mesh.vertices.data();
        glVertexPointer(3, GL_FLOAT, sizeof(MeshVertex), &base->x);
        glNormalPointer(GL_FLOAT, sizeof(MeshVertex), &base->nx);
        if (texId != 0) glTexCoordPointer(2, GL_FLOAT, sizeof(MeshVertex), &base->u);
    }

    drawMeshBound(mesh, vbo, texId, center, halfExtents, col, yawDeg, rollDeg);

    if (vbo != 0) glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (texId != 0) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    if (texId != 0) glDisable(GL_TEXTURE_2D);
}

void RendererGL::pushBox(std::vector<BatchBoxVert>& batch, const Vec3& c, const Vec3& h, Color4 col) {
    float x0 = c.x - h.x, x1 = c.x + h.x;
    float y0 = c.y - h.y, y1 = c.y + h.y;
    float z0 = c.z - h.z, z1 = c.z + h.z;

    Color4 cTop = tintColor(col, 1.12f);
    Color4 cFront = col;
    Color4 cSide = tintColor(col, 0.84f);
    Color4 cBack = tintColor(col, 0.72f);
    Color4 cBot = tintColor(col, 0.60f);

    auto tri = [&](float ax, float ay, float az, float bx, float by, float bz, float cx_, float cy_, float cz_, Color4 fc) {
        batch.push_back({ax, ay, az, fc.r, fc.g, fc.b, fc.a});
        batch.push_back({bx, by, bz, fc.r, fc.g, fc.b, fc.a});
        batch.push_back({cx_, cy_, cz_, fc.r, fc.g, fc.b, fc.a});
    };

    // +Z front
    tri(x0,y0,z1, x1,y0,z1, x1,y1,z1, cFront);
    tri(x0,y0,z1, x1,y1,z1, x0,y1,z1, cFront);
    // -Z back
    tri(x1,y0,z0, x0,y0,z0, x0,y1,z0, cBack);
    tri(x1,y0,z0, x0,y1,z0, x1,y1,z0, cBack);
    // +Y top
    tri(x0,y1,z1, x1,y1,z1, x1,y1,z0, cTop);
    tri(x0,y1,z1, x1,y1,z0, x0,y1,z0, cTop);
    // -Y bottom
    tri(x0,y0,z0, x1,y0,z0, x1,y0,z1, cBot);
    tri(x0,y0,z0, x1,y0,z1, x0,y0,z1, cBot);
    // +X right
    tri(x1,y0,z1, x1,y0,z0, x1,y1,z0, cSide);
    tri(x1,y0,z1, x1,y1,z0, x1,y1,z1, cSide);
    // -X left
    tri(x0,y0,z0, x0,y0,z1, x0,y1,z1, cSide);
    tri(x0,y0,z0, x0,y1,z1, x0,y1,z0, cSide);
}

void RendererGL::pushShadow(const Vec3& pos, float r, uint8_t alpha) {
    float x0 = pos.x - r, x1 = pos.x + r;
    float z0 = pos.z - r, z1 = pos.z + r;
    float y = pos.y + 0.04f;
    shadowBatch_.push_back({x0, y, z1, 10, 12, 16, alpha});
    shadowBatch_.push_back({x1, y, z1, 10, 12, 16, alpha});
    shadowBatch_.push_back({x1, y, z0, 10, 12, 16, alpha});
    shadowBatch_.push_back({x0, y, z1, 10, 12, 16, alpha});
    shadowBatch_.push_back({x1, y, z0, 10, 12, 16, alpha});
    shadowBatch_.push_back({x0, y, z0, 10, 12, 16, alpha});
}

void RendererGL::flushBoxes(const std::vector<BatchBoxVert>& batch) {
    if (batch.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(BatchBoxVert), &batch[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(BatchBoxVert), &batch[0].r);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(batch.size()));
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

void RendererGL::drawStructures(const GameSim& sim) {
    const Vec3& pPos = sim.player().pos;
    const Structure* s = sim.structures();
    for (int i = 0; i < MAX_STRUCTURES; ++i) {
        if (!s[i].active) continue;
        if ((s[i].pos - pPos).lengthSqXZ() > kCullDistSq) continue;
        if (isBehindCamera(s[i].pos, 4.0f)) continue;

        Color4 col{80, 220, 120, 255};
        Vec3 he{1.2f, 2.2f, 1.2f};
        AssetSlot slot = AssetSlot::Shrine;
        switch (s[i].kind) {
            case StructureKind::ChargeShrine:       col = s[i].completed ? Color4{70, 90, 80, 255} : COL_SHRINE; break;
            case StructureKind::GoldenChargeShrine: col = s[i].completed ? Color4{90, 80, 50, 255} : COL_SHRINE_GOLD; break;
            case StructureKind::ChallengeShrine:    col = {255, 130, 45, 255}; break;
            case StructureKind::ShrineOfSucc:       col = {95, 205, 255, 255}; break;
            case StructureKind::BossCurseShrine:    col = {220, 40, 60, 255}; break;
            case StructureKind::MoaiShrine:         col = {175, 175, 185, 255}; he = {1.5f, 3.0f, 1.5f}; break;
            case StructureKind::Pot:                col = {185, 125, 75, 255}; he = {0.5f, 0.6f, 0.5f}; slot = AssetSlot::Pot; break;
            case StructureKind::SilverPot:          col = {210, 220, 235, 255}; he = {0.6f, 0.7f, 0.6f}; slot = AssetSlot::Pot; break;
            case StructureKind::Chest:              col = s[i].completed ? Color4{85, 70, 40, 255} : Color4{245, 200, 40, 255}; he = {0.9f, 0.7f, 0.7f}; slot = AssetSlot::Chest; break;
            case StructureKind::BossPortal:         col = COL_PORTAL; he = {2.4f, 3.8f, 0.6f}; slot = AssetSlot::Portal; break;
        }
        int idx = static_cast<int>(slot);
        float animT = sim.stageTimer();
        float sYaw = (s[i].kind == StructureKind::BossPortal || s[i].kind == StructureKind::GoldenChargeShrine)
                   ? std::fmod(animT * 28.0f + i * 37.0f, 360.0f) : 0.0f;
        float sBob = (s[i].kind == StructureKind::GoldenChargeShrine) ? std::sin(animT * 3.0f) * 0.22f : 0.0f;
        drawMeshOrBox(meshes_[idx], meshVbos_[idx], texIds_[idx], s[i].pos + Vec3{0.0f, he.y + sBob, 0.0f}, he, col, sYaw, 0.0f);
    }
}

void RendererGL::drawEntities(const GameSim& sim) {
    boxBatch_.clear();
    shadowBatch_.clear();
    for (int i = 0; i < static_cast<int>(AssetSlot::COUNT); ++i) {
        enemySlotLists_[i].clear();
    }

    const Vec3& pPos = sim.player().pos;
    int cIdx = static_cast<int>(sim.player().charId);
    const CharacterDef& cdef = kCharacters[cIdx];
    const MeshData& pMesh = charMeshes_[cIdx].loaded ? charMeshes_[cIdx] : meshes_[static_cast<int>(AssetSlot::Player)];
    unsigned int pVbo = charMeshes_[cIdx].loaded ? charVbos_[cIdx] : meshVbos_[static_cast<int>(AssetSlot::Player)];
    unsigned int pTex = charMeshes_[cIdx].loaded ? charTexIds_[cIdx] : texIds_[static_cast<int>(AssetSlot::Player)];
    const PlayerState& pl = sim.player();
    float pQTime = std::floor(sim.stageTimer() * 8.0f) * 0.125f;
    float pSpeed = pl.vel.lengthXZ();
    float pBob = (pl.grounded && !pl.sliding && pSpeed > 0.6f) ? std::fabs(std::sin(pQTime * 11.0f)) * 0.18f : 0.0f;
    float pScaleY = pl.sliding ? 0.58f : (!pl.grounded && pl.vel.y > 1.5f ? 1.15f : 1.0f);
    float pScaleXZ = pl.sliding ? 0.68f : (!pl.grounded && pl.vel.y > 1.5f ? 0.48f : 0.55f);
    float pRoll = (pl.grounded && !pl.sliding && pSpeed > 0.6f) ? std::sin(pQTime * 11.0f) * 6.5f : 0.0f;
    drawMeshOrBox(pMesh, pVbo, pTex, pPos + Vec3{0.0f, pScaleY + pBob, 0.0f}, {pScaleXZ, pScaleY, pScaleXZ}, cdef.color, pl.yaw * 57.29578f, pRoll);
    pushShadow({pPos.x, sim.sampleHeight(pPos.x, pPos.z), pPos.z}, 0.65f, 115);

    const Enemy* en = sim.enemies();
    const float cullSq = sim.lowPerfMode() ? kCullDistSqLow : kCullDistSq;
    const float lodSq = sim.lowPerfMode() ? kLodDistSqLow : kLodDistSq;
    const float qTime = std::floor(sim.stageTimer() * 8.0f) * 0.125f;
    const int endIdx = sim.maxActiveEnemyIdx() + 1;

    // 1. Classify visible enemies: near uses grouped VBO mesh draw, far uses single batched colored cube LOD
    for (int i = 0; i < endIdx; ++i) {
        if (!en[i].active) continue;
        float distSq = (en[i].pos - pPos).lengthSqXZ();
        if (distSq > cullSq) continue;
        if (isBehindCamera(en[i].pos, en[i].radius * 2.5f)) continue;

        Color4 col{200, 65, 65, 255};
        AssetSlot slot = AssetSlot::Goblin;
        switch (en[i].kind) {
            case EnemyKind::Goblin:    col = {85, 175, 70, 255};   slot = AssetSlot::Goblin; break;
            case EnemyKind::Skeleton:  col = {225, 220, 205, 255}; slot = AssetSlot::Skeleton; break;
            case EnemyKind::Baneling:  col = {255, 145, 35, 255};  slot = AssetSlot::Baneling; break;
            case EnemyKind::Elite:     col = {190, 70, 245, 255};  slot = AssetSlot::Elite; break;
            case EnemyKind::MiniBoss:  col = {230, 55, 120, 255};  slot = AssetSlot::MiniBoss; break;
            case EnemyKind::StageBoss: col = {255, 35, 35, 255};   slot = AssetSlot::StageBoss; break;
        }
        if (en[i].marked) col = {255, 240, 80, 255};
        if (en[i].flashTimer > 0.0f) col = {255, 255, 255, 255};

        float r = en[i].radius;
        float bob = std::fabs(std::sin(qTime * 9.0f + static_cast<float>(i) * 1.37f)) * (r * 0.14f);
        if (distSq < 28.0f * 28.0f || en[i].kind == EnemyKind::StageBoss) {
            pushShadow(en[i].pos, r * 0.68f, 95);
        }

        int sIdx = static_cast<int>(slot);
        bool useMesh = meshes_[sIdx].loaded && !meshes_[sIdx].vertices.empty() &&
                       (distSq <= lodSq || en[i].kind == EnemyKind::StageBoss || en[i].kind == EnemyKind::MiniBoss);
        if (useMesh) {
            enemySlotLists_[sIdx].push_back(i);
        } else {
            pushBox(boxBatch_, en[i].pos + Vec3{0.0f, r + bob, 0.0f}, {r * 0.72f, r, r * 0.72f}, col);
        }
    }

    // 2. Render each active mesh slot with ONE VBO/texture bind per enemy archetype
    for (int sIdx = 0; sIdx < static_cast<int>(AssetSlot::COUNT); ++sIdx) {
        const auto& list = enemySlotLists_[sIdx];
        if (list.empty()) continue;
        const MeshData& mesh = meshes_[sIdx];
        unsigned int vbo = meshVbos_[sIdx];
        unsigned int tex = texIds_[sIdx];

        if (tex != 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, tex);
        }
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        if (tex != 0) glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        if (vbo != 0) {
            glBindBuffer(GL_ARRAY_BUFFER, vbo);
            glVertexPointer(3, GL_FLOAT, sizeof(MeshVertex), reinterpret_cast<const void*>(offsetof(MeshVertex, x)));
            glNormalPointer(GL_FLOAT, sizeof(MeshVertex), reinterpret_cast<const void*>(offsetof(MeshVertex, nx)));
            if (tex != 0) glTexCoordPointer(2, GL_FLOAT, sizeof(MeshVertex), reinterpret_cast<const void*>(offsetof(MeshVertex, u)));
        } else {
            const MeshVertex* base = mesh.vertices.data();
            glVertexPointer(3, GL_FLOAT, sizeof(MeshVertex), &base->x);
            glNormalPointer(GL_FLOAT, sizeof(MeshVertex), &base->nx);
            if (tex != 0) glTexCoordPointer(2, GL_FLOAT, sizeof(MeshVertex), &base->u);
        }

        for (int idx : list) {
            const Enemy& e = en[idx];
            Color4 col{200, 65, 65, 255};
            switch (e.kind) {
                case EnemyKind::Goblin:    col = {85, 175, 70, 255}; break;
                case EnemyKind::Skeleton:  col = {225, 220, 205, 255}; break;
                case EnemyKind::Baneling:  col = {255, 145, 35, 255}; break;
                case EnemyKind::Elite:     col = {190, 70, 245, 255}; break;
                case EnemyKind::MiniBoss:  col = {230, 55, 120, 255}; break;
                case EnemyKind::StageBoss: col = {255, 35, 35, 255}; break;
            }
            if (e.bossShieldTimer > 0.0f) col = {120, 225, 255, 255};
            if (e.marked) col = {255, 240, 80, 255};
            if (e.flashTimer > 0.0f) col = {255, 255, 255, 255};
            float r = e.radius;
            float pop = (e.flashTimer > 0.0f) ? 1.14f : 1.0f;
            float bob = std::fabs(std::sin(qTime * 9.0f + static_cast<float>(idx) * 1.37f)) * (r * 0.14f);
            float eRoll = std::sin(qTime * 9.0f + static_cast<float>(idx) * 1.37f) * 7.5f;
            float eYaw = std::atan2(pPos.x - e.pos.x, pPos.z - e.pos.z) * 57.29578f;
            drawMeshBound(mesh, vbo, tex, e.pos + Vec3{0.0f, r * pop + bob, 0.0f}, {r * 0.8f * pop, r * pop, r * 0.8f * pop}, col, eYaw, eRoll);
        }

        if (vbo != 0) glBindBuffer(GL_ARRAY_BUFFER, 0);
        if (tex != 0) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        if (tex != 0) glDisable(GL_TEXTURE_2D);
    }

    // 3. Batch projectiles, XP orbs, and power-ups into one single vertex-array draw call
    const Projectile* pr = sim.projectiles();
    for (int i = 0; i < MAX_PROJECTILES; ++i) {
        if (!pr[i].active) continue;
        if ((pr[i].pos - pPos).lengthSqXZ() > cullSq) continue;
        if (isBehindCamera(pr[i].pos, 1.5f)) continue;
        float r = pr[i].radius * 0.45f;
        pushBox(boxBatch_, pr[i].pos, {r, r, r}, pr[i].color);
    }

    const XpOrb* orbs = sim.xpOrbs();
    for (int i = 0; i < MAX_XP_ORBS; ++i) {
        if (!orbs[i].active) continue;
        if ((orbs[i].pos - pPos).lengthSqXZ() > cullSq) continue;
        if (isBehindCamera(orbs[i].pos, 0.6f)) continue;
        Color4 col = orbs[i].isGold ? Color4{255, 215, 45, 255} : Color4{95, 235, 255, 255};
        pushBox(boxBatch_, orbs[i].pos + Vec3{0.0f, 0.4f, 0.0f}, {0.25f, 0.25f, 0.25f}, col);
    }

    const PowerUpDrop* pws = sim.powerUps();
    for (int i = 0; i < MAX_POWERUPS; ++i) {
        if (!pws[i].active) continue;
        if ((pws[i].pos - pPos).lengthSqXZ() > cullSq) continue;
        if (isBehindCamera(pws[i].pos, 1.0f)) continue;
        Color4 col = {255, 255, 255, 255};
        switch (pws[i].kind) {
            case PowerUpKind::ArmorBoost: col = {85, 245, 120, 255}; break;
            case PowerUpKind::Magnet:     col = {90, 175, 255, 255}; break;
            case PowerUpKind::Overcharge: col = {255, 215, 60, 255}; break;
            case PowerUpKind::Nuke:       col = {255, 85, 65, 255}; break;
            default: break;
        }
        pushBox(boxBatch_, pws[i].pos + Vec3{0.0f, 0.45f, 0.0f}, {0.42f, 0.42f, 0.42f}, col);
    }

    // Flush batched boxes & contact shadows with lighting off (directional tints already baked)
    glDisable(GL_LIGHTING);
    glDisable(GL_NORMALIZE);
    flushBoxes(boxBatch_);
    if (!shadowBatch_.empty()) {
        glDepthMask(GL_FALSE);
        flushBoxes(shadowBatch_);
        glDepthMask(GL_TRUE);
    }
}

void RendererGL::drawQuad2D(float x, float y, float w, float h, Color4 col) {
    float x1 = x + w, y1 = y + h;
    batch2D_.push_back({x,  y,  col.r, col.g, col.b, col.a});
    batch2D_.push_back({x1, y,  col.r, col.g, col.b, col.a});
    batch2D_.push_back({x1, y1, col.r, col.g, col.b, col.a});
    batch2D_.push_back({x,  y,  col.r, col.g, col.b, col.a});
    batch2D_.push_back({x1, y1, col.r, col.g, col.b, col.a});
    batch2D_.push_back({x,  y1, col.r, col.g, col.b, col.a});
}

void RendererGL::drawPanel(float x, float y, float w, float h, Color4 fill, Color4 border, float borderPx) {
    drawQuad2D(x - borderPx, y - borderPx, w + borderPx * 2.0f, h + borderPx * 2.0f, border);
    drawQuad2D(x, y, w, h, fill);
}

void RendererGL::drawText(float x, float y, float scale, const char* text, Color4 col) {
    if (!text) return;
    float cx = x;
    for (const char* p = text; *p; ++p) {
        const uint8_t* glyph = getGlyph5x7(*p);
        for (int gx = 0; gx < 5; ++gx) {
            uint8_t bits = glyph[gx];
            for (int gy = 0; gy < 7; ++gy) {
                if (bits & (1u << gy)) {
                    drawQuad2D(cx + gx * scale, y + gy * scale, scale, scale, col);
                }
            }
        }
        cx += 6.0f * scale;
    }
}

void RendererGL::flush2D() {
    if (batch2D_.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(Vert2D), &batch2D_[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vert2D), &batch2D_[0].r);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(batch2D_.size()));
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    batch2D_.clear();
}

void RendererGL::drawMinimap(const GameSim& sim) {
    bool full = sim.showFullMap();
    float size = full ? 340.0f : 124.0f;
    float mx = full ? 456.0f : (kScreenW - size - 16.0f);
    float my = full ? 92.0f : 22.0f;

    if (full) {
        // Megabonk Tab overlay: live stats panel on left + enlarged fog/arena map on right
        char buf[64];
        const PlayerStats& st = sim.player().stats;
        drawPanel(140.0f, 92.0f, 296.0f, 340.0f, COL_PANEL, COL_BORDER_MUTED, 2.0f);
        drawText(158.0f, 108.0f, 2.0f, "LIVE STATS", COL_ACCENT_GOLD);
        std::snprintf(buf, sizeof(buf), "HP      %d / %d", static_cast<int>(st.hp), static_cast<int>(st.maxHp));
        drawText(158.0f, 144.0f, 1.4f, buf, {235, 240, 250, 255});
        std::snprintf(buf, sizeof(buf), "SHIELD  %d / %d", static_cast<int>(st.shield), static_cast<int>(st.maxShield));
        drawText(158.0f, 168.0f, 1.4f, buf, COL_SHIELD);
        std::snprintf(buf, sizeof(buf), "DAMAGE  %.2fX", sim.computeEffectiveDamageMult());
        drawText(158.0f, 192.0f, 1.4f, buf, {255, 220, 140, 255});
        std::snprintf(buf, sizeof(buf), "ATK SPD %.2fX", st.attackSpeedMult);
        drawText(158.0f, 216.0f, 1.4f, buf, {235, 240, 250, 255});
        std::snprintf(buf, sizeof(buf), "CRIT    %d%%", static_cast<int>(st.critChance * 100.0f));
        drawText(158.0f, 240.0f, 1.4f, buf, {235, 240, 250, 255});
        std::snprintf(buf, sizeof(buf), "ARMOR   %d%%", static_cast<int>(std::min(0.80f, st.armor) * 100.0f));
        drawText(158.0f, 264.0f, 1.4f, buf, {235, 240, 250, 255});
        std::snprintf(buf, sizeof(buf), "EVASION %d%%", static_cast<int>(std::min(0.75f, st.evasion) * 100.0f));
        drawText(158.0f, 288.0f, 1.4f, buf, {235, 240, 250, 255});
        std::snprintf(buf, sizeof(buf), "LUCK    +%d%%", static_cast<int>(st.luck * 100.0f));
        drawText(158.0f, 312.0f, 1.4f, buf, COL_SHRINE);
        std::snprintf(buf, sizeof(buf), "PICKUP  %.1fM", st.pickupRange);
        drawText(158.0f, 336.0f, 1.4f, buf, COL_XP);
        std::snprintf(buf, sizeof(buf), "DIFF    +%d%%", static_cast<int>(st.difficulty * 100.0f));
        drawText(158.0f, 360.0f, 1.4f, buf, {255, 115, 115, 255});
        std::snprintf(buf, sizeof(buf), "ENEMIES %d", sim.activeEnemyCount());
        drawText(158.0f, 388.0f, 1.4f, buf, {205, 215, 230, 255});
    }

    drawPanel(mx, my, size, size, {12, 16, 24, 205}, {110, 125, 145, 230}, 2.0f);

    float scale = size / (ARENA_HALF_SIZE * 2.0f);
    float cx = mx + size * 0.5f;
    float cy = my + size * 0.5f;

    const Structure* s = sim.structures();
    for (int i = 0; i < MAX_STRUCTURES; ++i) {
        if (!s[i].active || s[i].completed) continue;
        float sx = cx + s[i].pos.x * scale;
        float sy = cy + s[i].pos.z * scale;
        Color4 col = COL_SHRINE;
        float sz = 5.0f;
        if (s[i].kind == StructureKind::GoldenChargeShrine) { col = COL_SHRINE_GOLD; sz = 6.0f; }
        else if (s[i].kind == StructureKind::Chest) col = {245, 190, 45, 255};
        else if (s[i].kind == StructureKind::Pot || s[i].kind == StructureKind::SilverPot) { col = {235, 235, 235, 200}; sz = 3.5f; }
        else if (s[i].kind == StructureKind::BossPortal) { col = COL_PORTAL; sz = 7.0f; }
        drawQuad2D(sx - sz * 0.5f, sy - sz * 0.5f, sz, sz, col);
    }

    // Active StageBoss markers
    const Enemy* en = sim.enemies();
    int endIdx = sim.maxActiveEnemyIdx() + 1;
    for (int i = 0; i < endIdx; ++i) {
        if (!en[i].active || en[i].kind != EnemyKind::StageBoss) continue;
        float bx = cx + en[i].pos.x * scale;
        float by = cy + en[i].pos.z * scale;
        drawQuad2D(bx - 3.5f, by - 3.5f, 7.0f, 7.0f, {255, 40, 40, 255});
    }

    // Player marker
    float px = cx + sim.player().pos.x * scale;
    float py = cy + sim.player().pos.z * scale;
    drawQuad2D(px - 3.0f, py - 3.0f, 6.0f, 6.0f, {255, 255, 255, 255});

    // Chest cost pill directly beneath compact minimap
    if (!full) {
        char cbuf[32];
        drawPanel(mx, my + size + 6.0f, size, 20.0f, COL_PANEL_DARK, COL_BORDER_MUTED, 1.0f);
        std::snprintf(cbuf, sizeof(cbuf), "CHEST %dG", sim.player().chestCost);
        drawText(mx + 12.0f, my + size + 11.0f, 1.3f, cbuf, COL_ACCENT_GOLD);
    }
}

void RendererGL::drawHud2D(const GameSim& sim) {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, kScreenW, kScreenH, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_TEXTURE_2D);

    batch2D_.clear();
    char buf[96];

    // 1. Start / Title Screen (1:1 Megabonk MainMenu layout over live 3D arena)
    if (sim.mode() == GameMode::Title) {
        drawQuad2D(0, 0, kScreenW, kScreenH, {8, 12, 20, 120});
        // Bold shadowed logo
        drawText(267, 59, 6.0f, "OPENBONK", {0, 0, 0, 220});
        drawText(264, 56, 6.0f, "OPENBONK", COL_ACCENT_GOLD);
        drawText(392, 108, 2.0f, "VITA EDITION", {235, 240, 250, 255});

        // Vertical MainMenu stack on the left
        static const char* kMenuLabels[6] = {"PLAY", "CHARACTERS", "UNLOCKS", "SHOP", "SETTINGS", "EXIT"};
        drawPanel(64, 168, 250, 308, COL_PANEL, COL_BORDER_MUTED, 2.0f);
        int selMenu = sim.selectedMenuIndex();
        for (int i = 0; i < 6; ++i) {
            bool sel = (i == selMenu);
            Color4 bg = sel ? Color4{44, 58, 86, 250} : Color4{20, 26, 40, 230};
            Color4 bd = sel ? COL_ACCENT_GOLD : COL_BORDER_MUTED;
            drawPanel(78, 180.0f + i * 48.0f, 222, 38, bg, bd, sel ? 2.0f : 1.0f);
            drawText(98, 192.0f + i * 48.0f, 1.9f, kMenuLabels[i], sel ? COL_ACCENT_GOLD : Color4{225, 235, 245, 255});
        }

        // Bottom-right Silver pill
        drawPanel(730, 492, 212, 32, COL_PANEL, COL_ACCENT_GOLD, 1.5f);
        std::snprintf(buf, sizeof(buf), "SILVER %u", sim.profile().silver);
        drawText(752, 501, 1.8f, buf, COL_ACCENT_GOLD);

        // Bottom-left asset hint & performance badge
        drawText(18, 518, 1.15f, "BYO ASSETS: UX0:/DATA/OPENBONK/ASSETS", {170, 190, 215, 220});
        flush2D();
        glEnable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        return;
    }

    // 2. Character Select (5x4 Roster Grid + Right Detail Panel)
    if (sim.mode() == GameMode::CharSelect) {
        int sel = sim.selectedCharIndex();
        const CharacterDef& cd = kCharacters[sel];
        drawQuad2D(0, 0, kScreenW, kScreenH, COL_BG_DIM);
        drawText(32, 20, 2.8f, "CHARACTER SELECT", COL_ACCENT_GOLD);
        std::snprintf(buf, sizeof(buf), "SILVER %u", sim.profile().silver);
        drawText(756, 24, 1.8f, buf, COL_ACCENT_GOLD);

        // Left 5x4 grid (20 characters)
        for (int i = 0; i < static_cast<int>(CharId::COUNT); ++i) {
            int col = i % 5;
            int row = i / 5;
            float gx = 32.0f + col * 84.0f;
            float gy = 72.0f + row * 72.0f;
            bool isSel = (i == sel);
            bool unlocked = sim.isCharacterUnlocked(static_cast<CharId>(i));
            Color4 bg = unlocked ? Color4{28, 36, 54, 240} : Color4{16, 20, 28, 220};
            Color4 bd = isSel ? COL_ACCENT_GOLD : (unlocked ? COL_BORDER_MUTED : Color4{60, 40, 44, 200});
            drawPanel(gx, gy, 76, 64, bg, bd, isSel ? 3.0f : 1.0f);
            drawQuad2D(gx + 6, gy + 6, 64, 6, unlocked ? kCharacters[i].color : Color4{120, 50, 50, 200});
            char tag[4];
            shortTag(kCharacters[i].name, tag);
            drawText(gx + 16, gy + 26, 2.0f, tag, unlocked ? Color4{240, 245, 255, 255} : Color4{110, 115, 130, 200});
        }

        // Right detail panel
        drawPanel(472, 72, 456, 372, COL_PANEL, cd.color, 2.5f);
        drawQuad2D(472, 72, 456, 10, cd.color);
        drawText(494, 98, 2.8f, cd.name, cd.color);
        std::snprintf(buf, sizeof(buf), "HP %d   SPD %.1f", static_cast<int>(cd.baseHp), cd.baseSpeed);
        drawText(494, 142, 1.8f, buf, {235, 240, 250, 255});
        std::snprintf(buf, sizeof(buf), "WEAPON: %s", kWeapons[static_cast<int>(cd.startWeapon)].name);
        drawText(494, 174, 1.6f, buf, COL_ACCENT_GOLD);
        drawText(494, 214, 1.45f, cd.passiveDesc, {175, 215, 250, 255});

        CharId selId = static_cast<CharId>(sel);
        if (!sim.isCharacterUnlocked(selId)) {
            std::snprintf(buf, sizeof(buf), "COST %d SILV | %d KILLS | %d SHRINES",
                          cd.silverCost, cd.reqKills, cd.reqShrines);
            drawText(494, 300, 1.45f, buf, {255, 125, 115, 255});
            drawText(494, 336, 1.8f,
                     sim.canUnlockCharacter(selId) ? "SQUARE: UNLOCK NOW!" : "LOCKED",
                     sim.canUnlockCharacter(selId) ? COL_SHRINE : Color4{215, 110, 110, 255});
        } else {
            drawText(494, 336, 1.9f, "UNLOCKED - READY!", COL_SHRINE);
        }

        std::snprintf(buf, sizeof(buf), "KILLS %u   SHRINES %u   BEST %u",
                      sim.profile().totalKills, sim.profile().totalShrinesCharged, sim.profile().bestScore);
        drawText(494, 404, 1.35f, buf, {195, 210, 230, 255});

        drawText(140, 478, 1.8f, "D-PAD: SELECT   SQ: UNLOCK   X: PLAY   O: BACK", {225, 235, 245, 255});
        flush2D();
        glEnable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        return;
    }

    // 3. In-Game HUD
    float xpFrac = std::clamp(sim.player().xp / std::max(1.0f, sim.player().xpToNext), 0.0f, 1.0f);
    drawQuad2D(0, 0, kScreenW, 14, COL_PANEL_DARK);
    drawQuad2D(0, 0, kScreenW * xpFrac, 14, COL_XP);
    std::snprintf(buf, sizeof(buf), "LVL %d", sim.player().level);
    drawText(14, 2, 1.3f, buf, {255, 255, 255, 255});

    // Top-left cluster
    std::snprintf(buf, sizeof(buf), "KILLS %d", sim.player().kills);
    drawText(16, 24, 1.8f, buf, {240, 245, 255, 255});
    std::snprintf(buf, sizeof(buf), "GOLD %d", sim.player().gold);
    drawText(16, 46, 1.8f, buf, COL_ACCENT_GOLD);
    std::snprintf(buf, sizeof(buf), "SILV %d", sim.player().silver);
    drawText(16, 68, 1.5f, buf, {210, 220, 235, 255});
    std::snprintf(buf, sizeof(buf), "STG %d  SHR %d/%d", sim.currentStageNum(), sim.shrinesCharged(), sim.shrinesTotal());
    drawText(16, 88, 1.45f, buf, COL_SHRINE);

    // Top-center Timer
    int secLeft = std::max(0, static_cast<int>(sim.stageTimer()));
    std::snprintf(buf, sizeof(buf), "%02d:%02d", secLeft / 60, secLeft % 60);
    drawText(430, 20, 2.8f, sim.finalSwarm() ? "SWARM!" : buf,
             sim.finalSwarm() ? Color4{255, 65, 65, 255} : Color4{255, 255, 255, 255});

    // Top-center Boss HP bars (up to 6 stacked)
    int bars = 0;
    const Enemy* en = sim.enemies();
    int endIdx = sim.maxActiveEnemyIdx() + 1;
    for (int i = 0; i < endIdx && bars < MAX_BOSS_BARS; ++i) {
        if (!en[i].active || en[i].kind != EnemyKind::StageBoss) continue;
        float frac = std::clamp(en[i].hp / std::max(1.0f, en[i].maxHp), 0.0f, 1.0f);
        float by = 52.0f + bars * 20.0f;
        drawPanel(280.0f, by, 400.0f, 14.0f, {20, 14, 18, 225}, {120, 50, 60, 220}, 1.0f);
        drawQuad2D(281.0f, by + 1.0f, 398.0f * frac, 12.0f, COL_PORTAL);
        drawText(418.0f, by + 3.0f, 1.15f, (en[i].bossShieldTimer > 0.0f) ? "SHIELDED" : bossName(en[i].bossType),
                 (en[i].bossShieldTimer > 0.0f) ? COL_SHIELD : Color4{255, 245, 245, 255});
        bars++;
    }

    // Bottom-left 4 Weapon + 4 Tome slot grid
    for (int i = 0; i < MAX_EQUIP_WEAPONS; ++i) {
        float sx = 16.0f + i * 44.0f;
        const EquippedWeapon& w = sim.player().weapons[i];
        drawPanel(sx, 428.0f, 40.0f, 40.0f, COL_PANEL, w.active ? COL_ACCENT_GOLD : COL_BORDER_MUTED, w.active ? 1.5f : 1.0f);
        if (w.active) {
            char tag[4];
            shortTag(kWeapons[static_cast<int>(w.id)].name, tag);
            drawText(sx + 6.0f, 436.0f, 1.4f, tag, {255, 245, 220, 255});
            std::snprintf(buf, sizeof(buf), "L%d", w.level);
            drawText(sx + 10.0f, 452.0f, 1.15f, buf, COL_ACCENT_GOLD);
        }
    }
    for (int i = 0; i < 4; ++i) {
        float sx = 200.0f + i * 38.0f;
        const EquippedTome& t = sim.player().tomes[i];
        drawPanel(sx, 432.0f, 34.0f, 34.0f, COL_PANEL, t.active ? Color4{120, 175, 255, 230} : COL_BORDER_MUTED, 1.0f);
        if (t.active) {
            char tag[4];
            shortTag(kTomes[static_cast<int>(t.id)].name, tag);
            drawText(sx + 4.0f, 439.0f, 1.2f, tag, {220, 235, 255, 255});
            std::snprintf(buf, sizeof(buf), "L%d", t.level);
            drawText(sx + 8.0f, 452.0f, 1.0f, buf, COL_XP);
        }
    }

    // Bottom-left Shield & HP bars
    if (sim.player().stats.maxShield > 0.0f) {
        float shFrac = std::clamp(sim.player().stats.shield / std::max(1.0f, sim.player().stats.maxShield), 0.0f, 1.0f);
        drawPanel(16, 476, 240, 12, COL_PANEL_DARK, COL_BORDER_MUTED, 1.0f);
        drawQuad2D(17, 477, 238 * shFrac, 10, COL_SHIELD);
    }
    float hpFrac = std::clamp(sim.player().stats.hp / std::max(1.0f, sim.player().stats.maxHp), 0.0f, 1.0f);
    drawPanel(16, 492, 240, 22, COL_PANEL_DARK, COL_BORDER_MUTED, 1.5f);
    drawQuad2D(17, 493, 238 * hpFrac, 20, COL_HP);
    std::snprintf(buf, sizeof(buf), "%d/%d", static_cast<int>(sim.player().stats.hp), static_cast<int>(sim.player().stats.maxHp));
    drawText(26, 497, 1.6f, buf, {255, 255, 255, 255});

    if (sim.activeShrineCharge() > 0.0f) {
        Color4 sc = sim.activeShrineIsGold() ? COL_SHRINE_GOLD : COL_SHRINE;
        drawPanel(330, 398, 300, 18, COL_PANEL_DARK, sc, 1.5f);
        drawQuad2D(332, 400, 296.0f * sim.activeShrineCharge(), 14, sc);
        std::snprintf(buf, sizeof(buf), "%s %d%%", sim.activeShrineIsGold() ? "GOLDEN SHRINE" : "CHARGING SHRINE",
                      static_cast<int>(sim.activeShrineCharge() * 100.0f));
        drawText(392, 380, 1.45f, buf, sc);
    }
    if (const char* prompt = sim.nearbyInteractPrompt()) {
        drawPanel(340, 474, 280, 26, COL_PANEL, COL_ACCENT_GOLD, 1.5f);
        drawText(360, 481, 1.4f, prompt, COL_ACCENT_GOLD);
    }
    drawText(340, 524, 1.15f, "R/X:JUMP   L/O:SLIDE   SQ:USE   SEL:MAP   START:PAUSE", {190, 205, 225, 210});
    drawMinimap(sim);

    // 4. Level-Up / Shrine Offer Cards
    if (sim.mode() == GameMode::LevelUp || sim.mode() == GameMode::ShrineOffer) {
        drawQuad2D(0, 0, kScreenW, kScreenH, {8, 12, 20, 195});
        drawText(335, 52, 3.2f, sim.mode() == GameMode::LevelUp ? "LEVEL UP!" : "CHARGE SHRINE", COL_ACCENT_GOLD);
        const Offer* offs = sim.currentOffers();
        for (int i = 0; i < 3; ++i) {
            bool sel = (i == sim.selectedOfferIndex());
            float cx = 116.0f + i * 250.0f;
            float cy = 118.0f;
            Color4 rcol = rarityColor(offs[i].rarity);
            drawPanel(cx, cy, 228, 268, COL_PANEL, sel ? COL_ACCENT_GOLD : rcol, sel ? 5.0f : 3.0f);
            drawQuad2D(cx, cy, 228, 26, rcol);
            drawText(cx + 10, cy + 7, 1.35f, rarityName(offs[i].rarity), {10, 14, 22, 255});

            Color4 iconCol = offs[i].isWeapon ? COL_ACCENT_GOLD : (offs[i].isTome ? COL_XP : COL_SHRINE);
            drawPanel(cx + 82, cy + 44, 64, 64, COL_PANEL_DARK, iconCol, 2.0f);
            char tag[4];
            shortTag(offs[i].title, tag);
            drawText(cx + 92, cy + 68, 2.2f, tag, iconCol);

            drawText(cx + 14, cy + 128, 1.7f, offs[i].title, {255, 250, 235, 255});
            drawText(cx + 14, cy + 162, 1.35f, offs[i].desc, {195, 220, 245, 255});
        }
        drawPanel(222, 418, 156, 34, COL_PANEL_DARK, sim.refreshCharges() > 0 ? COL_ACCENT_GOLD : COL_BORDER_MUTED, 1.0f);
        std::snprintf(buf, sizeof(buf), "SQ:REROLL(%d)", sim.refreshCharges());
        drawText(236, 429, 1.25f, buf, sim.refreshCharges() > 0 ? COL_ACCENT_GOLD : Color4{120, 130, 145, 200});
        drawPanel(402, 418, 156, 34, COL_PANEL_DARK, sim.skipCharges() > 0 ? COL_XP : COL_BORDER_MUTED, 1.0f);
        std::snprintf(buf, sizeof(buf), "O:SKIP(%d)", sim.skipCharges());
        drawText(430, 429, 1.25f, buf, sim.skipCharges() > 0 ? COL_XP : Color4{120, 130, 145, 200});
        drawPanel(582, 418, 156, 34, COL_PANEL_DARK, sim.banishCharges() > 0 ? COL_PORTAL : COL_BORDER_MUTED, 1.0f);
        std::snprintf(buf, sizeof(buf), "TRI:BANISH(%d)", sim.banishCharges());
        drawText(596, 429, 1.25f, buf, sim.banishCharges() > 0 ? COL_PORTAL : Color4{120, 130, 145, 200});
        drawText(330, 474, 1.7f, "LEFT/RIGHT SELECT   X PICK", {230, 235, 245, 255});
    } else if (sim.mode() == GameMode::ChestRoll) {
        int count = static_cast<int>(ItemId::COUNT);
        int cur = static_cast<int>(sim.chestRollDisplayItem());
        int prev = (cur + count - 1) % count;
        int next = (cur + 1) % count;
        const ItemDef& defCur = kItems[cur];
        Color4 rcol = rarityColor(defCur.rarity);
        bool landed = sim.chestRollLanded();
        float prog = sim.chestRollProgress();

        drawQuad2D(0, 0, kScreenW, kScreenH, {6, 10, 18, 210});
        drawText(315, 72, 3.2f, landed ? "CHEST REWARD!" : "ROLLING CHEST...", rcol);

        drawPanel(280, 136, 400, 42, {20, 26, 38, 195}, COL_BORDER_MUTED, 1.0f);
        drawText(310, 150, 1.5f, kItems[prev].name, {130, 145, 165, 200});
        drawPanel(280, 326, 400, 42, {20, 26, 38, 195}, COL_BORDER_MUTED, 1.0f);
        drawText(310, 340, 1.5f, kItems[next].name, {130, 145, 165, 200});

        float pad = landed ? 7.0f : 4.0f;
        drawPanel(235, 190, 490, 122, {26, 34, 52, 250}, rcol, pad);
        drawText(206, 238, 2.8f, ">", rcol);
        drawText(738, 238, 2.8f, "<", rcol);
        drawText(260, 208, 1.6f, rarityName(defCur.rarity), rcol);
        drawText(260, 236, 2.5f, defCur.name, {255, 255, 255, 255});
        drawText(260, 278, 1.5f, defCur.desc, {195, 220, 245, 255});

        drawPanel(235, 384, 490, 12, {28, 34, 46, 220}, COL_BORDER_MUTED, 1.0f);
        drawQuad2D(235, 384, 490 * prog, 12, rcol);
        drawText(landed ? 355 : 315, 416, 1.9f, landed ? "X / O TO COLLECT" : "X TO SKIP ROLL", {235, 240, 250, 255});
    } else if (sim.mode() == GameMode::Paused) {
        drawQuad2D(0, 0, kScreenW, kScreenH, COL_BG_DIM);
        drawText(48, 48, 3.4f, "PAUSED", COL_ACCENT_GOLD);

        // Left action menu
        const char* kPauseItems[4] = {"RESUME", "MAP & STATS", sim.lowPerfMode() ? "MODE: PERF" : "MODE: FULL", "MAIN MENU"};
        drawPanel(48, 108, 250, 278, COL_PANEL, COL_BORDER_MUTED, 2.0f);
        int selP = sim.selectedPauseIndex();
        for (int i = 0; i < 4; ++i) {
            bool isSel = (i == selP);
            drawPanel(64, 124.0f + i * 62.0f, 218, 44, isSel ? Color4{44, 58, 86, 250} : COL_PANEL_DARK,
                      isSel ? COL_ACCENT_GOLD : COL_BORDER_MUTED, isSel ? 2.0f : 1.0f);
            drawText(84, 138.0f + i * 62.0f, 1.8f, kPauseItems[i], isSel ? COL_ACCENT_GOLD : Color4{225, 235, 245, 255});
        }

        // Right controls & run info panel
        drawPanel(326, 108, 586, 278, COL_PANEL, COL_BORDER_MUTED, 2.0f);
        drawText(350, 126, 1.9f, "CONTROLS", COL_ACCENT_GOLD);
        drawText(350, 162, 1.55f, "L-STICK / D-PAD : MOVE", {235, 240, 250, 255});
        drawText(350, 190, 1.55f, "R-STICK         : CAMERA", {235, 240, 250, 255});
        drawText(350, 218, 1.55f, "R / X : JUMP   L / O : SLIDE", {235, 240, 250, 255});
        drawText(350, 246, 1.55f, "SQ : USE / REROLL   TRI : BANISH", {235, 240, 250, 255});
        drawText(350, 274, 1.55f, "SELECT : MAP + STATS", {235, 240, 250, 255});
        drawText(350, 302, 1.55f, "LEFT STICK / D-PAD : MENUS", {235, 240, 250, 255});
        std::snprintf(buf, sizeof(buf), "ENEMIES %d / %d   MODE: %s",
                      sim.activeEnemyCount(), MAX_ENEMIES, sim.lowPerfMode() ? "PERF" : "FULL");
        drawText(350, 344, 1.4f, buf, COL_SHRINE);
        drawText(48, 418, 1.8f, "X : SELECT   START / O : RESUME", {220, 230, 245, 255});
    } else if (sim.mode() == GameMode::GameOver || sim.mode() == GameMode::Victory) {
        bool vic = (sim.mode() == GameMode::Victory);
        drawQuad2D(0, 0, kScreenW, kScreenH, {8, 12, 20, 200});
        drawPanel(220, 120, 520, 290, COL_PANEL, vic ? COL_SHRINE : COL_PORTAL, 3.0f);
        drawText(310, 152, 4.0f, vic ? "VICTORY!" : "YOU DED", vic ? COL_SHRINE : COL_PORTAL);
        std::snprintf(buf, sizeof(buf), "KILLS   %d", sim.player().kills);
        drawText(330, 224, 2.0f, buf, {240, 245, 255, 255});
        std::snprintf(buf, sizeof(buf), "SCORE   %d", static_cast<int>(sim.player().runScore));
        drawText(330, 258, 2.0f, buf, COL_ACCENT_GOLD);
        std::snprintf(buf, sizeof(buf), "SILVER  %d", sim.player().silver);
        drawText(330, 292, 2.0f, buf, {210, 220, 235, 255});
        drawText(325, 352, 2.0f, "PRESS X FOR CHARACTERS", {215, 225, 235, 255});
    }

    flush2D();
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
}

void RendererGL::render(const GameSim& sim) {
    GLfloat fogCol[4] = {0.16f, 0.28f, 0.24f, 1.0f};
    if (sim.stage() == StageId::Desert)      { fogCol[0] = 0.68f; fogCol[1] = 0.52f; fogCol[2] = 0.30f; }
    else if (sim.stage() == StageId::Crypt)  { fogCol[0] = 0.09f; fogCol[1] = 0.08f; fogCol[2] = 0.14f; }
    glClearColor(fogCol[0], fogCol[1], fogCol[2], 1.0f);

    float fogEnd = sim.lowPerfMode() ? 46.0f : 64.0f;
    glFogfv(GL_FOG_COLOR, fogCol);
    glFogf(GL_FOG_START, fogEnd * 0.45f);
    glFogf(GL_FOG_END, fogEnd);

    const PlayerState& p = sim.player();
    float speedXZ = p.vel.lengthXZ();
    float dynFov = 68.0f + std::min(10.0f, std::max(0.0f, (speedXZ - 10.0f) * 0.45f));
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    setPerspective(dynFov, static_cast<float>(kScreenW) / static_cast<float>(kScreenH), 0.5f, fogEnd + 16.0f);

    static float sTitleOrbit = 0.0f;
    float camYaw = p.yaw;
    float camPitch = p.pitch;
    if (sim.mode() == GameMode::Title) {
        sTitleOrbit += 0.006f;
        camYaw = sTitleOrbit;
        camPitch = 0.34f;
    }
    float camDist = (sim.mode() == GameMode::Title) ? 20.0f : 14.5f;
    float camX = p.pos.x - std::sin(camYaw) * std::cos(camPitch) * camDist;
    float camY = p.pos.y + 3.5f + std::sin(camPitch) * camDist;
    float camZ = p.pos.z - std::cos(camYaw) * std::cos(camPitch) * camDist;
    if (p.hitShakeTimer > 0.0f) {
        float mag = p.hitShakeTimer * 1.1f;
        camX += std::sin(sim.stageTimer() * 97.0f) * mag;
        camY += std::cos(sim.stageTimer() * 113.0f) * mag;
    }
    camPos_ = {camX, camY, camZ};
    Vec3 toTarget{p.pos.x - camX, (p.pos.y + 1.0f) - camY, p.pos.z - camZ};
    float tLen = toTarget.length();
    if (tLen > 1e-4f) camFwd_ = {toTarget.x / tLen, toTarget.y / tLen, toTarget.z / tLen};
    else camFwd_ = {0.0f, 0.0f, 1.0f};

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(camPitch * 57.29578f, 1.0f, 0.0f, 0.0f);
    glRotatef(180.0f - camYaw * 57.29578f, 0.0f, 1.0f, 0.0f);
    glTranslatef(-camX, -camY, -camZ);

    glEnable(GL_FOG);
    glDisable(GL_LIGHTING);
    drawTerrain(sim);
    glEnable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    drawStructures(sim);
    drawEntities(sim);
    glDisable(GL_LIGHTING);
    glDisable(GL_NORMALIZE);
    glDisable(GL_FOG);
    drawHud2D(sim);

    vglSwapBuffers(GL_FALSE);
}

} // namespace ob
