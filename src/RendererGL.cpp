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
static constexpr float kPi = 3.14159265f;
static constexpr const char* kAssetsRoot = "ux0:/data/openbonk/assets";
static constexpr float kCullDistSq = 72.0f * 72.0f;
static constexpr float kCullDistSqLow = 52.0f * 52.0f;
static constexpr float kLodDistSq = 28.0f * 28.0f;
static constexpr float kLodDistSqLow = 20.0f * 20.0f;

static const char* kCharAssetNames[static_cast<int>(CharId::COUNT)] = {
    "player_fox", "player_sir_oofie", "player_calcium", "player_megachad", "player_ogre",
    "player_cl4nk", "player_athena", "player_robinette", "player_monke", "player_tony_mczoom",
    "player_bush", "player_birdo", "player_noelle", "player_amog", "player_spaceman",
    "player_bandit", "player_ninja", "player_vlad", "player_sir_chadwell", "player_dicehead",
    "player_roberto"
};

// Authentic Megabonk beveled slate-teal UI palette (sampled from gameplay reference)
static constexpr Color4 COL_BG_DIM       = {6, 10, 12, 175};
static constexpr Color4 COL_PANEL        = {26, 36, 38, 232};
static constexpr Color4 COL_PANEL_DARK   = {14, 20, 22, 238};
static constexpr Color4 COL_PANEL_HOVER  = {42, 58, 62, 245};
static constexpr Color4 COL_BORDER_OUTER = {6, 9, 10, 250};
static constexpr Color4 COL_BORDER_INNER = {140, 162, 166, 235};
static constexpr Color4 COL_BORDER_MUTED = {92, 110, 114, 220};
static constexpr Color4 COL_ACCENT_GOLD  = {255, 214, 58, 255};
static constexpr Color4 COL_ACCENT_WARN  = {235, 148, 52, 255};
static constexpr Color4 COL_HP           = {217, 38, 38, 255};
static constexpr Color4 COL_SHIELD       = {95, 195, 255, 255};
static constexpr Color4 COL_XP           = {46, 168, 255, 255};
static constexpr Color4 COL_SHRINE       = {74, 222, 128, 255};
static constexpr Color4 COL_SHRINE_GOLD  = {255, 214, 58, 255};
static constexpr Color4 COL_PORTAL       = {235, 48, 62, 255};
static constexpr Color4 COL_TEXT_WHITE   = {244, 248, 248, 255};
static constexpr Color4 COL_TEXT_MUTED   = {166, 184, 188, 230};
static constexpr Color4 COL_OUTLINE_DARK = {8, 12, 14, 245};

// Megabonk rarity palette matching video frames & wiki
static Color4 rarityColor(Rarity rar) {
    switch (rar) {
        case Rarity::Uncommon:  return {74, 222, 128, 255};   // Green
        case Rarity::Rare:      return {70, 165, 255, 255};   // Blue
        case Rarity::Epic:      return {216, 86, 255, 255};   // Magenta / Epic
        case Rarity::Legendary: return {255, 214, 58, 255};   // Gold / Yellow
        default:                return {190, 204, 208, 255};  // Common light slate
    }
}

