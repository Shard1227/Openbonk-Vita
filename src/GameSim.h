#pragma once
#include <cstdint>
#include "Types.h"
#include "GameData.h"
#include "AudioSystem.h"

namespace ob {

struct EquippedWeapon {
    bool active = false;
    WeaponId id = WeaponId::Firestaff;
    int level = 1;
    float timer = 0.0f;
    float bonusDamage = 0.0f;
    float bonusSize = 0.0f;
    float bonusCooldown = 0.0f;
    float bonusProjCount = 0.0f;
};

struct EquippedTome {
    bool active = false;
    TomeId id = TomeId::Damage;
    int level = 1;
};

struct PlayerStats {
    float maxHp = 100.0f;
    float hp = 100.0f;
    float maxShield = 0.0f;
    float shield = 0.0f;
    float shieldRegenDelay = 0.0f;
    float hpRegenPerMin = 0.0f;
    float moveSpeed = 10.5f;
    float damageMult = 1.0f;
    float sizeMult = 1.0f;
    float attackSpeedMult = 1.0f;
    float projSpeedMult = 1.0f;
    float durationMult = 1.0f;
    float knockbackMult = 1.0f;
    float critChance = 0.05f;
    float critDamageMult = 2.0f;
    float evasion = 0.0f;
    float armor = 0.0f;
    float thorns = 0.0f;
    float lifesteal = 0.0f;
    float pickupRange = 4.8f;
    float luck = 0.0f;
    float xpMult = 1.0f;
    float goldMult = 1.0f;
    float silverMult = 1.0f;
    float difficulty = 0.0f;
    float projCountBonus = 0.0f;
    int extraJumps = 1;
};

struct PlayerState {
    CharId charId = CharId::Fox;
    Vec3 pos{0.0f, 0.0f, 0.0f};
    Vec3 vel{0.0f, 0.0f, 0.0f};
    float yaw = 0.0f;
    float pitch = 0.28f;
    bool grounded = true;
    bool sliding = false;
    int airJumpsLeft = 1;
    float invulnTimer = 0.0f;
    float bhopMomentum = 1.0f;
    float coyoteTimer = 0.0f;
    float jumpBufferTimer = 0.0f;

    // Character-specific passive state
    float calciumSpeedBonus = 0.0f;
    float megachadFlexTimer = 0.0f;
    bool  megachadFlexReady = false;
    float megachadFlexDmgBonus = 0.0f;
    float tonyZapCharge = 0.0f;
    float bushMarkTimer = 2.0f;

    // Active Power-Up drop buffs
    float armorBoostTimer = 0.0f;
    float overchargeTimer = 0.0f;
    float hitShakeTimer = 0.0f;

    int level = 1;
    float xp = 0.0f;
    float xpToNext = 20.0f;
    int gold = 0;
    int silver = 0;
    int kills = 0;
    int chestsOpened = 0;
    int paidChestsOpened = 0;
    int chestCost = 30;
    // Active item runtime state (all 85 Megabonk v1.0.69 items)
    int demonicBloodStacks = 0;
    int demonicSoulStacks = 0;
    int joesDaggerStacks = 0;
    int joesExecutesInWindow = 0;
    float joesExecWindowTimer = 0.0f;
    float idleJuiceTime = 0.0f;
    Vec3 idleAnchor{};
    float moveDistAccum = 0.0f;
    float bobDistAccum = 0.0f;
    float phantomShroudTimer = 0.0f;
    int phantomShroudStacks = 0;
    float speedBoiTimer = 0.0f;
    float speedBoiCd = 0.0f;
    float mirrorCd = 0.0f;
    float goldenShieldCd = 0.0f;
    float toxicBarrelCd = 0.0f;
    float thunderMittsCd = 0.0f;
    float moldyGlovesCd = 0.0f;
    float slurpGlovesCd = 0.0f;
    float powerGlovesCd = 0.0f;
    float cursedDollTimer = 0.0f;
    float gasMaskTimer = 0.0f;
    float gasMaskArmor = 0.0f;
    float suckyMagnetTimer = 0.0f;
    float energyCoreTimer = 0.0f;
    float bobsLightTimer = 0.0f;
    float zaWarudoTimer = 0.0f;
    int sluttyCannonTickProcs = 0;
    float runScore = 0.0f;

