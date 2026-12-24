#pragma once
#include <cstdint>

namespace ob {

enum class AudioEvent : uint32_t {
    None       = 0,
    Hit        = 1u << 0,
    Kill       = 1u << 1,
    LevelUp    = 1u << 2,
    Shrine     = 1u << 3,
    PowerUp    = 1u << 4,
    BossSpawn  = 1u << 5,
    PlayerHurt = 1u << 6,
    Nuke       = 1u << 7,
    ChestOpen  = 1u << 8,
    ChestTick  = 1u << 9
};

enum class MusicContext : uint8_t {
    Stage   = 0,
    Boss    = 1,
    Chest   = 2,
    Menu    = 3,
    Victory = 4
};

inline AudioEvent operator|(AudioEvent a, AudioEvent b) {
    return static_cast<AudioEvent>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}
inline bool hasAudioEvent(uint32_t mask, AudioEvent ev) {
    return (mask & static_cast<uint32_t>(ev)) != 0;
}

class AudioSystem {
public:
    bool init();
    void loadWeaponSfx(int weaponCount, const char* const* weaponNames);
    void shutdown();
    void processEvents(uint32_t eventMask, bool bossActive);
    // Returns true if hardware audio output blocked (paced the thread); false if audio port unavailable.
    bool processEventsEx(uint32_t eventMask, MusicContext musicCtx, uint32_t weaponFireMask);
};

} // namespace ob