static const char* rarityName(Rarity rar) {
    switch (rar) {
        case Rarity::Uncommon:  return "UNCOMMON";
        case Rarity::Rare:      return "RARE";
        case Rarity::Epic:      return "EPIC";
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

static const char* stageBannerName(StageId st) {
    switch (st) {
        case StageId::Desert: return "- SCORCHED DESERT -";
        case StageId::Crypt:  return "- ANCIENT CRYPT -";
        default:              return "- GREEN FOREST -";
    }
}

static void slugName(const char* src, char* dst, size_t dstLen) {
    size_t n = 0;
    bool prevUnder = false;
    for (size_t i = 0; src && src[i] && n + 1 < dstLen; ++i) {
        char c = src[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            dst[n++] = c;
            prevUnder = false;
        } else if ((c == ' ' || c == '-' || c == '_') && n > 0 && !prevUnder) {
            dst[n++] = '_';
            prevUnder = true;
        }
    }
    if (n > 0 && dst[n - 1] == '_') --n;
    dst[n] = '\0';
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

static uint32_t hash2i(int x, int z, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(z) * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static void mat4Mul(const float a[16], const float b[16], float out[16]) {
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            out[col * 4 + row] =
                a[0 * 4 + row] * b[col * 4 + 0] +
                a[1 * 4 + row] * b[col * 4 + 1] +
                a[2 * 4 + row] * b[col * 4 + 2] +
                a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
}

static void buildLookTransform(float camX, float camY, float camZ, float pitchRad, float yawRad, float out[16]) {
    // Matches: glRotatef(pitchDeg, 1,0,0) * glRotatef(180-yawDeg, 0,1,0) * glTranslatef(-camX,-camY,-camZ)
    float cp = std::cos(pitchRad), sp = std::sin(pitchRad);
    float ry = kPi - yawRad;
    float cy = std::cos(ry), sy = std::sin(ry);

    float rxMat[16] = {
        1, 0,  0, 0,
        0, cp, sp, 0,
        0, -sp, cp, 0,
        0, 0,  0, 1
    };
    float ryMat[16] = {
        cy, 0, -sy, 0,
        0,  1,  0,  0,
        sy, 0,  cy, 0,
        0,  0,  0,  1
    };
    float trMat[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        -camX, -camY, -camZ, 1
    };
    float tmp[16];
    mat4Mul(rxMat, ryMat, tmp);
    mat4Mul(tmp, trMat, out);
}

bool RendererGL::init() {
    vglInit(0x1000000);
    vglWaitVblankStart(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Reserve batch buffers once at startup to eliminate per-frame allocations
    batch2D_.reserve(65536);
    boxBatch_.reserve(6144 * 36);
    shadowBatch_.reserve(2048 * 6);
    domeBatch_.reserve(16 * 216);
    for (int i = 0; i < static_cast<int>(AssetSlot::COUNT); ++i) {
        enemySlotLists_[i].reserve(512);
    }

    // Crisp outdoor sunlight matching Megabonk's bright low-poly look
    const GLfloat ambient[] = {0.50f, 0.54f, 0.54f, 1.0f};
    const GLfloat diffuse[] = {0.92f, 0.90f, 0.82f, 1.0f};
    const GLfloat lightPos[] = {0.42f, 0.88f, 0.32f, 0.0f};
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
        {-1,-1, 1,  0,0,1, 0,0}, { 1,-1, 1,  0,0,1, 1,0}, { 1, 1, 1,  0,0,1, 1,1},
        {-1,-1, 1,  0,0,1, 0,0}, { 1, 1, 1,  0,0,1, 1,1}, {-1, 1, 1,  0,0,1, 0,1},
        { 1,-1,-1,  0,0,-1, 0,0}, {-1,-1,-1,  0,0,-1, 1,0}, {-1, 1,-1,  0,0,-1, 1,1},
        { 1,-1,-1,  0,0,-1, 0,0}, {-1, 1,-1,  0,0,-1, 1,1}, { 1, 1,-1,  0,0,-1, 0,1},
        {-1, 1, 1,  0,1,0, 0,0}, { 1, 1, 1,  0,1,0, 1,0}, { 1, 1,-1,  0,1,0, 1,1},
        {-1, 1, 1,  0,1,0, 0,0}, { 1, 1,-1,  0,1,0, 1,1}, {-1, 1,-1,  0,1,0, 0,1},
        {-1,-1,-1,  0,-1,0, 0,0}, { 1,-1,-1,  0,-1,0, 1,0}, { 1,-1, 1,  0,-1,0, 1,1},
        {-1,-1,-1,  0,-1,0, 0,0}, { 1,-1, 1,  0,-1,0, 1,1}, {-1,-1, 1,  0,-1,0, 0,1},
        { 1,-1, 1,  1,0,0, 0,0}, { 1,-1,-1,  1,0,0, 1,0}, { 1, 1,-1,  1,0,0, 1,1},
        { 1,-1, 1,  1,0,0, 0,0}, { 1, 1,-1,  1,0,0, 1,1}, { 1, 1, 1,  1,0,0, 0,1},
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

unsigned int RendererGL::loadOptionalTexture(const char* relativePath) {
    char path[200];
    std::snprintf(path, sizeof(path), "%s/%s", kAssetsRoot, relativePath);
    TextureData tex;
    if (!AssetLoader::loadOBT(path, tex)) return 0;

    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex.width, tex.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, tex.rgba.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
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
        const bool isPot = (tex.width > 0) && (tex.height > 0) &&
                           ((tex.width & (tex.width - 1)) == 0) &&
                           ((tex.height & (tex.height - 1)) == 0);
        const GLint wrapMode = isPot ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapMode);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapMode);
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
        "miniboss", "boss", "shrine", "chest", "pot", "portal",
        "tree", "rock", "log",
        "shrine_gold", "shrine_challenge", "shrine_succ", "shrine_curse",
        "shrine_moai", "shrine_greed", "pot_silver", "chest_free",
        "boss_chadbark", "boss_anubis", "boss_barkvader",
        "xp_orb", "gold_orb", "powerup"
    };
#ifdef __vita__
    FILE* alog = std::fopen("ux0:/data/openbonk/assets_log.txt", "w");
#else
    FILE* alog = nullptr;
#endif
    for (int i = 0; i < static_cast<int>(AssetSlot::COUNT); ++i) {
        bool ok = tryLoadPair(kSlotNames[i], meshes_[i], texIds_[i], meshVbos_[i]);
        if (alog) {
            std::fprintf(alog, "[SLOT] %-10s mesh=%s (%lu verts) tex=%s\n",
                         kSlotNames[i], ok ? "OK" : "MISSING",
                         static_cast<unsigned long>(meshes_[i].vertices.size()),
                         texIds_[i] != 0 ? "OK" : "NONE");
            std::fflush(alog);
        }
    }
    for (int c = 0; c < static_cast<int>(CharId::COUNT); ++c) {
        bool ok = tryLoadPair(kCharAssetNames[c], charMeshes_[c], charTexIds_[c], charVbos_[c]);

        char slug[64];
        char rel[128];
        slugName(kCharacters[c].name, slug, sizeof(slug));
        std::snprintf(rel, sizeof(rel), "textures/portrait_%s.obt", slug);
        charPortraitTexIds_[c] = loadOptionalTexture(rel);
        if (alog) {
            std::fprintf(alog, "[CHAR] %-20s mesh=%s (%lu verts) tex=%s portrait=%s\n",
                         kCharAssetNames[c], ok ? "OK" : "MISSING",
                         static_cast<unsigned long>(charMeshes_[c].vertices.size()),
                         charTexIds_[c] != 0 ? "OK" : "NONE",
                         charPortraitTexIds_[c] != 0 ? "OK" : "NONE");
            std::fflush(alog);
        }
    }

    // Optional BYOA UI logo & weapon/tome/item icons
    logoTexId_ = loadOptionalTexture("textures/logo.obt");
    if (alog) {
        std::fprintf(alog, "[UI  ] %-20s tex=%s\n", "logo", logoTexId_ != 0 ? "OK" : "NONE");
    }
    int wIconsOk = 0, tIconsOk = 0, iIconsOk = 0;
    for (int w = 0; w < static_cast<int>(WeaponId::COUNT); ++w) {
        char slug[64];
        char rel[128];
        slugName(kWeapons[w].name, slug, sizeof(slug));
        std::snprintf(rel, sizeof(rel), "textures/icon_w_%s.obt", slug);
        weaponIconTexIds_[w] = loadOptionalTexture(rel);
        if (weaponIconTexIds_[w] != 0) ++wIconsOk;
        else if (alog) std::fprintf(alog, "[ICON] MISSING %s\n", rel);
    }
    for (int t = 0; t < static_cast<int>(TomeId::COUNT); ++t) {
        char slug[64];
        char rel[128];
        slugName(kTomes[t].name, slug, sizeof(slug));
        std::snprintf(rel, sizeof(rel), "textures/icon_t_%s.obt", slug);
        tomeIconTexIds_[t] = loadOptionalTexture(rel);
        if (tomeIconTexIds_[t] != 0) ++tIconsOk;
        else if (alog) std::fprintf(alog, "[ICON] MISSING %s\n", rel);
    }
    for (int it = 0; it < static_cast<int>(ItemId::COUNT); ++it) {
        char slug[64];
        char rel[128];
        slugName(kItems[it].name, slug, sizeof(slug));
        std::snprintf(rel, sizeof(rel), "textures/icon_i_%s.obt", slug);
        itemIconTexIds_[it] = loadOptionalTexture(rel);
        if (itemIconTexIds_[it] != 0) ++iIconsOk;
        else if (alog) std::fprintf(alog, "[ICON] MISSING %s\n", rel);
    }
    if (alog) {
        std::fprintf(alog, "[SUMMARY] weapon_icons=%d/%d tome_icons=%d/%d item_icons=%d/%d\n",
                     wIconsOk, static_cast<int>(WeaponId::COUNT),
                     tIconsOk, static_cast<int>(TomeId::COUNT),
                     iIconsOk, static_cast<int>(ItemId::COUNT));
        std::fclose(alog);
    }
}

void RendererGL::shutdown() {
    if (cubeVbo_ != 0) { GLuint b = cubeVbo_; glDeleteBuffers(1, &b); cubeVbo_ = 0; }
    if (logoTexId_ != 0) { GLuint id = logoTexId_; glDeleteTextures(1, &id); logoTexId_ = 0; }
    for (int i = 0; i < static_cast<int>(AssetSlot::COUNT); ++i) {
        if (meshVbos_[i] != 0) { GLuint b = meshVbos_[i]; glDeleteBuffers(1, &b); meshVbos_[i] = 0; }
        if (texIds_[i] != 0) { GLuint id = texIds_[i]; glDeleteTextures(1, &id); texIds_[i] = 0; }
    }
    for (int c = 0; c < static_cast<int>(CharId::COUNT); ++c) {
        if (charVbos_[c] != 0) { GLuint b = charVbos_[c]; glDeleteBuffers(1, &b); charVbos_[c] = 0; }
        if (charTexIds_[c] != 0) { GLuint id = charTexIds_[c]; glDeleteTextures(1, &id); charTexIds_[c] = 0; }
        if (charPortraitTexIds_[c] != 0) { GLuint id = charPortraitTexIds_[c]; glDeleteTextures(1, &id); charPortraitTexIds_[c] = 0; }
    }
    for (int w = 0; w < static_cast<int>(WeaponId::COUNT); ++w) {
        if (weaponIconTexIds_[w] != 0) { GLuint id = weaponIconTexIds_[w]; glDeleteTextures(1, &id); weaponIconTexIds_[w] = 0; }
    }
    for (int t = 0; t < static_cast<int>(TomeId::COUNT); ++t) {
        if (tomeIconTexIds_[t] != 0) { GLuint id = tomeIconTexIds_[t]; glDeleteTextures(1, &id); tomeIconTexIds_[t] = 0; }
    }
    for (int it = 0; it < static_cast<int>(ItemId::COUNT); ++it) {
        if (itemIconTexIds_[it] != 0) { GLuint id = itemIconTexIds_[it]; glDeleteTextures(1, &id); itemIconTexIds_[it] = 0; }
    }
    vglEnd();
}

static void buildPerspective(float fovDeg, float aspect, float zNear, float zFar, float m[16]) {
    float f = 1.0f / std::tan(fovDeg * 0.5f * kPi / 180.0f);
    m[0] = f / aspect; m[1] = 0; m[2] = 0; m[3] = 0;
    m[4] = 0;          m[5] = f; m[6] = 0; m[7] = 0;
    m[8] = 0;          m[9] = 0; m[10] = (zFar + zNear) / (zNear - zFar); m[11] = -1;
    m[12] = 0;         m[13] = 0; m[14] = (2.0f * zFar * zNear) / (zNear - zFar); m[15] = 0;
}

bool RendererGL::isBehindCamera(const Vec3& pos, float pad) const {
    float vx = pos.x - camPos_.x;
    float vy = pos.y - camPos_.y;
    float vz = pos.z - camPos_.z;
    return (vx * camFwd_.x + vy * camFwd_.y + vz * camFwd_.z) < -pad;
}

bool RendererGL::projectWorldToScreen(const Vec3& world, float& outX, float& outY) const {
    float vx = lastView_[0] * world.x + lastView_[4] * world.y + lastView_[8] * world.z + lastView_[12];
    float vy = lastView_[1] * world.x + lastView_[5] * world.y + lastView_[9] * world.z + lastView_[13];
    float vz = lastView_[2] * world.x + lastView_[6] * world.y + lastView_[10] * world.z + lastView_[14];
    float vw = lastView_[3] * world.x + lastView_[7] * world.y + lastView_[11] * world.z + lastView_[15];

    float cx = lastProj_[0] * vx + lastProj_[4] * vy + lastProj_[8] * vz + lastProj_[12] * vw;
    float cy = lastProj_[1] * vx + lastProj_[5] * vy + lastProj_[9] * vz + lastProj_[13] * vw;
    float cw = lastProj_[3] * vx + lastProj_[7] * vy + lastProj_[11] * vz + lastProj_[15] * vw;
    if (cw <= 0.1f) return false;

    float ndcX = cx / cw;
    float ndcY = cy / cw;
    outX = (ndcX * 0.5f + 0.5f) * static_cast<float>(kScreenW);
    outY = (0.5f - ndcY * 0.5f) * static_cast<float>(kScreenH);
    return (outX >= -80.0f && outX <= kScreenW + 80.0f && outY >= -80.0f && outY <= kScreenH + 80.0f);
}

static Color4 sampleTerrainColor(const GameSim& sim, float x, float z, float h, float slope) {
    uint32_t hv = hash2i(static_cast<int>(std::floor(x * 0.25f)), static_cast<int>(std::floor(z * 0.25f)), sim.terrainSeed());
    float jitter = (static_cast<float>(hv & 31u) / 31.0f - 0.5f) * 26.0f;
    float shade = 158.0f + h * 16.0f + jitter;
    if (shade < 86.0f) shade = 86.0f;
    if (shade > 235.0f) shade = 235.0f;

    if (sim.stage() == StageId::Forest) {
        if (sim.isWaterOrMud(x, z)) return {48, 102, 126, 255};
        // Steep slopes render as crisp grey cliff rock matching Green Forest cliffs
        if (slope > 0.58f) {
            uint8_t rock = static_cast<uint8_t>(std::clamp(shade * 0.78f, 65.0f, 172.0f));
            return {rock, static_cast<uint8_t>(rock + 2), static_cast<uint8_t>(rock + 4), 255};
        }
        // Winding warm dirt paths through lush mossy grass (matching 00:25 & 16:20 frames)
        float pathWave = std::sin(x * 0.085f + z * 0.032f) + std::cos(z * 0.095f - x * 0.025f);
        if (std::fabs(pathWave) < 0.22f) {
            uint8_t r = static_cast<uint8_t>(std::clamp(shade * 0.62f, 68.0f, 152.0f));
            uint8_t g = static_cast<uint8_t>(std::clamp(shade * 0.49f, 52.0f, 122.0f));
            uint8_t b = static_cast<uint8_t>(std::clamp(shade * 0.29f, 30.0f, 76.0f));
            return {r, g, b, 255};
        }
        uint8_t r = static_cast<uint8_t>(std::clamp(shade * 0.34f, 36.0f, 96.0f));
        uint8_t g = static_cast<uint8_t>(std::clamp(shade * 0.64f, 68.0f, 168.0f));
        uint8_t b = static_cast<uint8_t>(std::clamp(shade * 0.28f, 30.0f, 78.0f));
        return {r, g, b, 255};
    } else if (sim.stage() == StageId::Desert) {
        if (slope > 0.55f) {
            uint8_t r = static_cast<uint8_t>(std::clamp(shade * 0.78f, 90.0f, 190.0f));
            return {r, static_cast<uint8_t>(r * 0.68f), static_cast<uint8_t>(r * 0.46f), 255};
        }
        uint8_t r = static_cast<uint8_t>(std::clamp(shade * 1.02f, 125.0f, 232.0f));
        uint8_t g = static_cast<uint8_t>(std::clamp(shade * 0.80f, 96.0f, 186.0f));
        uint8_t b = static_cast<uint8_t>(std::clamp(shade * 0.44f, 52.0f, 108.0f));
        return {r, g, b, 255};
    } else {
        if (slope > 0.55f) {
            uint8_t r = static_cast<uint8_t>(std::clamp(shade * 0.42f, 45.0f, 110.0f));
            return {r, r, static_cast<uint8_t>(r + 14), 255};
        }
        uint8_t r = static_cast<uint8_t>(std::clamp(shade * 0.46f, 46.0f, 115.0f));
        uint8_t g = static_cast<uint8_t>(std::clamp(shade * 0.45f, 44.0f, 112.0f));
        uint8_t b = static_cast<uint8_t>(std::clamp(shade * 0.56f, 58.0f, 140.0f));
        return {r, g, b, 255};
    }
}

void RendererGL::rebuildTerrainCache(const GameSim& sim, float cx, float cz, float step, float range) {
    terrainVerts_.clear();
    int cells = static_cast<int>(std::ceil((range * 2.0f) / step));
    terrainVerts_.reserve(static_cast<size_t>(cells * cells * 6));

    for (float z = cz - range; z < cz + range; z += step) {
        for (float x = cx - range; x < cx + range; x += step) {
            float h00 = sim.sampleHeight(x, z);
            float h10 = sim.sampleHeight(x + step, z);
            float h01 = sim.sampleHeight(x, z + step);
            float h11 = sim.sampleHeight(x + step, z + step);

            float dx0 = std::fabs(h10 - h00) / step;
            float dz0 = std::fabs(h01 - h00) / step;
            float dx1 = std::fabs(h11 - h01) / step;
            float dz1 = std::fabs(h11 - h10) / step;

            Color4 c00 = sampleTerrainColor(sim, x, z, h00, dx0 + dz0);
            Color4 c10 = sampleTerrainColor(sim, x + step, z, h10, dx0 + dz1);
            Color4 c01 = sampleTerrainColor(sim, x, z + step, h01, dx1 + dz0);
            Color4 c11 = sampleTerrainColor(sim, x + step, z + step, h11, dx1 + dz1);

            terrainVerts_.push_back({x, h00, z, c00.r, c00.g, c00.b, 255});
            terrainVerts_.push_back({x, h01, z + step, c01.r, c01.g, c01.b, 255});
            terrainVerts_.push_back({x + step, h10, z, c10.r, c10.g, c10.b, 255});

            terrainVerts_.push_back({x + step, h10, z, c10.r, c10.g, c10.b, 255});
            terrainVerts_.push_back({x, h01, z + step, c01.r, c01.g, c01.b, 255});
            terrainVerts_.push_back({x + step, h11, z + step, c11.r, c11.g, c11.b, 255});
        }
    }

    terrainCacheX_ = cx;
    terrainCacheZ_ = cz;
    terrainCacheStage_ = sim.stage();
    terrainCacheLowPerf_ = sim.lowPerfMode();
    terrainCacheSeed_ = sim.terrainSeed();
}

void RendererGL::drawTerrain(const GameSim& sim) {
    float step = sim.lowPerfMode() ? 7.0f : 5.0f;
    float cx = std::floor(sim.player().pos.x / step) * step;
    float cz = std::floor(sim.player().pos.z / step) * step;
    float range = sim.lowPerfMode() ? 52.0f : 70.0f;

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
    (void)vbo;
    (void)texId;
    glPushMatrix();
    glTranslatef(center.x, center.y - halfExtents.y, center.z);
    if (yawDeg != 0.0f) glRotatef(yawDeg, 0.0f, 1.0f, 0.0f);
    if (rollDeg != 0.0f) glRotatef(rollDeg, 0.0f, 0.0f, 1.0f);
    glScalef(halfExtents.x, halfExtents.y, halfExtents.z);
    glColor4ub(col.r, col.g, col.b, col.a);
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

    Color4 cTop = tintColor(col, 1.15f);
    Color4 cFront = col;
    Color4 cSide = tintColor(col, 0.82f);
    Color4 cBack = tintColor(col, 0.70f);
    Color4 cBot = tintColor(col, 0.58f);

    auto tri = [&](float ax, float ay, float az, float bx, float by, float bz, float cx_, float cy_, float cz_, Color4 fc) {
        batch.push_back({ax, ay, az, fc.r, fc.g, fc.b, fc.a});
        batch.push_back({bx, by, bz, fc.r, fc.g, fc.b, fc.a});
        batch.push_back({cx_, cy_, cz_, fc.r, fc.g, fc.b, fc.a});
    };

    tri(x0,y0,z1, x1,y0,z1, x1,y1,z1, cFront);
    tri(x0,y0,z1, x1,y1,z1, x0,y1,z1, cFront);
    tri(x1,y0,z0, x0,y0,z0, x0,y1,z0, cBack);
    tri(x1,y0,z0, x0,y1,z0, x1,y1,z0, cBack);
    tri(x0,y1,z1, x1,y1,z1, x1,y1,z0, cTop);
    tri(x0,y1,z1, x1,y1,z0, x0,y1,z0, cTop);
    tri(x0,y0,z0, x1,y0,z0, x1,y0,z1, cBot);
    tri(x0,y0,z0, x1,y0,z1, x0,y0,z1, cBot);
    tri(x1,y0,z1, x1,y0,z0, x1,y1,z0, cSide);
    tri(x1,y0,z1, x1,y1,z0, x1,y1,z1, cSide);
    tri(x0,y0,z0, x0,y0,z1, x0,y1,z1, cSide);
    tri(x0,y0,z0, x0,y1,z1, x0,y1,z0, cSide);
}

void RendererGL::pushShadow(const Vec3& pos, float r, uint8_t alpha) {
    float x0 = pos.x - r, x1 = pos.x + r;
    float z0 = pos.z - r, z1 = pos.z + r;
    float y = pos.y + 0.04f;
    shadowBatch_.push_back({x0, y, z1, 8, 12, 14, alpha});
    shadowBatch_.push_back({x1, y, z1, 8, 12, 14, alpha});
    shadowBatch_.push_back({x1, y, z0, 8, 12, 14, alpha});
    shadowBatch_.push_back({x0, y, z1, 8, 12, 14, alpha});
    shadowBatch_.push_back({x1, y, z0, 8, 12, 14, alpha});
    shadowBatch_.push_back({x0, y, z0, 8, 12, 14, alpha});
}

void RendererGL::pushTranslucentDome(const Vec3& center, float radius, Color4 col) {
    // Low-poly hemisphere dome matching Megabonk's orange/gold shrine charging sphere (18:20)
    static constexpr int kSegs = 12;
    static constexpr int kRings = 3;
    for (int r = 0; r < kRings; ++r) {
        float phi0 = (static_cast<float>(r) / kRings) * (kPi * 0.5f);
        float phi1 = (static_cast<float>(r + 1) / kRings) * (kPi * 0.5f);
        float y0 = std::sin(phi0) * radius;
        float y1 = std::sin(phi1) * radius;
        float rad0 = std::cos(phi0) * radius;
        float rad1 = std::cos(phi1) * radius;
        for (int s = 0; s < kSegs; ++s) {
            float a0 = (static_cast<float>(s) / kSegs) * (kPi * 2.0f);
            float a1 = (static_cast<float>(s + 1) / kSegs) * (kPi * 2.0f);
            float c0 = std::cos(a0), s0 = std::sin(a0);
            float c1 = std::cos(a1), s1 = std::sin(a1);

            BatchBoxVert v00{center.x + c0 * rad0, center.y + y0, center.z + s0 * rad0, col.r, col.g, col.b, col.a};
            BatchBoxVert v10{center.x + c1 * rad0, center.y + y0, center.z + s1 * rad0, col.r, col.g, col.b, col.a};
            BatchBoxVert v11{center.x + c1 * rad1, center.y + y1, center.z + s1 * rad1, col.r, col.g, col.b, col.a};
            BatchBoxVert v01{center.x + c0 * rad1, center.y + y1, center.z + s0 * rad1, col.r, col.g, col.b, col.a};

            domeBatch_.push_back(v00); domeBatch_.push_back(v10); domeBatch_.push_back(v11);
            domeBatch_.push_back(v00); domeBatch_.push_back(v11); domeBatch_.push_back(v01);
        }
    }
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

void RendererGL::drawEnvironmentProps(const GameSim& sim) {
    if (sim.lowPerfMode()) return;
    const Vec3& pPos = sim.player().pos;
    int cellStep = 18;
    int pCellX = static_cast<int>(std::floor(pPos.x / cellStep));
    int pCellZ = static_cast<int>(std::floor(pPos.z / cellStep));
    int rad = 3;

    for (int cz = pCellZ - rad; cz <= pCellZ + rad; ++cz) {
        for (int cx = pCellX - rad; cx <= pCellX + rad; ++cx) {
            uint32_t h = hash2i(cx, cz, sim.terrainSeed() ^ 0x9E37u);
            if ((h & 3u) == 0u) continue; // ~75% cells have a prop

            float px = static_cast<float>(cx * cellStep) + static_cast<float>((h >> 4) & 15u) - 1.0f;
            float pz = static_cast<float>(cz * cellStep) + static_cast<float>((h >> 8) & 15u) - 1.0f;
            if (std::fabs(px) > ARENA_HALF_SIZE - 4.0f || std::fabs(pz) > ARENA_HALF_SIZE - 4.0f) continue;

            Vec3 pos{px, sim.sampleHeight(px, pz), pz};
            if ((pos - pPos).lengthSqXZ() > kCullDistSq) continue;
            if (isBehindCamera(pos, 5.0f)) continue;
            if (sim.stage() == StageId::Forest && sim.isWaterOrMud(px, pz)) continue;

            uint32_t kind = (h >> 12) % 10u;
            if (sim.stage() == StageId::Forest) {
                if (kind < 6u) {
                    // Blocky low-poly forest tree matching Green Forest screenshots
                    int treeIdx = static_cast<int>(AssetSlot::Tree);
                    if (meshes_[treeIdx].loaded) {
                        drawMeshOrBox(meshes_[treeIdx], meshVbos_[treeIdx], texIds_[treeIdx], pos + Vec3{0, 2.8f, 0}, {2.0f, 2.8f, 2.0f}, {255, 255, 255, 255}, static_cast<float>(h % 360u));
                    } else {
                        pushBox(boxBatch_, pos + Vec3{0.0f, 2.1f, 0.0f}, {0.42f, 2.1f, 0.42f}, {112, 74, 42, 255});
                        pushBox(boxBatch_, pos + Vec3{0.0f, 4.6f, 0.0f}, {1.65f, 1.25f, 1.65f}, {62, 108, 48, 255});
                        pushBox(boxBatch_, pos + Vec3{0.7f, 5.3f, 0.5f}, {1.05f, 0.85f, 1.05f}, {84, 134, 62, 255});
                        pushBox(boxBatch_, pos + Vec3{-0.8f, 4.2f, -0.4f}, {0.95f, 0.8f, 0.95f}, {48, 90, 42, 255});
                        pushShadow(pos, 1.9f, 75);
                    }
                } else if (kind < 8u) {
                    // Faceted grey boulder
                    int rockIdx = static_cast<int>(AssetSlot::Rock);
                    if (meshes_[rockIdx].loaded) {
                        drawMeshOrBox(meshes_[rockIdx], meshVbos_[rockIdx], texIds_[rockIdx], pos + Vec3{0, 0.9f, 0}, {1.5f, 0.9f, 1.4f}, {148, 154, 158, 255}, static_cast<float>(h % 360u));
                    } else {
                        pushBox(boxBatch_, pos + Vec3{0.0f, 0.75f, 0.0f}, {1.35f, 0.75f, 1.15f}, {132, 138, 142, 255});
                        pushBox(boxBatch_, pos + Vec3{0.35f, 1.35f, -0.1f}, {0.85f, 0.55f, 0.80f}, {154, 160, 164, 255});
                        pushShadow(pos, 1.45f, 80);
                    }
                } else {
                    // Fallen brown wooden log (matching 00:12 & 02:42!)
                    int logIdx = static_cast<int>(AssetSlot::Log);
                    if (meshes_[logIdx].loaded) {
                        drawMeshOrBox(meshes_[logIdx], meshVbos_[logIdx], texIds_[logIdx], pos + Vec3{0, 0.35f, 0}, {1.4f, 0.35f, 0.45f}, {118, 78, 42, 255}, static_cast<float>(h % 360u));
                    } else {
                        pushBox(boxBatch_, pos + Vec3{0.0f, 0.34f, 0.0f}, {1.45f, 0.32f, 0.36f}, {118, 78, 42, 255});
                        pushShadow(pos, 1.1f, 65);
                    }
                }
            } else if (sim.stage() == StageId::Desert) {
                if (kind < 5u) {
                    // Desert cactus
                    pushBox(boxBatch_, pos + Vec3{0.0f, 1.8f, 0.0f}, {0.36f, 1.8f, 0.36f}, {72, 132, 68, 255});
                    pushBox(boxBatch_, pos + Vec3{0.65f, 2.2f, 0.0f}, {0.32f, 0.25f, 0.28f}, {72, 132, 68, 255});
                    pushBox(boxBatch_, pos + Vec3{0.85f, 2.75f, 0.0f}, {0.22f, 0.65f, 0.22f}, {82, 146, 76, 255});
                    pushShadow(pos, 0.9f, 70);
                } else {
                    pushBox(boxBatch_, pos + Vec3{0.0f, 0.7f, 0.0f}, {1.2f, 0.7f, 1.0f}, {182, 146, 98, 255});
                    pushShadow(pos, 1.25f, 75);
                }
            } else {
                // Crypt stone pillars / gravestones
                pushBox(boxBatch_, pos + Vec3{0.0f, 1.6f, 0.0f}, {0.55f, 1.6f, 0.55f}, {92, 92, 112, 255});
                pushBox(boxBatch_, pos + Vec3{0.0f, 3.25f, 0.0f}, {0.72f, 0.22f, 0.72f}, {112, 112, 134, 255});
                pushShadow(pos, 0.95f, 80);
            }
        }
    }
}

void RendererGL::drawStructures(const GameSim& sim) {
    const Vec3& pPos = sim.player().pos;
    const Structure* s = sim.structures();
    float animT = sim.stageTimer();

    const float cullSq = sim.lowPerfMode() ? kCullDistSqLow : kCullDistSq;
    for (int i = 0; i < MAX_STRUCTURES; ++i) {
        if (!s[i].active) continue;
        if ((s[i].pos - pPos).lengthSqXZ() > cullSq) continue;
        if (isBehindCamera(s[i].pos, 5.0f)) continue;

        Color4 col{80, 220, 120, 255};
        Vec3 he{1.0f, 2.0f, 1.0f};
        AssetSlot slot = AssetSlot::Shrine;
        AssetSlot fallbackSlot = AssetSlot::Shrine;
        switch (s[i].kind) {
            case StructureKind::ChargeShrine:       col = s[i].completed ? Color4{76, 86, 86, 255} : Color4{172, 182, 184, 255}; break;
            case StructureKind::GoldenChargeShrine: col = s[i].completed ? Color4{96, 86, 52, 255} : COL_SHRINE_GOLD; slot = AssetSlot::ShrineGold; break;
            case StructureKind::ChallengeShrine:    col = {255, 130, 45, 255}; slot = AssetSlot::ShrineChallenge; break;
            case StructureKind::ShrineOfSucc:       col = {95, 205, 255, 255}; slot = AssetSlot::ShrineSucc; break;
            case StructureKind::BossCurseShrine:    col = {215, 42, 60, 255}; slot = AssetSlot::ShrineCurse; break;
            case StructureKind::MoaiShrine:         col = {166, 170, 176, 255}; he = {1.35f, 2.7f, 1.25f}; slot = AssetSlot::ShrineMoai; break;
            case StructureKind::GreedShrine:        col = s[i].completed ? Color4{84, 72, 34, 255} : COL_ACCENT_GOLD; slot = AssetSlot::ShrineGreed; break;
            case StructureKind::Pot:                col = {185, 125, 75, 255}; he = {0.48f, 0.56f, 0.48f}; slot = AssetSlot::Pot; fallbackSlot = AssetSlot::Pot; break;
            case StructureKind::SilverPot:          col = {210, 220, 235, 255}; he = {0.58f, 0.68f, 0.58f}; slot = AssetSlot::PotSilver; fallbackSlot = AssetSlot::Pot; break;
            case StructureKind::Chest:              col = s[i].completed ? Color4{96, 72, 42, 255} : Color4{212, 136, 48, 255}; he = {0.86f, 0.58f, 0.64f}; slot = s[i].isFree ? AssetSlot::ChestFree : AssetSlot::Chest; fallbackSlot = AssetSlot::Chest; break;
            case StructureKind::BossPortal:         col = COL_PORTAL; he = {2.2f, 3.6f, 0.55f}; slot = AssetSlot::Portal; fallbackSlot = AssetSlot::Portal; break;
        }
        int idx = static_cast<int>(slot);
        if (!meshes_[idx].loaded) idx = static_cast<int>(fallbackSlot);
        float sYaw = (s[i].kind == StructureKind::BossPortal || s[i].kind == StructureKind::GoldenChargeShrine)
                   ? std::fmod(animT * 28.0f + i * 37.0f, 360.0f) : 0.0f;
        float sBob = (s[i].kind == StructureKind::GoldenChargeShrine) ? std::sin(animT * 3.0f) * 0.22f : 0.0f;

        if (meshes_[idx].loaded) {
            Color4 sDrawCol = (texIds_[idx] != 0 && !s[i].completed) ? Color4{255, 255, 255, 255} : col;
            drawMeshOrBox(meshes_[idx], meshVbos_[idx], texIds_[idx], s[i].pos + Vec3{0.0f, he.y + sBob, 0.0f}, he, sDrawCol, sYaw, 0.0f);
        } else {
            // Stylized multi-part procedural fallback matching Megabonk shrines, chests & portals
            if (s[i].kind == StructureKind::Chest) {
                pushBox(boxBatch_, s[i].pos + Vec3{0.0f, 0.42f, 0.0f}, {0.82f, 0.42f, 0.56f}, col);
                pushBox(boxBatch_, s[i].pos + Vec3{0.0f, 0.88f, 0.0f}, {0.86f, 0.16f, 0.60f}, tintColor(col, 1.18f));
                pushBox(boxBatch_, s[i].pos + Vec3{0.0f, 0.65f, 0.58f}, {0.16f, 0.16f, 0.06f}, COL_ACCENT_GOLD);
            } else if (s[i].kind == StructureKind::BossPortal) {
                pushBox(boxBatch_, s[i].pos + Vec3{-1.6f, 2.2f, 0.0f}, {0.45f, 2.2f, 0.45f}, {122, 128, 132, 255});
                pushBox(boxBatch_, s[i].pos + Vec3{ 1.6f, 2.2f, 0.0f}, {0.45f, 2.2f, 0.45f}, {122, 128, 132, 255});
                pushBox(boxBatch_, s[i].pos + Vec3{ 0.0f, 4.3f, 0.0f}, {2.1f, 0.42f, 0.55f}, {136, 142, 146, 255});
                pushBox(boxBatch_, s[i].pos + Vec3{ 0.0f, 2.2f, 0.0f}, {1.15f, 1.8f, 0.18f}, COL_PORTAL);
            } else if (s[i].kind == StructureKind::ChargeShrine || s[i].kind == StructureKind::GoldenChargeShrine) {
                pushBox(boxBatch_, s[i].pos + Vec3{0.0f, 0.25f, 0.0f}, {1.15f, 0.25f, 1.15f}, {112, 118, 122, 255});
                pushBox(boxBatch_, s[i].pos + Vec3{0.0f, 1.75f + sBob, 0.0f}, {0.75f, 1.35f, 0.62f}, col);
                Color4 screenCol = s[i].completed ? Color4{56, 68, 70, 255}
                                 : (s[i].kind == StructureKind::GoldenChargeShrine ? COL_SHRINE_GOLD : COL_XP);
                pushBox(boxBatch_, s[i].pos + Vec3{0.0f, 2.0f + sBob, 0.64f}, {0.46f, 0.42f, 0.06f}, screenCol);
            } else {
                pushBox(boxBatch_, s[i].pos + Vec3{0.0f, he.y + sBob, 0.0f}, he, col);
            }
        }

        // Translucent charging dome sphere around active Charge Shrine (matching 18:20 video frame!)
        if (!s[i].completed && (s[i].kind == StructureKind::ChargeShrine || s[i].kind == StructureKind::GoldenChargeShrine)) {
            if (s[i].charge > 0.0f) {
                Color4 domeCol = (s[i].kind == StructureKind::GoldenChargeShrine)
                               ? Color4{255, 200, 48, 86}
                               : Color4{242, 152, 42, 80};
                pushTranslucentDome(s[i].pos, s[i].radius, domeCol);
            }
        } else if (s[i].completed &&
                   (s[i].kind == StructureKind::ChargeShrine || s[i].kind == StructureKind::GoldenChargeShrine) &&
                   sim.player().items[static_cast<int>(ItemId::Beacon)] > 0) {
            pushTranslucentDome(s[i].pos, s[i].radius, Color4{72, 230, 120, 56});
        }
    }
}

void RendererGL::drawEntities(const GameSim& sim) {
    boxBatch_.clear();
    shadowBatch_.clear();
    domeBatch_.clear();
    for (int i = 0; i < static_cast<int>(AssetSlot::COUNT); ++i) {
        enemySlotLists_[i].clear();
    }

    drawEnvironmentProps(sim);
    drawStructures(sim);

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
    Color4 pDrawCol = (pTex != 0) ? Color4{255, 255, 255, 255} : cdef.color;
    drawMeshOrBox(pMesh, pVbo, pTex, pPos + Vec3{0.0f, pScaleY + pBob, 0.0f}, {pScaleXZ, pScaleY, pScaleXZ}, pDrawCol, pl.yaw * 57.29578f, pRoll);
    pushShadow({pPos.x, sim.sampleHeight(pPos.x, pPos.z), pPos.z}, 0.68f, 120);

    const Enemy* en = sim.enemies();
    const float cullSq = sim.lowPerfMode() ? kCullDistSqLow : kCullDistSq;
    const float lodSq = sim.lowPerfMode() ? kLodDistSqLow : kLodDistSq;
    const float qTime = std::floor(sim.stageTimer() * 8.0f) * 0.125f;
    const int endIdx = sim.maxActiveEnemyIdx() + 1;

    for (int i = 0; i < endIdx; ++i) {
        if (!en[i].active) continue;
        float distSq = (en[i].pos - pPos).lengthSqXZ();
        if (distSq > cullSq) continue;
        if (isBehindCamera(en[i].pos, en[i].radius * 2.5f)) continue;

        Color4 col{200, 65, 65, 255};
        AssetSlot slot = AssetSlot::Goblin;
        switch (en[i].kind) {
            case EnemyKind::Goblin:    col = {82, 182, 68, 255};   slot = AssetSlot::Goblin; break;
            case EnemyKind::Skeleton:  col = {225, 220, 205, 255}; slot = AssetSlot::Skeleton; break;
            case EnemyKind::Baneling:  col = {255, 145, 35, 255};  slot = AssetSlot::Baneling; break;
            case EnemyKind::Elite:     col = {190, 70, 245, 255};  slot = AssetSlot::Elite; break;
            case EnemyKind::MiniBoss:  col = {230, 55, 120, 255};  slot = AssetSlot::MiniBoss; break;
            case EnemyKind::StageBoss: col = {235, 38, 38, 255};   slot = AssetSlot::StageBoss; break;
        }
        if (en[i].marked) col = {255, 240, 80, 255};
        if (en[i].flashTimer > 0.0f) col = {255, 255, 255, 255};

        float r = en[i].radius;
        float bob = std::fabs(std::sin(qTime * 9.0f + static_cast<float>(i) * 1.37f)) * (r * 0.14f);
        const float shadowSq = sim.lowPerfMode() ? (14.0f * 14.0f) : (28.0f * 28.0f);
        if (distSq < shadowSq || en[i].kind == EnemyKind::StageBoss) {
            pushShadow(en[i].pos, r * 0.68f, 95);
        }

        int sIdx = static_cast<int>(slot);
        bool useMesh = meshes_[sIdx].loaded && !meshes_[sIdx].vertices.empty() &&
                       (distSq <= lodSq || en[i].kind == EnemyKind::StageBoss || en[i].kind == EnemyKind::MiniBoss);
        if (useMesh) {
            enemySlotLists_[sIdx].push_back(i);
        } else {
            pushBox(boxBatch_, en[i].pos + Vec3{0.0f, r + bob, 0.0f}, {r * 0.68f, r, r * 0.68f}, col);
        }
    }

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
            Color4 col = (tex != 0) ? Color4{255, 255, 255, 255} : Color4{200, 65, 65, 255};
            if (tex == 0) {
                switch (e.kind) {
                    case EnemyKind::Goblin:    col = {82, 182, 68, 255}; break;
                    case EnemyKind::Skeleton:  col = {225, 220, 205, 255}; break;
                    case EnemyKind::Baneling:  col = {255, 145, 35, 255}; break;
                    case EnemyKind::Elite:     col = {190, 70, 245, 255}; break;
                    case EnemyKind::MiniBoss:  col = {230, 55, 120, 255}; break;
                    case EnemyKind::StageBoss: col = {235, 38, 38, 255}; break;
                }
            }
            if (e.bossShieldTimer > 0.0f) col = {120, 225, 255, 255};
            if (e.marked) col = {255, 240, 80, 255};
            if (e.flashTimer > 0.0f) col = {255, 255, 255, 255};
            float r = e.radius;
            float pop = (e.flashTimer > 0.0f) ? 1.14f : 1.0f;
            float bob = std::fabs(std::sin(qTime * 9.0f + static_cast<float>(idx) * 1.37f)) * (r * 0.14f);
            float eRoll = std::sin(qTime * 9.0f + static_cast<float>(idx) * 1.37f) * 7.5f;
            float eYaw = std::atan2(pPos.x - e.pos.x, pPos.z - e.pos.z) * 57.29578f;
            if (e.kind == EnemyKind::StageBoss) {
                AssetSlot bSlot = (e.bossType == BossArchetype::Anubis) ? AssetSlot::BossAnubis
                                : (e.bossType == BossArchetype::BarkVader) ? AssetSlot::BossBarkVader
                                : AssetSlot::BossChadbark;
                int bIdx = static_cast<int>(bSlot);
                if (meshes_[bIdx].loaded) {
                    // Cleanly unbind outer batch state, draw archetype mesh, then restore outer state
                    if (vbo != 0) glBindBuffer(GL_ARRAY_BUFFER, 0);
                    if (tex != 0) { glDisableClientState(GL_TEXTURE_COORD_ARRAY); glDisable(GL_TEXTURE_2D); }
                    glDisableClientState(GL_NORMAL_ARRAY);
                    glDisableClientState(GL_VERTEX_ARRAY);
                    drawMeshOrBox(meshes_[bIdx], meshVbos_[bIdx], texIds_[bIdx],
                                  e.pos + Vec3{0.0f, r * pop + bob, 0.0f},
                                  {r * 0.8f * pop, r * pop, r * 0.8f * pop},
                                  col, eYaw, eRoll);
                    if (tex != 0) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, tex); }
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
                    continue;
                }
            }
            drawMeshBound(mesh, vbo, tex, e.pos + Vec3{0.0f, r * pop + bob, 0.0f}, {r * 0.8f * pop, r * pop, r * 0.8f * pop}, col, eYaw, eRoll);
        }

        if (vbo != 0) glBindBuffer(GL_ARRAY_BUFFER, 0);
        if (tex != 0) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        if (tex != 0) glDisable(GL_TEXTURE_2D);
    }

    const Projectile* pr = sim.projectiles();
    for (int i = 0; i < MAX_PROJECTILES; ++i) {
        if (!pr[i].active) continue;
        if ((pr[i].pos - pPos).lengthSqXZ() > cullSq) continue;
        if (isBehindCamera(pr[i].pos, 1.5f)) continue;
        float r = pr[i].radius * 0.48f;
        pushBox(boxBatch_, pr[i].pos, {r, r, r}, pr[i].color);
    }

    const XpOrb* orbs = sim.xpOrbs();
    for (int i = 0; i < MAX_XP_ORBS; ++i) {
        if (!orbs[i].active) continue;
        if ((orbs[i].pos - pPos).lengthSqXZ() > cullSq) continue;
        if (isBehindCamera(orbs[i].pos, 0.6f)) continue;
        Color4 col = orbs[i].isGold ? COL_ACCENT_GOLD : COL_XP;
        pushBox(boxBatch_, orbs[i].pos + Vec3{0.0f, 0.4f, 0.0f}, {0.22f, 0.28f, 0.22f}, col);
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
            case PowerUpKind::Overcharge: col = COL_ACCENT_GOLD; break;
            case PowerUpKind::Nuke:       col = {255, 85, 65, 255}; break;
            default: break;
        }
        pushBox(boxBatch_, pws[i].pos + Vec3{0.0f, 0.48f, 0.0f}, {0.42f, 0.42f, 0.42f}, col);
    }

    glDisable(GL_LIGHTING);
    glDisable(GL_NORMALIZE);
    flushBoxes(boxBatch_);
    if (!shadowBatch_.empty() || !domeBatch_.empty()) {
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        if (!shadowBatch_.empty()) flushBoxes(shadowBatch_);
        if (!domeBatch_.empty()) flushBoxes(domeBatch_);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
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

void RendererGL::drawTri2D(float x0, float y0, float x1, float y1, float x2, float y2, Color4 col) {
    batch2D_.push_back({x0, y0, col.r, col.g, col.b, col.a});
    batch2D_.push_back({x1, y1, col.r, col.g, col.b, col.a});
    batch2D_.push_back({x2, y2, col.r, col.g, col.b, col.a});
}

void RendererGL::drawCircle2D(float cx, float cy, float r, int segs, Color4 col) {
    for (int i = 0; i < segs; ++i) {
        float a0 = (static_cast<float>(i) / segs) * (kPi * 2.0f);
        float a1 = (static_cast<float>(i + 1) / segs) * (kPi * 2.0f);
        drawTri2D(cx, cy, cx + std::cos(a0) * r, cy + std::sin(a0) * r, cx + std::cos(a1) * r, cy + std::sin(a1) * r, col);
    }
}

void RendererGL::drawRing2D(float cx, float cy, float rInner, float rOuter, int segs, Color4 col) {
    for (int i = 0; i < segs; ++i) {
        float a0 = (static_cast<float>(i) / segs) * (kPi * 2.0f);
        float a1 = (static_cast<float>(i + 1) / segs) * (kPi * 2.0f);
        float c0 = std::cos(a0), s0 = std::sin(a0);
        float c1 = std::cos(a1), s1 = std::sin(a1);
        drawTri2D(cx + c0 * rInner, cy + s0 * rInner, cx + c0 * rOuter, cy + s0 * rOuter, cx + c1 * rOuter, cy + s1 * rOuter, col);
        drawTri2D(cx + c0 * rInner, cy + s0 * rInner, cx + c1 * rOuter, cy + s1 * rOuter, cx + c1 * rInner, cy + s1 * rInner, col);
    }
}

void RendererGL::drawTexturedQuad2D(unsigned int texId, float x, float y, float w, float h, Color4 tint) {
    if (texId == 0) return;
    flush2D();

    struct TexVert2D { float x, y, u, v; };
    TexVert2D verts[6] = {
        {x,     y,     0.0f, 0.0f},
        {x + w, y,     1.0f, 0.0f},
        {x + w, y + h, 1.0f, 1.0f},
        {x,     y,     0.0f, 0.0f},
        {x + w, y + h, 1.0f, 1.0f},
        {x,     y + h, 0.0f, 1.0f}
    };
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texId);
    glColor4ub(tint.r, tint.g, tint.b, tint.a);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(TexVert2D), &verts[0].x);
    glTexCoordPointer(2, GL_FLOAT, sizeof(TexVert2D), &verts[0].u);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