    PlayerStats stats;
    EquippedWeapon weapons[MAX_EQUIP_WEAPONS];
    EquippedTome tomes[MAX_EQUIP_TOMES];
    uint8_t items[static_cast<int>(ItemId::COUNT)] = {};
};

enum class EnemyKind : uint8_t {
    Goblin = 0,
    Skeleton,
    Baneling,
    Elite,
    MiniBoss,
    StageBoss
};

enum class BossArchetype : uint8_t {
    Chadbark = 0,   // Forest
    Anubis   = 1,   // Desert
    BarkVader = 2   // Crypt
};

struct Enemy {
    bool active = false;
    EnemyKind kind = EnemyKind::Goblin;
    BossArchetype bossType = BossArchetype::Chadbark;
    uint8_t bossPhase = 1;          // 1 (>66%), 2 (33-66%), 3 (<33%)
    float bossShieldTimer = 0.0f;   // Bark Vader phase-2 shield pylon invuln
    Vec3 pos;
    Vec3 vel;
    float hp = 20.0f;
    float maxHp = 20.0f;
    float speed = 4.0f;
    float damage = 8.0f;
    float radius = 0.8f;
    float mass = 1.0f;
    float flashTimer = 0.0f;
    float poisonTimer = 0.0f;
    float freezeTimer = 0.0f;
    float attackTimer = 0.0f;
    bool marked = false;
    bool fromChallenge = false;
    bool cursed = false;
    float burnTimer = 0.0f;
    float bloodmarkTimer = 0.0f;
    int bloodmarkStacks = 0;
    uint8_t ccCount = 0;
    int xpValue = 3;
};

// Immutable per-tick snapshot for lock-free read-only separation checks across worker threads.
struct EnemySnap {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float radius = -1.0f; // < 0 means inactive
};

struct DeferredEnemyDmg {
    int idx = -1;
    float dmg = 0.0f;
    float dirX = 0.0f;
    float dirZ = 0.0f;
    float knockback = 0.0f;
    bool isPoison = false;
};

struct BanelingHit {
    int idx = -1;
    float px = 0.0f;
    float py = 0.0f;
    float pz = 0.0f;
    float dirX = 0.0f;
    float dirZ = 0.0f;
};

// Cache-line aligned per-worker reduction buffer merged deterministically on Core 0.
struct alignas(64) PhysicsReduction {
    float maxPlayerDmg = 0.0f;
    int bestAttackerIdx = -1;
    uint32_t audioMask = 0;

    int bossUpdateIndices[16] = {};
    int bossUpdateCount = 0;

    DeferredEnemyDmg deferredDmg[256] = {};
    int deferredCount = 0;

    BanelingHit banelingHits[64] = {};
    int banelingCount = 0;

