#pragma once
#include <cstdint>
#include <cmath>

namespace ob {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }

    float lengthSq() const { return x * x + y * y + z * z; }
    float lengthSqXZ() const { return x * x + z * z; }
    float length() const { return std::sqrt(lengthSq()); }
    float lengthXZ() const { return std::sqrt(lengthSqXZ()); }
    Vec3 normalizedXZ() const {
        float l = lengthXZ();
        return (l > 1e-5f) ? Vec3{x / l, 0.0f, z / l} : Vec3{0.0f, 0.0f, 0.0f};
    }
};

struct Color4 {
    uint8_t r = 255, g = 255, b = 255, a = 255;
};

struct InputState {
    float moveX = 0.0f;     // Left stick / D-pad [-1, 1]
    float moveY = 0.0f;
    float lookX = 0.0f;     // Right stick [-1, 1]
    float lookY = 0.0f;
    bool jumpHeld = false;
    bool jumpPressed = false;
    bool slideHeld = false;
    bool interactPressed = false;
    bool pausePressed = false;
    bool confirmPressed = false;
    bool cancelPressed = false;
    bool upPressed = false;
    bool downPressed = false;
    bool leftPressed = false;
    bool rightPressed = false;
    bool mapTogglePressed = false;
    bool perfModeToggle = false;
};

enum class StageId : uint8_t {
    Forest = 0,
    Desert = 1,
    Crypt = 2
};

enum class GameMode : uint8_t {
    Title = 0,
    CharSelect = 1,
    Playing = 2,
    LevelUp = 3,
    ShrineOffer = 4,
    Paused = 5,
    GameOver = 6,
    Victory = 7,
    ChestRoll = 8
};

enum class Rarity : uint8_t {
    Common = 0,
    Uncommon = 1,
    Rare = 2,
    Epic = 3,
    Legendary = 4
};

// Fixed pool caps scaled for 4-core Vita (CapUnlocker) Megabonk-sized swarms.
static constexpr int MAX_ENEMIES       = 1536;
static constexpr int MAX_PROJECTILES   = 512;
static constexpr int MAX_XP_ORBS       = 2048;
static constexpr int MAX_STRUCTURES    = 72;
static constexpr int MAX_BOSS_BARS     = 6;
static constexpr int MAX_EQUIP_WEAPONS = 4;
static constexpr int MAX_EQUIP_TOMES   = 6;
static constexpr int HASH_GRID_SIZE    = 64;
static constexpr float HASH_CELL_SIZE  = 4.0f;
static constexpr float HASH_INV_CELL   = 0.25f;
static constexpr int HASH_CELL_MASK    = HASH_GRID_SIZE - 1;
static constexpr float ARENA_HALF_SIZE = 120.0f;
static constexpr float STAGE_DURATION  = 600.0f; // 10:00 timer per stage
static constexpr int DEFAULT_SHRINES_PER_STAGE = 15;

} // namespace ob