void RendererGL::drawPanel(float x, float y, float w, float h, Color4 fill, Color4 border, float borderPx) {
    drawQuad2D(x - borderPx, y - borderPx, w + borderPx * 2.0f, h + borderPx * 2.0f, border);
    drawQuad2D(x, y, w, h, fill);
}

void RendererGL::drawBevelPanel(float x, float y, float w, float h, Color4 fill, Color4 outerBorder, Color4 innerBorder) {
    drawQuad2D(x - 3.0f, y - 3.0f, w + 6.0f, h + 6.0f, outerBorder);
    drawQuad2D(x - 1.5f, y - 1.5f, w + 3.0f, h + 3.0f, innerBorder);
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

void RendererGL::drawTextOutlined(float x, float y, float scale, const char* text, Color4 col, Color4 outline) {
    if (!text) return;
    float d = std::max(1.0f, scale * 0.72f);
    drawText(x + d, y + d, scale, text, outline);
    drawText(x, y, scale, text, col);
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

void RendererGL::drawInventoryPanel(const GameSim& sim, float x, float y, float w, float h) {
    drawBevelPanel(x, y, w, h, COL_PANEL, COL_BORDER_OUTER, COL_BORDER_INNER);
    drawTextOutlined(x + 12.0f, y + 10.0f, 1.7f, "INVENTORY", COL_TEXT_WHITE);

    // Weapons section
    drawText(x + 12.0f, y + 36.0f, 1.25f, "WEAPONS", COL_TEXT_MUTED);
    for (int i = 0; i < MAX_EQUIP_WEAPONS; ++i) {
        float sx = x + 12.0f + i * 44.0f;
        float sy = y + 54.0f;
        const EquippedWeapon& we = sim.player().weapons[i];
        drawBevelPanel(sx, sy, 38.0f, 38.0f, COL_PANEL_DARK, COL_BORDER_OUTER, we.active ? COL_ACCENT_GOLD : COL_BORDER_MUTED);
        if (we.active) {
            unsigned int tex = weaponIconTexIds_[static_cast<int>(we.id)];
            if (tex != 0) {
                drawTexturedQuad2D(tex, sx + 2.0f, sy + 2.0f, 34.0f, 34.0f, {255, 255, 255, 255});
            } else {
                char tag[4];
                shortTag(kWeapons[static_cast<int>(we.id)].name, tag);
                drawText(sx + 5.0f, sy + 10.0f, 1.35f, tag, COL_ACCENT_GOLD);
            }
            char lb[16];
            std::snprintf(lb, sizeof(lb), "L%d", we.level);
            drawTextOutlined(sx + 10.0f, sy + 26.0f, 1.0f, lb, COL_TEXT_WHITE);
        }
    }

    // Tomes section
    drawText(x + 12.0f, y + 106.0f, 1.25f, "TOMES", COL_TEXT_MUTED);
    for (int i = 0; i < 4; ++i) {
        float sx = x + 12.0f + i * 44.0f;
        float sy = y + 124.0f;
        const EquippedTome& tm = sim.player().tomes[i];
        drawBevelPanel(sx, sy, 38.0f, 38.0f, COL_PANEL_DARK, COL_BORDER_OUTER, tm.active ? COL_XP : COL_BORDER_MUTED);
        if (tm.active) {
            unsigned int tex = tomeIconTexIds_[static_cast<int>(tm.id)];
            if (tex != 0) {
                drawTexturedQuad2D(tex, sx + 2.0f, sy + 2.0f, 34.0f, 34.0f, {255, 255, 255, 255});
            } else {
                char tag[4];
                shortTag(kTomes[static_cast<int>(tm.id)].name, tag);
                drawText(sx + 5.0f, sy + 10.0f, 1.35f, tag, COL_XP);
            }
            char lb[16];
            std::snprintf(lb, sizeof(lb), "L%d", tm.level);
            drawTextOutlined(sx + 10.0f, sy + 26.0f, 1.0f, lb, COL_TEXT_WHITE);
        }
    }

    // Items grid
    drawText(x + 12.0f, y + 178.0f, 1.25f, "ITEMS", COL_TEXT_MUTED);
    int slot = 0;
    for (int it = 0; it < static_cast<int>(ItemId::COUNT) && slot < 12; ++it) {
        uint8_t cnt = sim.player().items[it];
        if (cnt == 0) continue;
        float sx = x + 12.0f + (slot % 4) * 44.0f;
        float sy = y + 196.0f + (slot / 4) * 44.0f;
        Color4 rcol = rarityColor(kItems[it].rarity);
        drawBevelPanel(sx, sy, 38.0f, 38.0f, COL_PANEL_DARK, COL_BORDER_OUTER, rcol);
        unsigned int tex = itemIconTexIds_[it];
        if (tex != 0) {
            drawTexturedQuad2D(tex, sx + 2.0f, sy + 2.0f, 34.0f, 34.0f, {255, 255, 255, 255});
        } else {
            char tag[4];
            shortTag(kItems[it].name, tag);
            drawText(sx + 5.0f, sy + 10.0f, 1.3f, tag, rcol);
        }
        char cb[16];
        std::snprintf(cb, sizeof(cb), "X%d", cnt);
        drawTextOutlined(sx + 12.0f, sy + 26.0f, 0.95f, cb, COL_TEXT_WHITE);
        slot++;
    }
}

void RendererGL::drawStatsPanel(const GameSim& sim, float x, float y, float w, float h) {
    char buf[48];
    const PlayerStats& st = sim.player().stats;
    drawBevelPanel(x, y, w, h, COL_PANEL, COL_BORDER_OUTER, COL_BORDER_INNER);
    drawTextOutlined(x + 12.0f, y + 10.0f, 1.7f, "STATS", COL_TEXT_WHITE);

    struct StatRow { const char* label; float val; const char* fmt; Color4 col; };
    StatRow rows[] = {
        {"MAX HP",   st.maxHp,                                  "%.0f",   COL_TEXT_WHITE},
        {"HP REGEN", st.hpRegenPerMin,                          "%.1f",   COL_SHRINE},
        {"SHIELD",   st.maxShield,                              "%.0f",   COL_SHIELD},
        {"ARMOR",    std::min(0.80f, st.armor) * 100.0f,        "%.0f%%", COL_TEXT_WHITE},
        {"EVASION",  std::min(0.75f, st.evasion) * 100.0f,      "%.0f%%", COL_TEXT_WHITE},
        {"LIFESTEL", st.lifesteal * 100.0f,                     "%.0f%%", COL_HP},
        {"THORNS",   st.thorns,                                 "%.0f",   COL_TEXT_WHITE},
        {"DAMAGE",   sim.computeEffectiveDamageMult(),          "%.2fX",  COL_ACCENT_GOLD},
        {"CRIT %",   st.critChance * 100.0f,                    "%.0f%%", COL_ACCENT_GOLD},
        {"CRIT DMG", st.critDamageMult,                         "%.2fX",  COL_TEXT_WHITE},
        {"ATK SPD",  st.attackSpeedMult,                        "%.2fX",  COL_TEXT_WHITE},
        {"PROJ+",    st.projCountBonus,                         "%.1f",   COL_XP},
        {"SIZE",     st.sizeMult,                               "%.2fX",  COL_TEXT_WHITE},
        {"SPEED",    st.moveSpeed,                              "%.1f",   COL_TEXT_WHITE},
        {"JUMPS",    static_cast<float>(st.extraJumps),         "%.0f",   COL_TEXT_WHITE},
        {"PICKUP",   st.pickupRange,                            "%.1fM",  COL_XP},
        {"LUCK",     st.luck * 100.0f,                          "+%.0f%%",COL_SHRINE},
        {"GOLD",     st.goldMult,                               "%.2fX",  COL_ACCENT_GOLD},
        {"SILVER",   st.silverMult,                             "%.2fX",  COL_TEXT_MUTED},
        {"DIFF",     st.difficulty * 100.0f,                    "+%.0f%%",COL_PORTAL}
    };

    float ry = y + 36.0f;
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
        drawText(x + 12.0f, ry, 1.15f, rows[i].label, COL_TEXT_MUTED);
        std::snprintf(buf, sizeof(buf), rows[i].fmt, rows[i].val);
        drawText(x + w - 72.0f, ry, 1.15f, buf, rows[i].col);
        ry += 16.5f;
    }
}

void RendererGL::drawMinimap(const GameSim& sim) {
    bool full = sim.showFullMap();
    if (full) {
        drawStatsPanel(sim, 128.0f, 76.0f, 224.0f, 386.0f);
        drawBevelPanel(380.0f, 76.0f, 386.0f, 386.0f, {10, 14, 16, 228}, COL_BORDER_OUTER, COL_BORDER_INNER);

        float size = 366.0f;
        float cx = 380.0f + 193.0f;
        float cy = 76.0f + 193.0f;
        float scale = size / (ARENA_HALF_SIZE * 2.0f);

        const Structure* s = sim.structures();
        for (int i = 0; i < MAX_STRUCTURES; ++i) {
            if (!s[i].active || s[i].completed) continue;
            float sx = cx + s[i].pos.x * scale;
            float sy = cy + s[i].pos.z * scale;
            Color4 col = COL_SHRINE;
            float sz = 6.0f;
            if (s[i].kind == StructureKind::GoldenChargeShrine) { col = COL_SHRINE_GOLD; sz = 7.0f; }
            else if (s[i].kind == StructureKind::Chest) col = COL_ACCENT_GOLD;
            else if (s[i].kind == StructureKind::Pot || s[i].kind == StructureKind::SilverPot) { col = {230, 235, 238, 210}; sz = 3.5f; }
            else if (s[i].kind == StructureKind::BossPortal) { col = COL_PORTAL; sz = 8.5f; }
            drawQuad2D(sx - sz * 0.5f, sy - sz * 0.5f, sz, sz, col);
        }

        const Enemy* en = sim.enemies();
        int endIdx = sim.maxActiveEnemyIdx() + 1;
        for (int i = 0; i < endIdx; ++i) {
            if (!en[i].active || en[i].kind != EnemyKind::StageBoss) continue;
            drawQuad2D(cx + en[i].pos.x * scale - 4.0f, cy + en[i].pos.z * scale - 4.0f, 8.0f, 8.0f, COL_PORTAL);
        }
        drawCircle2D(cx + sim.player().pos.x * scale, cy + sim.player().pos.z * scale, 4.5f, 10, COL_XP);
        return;
    }

    // Authentic Megabonk top-right circular radar minimap (matching 00:12 - 19:40!)
    float radius = 58.0f;
    float cx = kScreenW - radius - 18.0f;
    float cy = 44.0f + radius;

    // Gold chest cost icon + x30 and big LVL X above minimap
    char buf[32];
    drawCircle2D(cx - 56.0f, 25.0f, 6.0f, 10, COL_ACCENT_GOLD);
    std::snprintf(buf, sizeof(buf), "X%d", sim.player().chestCost);
    drawTextOutlined(cx - 46.0f, 20.0f, 1.45f, buf, COL_ACCENT_GOLD);
    std::snprintf(buf, sizeof(buf), "LVL %d", sim.player().level);
    drawTextOutlined(cx + 2.0f, 18.0f, 1.7f, buf, COL_TEXT_WHITE);

    // Circular radar background & beveled ring
    drawCircle2D(cx, cy, radius + 3.0f, 24, COL_BORDER_OUTER);
    drawCircle2D(cx, cy, radius, 24, {10, 14, 16, 210});
    drawRing2D(cx, cy, radius - 2.0f, radius + 1.0f, 24, COL_BORDER_INNER);

    float scale = (radius * 0.90f) / ARENA_HALF_SIZE;

    const Structure* s = sim.structures();
    for (int i = 0; i < MAX_STRUCTURES; ++i) {
        if (!s[i].active || s[i].completed) continue;
        float dx = s[i].pos.x * scale;
        float dy = s[i].pos.z * scale;
        if (dx * dx + dy * dy > (radius - 6.0f) * (radius - 6.0f)) continue;
        Color4 col = COL_XP; // Blue charge shrine matching Megabonk minimap
        float sz = 4.0f;
        if (s[i].kind == StructureKind::GoldenChargeShrine) { col = COL_SHRINE_GOLD; sz = 5.0f; }
        else if (s[i].kind == StructureKind::Chest) col = COL_ACCENT_GOLD;
        else if (s[i].kind == StructureKind::Pot || s[i].kind == StructureKind::SilverPot) { col = {230, 235, 238, 185}; sz = 2.5f; }
        else if (s[i].kind == StructureKind::BossPortal) { col = COL_PORTAL; sz = 6.5f; }
        else if (s[i].kind == StructureKind::BossCurseShrine) { col = {255, 130, 40, 255}; sz = 5.0f; }
        drawQuad2D(cx + dx - sz * 0.5f, cy + dy - sz * 0.5f, sz, sz, col);
    }

    // Distant enemy radar blips (capped lightly for Vita performance)
    const Enemy* en = sim.enemies();
    int endIdx = sim.maxActiveEnemyIdx() + 1;
    for (int i = 0; i < endIdx; ++i) {
        if (!en[i].active) continue;
        float dx = en[i].pos.x * scale;
        float dy = en[i].pos.z * scale;
        if (dx * dx + dy * dy > (radius - 5.0f) * (radius - 5.0f)) continue;
        if (en[i].kind == EnemyKind::StageBoss) {
            drawQuad2D(cx + dx - 3.5f, cy + dy - 3.5f, 7.0f, 7.0f, COL_PORTAL);
        } else if ((i & 7) == 0) {
            drawQuad2D(cx + dx - 1.0f, cy + dy - 1.0f, 2.0f, 2.0f, {220, 226, 228, 150});
        }
    }

    // Player dot
    float px = sim.player().pos.x * scale;
    float py = sim.player().pos.z * scale;
    drawCircle2D(cx + px, cy + py, 3.2f, 8, COL_XP);

    // Compass labels (N / E / S / W)
    drawTextOutlined(cx - 3.0f, cy - radius - 2.0f, 1.05f, "N", COL_TEXT_WHITE);
    drawTextOutlined(cx - 3.0f, cy + radius - 6.0f, 1.05f, "S", COL_TEXT_MUTED);
    drawTextOutlined(cx + radius - 5.0f, cy - 3.0f, 1.05f, "E", COL_TEXT_MUTED);
    drawTextOutlined(cx - radius - 1.0f, cy - 3.0f, 1.05f, "W", COL_TEXT_MUTED);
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
    glEnable(GL_BLEND);

    batch2D_.clear();
    char buf[96];

    // 1. Title Screen — exact Megabonk layout over live bright 3D forest (01:27)
    if (sim.mode() == GameMode::Title) {
        if (logoTexId_ != 0) {
            drawTexturedQuad2D(logoTexId_, 290.0f, 44.0f, 380.0f, 110.0f, {255, 255, 255, 255});
        } else {
            drawTextOutlined(262.0f, 64.0f, 6.2f, "OPENBONK", COL_TEXT_WHITE, COL_OUTLINE_DARK);
            drawTextOutlined(298.0f, 118.0f, 1.65f, "NO, YOU CANT SPEEDRUN THIS GAME", COL_ACCENT_GOLD, COL_OUTLINE_DARK);
        }

        // Center primary buttons (PLAY / UNLOCKS)
        static const char* kMenuLabels[6] = {"PLAY", "CHARACTERS", "UNLOCKS", "SHOP", "SETTINGS", "EXIT"};
        int selMenu = sim.selectedMenuIndex();

        // Center PLAY (index 0) and UNLOCKS (index 2)
        bool playSel = (selMenu == 0);
        drawBevelPanel(386.0f, 224.0f, 188.0f, 48.0f, playSel ? COL_PANEL_HOVER : COL_PANEL,
                       COL_BORDER_OUTER, playSel ? COL_ACCENT_GOLD : COL_BORDER_INNER);
        drawTextOutlined(444.0f, 238.0f, 2.8f, "PLAY", playSel ? COL_ACCENT_GOLD : COL_TEXT_WHITE);

        bool unlSel = (selMenu == 2);
        drawBevelPanel(386.0f, 286.0f, 188.0f, 48.0f, unlSel ? COL_PANEL_HOVER : COL_PANEL,
                       COL_BORDER_OUTER, unlSel ? COL_ACCENT_GOLD : COL_BORDER_INNER);
        drawTextOutlined(422.0f, 300.0f, 2.5f, "UNLOCKS", unlSel ? COL_ACCENT_GOLD : COL_TEXT_WHITE);
        drawQuad2D(552.0f, 279.0f, 18.0f, 22.0f, COL_ACCENT_GOLD);
        drawText(558.0f, 283.0f, 1.8f, "!", COL_BORDER_OUTER);

        // Left vertical secondary stack (matching 01:27 side buttons)
        const int sideIdx[4] = {1, 3, 4, 5};
        for (int s = 0; s < 4; ++s) {
            int idx = sideIdx[s];
            bool sel = (idx == selMenu);
            float by = 290.0f + s * 46.0f;
            drawBevelPanel(28.0f, by, 174.0f, 36.0f, sel ? COL_PANEL_HOVER : COL_PANEL,
                           COL_BORDER_OUTER, sel ? COL_ACCENT_GOLD : COL_BORDER_INNER);
            drawTextOutlined(48.0f, by + 11.0f, 1.65f, kMenuLabels[idx], sel ? COL_ACCENT_GOLD : COL_TEXT_WHITE);
        }

        // Top-right Silver coin readout
        drawCircle2D(868.0f, 24.0f, 7.0f, 10, {210, 222, 228, 255});
        std::snprintf(buf, sizeof(buf), "%u", sim.profile().silver);
        drawTextOutlined(882.0f, 18.0f, 1.8f, buf, COL_TEXT_WHITE);

        // Bottom-right version stamp
        drawTextOutlined(846.0f, 520.0f, 1.25f, "VITA V1.0", COL_TEXT_MUTED);
        drawTextOutlined(28.0f, 520.0f, 1.1f, "ASSETS: UX0:/DATA/OPENBONK/ASSETS", COL_TEXT_MUTED);

        flush2D();
        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        return;
    }

    // 2. Character Select (beveled roster grid on left + live 3D preview center + detail card right)
    if (sim.mode() == GameMode::CharSelect) {
        int sel = sim.selectedCharIndex();
        const CharacterDef& cd = kCharacters[sel];
        drawQuad2D(0, 0, kScreenW, kScreenH, {6, 10, 12, 130});

        drawBevelPanel(24.0f, 20.0f, 342.0f, 446.0f, COL_PANEL, COL_BORDER_OUTER, COL_BORDER_INNER);
        drawTextOutlined(38.0f, 32.0f, 2.2f, "CHARACTERS", COL_TEXT_WHITE);

        for (int i = 0; i < static_cast<int>(CharId::COUNT); ++i) {
            int col = i % 4;
            int row = i / 4;
            float gx = 36.0f + col * 80.0f;
            float gy = 64.0f + row * 64.0f;
            bool isSel = (i == sel);
            bool unlocked = sim.isCharacterUnlocked(static_cast<CharId>(i));
            drawBevelPanel(gx, gy, 72.0f, 58.0f,
                           unlocked ? COL_PANEL_DARK : Color4{12, 14, 16, 235},
                           COL_BORDER_OUTER,
                           isSel ? COL_ACCENT_GOLD : (unlocked ? COL_BORDER_INNER : COL_BORDER_MUTED));
            drawQuad2D(gx + 3.0f, gy + 3.0f, 66.0f, 6.0f, unlocked ? kCharacters[i].color : Color4{92, 42, 46, 220});
            if (charPortraitTexIds_[i] != 0 && unlocked) {
                drawTexturedQuad2D(charPortraitTexIds_[i], gx + 14.0f, gy + 10.0f, 44.0f, 44.0f, {255, 255, 255, 255});
            } else {
                char tag[4];
                shortTag(kCharacters[i].name, tag);
                drawTextOutlined(gx + 14.0f, gy + 28.0f, 1.95f, tag, unlocked ? COL_TEXT_WHITE : Color4{96, 102, 108, 220});
            }
        }

        // Right detail card matching Map/Character Select card (00:00 / 01:40)
        drawBevelPanel(602.0f, 20.0f, 334.0f, 446.0f, COL_PANEL, COL_BORDER_OUTER, COL_BORDER_INNER);
        drawQuad2D(602.0f, 20.0f, 334.0f, 10.0f, cd.color);
        drawTextOutlined(620.0f, 44.0f, 2.5f, cd.name, cd.color);
        std::snprintf(buf, sizeof(buf), "HP %d    SPD %.1f", static_cast<int>(cd.baseHp), cd.baseSpeed);
        drawText(620.0f, 84.0f, 1.55f, buf, COL_TEXT_WHITE);
        std::snprintf(buf, sizeof(buf), "WEAPON: %s", kWeapons[static_cast<int>(cd.startWeapon)].name);
        drawText(620.0f, 114.0f, 1.45f, buf, COL_ACCENT_GOLD);
        drawText(620.0f, 152.0f, 1.35f, cd.passiveDesc, {178, 218, 240, 255});

        CharId selId = static_cast<CharId>(sel);
        if (!sim.isCharacterUnlocked(selId)) {
            std::snprintf(buf, sizeof(buf), "COST %d SILV | %d KILLS", cd.silverCost, cd.reqKills);
            drawText(620.0f, 272.0f, 1.35f, buf, {255, 128, 118, 255});
            std::snprintf(buf, sizeof(buf), "SHRINES REQ: %d", cd.reqShrines);
            drawText(620.0f, 294.0f, 1.35f, buf, {255, 128, 118, 255});
            drawBevelPanel(620.0f, 326.0f, 298.0f, 42.0f,
                           sim.canUnlockCharacter(selId) ? Color4{36, 98, 146, 245} : COL_PANEL_DARK,
                           COL_BORDER_OUTER, sim.canUnlockCharacter(selId) ? COL_XP : COL_BORDER_MUTED);
            drawTextOutlined(668.0f, 339.0f, 1.75f, sim.canUnlockCharacter(selId) ? "SQ: BUY UNLOCK" : "LOCKED", COL_TEXT_WHITE);
        } else {
            drawBevelPanel(620.0f, 326.0f, 298.0f, 44.0f, {136, 86, 36, 240}, COL_BORDER_OUTER, COL_ACCENT_WARN);
            drawTextOutlined(692.0f, 340.0f, 2.0f, "CONFIRM (X)", COL_TEXT_WHITE);
        }

        std::snprintf(buf, sizeof(buf), "SILVER %u  BEST %u", sim.profile().silver, sim.profile().bestScore);
        drawText(620.0f, 422.0f, 1.35f, buf, COL_ACCENT_GOLD);

        drawTextOutlined(262.0f, 496.0f, 1.65f, "D-PAD: SELECT   SQ: UNLOCK   X: PLAY   O: BACK", COL_TEXT_WHITE);
        flush2D();
        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        return;
    }

    // 3. In-Game HUD (exact Megabonk layout from 00:12 - 19:40)
    // Top edge full-width thin XP bar
    float xpFrac = std::clamp(sim.player().xp / std::max(1.0f, sim.player().xpToNext), 0.0f, 1.0f);
    drawQuad2D(0, 0, kScreenW, 10, COL_PANEL_DARK);
    drawQuad2D(0, 0, kScreenW * xpFrac, 10, COL_XP);

    // Top-left mini stat strip (elapsed, silver, gold, kills)
    int elapsedSec = std::max(0, static_cast<int>(STAGE_DURATION - sim.stageTimer()));
    std::snprintf(buf, sizeof(buf), "%d:%02d", elapsedSec / 60, elapsedSec % 60);
    drawTextOutlined(16, 18, 1.3f, buf, COL_TEXT_WHITE);
    drawCircle2D(76, 22, 4.5f, 8, {205, 220, 226, 255});
    std::snprintf(buf, sizeof(buf), "%d", sim.player().silver);
    drawTextOutlined(85, 18, 1.3f, buf, COL_TEXT_WHITE);
    drawCircle2D(130, 22, 4.5f, 8, COL_ACCENT_GOLD);
    std::snprintf(buf, sizeof(buf), "%d", sim.player().gold);
    drawTextOutlined(139, 18, 1.3f, buf, COL_ACCENT_GOLD);
    std::snprintf(buf, sizeof(buf), "K %d", sim.player().kills);
    drawTextOutlined(186, 18, 1.3f, buf, COL_TEXT_WHITE);

    // Top-left HP bar (wide red bar with centered HP/MAX) + Shield strip above
    if (sim.player().stats.maxShield > 0.0f) {
        float shFrac = std::clamp(sim.player().stats.shield / std::max(1.0f, sim.player().stats.maxShield), 0.0f, 1.0f);
        drawBevelPanel(16, 36, 220, 8, COL_PANEL_DARK, COL_BORDER_OUTER, COL_BORDER_MUTED);
        drawQuad2D(16, 36, 220.0f * shFrac, 8, COL_SHIELD);
    }
    float hpFrac = std::clamp(sim.player().stats.hp / std::max(1.0f, sim.player().stats.maxHp), 0.0f, 1.0f);
    drawBevelPanel(16, 48, 220, 22, COL_PANEL_DARK, COL_BORDER_OUTER, COL_BORDER_MUTED);
    drawQuad2D(16, 48, 220.0f * hpFrac, 22, COL_HP);
    std::snprintf(buf, sizeof(buf), "%d / %d", static_cast<int>(sim.player().stats.hp), static_cast<int>(sim.player().stats.maxHp));
    drawTextOutlined(86, 54, 1.45f, buf, COL_TEXT_WHITE);

    // Character Portrait + LVL badge directly below HP bar
    int curCharIdx = static_cast<int>(sim.player().charId);
    drawBevelPanel(16, 76, 42, 42, COL_PANEL_DARK, COL_BORDER_OUTER, COL_BORDER_INNER);
    if (charPortraitTexIds_[curCharIdx] != 0) {
        drawTexturedQuad2D(charPortraitTexIds_[curCharIdx], 18, 78, 38, 38, {255, 255, 255, 255});
    } else {
        drawQuad2D(18, 78, 38, 38, kCharacters[curCharIdx].color);
        char tag[4];
        shortTag(kCharacters[curCharIdx].name, tag);
        drawTextOutlined(22, 92, 1.35f, tag, COL_TEXT_WHITE);
    }
    std::snprintf(buf, sizeof(buf), "LVL %d", sim.player().level);
    drawTextOutlined(16, 124, 1.1f, buf, COL_TEXT_WHITE);

    // Vertical equipped weapons & tomes stack directly below portrait
    float slotY = 140.0f;
    for (int i = 0; i < MAX_EQUIP_WEAPONS; ++i) {
        const EquippedWeapon& w = sim.player().weapons[i];
        if (!w.active) continue;
        drawBevelPanel(16, slotY, 34, 34, COL_PANEL_DARK, COL_BORDER_OUTER, COL_ACCENT_GOLD);
        unsigned int tex = weaponIconTexIds_[static_cast<int>(w.id)];
        if (tex != 0) {
            drawTexturedQuad2D(tex, 18, slotY + 2, 30, 30, {255, 255, 255, 255});
        } else {
            char tag[4];
            shortTag(kWeapons[static_cast<int>(w.id)].name, tag);
            drawText(19, slotY + 12, 1.1f, tag, COL_ACCENT_GOLD);
        }
        std::snprintf(buf, sizeof(buf), "LVL %d", w.level);
        drawTextOutlined(56, slotY + 12, 1.1f, buf, COL_TEXT_WHITE);
        slotY += 40.0f;
    }
    for (int i = 0; i < 4; ++i) {
        const EquippedTome& t = sim.player().tomes[i];
        if (!t.active) continue;
        drawBevelPanel(16, slotY, 34, 34, COL_PANEL_DARK, COL_BORDER_OUTER, COL_XP);
        unsigned int tex = tomeIconTexIds_[static_cast<int>(t.id)];
        if (tex != 0) {
            drawTexturedQuad2D(tex, 18, slotY + 2, 30, 30, {255, 255, 255, 255});
        } else {
            char tag[4];
            shortTag(kTomes[static_cast<int>(t.id)].name, tag);
            drawText(19, slotY + 12, 1.1f, tag, COL_XP);
        }
        std::snprintf(buf, sizeof(buf), "LVL %d", t.level);
        drawTextOutlined(56, slotY + 12, 1.1f, buf, COL_TEXT_WHITE);
        slotY += 40.0f;
    }

    // Objective checkbox strip
    drawQuad2D(14, slotY + 4, 188, 22, {12, 16, 18, 180});
    drawPanel(18, slotY + 9, 10, 10, {20, 26, 28, 240}, COL_TEXT_WHITE, 1.0f);
    drawTextOutlined(34, slotY + 10, 1.1f, sim.finalSwarm() ? "ENTER THE PORTAL!" : "FIND THE BOSS PORTAL", COL_TEXT_WHITE);

    // Top-center large outlined countdown timer
    int secLeft = std::max(0, static_cast<int>(sim.stageTimer()));
    std::snprintf(buf, sizeof(buf), "%d:%02d", secLeft / 60, secLeft % 60);
    drawTextOutlined(440, 18, 3.0f, sim.finalSwarm() ? "SWARM!" : buf,
                     sim.finalSwarm() ? COL_PORTAL : COL_TEXT_WHITE);

    // Stage Intro Banner (first 4 seconds, matching 00:12 & 16:00!)
    if (sim.mode() == GameMode::Playing && sim.stageTimer() > STAGE_DURATION - 4.0f) {
        drawTextOutlined(336, 98, 2.5f, stageBannerName(sim.stage()), COL_TEXT_WHITE);
        drawTextOutlined(416, 128, 1.5f, "TIME TO COOK", COL_TEXT_MUTED);
    }

    // Boss HP Bars (up to 6 stacked, name ABOVE bar, HP/MAX inside!)
    int bars = 0;
    const Enemy* en = sim.enemies();
    int endIdx = sim.maxActiveEnemyIdx() + 1;
    for (int i = 0; i < endIdx && bars < MAX_BOSS_BARS; ++i) {
        if (!en[i].active || en[i].kind != EnemyKind::StageBoss) continue;
        float frac = std::clamp(en[i].hp / std::max(1.0f, en[i].maxHp), 0.0f, 1.0f);
        float by = 72.0f + bars * 36.0f;
        const char* bLabel = (en[i].bossShieldTimer > 0.0f) ? "SHIELDED" : bossName(en[i].bossType);
        drawTextOutlined(442.0f, by - 14.0f, 1.5f, bLabel, (en[i].bossShieldTimer > 0.0f) ? COL_SHIELD : COL_TEXT_WHITE);
        drawBevelPanel(250.0f, by, 460.0f, 16.0f, COL_PANEL_DARK, COL_BORDER_OUTER, COL_BORDER_MUTED);
        drawQuad2D(250.0f, by, 460.0f * frac, 16.0f, COL_HP);
        std::snprintf(buf, sizeof(buf), "%d / %d", static_cast<int>(en[i].hp), static_cast<int>(en[i].maxHp));
        drawTextOutlined(436.0f, by + 3.0f, 1.15f, buf, COL_TEXT_WHITE);
        bars++;
    }

    // World-space player HP bar + '!' indicators over nearby interactables (00:12 - 18:20)
    if (sim.mode() == GameMode::Playing) {
        float sx = 0.0f, sy = 0.0f;
        if (projectWorldToScreen(sim.player().pos + Vec3{0.0f, -0.35f, 0.0f}, sx, sy)) {
            drawQuad2D(sx - 26.0f, sy + 4.0f, 52.0f, 7.0f, COL_BORDER_OUTER);
            drawQuad2D(sx - 25.0f, sy + 5.0f, 50.0f * hpFrac, 5.0f, COL_HP);
        }
        const Structure* st = sim.structures();
        for (int i = 0; i < MAX_STRUCTURES; ++i) {
            if (!st[i].active || st[i].completed) continue;
            if (st[i].kind != StructureKind::ChargeShrine &&
                st[i].kind != StructureKind::GoldenChargeShrine &&
                st[i].kind != StructureKind::Chest) continue;
            if ((st[i].pos - sim.player().pos).lengthSqXZ() > 18.0f * 18.0f) continue;
            if (projectWorldToScreen(st[i].pos + Vec3{0.0f, 4.1f, 0.0f}, sx, sy)) {
                drawTextOutlined(sx - 4.0f, sy - 8.0f, 2.2f, "!", COL_TEXT_WHITE);
            }
        }
    }

    // Shrine charge progress bar & interact prompt
    if (sim.activeShrineCharge() > 0.0f) {
        Color4 sc = sim.activeShrineIsGold() ? COL_SHRINE_GOLD : COL_ACCENT_WARN;
        drawBevelPanel(330, 444, 300, 16, COL_PANEL_DARK, COL_BORDER_OUTER, sc);
        drawQuad2D(330, 444, 300.0f * sim.activeShrineCharge(), 16, sc);
        std::snprintf(buf, sizeof(buf), "%s %d%%", sim.activeShrineIsGold() ? "GOLDEN SHRINE" : "CHARGING SHRINE",
                      static_cast<int>(sim.activeShrineCharge() * 100.0f));
        drawTextOutlined(392, 426, 1.4f, buf, sc);
    }
    if (const char* prompt = sim.nearbyInteractPrompt()) {
        drawBevelPanel(340, 480, 280, 28, COL_PANEL, COL_BORDER_OUTER, COL_ACCENT_GOLD);
        drawTextOutlined(360, 488, 1.45f, prompt, COL_ACCENT_GOLD);
    }
    drawMinimap(sim);

    // 4. Level-Up / Shrine Upgrade Offers (exact 3-column Megabonk layout from 02:05!)
    if (sim.mode() == GameMode::LevelUp || sim.mode() == GameMode::ShrineOffer) {
        drawQuad2D(0, 0, kScreenW, kScreenH, COL_BG_DIM);
        drawInventoryPanel(sim, 16.0f, 76.0f, 204.0f, 386.0f);
        drawStatsPanel(sim, 740.0f, 76.0f, 204.0f, 386.0f);

        drawBevelPanel(238.0f, 76.0f, 484.0f, 386.0f, COL_PANEL, COL_BORDER_OUTER, COL_BORDER_INNER);
        drawTextOutlined(342.0f, 92.0f, 2.3f,
                         sim.mode() == GameMode::LevelUp ? "UPGRADE OFFERS" : "SHRINE OFFERS",
                         COL_TEXT_WHITE);

        const Offer* offs = sim.currentOffers();
        for (int i = 0; i < 3; ++i) {
            bool sel = (i == sim.selectedOfferIndex());
            float cy = 128.0f + i * 94.0f;
            Color4 rcol = rarityColor(offs[i].rarity);
            drawBevelPanel(254.0f, cy, 452.0f, 82.0f,
                           sel ? COL_PANEL_HOVER : COL_PANEL_DARK,
                           COL_BORDER_OUTER,
                           sel ? COL_ACCENT_GOLD : rcol);

            // Left square rarity-bordered icon
            drawBevelPanel(266.0f, cy + 12.0f, 58.0f, 58.0f, COL_PANEL, COL_BORDER_OUTER, rcol);
            unsigned int iconTex = 0;
            if (offs[i].isWeapon) iconTex = weaponIconTexIds_[static_cast<int>(offs[i].weaponId)];
            else if (offs[i].isTome) iconTex = tomeIconTexIds_[static_cast<int>(offs[i].tomeId)];
            else if (offs[i].isItem) iconTex = itemIconTexIds_[static_cast<int>(offs[i].itemId)];

            if (iconTex != 0) {
                drawTexturedQuad2D(iconTex, 268.0f, cy + 14.0f, 54.0f, 54.0f, {255, 255, 255, 255});
            } else {
                char tag[4];
                shortTag(offs[i].title, tag);
                drawTextOutlined(277.0f, cy + 34.0f, 2.0f, tag, rcol);
            }

            // Rarity label + Title + Level/Stat delta
            drawTextOutlined(336.0f, cy + 10.0f, 1.2f, rarityName(offs[i].rarity), rcol);
            drawTextOutlined(336.0f, cy + 28.0f, 1.9f, offs[i].title, COL_TEXT_WHITE);
            drawText(336.0f, cy + 54.0f, 1.25f, offs[i].desc, COL_TEXT_MUTED);
        }

        // Action row inside modal bottom (Reroll / Skip / Banish)
        drawBevelPanel(254.0f, 412.0f, 140.0f, 34.0f, COL_PANEL_DARK, COL_BORDER_OUTER,
                       sim.refreshCharges() > 0 ? COL_ACCENT_GOLD : COL_BORDER_MUTED);
        std::snprintf(buf, sizeof(buf), "SQ:REROLL(%d)", sim.refreshCharges());
        drawText(266.0f, 424.0f, 1.15f, buf, sim.refreshCharges() > 0 ? COL_ACCENT_GOLD : COL_TEXT_MUTED);

        drawBevelPanel(410.0f, 412.0f, 140.0f, 34.0f, COL_PANEL_DARK, COL_BORDER_OUTER,
                       sim.skipCharges() > 0 ? COL_XP : COL_BORDER_MUTED);
        std::snprintf(buf, sizeof(buf), "O:SKIP(%d)", sim.skipCharges());
        drawText(436.0f, 424.0f, 1.15f, buf, sim.skipCharges() > 0 ? COL_XP : COL_TEXT_MUTED);

        drawBevelPanel(566.0f, 412.0f, 140.0f, 34.0f, COL_PANEL_DARK, COL_BORDER_OUTER,
                       sim.banishCharges() > 0 ? COL_PORTAL : COL_BORDER_MUTED);
        std::snprintf(buf, sizeof(buf), "TRI:BANISH(%d)", sim.banishCharges());
        drawText(578.0f, 424.0f, 1.15f, buf, sim.banishCharges() > 0 ? COL_PORTAL : COL_TEXT_MUTED);
    } else if (sim.mode() == GameMode::ChestRoll) {
        // Exact Megabonk Chest Opening screen with Inventory + Stats panels & fanning light rays (02:30, 16:40!)
        int cur = static_cast<int>(sim.chestRollDisplayItem());
        const ItemDef& defCur = kItems[cur];
        Color4 rcol = rarityColor(defCur.rarity);
        bool landed = sim.chestRollLanded();
        float prog = sim.chestRollProgress();

        drawQuad2D(0, 0, kScreenW, kScreenH, COL_BG_DIM);
        drawInventoryPanel(sim, 16.0f, 76.0f, 204.0f, 386.0f);
        drawStatsPanel(sim, 740.0f, 76.0f, 204.0f, 386.0f);

        drawBevelPanel(238.0f, 76.0f, 484.0f, 386.0f, {16, 26, 30, 245}, COL_BORDER_OUTER, COL_BORDER_INNER);

        // Fanning rarity light rays rising from chest (matching green/magenta bursts in video!)
        Color4 rayCol = {rcol.r, rcol.g, rcol.b, static_cast<uint8_t>(landed ? 150 : 90)};
        float ox = 480.0f, oy = 310.0f;
        for (int r = -3; r <= 3; ++r) {
            float a = -kPi * 0.5f + r * 0.19f + std::sin(sim.stageTimer() * 4.0f + r) * 0.03f;
            float spread = 0.065f;
            float len = 225.0f;
            drawTri2D(ox, oy,
                      ox + std::cos(a - spread) * len, oy + std::sin(a - spread) * len,
                      ox + std::cos(a + spread) * len, oy + std::sin(a + spread) * len,
                      rayCol);
        }

        // Chest silhouette
        drawBevelPanel(414.0f, 294.0f, 132.0f, 68.0f, {126, 78, 36, 255}, COL_BORDER_OUTER, {186, 128, 62, 255});
        drawQuad2D(414.0f, 314.0f, 132.0f, 8.0f, COL_ACCENT_GOLD);

        // Floating item icon/badge above chest
        drawBevelPanel(442.0f, 198.0f, 76.0f, 76.0f, COL_PANEL_DARK, COL_BORDER_OUTER, rcol);
        unsigned int itex = itemIconTexIds_[cur];
        if (itex != 0) {
            drawTexturedQuad2D(itex, 445.0f, 201.0f, 70.0f, 70.0f, {255, 255, 255, 255});
        } else {
            char tag[4];
            shortTag(defCur.name, tag);
            drawTextOutlined(455.0f, 228.0f, 2.3f, tag, rcol);
        }

        drawTextOutlined(376.0f, 94.0f, 2.2f, landed ? "CHEST REWARD!" : "OPENING CHEST...", rcol);
        drawTextOutlined(356.0f, 132.0f, 1.9f, defCur.name, COL_TEXT_WHITE);
        drawText(316.0f, 162.0f, 1.25f, defCur.desc, COL_TEXT_MUTED);

        drawBevelPanel(284.0f, 392.0f, 392.0f, 12.0f, COL_PANEL_DARK, COL_BORDER_OUTER, COL_BORDER_MUTED);
        drawQuad2D(284.0f, 392.0f, 392.0f * prog, 12.0f, rcol);
        drawTextOutlined(landed ? 392.0f : 374.0f, 420.0f, 1.55f,
                         landed ? "X / O TO COLLECT" : "X TO SKIP", COL_TEXT_WHITE);
    } else if (sim.mode() == GameMode::Paused) {
        drawQuad2D(0, 0, kScreenW, kScreenH, COL_BG_DIM);
        drawInventoryPanel(sim, 16.0f, 76.0f, 204.0f, 386.0f);
        drawStatsPanel(sim, 740.0f, 76.0f, 204.0f, 386.0f);

        const char* kPauseItems[4] = {"RESUME", "MAP & STATS", sim.lowPerfMode() ? "MODE: PERF" : "MODE: FULL", "MAIN MENU"};
        drawBevelPanel(318.0f, 108.0f, 324.0f, 318.0f, COL_PANEL, COL_BORDER_OUTER, COL_BORDER_INNER);
        drawTextOutlined(412.0f, 128.0f, 2.8f, "PAUSED", COL_TEXT_WHITE);
        int selP = sim.selectedPauseIndex();
        for (int i = 0; i < 4; ++i) {
            bool isSel = (i == selP);
            drawBevelPanel(344.0f, 174.0f + i * 56.0f, 272.0f, 42.0f,
                           isSel ? COL_PANEL_HOVER : COL_PANEL_DARK,
                           COL_BORDER_OUTER, isSel ? COL_ACCENT_GOLD : COL_BORDER_INNER);
            drawTextOutlined(382.0f, 187.0f + i * 56.0f, 1.9f, kPauseItems[i], isSel ? COL_ACCENT_GOLD : COL_TEXT_WHITE);
        }
    } else if (sim.mode() == GameMode::GameOver || sim.mode() == GameMode::Victory) {
        bool vic = (sim.mode() == GameMode::Victory);
        drawQuad2D(0, 0, kScreenW, kScreenH, COL_BG_DIM);
        drawBevelPanel(240.0f, 120.0f, 480.0f, 294.0f, COL_PANEL, COL_BORDER_OUTER, vic ? COL_SHRINE : COL_PORTAL);
        drawTextOutlined(336.0f, 152.0f, 4.0f, vic ? "VICTORY!" : "YOU DED", vic ? COL_SHRINE : COL_PORTAL);
        std::snprintf(buf, sizeof(buf), "KILLS   %d", sim.player().kills);
        drawTextOutlined(352.0f, 224.0f, 2.0f, buf, COL_TEXT_WHITE);
        std::snprintf(buf, sizeof(buf), "SCORE   %d", static_cast<int>(sim.player().runScore));
        drawTextOutlined(352.0f, 258.0f, 2.0f, buf, COL_ACCENT_GOLD);
        std::snprintf(buf, sizeof(buf), "SILVER  %d", sim.player().silver);
        drawTextOutlined(352.0f, 292.0f, 2.0f, buf, COL_TEXT_MUTED);
        drawTextOutlined(320.0f, 354.0f, 1.85f, "PRESS X FOR CHARACTERS", COL_TEXT_WHITE);
    }

    flush2D();
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
}

void RendererGL::render(const GameSim& sim) {
    // Authentic Megabonk fog & horizon colors (sampled from video frames!)
    GLfloat fogCol[4] = {0.29f, 0.49f, 0.47f, 1.0f}; // Misty teal-green Forest
    if (sim.stage() == StageId::Desert)      { fogCol[0] = 0.76f; fogCol[1] = 0.60f; fogCol[2] = 0.36f; }
    else if (sim.stage() == StageId::Crypt)  { fogCol[0] = 0.10f; fogCol[1] = 0.09f; fogCol[2] = 0.16f; }
    glClearColor(fogCol[0], fogCol[1], fogCol[2], 1.0f);

    float fogEnd = sim.lowPerfMode() ? 50.0f : 72.0f;
    glFogfv(GL_FOG_COLOR, fogCol);
    glFogf(GL_FOG_START, fogEnd * 0.38f);
    glFogf(GL_FOG_END, fogEnd);

    const PlayerState& p = sim.player();
    float speedXZ = p.vel.lengthXZ();
    float dynFov = 68.0f + std::min(10.0f, std::max(0.0f, (speedXZ - 10.0f) * 0.45f));
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    buildPerspective(dynFov, static_cast<float>(kScreenW) / static_cast<float>(kScreenH), 0.5f, fogEnd + 18.0f, lastProj_);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(lastProj_);

    static float sTitleOrbit = 0.0f;
    float camYaw = p.yaw;
    float camPitch = p.pitch;
    if (sim.mode() == GameMode::Title) {
        sTitleOrbit += 0.005f;
        camYaw = sTitleOrbit;
        camPitch = 0.24f;
    } else if (sim.mode() == GameMode::CharSelect) {
        camYaw = p.yaw + kPi * 0.92f;
        camPitch = 0.18f;
    }
    float camDist = (sim.mode() == GameMode::Title) ? 21.0f : (sim.mode() == GameMode::CharSelect ? 7.5f : 14.5f);
    float camX = p.pos.x - std::sin(camYaw) * std::cos(camPitch) * camDist;
    float camY = p.pos.y + 3.2f + std::sin(camPitch) * camDist;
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

    buildLookTransform(camX, camY, camZ, camPitch, camYaw, lastView_);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(lastView_);

    glEnable(GL_FOG);
    glDisable(GL_LIGHTING);
    drawTerrain(sim);
    glEnable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    drawEntities(sim);
    glDisable(GL_LIGHTING);
    glDisable(GL_NORMALIZE);
    glDisable(GL_FOG);
    drawHud2D(sim);

    vglSwapBuffers(GL_FALSE);
}

} // namespace ob