    void reset() {
        maxPlayerDmg = 0.0f;
        bestAttackerIdx = -1;
        audioMask = 0;
        bossUpdateCount = 0;
        deferredCount = 0;
        banelingCount = 0;
    }
};

struct Projectile {
    bool active = false;
    WeaponId source = WeaponId::Firestaff;
    WeaponKind kind = WeaponKind::Projectile;
    bool enemyOwned = false;
    bool useGravity = false;
    Vec3 pos;
    Vec3 vel;
    Vec3 origin;
    float damage = 10.0f;
    float radius = 0.5f;
    float knockback = 1.0f;
    float life = 1.0f;
    float maxLife = 1.0f;
    bool returning = false;
    int piercesLeft = 0;
    Color4 color{255, 255, 255, 255};
};

struct XpOrb {
    bool active = false;
    Vec3 pos;
    int value = 2;
    bool isGold = false;
    bool magnetized = false;
};

static constexpr int MAX_POWERUPS = 24;
struct PowerUpDrop {
    bool active = false;
    PowerUpKind kind = PowerUpKind::Magnet;
    Vec3 pos;
    float life = 25.0f;
};

enum class StructureKind : uint8_t {
    ChargeShrine = 0,
    GoldenChargeShrine,
    ChallengeShrine,
    ShrineOfSucc,
    BossCurseShrine,
    MoaiShrine,
    GreedShrine,
    Pot,
    SilverPot,
    Chest,
    BossPortal
};

struct Structure {
    bool active = false;
    StructureKind kind = StructureKind::ChargeShrine;
    Vec3 pos;
    float radius = 5.0f;
    float charge = 0.0f;
    bool completed = false;
    bool discovered = false;
    bool isFree = false;
    float fxTimer = 0.0f;
};

struct Offer {
    bool isWeapon = false;
    bool isTome = false;
    bool isItem = false;
    WeaponId weaponId = WeaponId::Firestaff;
    TomeId tomeId = TomeId::Damage;
    ItemId itemId = ItemId::MoldyCheese;
    Rarity rarity = Rarity::Common;
    const char* title = "";
    const char* desc = "";
    float statValue = 0.0f;
};

struct ProfileSave {
    uint32_t magic = 0x4F425654;
    uint32_t version = 2;
    uint32_t silver = 0;
    uint32_t bestScore = 0;
    uint32_t bestKills = 0;
    uint32_t totalKills = 0;
    uint32_t totalShrinesCharged = 0;
    uint32_t totalPotsBroken = 0;
    uint32_t runsCleared = 0;
    uint32_t unlockedCharMask = 0x03u; // Fox + Sir Oofie unlocked by default
    uint8_t lowPerfMode = 0;
    uint8_t reserved[3] = {0, 0, 0};
};

class GameSim {
public:
    using ParallelDispatchFn = void (*)(GameSim* sim, float dt, void* userCtx);

    GameSim();

    void setParallelEnemyDispatcher(ParallelDispatchFn fn, void* userCtx) {
        parallelDispatchFn_ = fn;
        parallelDispatchCtx_ = userCtx;
    }

    // Worker-safe enemy physics slice: reads only player_.pos, enemySnaps_, hashHead_/hashNext_,
    // and writes only enemies_[startIdx..endIdx) and its own PhysicsReduction buffer.
    void stepEnemiesRange(float dt, int startIdx, int endIdx, PhysicsReduction& out);
    PhysicsReduction& reductionBuffer(int workerIdx) { return physicsRed_[workerIdx & 1]; }

    void resetRun(CharId character, StageId stage, int tier);
    void step(float dt, const InputState& in);

    float sampleHeight(float x, float z) const;
    Vec3 sampleNormal(float x, float z) const;
    bool isWaterOrMud(float x, float z) const;

    void selectOffer(int index);
    bool rerollOffers();
    bool skipOffers();
    bool banishSelectedOffer();
    void grantItem(ItemId item);
    void startChestRoll();
    bool chestRollLanded() const { return chestRollLanded_; }
    float chestRollProgress() const { return chestRollTimer_ / chestRollDuration_; }
    ItemId chestRollDisplayItem() const { return static_cast<ItemId>(chestRollDisplayIdx_); }
    ItemId chestRollFinalItem() const { return chestRollFinalItem_; }
    void spawnPowerUp(PowerUpKind kind, const Vec3& pos);
    void applyPowerUp(PowerUpKind kind);
    ItemId rollWeightedItem();
    void updateChestRoll(float dt, const InputState& in);
    void triggerShrineOfSucc();
    void applyBossCurse();
    void spawnStageBoss();
    bool isCharacterUnlocked(CharId c) const;
    bool canUnlockCharacter(CharId c) const;
    bool tryUnlockCharacter(CharId c);

    int computeEffectiveProjectileCount(const EquippedWeapon& w) const;
    float computeEffectiveDamageMult() const;
    int countFrozenEnemies() const;
    uint32_t consumeAudioEvents() { uint32_t m = audioEventMask_; audioEventMask_ = 0; return m; }
    uint32_t consumeWeaponAudioEvents() { uint32_t m = weaponAudioMask_; weaponAudioMask_ = 0; return m; }

    void forceHitPlayer(float rawDmg) { player_.invulnTimer = 0.0f; damagePlayer(rawDmg); }
    void forceLevelUp() { grantXp(player_.xpToNext); }
    void forceDamageFirstBoss(float dmg);

    GameMode mode() const { return mode_; }
    void setMode(GameMode m) { mode_ = m; }
    StageId stage() const { return stage_; }
    uint32_t terrainSeed() const { return terrainSeed_; }
    int tier() const { return tier_; }
    int currentStageNum() const { return currentStageNum_; }
    int maxActiveEnemyIdx() const { return maxActiveEnemyIdx_; }
    float stageTimer() const { return stageTimer_; }
    bool finalSwarm() const { return finalSwarm_; }
    int bossCurses() const { return bossCurses_; }
    int shrinesCharged() const { return shrinesCharged_; }
    int shrinesTotal() const { return shrinesTotal_; }
    bool showFullMap() const { return showFullMap_; }
    bool lowPerfMode() const { return lowPerfMode_; }
    void setLowPerfMode(bool v) { lowPerfMode_ = v; }
    bool profileDirty() const { return profileDirty_; }
    void clearProfileDirty() { profileDirty_ = false; }

    const PlayerState& player() const { return player_; }
    const Enemy* enemies() const { return enemies_; }
    const Projectile* projectiles() const { return projectiles_; }
    const XpOrb* xpOrbs() const { return xpOrbs_; }
    const PowerUpDrop* powerUps() const { return powerUps_; }
    const Structure* structures() const { return structures_; }
    const Offer* currentOffers() const { return offers_; }
    int selectedOfferIndex() const { return selectedOfferIdx_; }
    int selectedCharIndex() const { return selectedCharIdx_; }
    int selectedMenuIndex() const { return selectedMenuIdx_; }
    int selectedPauseIndex() const { return selectedPauseIdx_; }
    int refreshCharges() const { return refreshCharges_; }
    int skipCharges() const { return skipCharges_; }
    int banishCharges() const { return banishCharges_; }
    float activeShrineCharge() const { return activeShrineCharge_; }
    bool activeShrineIsGold() const { return activeShrineIsGold_; }
    const char* nearbyInteractPrompt() const { return nearbyPrompt_; }
    float cantAffordTimer() const { return cantAffordTimer_; }
    const Vec3& cantAffordPos() const { return cantAffordPos_; }
    ProfileSave& profile() { return profile_; }
    const ProfileSave& profile() const { return profile_; }

    int activeEnemyCount() const;
    int activeBossCount() const;

    float randFloat();
    int randRange(int minV, int maxV);

private:
    void fixedTick(float dt, const InputState& in);
    void emitAudio(AudioEvent ev) { audioEventMask_ |= static_cast<uint32_t>(ev); }
    void rebuildSpatialHash();
    int findNearestEnemy(const Vec3& pos, float maxDist) const;
    void applyRadialImpulseHash(const Vec3& center, float radius, float impulse, int excludeIdx);
    void mergePhysicsReductions(float dt, const PhysicsReduction& r0, const PhysicsReduction& r1);
    void updatePlayerPhysics(float dt, const InputState& in);
    void updateCharacterPassives(float dt);
    void updateWeapons(float dt);
    void fireWeapon(EquippedWeapon& w);
    void updateProjectiles(float dt);
    void updateEnemiesPhysics(float dt);
    void updateBossAI(Enemy& e, const Vec3& dir, float dt);
    void spawnEnemyProjectile(const Vec3& pos, const Vec3& vel, float dmg, float radius, Color4 col);
    void updateSpawning(float dt);
    void updateStructures(float dt, const InputState& in);
    void updateXpOrbs(float dt);
    void updatePowerUps(float dt);
    void damageEnemy(int idx, float baseDmg, const Vec3& hitDir, float knockback, bool isPoison = false, bool allowChain = true);
    void damagePlayer(float rawDmg, int attackerIdx = -1);
    void grantXp(float amount);
    void checkPendingLevelUp();
    void recordTome(TomeId id);
    void applyTomeStat(TomeId id, float v);
    void rollOffers(bool isShrine, bool guaranteedLegendary);
    void spawnEnemy(EnemyKind kind, const Vec3& pos);
    void spawnXpOrb(const Vec3& pos, int value, bool isGold);
    void populateStageStructures();
    void applyCharacterLevelPassive();
    void triggerOnInteractItems(const Vec3& pos);
    void spawnItemHomingBolt(const Vec3& pos, float dmg, float duration, Color4 col);
    void dealSelfDamage(float rawDmg);
    void advanceStageOrWin();

    GameMode mode_ = GameMode::Title;
    StageId stage_ = StageId::Forest;
    int tier_ = 1;
    int currentStageNum_ = 1;

    float stageTimer_ = STAGE_DURATION;
    float spawnAccum_ = 0.0f;
    float physAccum_ = 0.0f;
    uint32_t tickCounter_ = 0;
    uint32_t audioEventMask_ = 0;
    uint32_t weaponAudioMask_ = 0;
    float chestRollTimer_ = 0.0f;
    static constexpr float chestRollDuration_ = 1.35f;
    int chestRollDisplayIdx_ = 0;
    int chestRollLastTick_ = -1;
    ItemId chestRollFinalItem_ = ItemId::MoldyCheese;
    bool chestRollLanded_ = false;
    bool pendingStageAdvance_ = false;

    bool miniBoss7Triggered_ = false;
    bool miniBoss2Triggered_ = false;
    bool swarm6Triggered_ = false;
    bool swarm3Triggered_ = false;
    bool finalSwarm_ = false;
    bool bossSpawned_ = false;

    int bossCurses_ = 0;
    int stageBossesKilled_ = 0;
    int challengeElitesAlive_ = 0;
    bool pendingChallengeOffer_ = false;
    float robertoChestTimer_ = 0.0f;
    int shrinesCharged_ = 0;
    int shrinesTotal_ = DEFAULT_SHRINES_PER_STAGE;
    int extraShrinesNextStage_ = 0; // Beacon item
    int extraPotsNextStage_ = 0;    // Pumpkin item
    bool showFullMap_ = false;
    bool lowPerfMode_ = false;
    bool profileDirty_ = false;

    int selectedOfferIdx_ = 0;
    int selectedCharIdx_ = 0;
    int selectedMenuIdx_ = 0;
    int selectedPauseIdx_ = 0;
    int refreshCharges_ = 3;
    int skipCharges_ = 3;
    int banishCharges_ = 2;
    uint32_t banishedWeaponMask_ = 0;
    uint32_t banishedTomeMask_ = 0;
    bool offerIsShrine_ = false;
    bool offerGuaranteedGold_ = false;
    float activeShrineCharge_ = 0.0f;
    bool activeShrineIsGold_ = false;
    const char* nearbyPrompt_ = nullptr;
    float cantAffordTimer_ = 0.0f;
    Vec3 cantAffordPos_{};
    int maxActiveEnemyIdx_ = -1;
    Offer offers_[3];

    PlayerState player_;
    Enemy enemies_[MAX_ENEMIES];
    EnemySnap enemySnaps_[MAX_ENEMIES];
    Projectile projectiles_[MAX_PROJECTILES];
    XpOrb xpOrbs_[MAX_XP_ORBS];
    PowerUpDrop powerUps_[MAX_POWERUPS];
    Structure structures_[MAX_STRUCTURES];

    int hashHead_[HASH_GRID_SIZE * HASH_GRID_SIZE];
    int hashNext_[MAX_ENEMIES];

    PhysicsReduction physicsRed_[2];
    ParallelDispatchFn parallelDispatchFn_ = nullptr;
    void* parallelDispatchCtx_ = nullptr;

    ProfileSave profile_;
    uint32_t rngState_ = 0x13579BDFu;
    uint32_t terrainSeed_ = 1u;
    float terrainOffX_ = 0.0f;
    float terrainOffZ_ = 0.0f;
    float terrainAmp_ = 1.0f;
};

} // namespace ob
