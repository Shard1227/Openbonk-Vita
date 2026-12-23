#include "GameSim.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ob {

static constexpr float kPi = 3.1415926535f;
static constexpr float kFixedDt = 1.0f / 60.0f;
static constexpr float kMaxPlayerSpeed = 38.0f;

static float dot3(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

GameSim::GameSim() {
    std::memset(hashHead_, -1, sizeof(hashHead_));
    std::memset(hashNext_, -1, sizeof(hashNext_));
    resetRun(CharId::Fox, StageId::Forest, 1);
    mode_ = GameMode::Title;
}

float GameSim::randFloat() {
    uint32_t x = rngState_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState_ = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

int GameSim::randRange(int minV, int maxV) {
    if (maxV <= minV) return minV;
    return minV + static_cast<int>(randFloat() * static_cast<float>(maxV - minV + 1)) % (maxV - minV + 1);
}

float GameSim::sampleHeight(float x, float z) const {
    float sx = x + terrainOffX_;
    float sz = z + terrainOffZ_;
    if (stage_ == StageId::Forest) {
        return (std::sin(sx * 0.045f) * std::cos(sz * 0.045f) * 2.2f
             +  std::sin((sx + sz) * 0.02f) * 1.1f) * terrainAmp_;
    } else if (stage_ == StageId::Desert) {
        return (std::sin(sx * 0.032f + 0.5f) * 3.0f
             +  std::cos(sz * 0.028f) * 1.8f) * terrainAmp_;
    }
    float r = std::sqrt(x * x + z * z);
    return (r > 70.0f) ? (r - 70.0f) * 0.12f * terrainAmp_ : std::sin(sx * 0.08f) * std::cos(sz * 0.08f) * 0.35f;
}

Vec3 GameSim::sampleNormal(float x, float z) const {
    constexpr float eps = 0.35f;
    float hC = sampleHeight(x, z);
    float dHx = (sampleHeight(x + eps, z) - hC) / eps;
    float dHz = (sampleHeight(x, z + eps) - hC) / eps;
    float nx = -dHx, ny = 1.0f, nz = -dHz;
    float invLen = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz);
    return {nx * invLen, ny * invLen, nz * invLen};
}

bool GameSim::isWaterOrMud(float x, float z) const {
    if (stage_ == StageId::Forest) return sampleHeight(x, z) < -1.85f;
    return false;
}

bool GameSim::isCharacterUnlocked(CharId c) const {
    uint32_t bit = 1u << static_cast<uint32_t>(c);
    return kCharacters[static_cast<int>(c)].unlockedDefault || ((profile_.unlockedCharMask & bit) != 0u);
}

bool GameSim::canUnlockCharacter(CharId c) const {
    if (isCharacterUnlocked(c)) return false;
    const CharacterDef& cd = kCharacters[static_cast<int>(c)];
    return profile_.totalKills >= cd.reqKills
        && profile_.totalShrinesCharged >= cd.reqShrines
        && profile_.silver >= static_cast<uint32_t>(cd.silverCost);
}

bool GameSim::tryUnlockCharacter(CharId c) {
    if (!canUnlockCharacter(c)) return false;
    const CharacterDef& cd = kCharacters[static_cast<int>(c)];
    profile_.silver -= static_cast<uint32_t>(cd.silverCost);
    profile_.unlockedCharMask |= (1u << static_cast<uint32_t>(c));
    profileDirty_ = true;
    emitAudio(AudioEvent::Shrine);
    return true;
}

void GameSim::resetRun(CharId character, StageId stage, int tier) {
    stage_ = stage;
    tier_ = std::max(1, std::min(3, tier));
    currentStageNum_ = 1;
    stageTimer_ = STAGE_DURATION;
    spawnAccum_ = 0.0f;
    physAccum_ = 0.0f;
    tickCounter_ = 0;
    audioEventMask_ = 0;
    miniBoss7Triggered_ = false;
    miniBoss2Triggered_ = false;
    swarm6Triggered_ = false;
    swarm3Triggered_ = false;
    finalSwarm_ = false;
    bossSpawned_ = false;
    bossCurses_ = 0;
    shrinesCharged_ = 0;
    extraShrinesNextStage_ = 0;
    shrinesTotal_ = DEFAULT_SHRINES_PER_STAGE;
    showFullMap_ = false;
    // Keep profileDirty_ so recent CharSelect unlocks are still flushed to disk
    mode_ = GameMode::Playing;

    for (auto& e : enemies_) e = Enemy{};
    for (auto& sn : enemySnaps_) sn = EnemySnap{};
    maxActiveEnemyIdx_ = -1;
    physicsRed_[0].reset();
    physicsRed_[1].reset();
    for (auto& p : projectiles_) p = Projectile{};
    for (auto& o : xpOrbs_) o = XpOrb{};
    for (auto& pw : powerUps_) pw = PowerUpDrop{};
    chestRollTimer_ = 0.0f;
    chestRollDisplayIdx_ = 0;
    chestRollLastTick_ = -1;
    chestRollFinalItem_ = ItemId::MoldyCheese;
    chestRollLanded_ = false;
    selectedOfferIdx_ = 0;
    selectedPauseIdx_ = 0;
    refreshCharges_ = 3;
    skipCharges_ = 3;
    banishCharges_ = 2;
    banishedWeaponMask_ = 0;
    banishedTomeMask_ = 0;
    activeShrineCharge_ = 0.0f;
    activeShrineIsGold_ = false;
    nearbyPrompt_ = nullptr;
    pendingStageAdvance_ = false;
    for (auto& s : structures_) s = Structure{};

    const CharacterDef& cdef = kCharacters[static_cast<int>(character)];
    player_ = PlayerState{};
    player_.charId = character;
    player_.stats.maxHp = cdef.baseHp;
    player_.stats.hp = cdef.baseHp;
    player_.stats.moveSpeed = cdef.baseSpeed;
    player_.pos = {0.0f, sampleHeight(0.0f, 0.0f), 0.0f};
    player_.airJumpsLeft = player_.stats.extraJumps;

    if (character == CharId::Megachad) {
        player_.megachadFlexReady = true;
        player_.megachadFlexTimer = 0.0f;
    }

    player_.weapons[0].active = true;
    player_.weapons[0].id = cdef.startWeapon;
    player_.weapons[0].level = 1;
    player_.weapons[0].timer = 0.1f;

    terrainSeed_ = rngState_ ^ 0xA5A55A5Au;
    terrainOffX_ = (randFloat() * 2.0f - 1.0f) * 250.0f;
    terrainOffZ_ = (randFloat() * 2.0f - 1.0f) * 250.0f;
    terrainAmp_  = 0.85f + randFloat() * 0.45f;
    populateStageStructures();
    extraShrinesNextStage_ = 0;
}

void GameSim::populateStageStructures() {
    for (auto& st : structures_) st = Structure{};
    int s = 0;
    shrinesTotal_ = std::min(25, DEFAULT_SHRINES_PER_STAGE + extraShrinesNextStage_);

    for (int i = 0; i < shrinesTotal_ && s < MAX_STRUCTURES; ++i) {
        float angle = (static_cast<float>(i) / shrinesTotal_) * 2.0f * kPi + randFloat() * 0.25f;
        float dist = 24.0f + randFloat() * (ARENA_HALF_SIZE - 42.0f);
        float px = std::cos(angle) * dist;
        float pz = std::sin(angle) * dist;
        structures_[s++] = {
            true,
            (i == 0) ? StructureKind::GoldenChargeShrine : StructureKind::ChargeShrine,
            {px, sampleHeight(px, pz), pz},
            5.2f, 0.0f, false, false
        };
    }

    StructureKind extras[] = {
        StructureKind::ChallengeShrine,
        StructureKind::ShrineOfSucc,
        StructureKind::BossCurseShrine,
        StructureKind::MoaiShrine,
        StructureKind::BossPortal
    };
    for (int i = 0; i < 5 && s < MAX_STRUCTURES; ++i) {
        float angle = randFloat() * 2.0f * kPi;
        float dist = (extras[i] == StructureKind::BossPortal) ? (60.0f + randFloat() * 35.0f) : (28.0f + randFloat() * 55.0f);
        float px = std::cos(angle) * dist;
        float pz = std::sin(angle) * dist;
        structures_[s++] = { true, extras[i], {px, sampleHeight(px, pz), pz}, 4.5f, 0.0f, false, false };
    }

    for (int i = 0; i < 10 && s < MAX_STRUCTURES; ++i) {
        float px = (randFloat() * 2.0f - 1.0f) * (ARENA_HALF_SIZE - 20.0f);
        float pz = (randFloat() * 2.0f - 1.0f) * (ARENA_HALF_SIZE - 20.0f);
        structures_[s++] = { true, StructureKind::Chest, {px, sampleHeight(px, pz), pz}, 2.4f, 0.0f, false, false };
    }

    for (int i = 0; i < 20 && s < MAX_STRUCTURES; ++i) {
        float px = (randFloat() * 2.0f - 1.0f) * (ARENA_HALF_SIZE - 16.0f);
        float pz = (randFloat() * 2.0f - 1.0f) * (ARENA_HALF_SIZE - 16.0f);
        structures_[s++] = {
            true,
            (i % 5 == 0) ? StructureKind::SilverPot : StructureKind::Pot,
            {px, sampleHeight(px, pz), pz},
            1.6f, 0.0f, false, false
        };
    }
}

void GameSim::grantItem(ItemId item) {
    int idx = static_cast<int>(item);
    if (idx < 0 || idx >= static_cast<int>(ItemId::COUNT)) return;
    player_.items[idx]++;
    PlayerStats& st = player_.stats;
    switch (item) {
        // Common (14)
        case ItemId::MoldyCheese:   break; // Handled on hit (poison chance)
        case ItemId::CreditCard:    st.luck += 0.02f * static_cast<float>(player_.chestsOpened); break;
        case ItemId::Campfire:      break; // Handled in fixedTick (standstill regen)
        case ItemId::MagnetCharm:   st.pickupRange *= 1.30f; break;
        case ItemId::IronPlate:     st.armor += 0.08f; break;
        case ItemId::LeatherBoots:  st.moveSpeed *= 1.06f; break;
        case ItemId::Whetstone:     st.damageMult += 0.10f; break;
        case ItemId::SmallShield:   st.maxShield += 18.0f; st.shield += 18.0f; break;
        case ItemId::VitalityBerry: st.maxHp += 25.0f; st.hp = std::min(st.maxHp, st.hp + 25.0f); break;
        case ItemId::SwiftFeather:  st.attackSpeedMult += 0.08f; break;
        case ItemId::WoodenSpoon:   st.knockbackMult += 0.12f; break;
        case ItemId::PennyPouch:    st.goldMult += 0.18f; break;
        case ItemId::OakBranch:     st.sizeMult += 0.10f; break;
        case ItemId::BandageRoll:   st.hpRegenPerMin += 12.0f; break;
        // Uncommon (12)
        case ItemId::IceCrystal:    break; // Handled on hit (freeze chance)
        case ItemId::Tonic:         st.critDamageMult += 0.25f; break;
        case ItemId::Timepiece:     st.durationMult += 0.20f; break;
        case ItemId::ThornsBelt:    st.thorns += 8.0f; break;
        case ItemId::LuckyCoin:     st.luck += 0.20f; break;
        case ItemId::SpringCoil:    st.extraJumps += 1; break;
        case ItemId::ScopeLens:     st.critChance += 0.10f; break;
        case ItemId::SpikedGloves:  st.damageMult += 0.15f; st.thorns += 5.0f; break;
        case ItemId::VampireFang:   st.lifesteal += 0.07f; break;
        case ItemId::SilverMagnet:  st.silverMult += 0.25f; break;
        case ItemId::HourglassSand: st.projSpeedMult += 0.15f; break;
        case ItemId::CursedRing:    st.damageMult += 0.22f; st.difficulty += 0.10f; break;
        // Rare (9)
        case ItemId::Backpack:      st.projCountBonus += 1.0f; break;
        case ItemId::Beacon:        extraShrinesNextStage_ += 2; break;
        case ItemId::BigBonk:       st.damageMult += 0.28f; st.sizeMult += 0.20f; break;
        case ItemId::LightningRod:  st.attackSpeedMult += 0.22f; st.critChance += 0.15f; break;
        case ItemId::FrostCore:     st.armor += 0.18f; st.maxShield += 30.0f; st.shield += 30.0f; break;
        case ItemId::GoldenTooth:   st.goldMult += 0.35f; st.xpMult += 0.25f; break;
        case ItemId::BerserkMask:   st.damageMult += 0.32f; st.moveSpeed *= 1.10f; break;
        case ItemId::PhantomCloak:  st.evasion += 0.14f; st.moveSpeed *= 1.12f; break;
        case ItemId::WarDrum:       st.sizeMult += 0.20f; st.attackSpeedMult += 0.18f; break;
        // Legendary (5)
        case ItemId::CrownOfGreed:  st.goldMult += 0.60f; st.silverMult += 0.50f; st.xpMult += 0.25f; break;
        case ItemId::DragonHeart:   st.maxHp += 90.0f; st.hp = std::min(st.maxHp, st.hp + 90.0f); st.lifesteal += 0.12f; break;
        case ItemId::ChaosOrb:      st.projCountBonus += 2.0f; st.damageMult += 0.25f; st.attackSpeedMult += 0.25f; st.sizeMult += 0.25f; break;
        case ItemId::InfinityLens:  st.critChance += 0.25f; st.critDamageMult += 0.65f; break;
        case ItemId::MilkCarton:    st.damageMult += 0.40f; st.moveSpeed *= 1.20f; st.extraJumps += 1; break;
        default: break;
    }
}

ItemId GameSim::rollWeightedItem() {
    float r = randFloat();
    float luckBoost = std::min(0.45f, player_.stats.luck * 0.20f);
    Rarity target = Rarity::Common;
    if (r < 0.05f + luckBoost * 0.28f)      target = Rarity::Legendary;
    else if (r < 0.20f + luckBoost * 0.55f) target = Rarity::Rare;
    else if (r < 0.50f + luckBoost * 0.60f) target = Rarity::Uncommon;

    int count = static_cast<int>(ItemId::COUNT);
    int matches[static_cast<int>(ItemId::COUNT)];
    int n = 0;
    for (int i = 0; i < count; ++i) {
        if (kItems[i].rarity == target) matches[n++] = i;
    }
    if (n > 0) return static_cast<ItemId>(matches[randRange(0, n - 1)]);
    return static_cast<ItemId>(randRange(0, count - 1));
}

void GameSim::startChestRoll() {
    chestRollTimer_ = 0.0f;
    chestRollLastTick_ = -1;
    chestRollLanded_ = false;
    chestRollFinalItem_ = rollWeightedItem();
    chestRollDisplayIdx_ = randRange(0, static_cast<int>(ItemId::COUNT) - 1);
    mode_ = GameMode::ChestRoll;
    emitAudio(AudioEvent::ChestOpen);
}

void GameSim::updateChestRoll(float dt, const InputState& in) {
    if (!chestRollLanded_) {
        chestRollTimer_ += dt;
        // Decelerating slot-machine ease-out curve for chest-opening dopamine roll
        float u = std::min(1.0f, chestRollTimer_ / chestRollDuration_);
        float eased = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
        int tick = static_cast<int>(eased * 18.0f);
        if (tick != chestRollLastTick_) {
            chestRollLastTick_ = tick;
            if (u < 1.0f) {
                chestRollDisplayIdx_ = (chestRollDisplayIdx_ + randRange(1, 7)) % static_cast<int>(ItemId::COUNT);
                emitAudio(AudioEvent::ChestTick);
            }
        }
        if (u >= 1.0f || in.confirmPressed) {
            chestRollTimer_ = chestRollDuration_;
            chestRollLanded_ = true;
            chestRollDisplayIdx_ = static_cast<int>(chestRollFinalItem_);
            grantItem(chestRollFinalItem_);
            emitAudio(AudioEvent::LevelUp);
            emitAudio(AudioEvent::PowerUp);
        }
    } else if (in.confirmPressed || in.cancelPressed) {
        mode_ = GameMode::Playing;
    }
}

void GameSim::spawnPowerUp(PowerUpKind kind, const Vec3& pos) {
    for (int i = 0; i < MAX_POWERUPS; ++i) {
        if (!powerUps_[i].active) {
            powerUps_[i] = { true, kind, {pos.x, sampleHeight(pos.x, pos.z) + 0.5f, pos.z}, 25.0f };
            return;
        }
    }
}

void GameSim::applyPowerUp(PowerUpKind kind) {
    emitAudio(AudioEvent::PowerUp);
    switch (kind) {
        case PowerUpKind::Magnet:
            triggerShrineOfSucc();
            break;
        case PowerUpKind::Nuke:
            emitAudio(AudioEvent::Nuke);
            player_.hitShakeTimer = 0.45f;
            for (int i = 0; i < MAX_ENEMIES; ++i) {
                if (!enemies_[i].active) continue;
                float dmg = (enemies_[i].kind == EnemyKind::StageBoss)
                          ? enemies_[i].maxHp * 0.22f
                          : enemies_[i].hp + 50.0f;
                damageEnemy(i, dmg, {0.0f, 0.0f, 0.0f}, 4.0f, false, false);
            }
            break;
        case PowerUpKind::ArmorBoost:
            player_.armorBoostTimer = 10.0f;
            player_.stats.shield = player_.stats.maxShield + 35.0f;
            break;
        case PowerUpKind::Overcharge:
            player_.overchargeTimer = 8.0f;
            break;
        default: break;
    }
}

void GameSim::updatePowerUps(float dt) {
    if (player_.armorBoostTimer > 0.0f) player_.armorBoostTimer -= dt;
    if (player_.overchargeTimer > 0.0f) player_.overchargeTimer -= dt;

    for (int i = 0; i < MAX_POWERUPS; ++i) {
        PowerUpDrop& p = powerUps_[i];
        if (!p.active) continue;
        p.life -= dt;
        if (p.life <= 0.0f) { p.active = false; continue; }
        Vec3 d = player_.pos - p.pos;
        if (d.lengthSqXZ() <= 4.0f) {
            p.active = false;
            applyPowerUp(p.kind);
        }
    }
}

int GameSim::computeEffectiveProjectileCount(const EquippedWeapon& w) const {
    const WeaponDef& def = kWeapons[static_cast<int>(w.id)];
    int wBase = static_cast<int>(std::floor(def.baseProjectileCount + w.bonusProjCount));
    int cBonus = static_cast<int>(std::floor(player_.stats.projCountBonus));
    return std::max(1, wBase + cBonus);
}

int GameSim::countFrozenEnemies() const {
    int c = 0;
    for (int i = 0; i < MAX_ENEMIES; ++i) {
        if (enemies_[i].active && enemies_[i].freezeTimer > 0.0f) c++;
    }
    return c;
}

float GameSim::computeEffectiveDamageMult() const {
    float m = player_.stats.damageMult;
    switch (player_.charId) {
        case CharId::Calcium:   m += player_.calciumSpeedBonus * 0.6f; break;
        case CharId::Megachad:  m += player_.megachadFlexDmgBonus; break;
        case CharId::Athena: {
            float missing = 1.0f - (player_.stats.hp / std::max(1.0f, player_.stats.maxHp));
            m += std::max(0.0f, missing) * 0.55f;
            break;
        }
        case CharId::Robinette: m += static_cast<float>(player_.gold) * 0.0006f; break;
        case CharId::Birdo:     if (!player_.grounded) m += 0.01f * static_cast<float>(player_.level); break;
        case CharId::Noelle:    m += 0.04f * static_cast<float>(countFrozenEnemies()); break;
        default: break;
    }
    return m;
}

void GameSim::rebuildSpatialHash() {
    std::memset(hashHead_, -1, sizeof(hashHead_));
    maxActiveEnemyIdx_ = -1;
    for (int i = 0; i < MAX_ENEMIES; ++i) {
        const Enemy& e = enemies_[i];
        if (!e.active) {
            enemySnaps_[i].radius = -1.0f;
            continue;
        }
        if (i > maxActiveEnemyIdx_) maxActiveEnemyIdx_ = i;
        enemySnaps_[i] = {e.pos.x, e.pos.y, e.pos.z, e.radius};
        int cx = static_cast<int>((e.pos.x + ARENA_HALF_SIZE) * HASH_INV_CELL);
        int cz = static_cast<int>((e.pos.z + ARENA_HALF_SIZE) * HASH_INV_CELL);
        if (cx < 0) cx = 0; else if (cx > HASH_CELL_MASK) cx = HASH_CELL_MASK;
        if (cz < 0) cz = 0; else if (cz > HASH_CELL_MASK) cz = HASH_CELL_MASK;
        int cell = (cz * HASH_GRID_SIZE) + cx;
        hashNext_[i] = hashHead_[cell];
        hashHead_[cell] = i;
    }
}

int GameSim::findNearestEnemy(const Vec3& pos, float maxDist) const {
    int best = -1;
    float bestSq = maxDist * maxDist;
    int cr = static_cast<int>(std::ceil(maxDist * HASH_INV_CELL));
    int cx0 = static_cast<int>(std::floor((pos.x + ARENA_HALF_SIZE) * HASH_INV_CELL));
    int cz0 = static_cast<int>(std::floor((pos.z + ARENA_HALF_SIZE) * HASH_INV_CELL));

    for (int dz = -cr; dz <= cr; ++dz) {
        int cz = cz0 + dz;
        if (cz < 0 || cz >= HASH_GRID_SIZE) continue;
        for (int dx = -cr; dx <= cr; ++dx) {
            int cx = cx0 + dx;
            if (cx < 0 || cx >= HASH_GRID_SIZE) continue;
            for (int i = hashHead_[cz * HASH_GRID_SIZE + cx]; i != -1; i = hashNext_[i]) {
                if (!enemies_[i].active) continue;
                Vec3 d = enemies_[i].pos - pos;
                float dSq = d.lengthSqXZ();
                if (dSq < bestSq) { bestSq = dSq; best = i; }
            }
        }
    }
    return best;
}

void GameSim::step(float dt, const InputState& in) {
    if (dt <= 0.0f) return;
    if (dt > 0.05f) dt = 0.05f;

    if (mode_ == GameMode::Title) {
        if (in.upPressed) selectedMenuIdx_ = (selectedMenuIdx_ + 5) % 6;
        if (in.downPressed) selectedMenuIdx_ = (selectedMenuIdx_ + 1) % 6;
        if (in.confirmPressed) {
            if (selectedMenuIdx_ == 0 || selectedMenuIdx_ == 1) mode_ = GameMode::CharSelect;
            else if (selectedMenuIdx_ == 4) lowPerfMode_ = !lowPerfMode_;
            else mode_ = GameMode::CharSelect;
        }
        return;
    }
    if (mode_ == GameMode::CharSelect) {
        constexpr int kCharCount = static_cast<int>(CharId::COUNT);
        if (in.rightPressed) selectedCharIdx_ = (selectedCharIdx_ + 1) % kCharCount;
        if (in.leftPressed) selectedCharIdx_ = (selectedCharIdx_ + kCharCount - 1) % kCharCount;
        if (in.downPressed) selectedCharIdx_ = (selectedCharIdx_ + 5) % kCharCount;
        if (in.upPressed) selectedCharIdx_ = (selectedCharIdx_ + kCharCount - 5) % kCharCount;
        if (in.cancelPressed) { mode_ = GameMode::Title; return; }
        CharId sel = static_cast<CharId>(selectedCharIdx_);
        if (in.interactPressed) tryUnlockCharacter(sel);
        if (in.confirmPressed && isCharacterUnlocked(sel)) resetRun(sel, stage_, tier_);
        return;
    }
    if (mode_ == GameMode::ChestRoll) {
        updateChestRoll(dt, in);
        return;
    }
    if (mode_ == GameMode::LevelUp || mode_ == GameMode::ShrineOffer) {
        if (in.upPressed || in.leftPressed) selectedOfferIdx_ = (selectedOfferIdx_ + 2) % 3;
        if (in.downPressed || in.rightPressed) selectedOfferIdx_ = (selectedOfferIdx_ + 1) % 3;
        if (in.interactPressed) { rerollOffers(); return; }
        if (in.cancelPressed) { skipOffers(); return; }
        if (in.perfModeToggle) { banishSelectedOffer(); return; }
        if (in.confirmPressed) selectOffer(selectedOfferIdx_);
        return;
    }
    if (mode_ == GameMode::Paused) {
        if (in.upPressed) selectedPauseIdx_ = (selectedPauseIdx_ + 3) % 4;
        if (in.downPressed) selectedPauseIdx_ = (selectedPauseIdx_ + 1) % 4;
        if (in.pausePressed || in.cancelPressed) { mode_ = GameMode::Playing; return; }
        if (in.confirmPressed) {
            if (selectedPauseIdx_ == 0) mode_ = GameMode::Playing;
            else if (selectedPauseIdx_ == 1) { showFullMap_ = !showFullMap_; mode_ = GameMode::Playing; }
            else if (selectedPauseIdx_ == 2) lowPerfMode_ = !lowPerfMode_;
            else mode_ = GameMode::Title;
        }
        return;
    }
    if (mode_ == GameMode::GameOver || mode_ == GameMode::Victory) {
        if (in.confirmPressed) mode_ = GameMode::CharSelect;
        return;
    }

    if (in.pausePressed) { mode_ = GameMode::Paused; return; }
    if (in.mapTogglePressed) showFullMap_ = !showFullMap_;

    physAccum_ += dt;
    int substeps = 0;
    while (physAccum_ >= kFixedDt && substeps < 2) {
        fixedTick(kFixedDt, in);
        physAccum_ -= kFixedDt;
        substeps++;
    }
    if (substeps == 2) physAccum_ = 0.0f;
}

void GameSim::fixedTick(float dt, const InputState& in) {
    tickCounter_++;

    stageTimer_ -= dt;
    if (stageTimer_ <= 0.0f) { stageTimer_ = 0.0f; finalSwarm_ = true; }

    if (!miniBoss7Triggered_ && stageTimer_ <= 420.0f) {
        miniBoss7Triggered_ = true;
        spawnEnemy(EnemyKind::MiniBoss, player_.pos + Vec3{24.0f, 0.0f, 0.0f});
    }
    if (!swarm6Triggered_ && stageTimer_ <= 360.0f) {
        swarm6Triggered_ = true;
        for (int i = 0; i < 24; ++i) {
            float a = (static_cast<float>(i) / 24.0f) * 2.0f * kPi;
            spawnEnemy(EnemyKind::Goblin, player_.pos + Vec3{std::cos(a) * 28.0f, 0.0f, std::sin(a) * 28.0f});
        }
    }
    if (!swarm3Triggered_ && stageTimer_ <= 180.0f) {
        swarm3Triggered_ = true;
        for (int i = 0; i < 32; ++i) {
            float a = (static_cast<float>(i) / 32.0f) * 2.0f * kPi;
            spawnEnemy((i % 4 == 0) ? EnemyKind::Baneling : EnemyKind::Skeleton,
                       player_.pos + Vec3{std::cos(a) * 26.0f, 0.0f, std::sin(a) * 26.0f});
        }
    }
    if (!miniBoss2Triggered_ && stageTimer_ <= 120.0f) {
        miniBoss2Triggered_ = true;
        spawnEnemy(EnemyKind::MiniBoss, player_.pos + Vec3{-24.0f, 0.0f, 12.0f});
    }

    updatePlayerPhysics(dt, in);
    rebuildSpatialHash();
    updateCharacterPassives(dt);
    updateWeapons(dt);
    updateProjectiles(dt);
    updateEnemiesPhysics(dt);
    updateSpawning(dt);
    updateStructures(dt, in);
    updateXpOrbs(dt);
    updatePowerUps(dt);

    // Passive HP Regen + Campfire item (extra heal while standing still)
    float regen = player_.stats.hpRegenPerMin;
    if (player_.items[static_cast<int>(ItemId::Campfire)] > 0 && player_.vel.lengthSqXZ() < 0.2f) {
        regen += 45.0f * static_cast<float>(player_.items[static_cast<int>(ItemId::Campfire)]);
    }
    if (regen > 0.0f && player_.stats.hp < player_.stats.maxHp) {
        player_.stats.hp = std::min(player_.stats.maxHp, player_.stats.hp + (regen / 60.0f) * dt);
    }

    if (player_.stats.shieldRegenDelay > 0.0f) {
        player_.stats.shieldRegenDelay -= dt;
    } else if (player_.stats.shield < player_.stats.maxShield) {
        player_.stats.shield = std::min(player_.stats.maxShield, player_.stats.shield + 8.0f * dt);
    }

    if (player_.invulnTimer > 0.0f) player_.invulnTimer -= dt;
    if (player_.hitShakeTimer > 0.0f) player_.hitShakeTimer = std::max(0.0f, player_.hitShakeTimer - dt);
    player_.runScore += dt * (1.0f + player_.stats.difficulty);
    if (pendingStageAdvance_ && mode_ == GameMode::Playing) {
        pendingStageAdvance_ = false;
        advanceStageOrWin();
    }
}

void GameSim::updateCharacterPassives(float dt) {
    if (player_.charId == CharId::Calcium && player_.vel.lengthSqXZ() > 1.0f) {
        player_.calciumSpeedBonus = std::min(1.50f, player_.calciumSpeedBonus + 0.08f * dt);
    }
    if (player_.charId == CharId::Megachad && !player_.megachadFlexReady) {
        player_.megachadFlexTimer -= dt;
        if (player_.megachadFlexTimer <= 0.0f) player_.megachadFlexReady = true;
    }
    if (player_.charId == CharId::TonyMcZoom) {
        float spd = player_.vel.lengthXZ();
        if (spd > 1.0f) {
            player_.tonyZapCharge += spd * dt;
            if (player_.tonyZapCharge >= 28.0f) {
                player_.tonyZapCharge = 0.0f;
                int target = findNearestEnemy(player_.pos, 26.0f);
                if (target >= 0) {
                    damageEnemy(target, 32.0f * computeEffectiveDamageMult(), {0.0f, 0.0f, 0.0f}, 6.0f);
                }
            }
        }
    }
    if (player_.charId == CharId::Bush) {
        player_.bushMarkTimer -= dt;
        if (player_.bushMarkTimer <= 0.0f) {
            player_.bushMarkTimer = 3.0f;
            int idx = randRange(0, MAX_ENEMIES - 1);
            for (int off = 0; off < MAX_ENEMIES; ++off) {
                int cand = (idx + off) % MAX_ENEMIES;
                if (enemies_[cand].active && !enemies_[cand].marked) {
                    enemies_[cand].marked = true;
                    break;
                }
            }
        }
    }
}

void GameSim::updatePlayerPhysics(float dt, const InputState& in) {
    player_.yaw -= in.lookX * 2.6f * dt;
    player_.pitch = std::max(-0.25f, std::min(1.05f, player_.pitch - in.lookY * 1.8f * dt));

    Vec3 fwd{std::sin(player_.yaw), 0.0f, std::cos(player_.yaw)};
    Vec3 right{-std::cos(player_.yaw), 0.0f, std::sin(player_.yaw)};
    Vec3 wishDir = fwd * in.moveY + right * in.moveX;
    float wishMag = wishDir.lengthXZ();
    if (wishMag > 1.0f) { wishDir.x /= wishMag; wishDir.z /= wishMag; wishMag = 1.0f; }

    if (in.jumpPressed) player_.jumpBufferTimer = 0.12f;
    else if (player_.jumpBufferTimer > 0.0f) player_.jumpBufferTimer -= dt;

    if (player_.grounded) player_.coyoteTimer = 0.10f;
    else if (player_.coyoteTimer > 0.0f) player_.coyoteTimer -= dt;

    Vec3 groundNormal = sampleNormal(player_.pos.x, player_.pos.z);
    bool inMud = isWaterOrMud(player_.pos.x, player_.pos.z);
    player_.sliding = player_.grounded && in.slideHeld;

    float baseSpeed = player_.stats.moveSpeed * (1.0f + player_.calciumSpeedBonus);
    if (inMud) baseSpeed *= 0.4f;

    float slopeFactor = 1.0f;
    if (player_.grounded && wishMag > 0.05f) {
        float slopeDot = wishDir.x * groundNormal.x + wishDir.z * groundNormal.z;
        if (slopeDot < 0.0f) slopeFactor = std::max(0.55f, 1.0f + slopeDot * 1.5f);
    }

    if (player_.grounded && !player_.sliding) {
        float friction = 8.5f;
        float speedXZ = player_.vel.lengthXZ();
        if (speedXZ > 0.01f) {
            float drop = speedXZ * friction * dt;
            float newSpd = std::max(0.0f, speedXZ - drop) / speedXZ;
            player_.vel.x *= newSpd;
            player_.vel.z *= newSpd;
        }
        float wishSpd = baseSpeed * player_.bhopMomentum * slopeFactor * wishMag;
        float currentDot = player_.vel.x * wishDir.x + player_.vel.z * wishDir.z;
        float addSpd = wishSpd - currentDot;
        if (addSpd > 0.0f) {
            float accelSpd = std::min(addSpd, 10.0f * baseSpeed * dt);
            player_.vel.x += wishDir.x * accelSpd;
            player_.vel.z += wishDir.z * accelSpd;
        }
        player_.bhopMomentum = std::max(1.0f, player_.bhopMomentum - 0.55f * dt);
    } else if (player_.sliding) {
        float slideFriction = 1.1f;
        player_.vel.x *= std::max(0.0f, 1.0f - slideFriction * dt);
        player_.vel.z *= std::max(0.0f, 1.0f - slideFriction * dt);
        player_.vel.x += groundNormal.x * 26.0f * dt;
        player_.vel.z += groundNormal.z * 26.0f * dt;
        player_.vel.x += wishDir.x * baseSpeed * 0.15f * 6.0f * dt;
        player_.vel.z += wishDir.z * baseSpeed * 0.15f * 6.0f * dt;
    } else {
        float wishSpd = baseSpeed * 0.45f * wishMag;
        float currentDot = player_.vel.x * wishDir.x + player_.vel.z * wishDir.z;
        float addSpd = wishSpd - currentDot;
        if (addSpd > 0.0f) {
            float accelSpd = std::min(addSpd, 5.5f * baseSpeed * dt);
            player_.vel.x += wishDir.x * accelSpd;
            player_.vel.z += wishDir.z * accelSpd;
        }
    }

    float spdXZ = player_.vel.lengthXZ();
    if (spdXZ > kMaxPlayerSpeed) {
        float s = kMaxPlayerSpeed / spdXZ;
        player_.vel.x *= s;
        player_.vel.z *= s;
    }

    if (player_.jumpBufferTimer > 0.0f) {
        if (player_.coyoteTimer > 0.0f) {
            player_.vel.y = 11.4f;
            player_.grounded = false;
            player_.coyoteTimer = 0.0f;
            player_.jumpBufferTimer = 0.0f;
            player_.bhopMomentum = std::min(1.70f, player_.bhopMomentum + 0.09f);
        } else if (player_.airJumpsLeft > 0) {
            player_.vel.y = 10.8f;
            player_.airJumpsLeft--;
            player_.jumpBufferTimer = 0.0f;
        }
    }

    float limit = ARENA_HALF_SIZE - 2.0f;
    bool nearWall = (std::fabs(player_.pos.x) >= limit - 0.5f) || (std::fabs(player_.pos.z) >= limit - 0.5f);
    if (player_.charId == CharId::Monke && nearWall && in.jumpHeld) {
        player_.vel.y = 8.0f;
    } else {
        float gravity = (player_.charId == CharId::Birdo && in.jumpHeld && player_.vel.y < 0.0f) ? 6.0f : 28.0f;
        player_.vel.y -= gravity * dt;
    }

    player_.pos += player_.vel * dt;

    if (player_.pos.x > limit)  { player_.pos.x = limit;  if (player_.vel.x > 0) player_.vel.x = 0; }
    if (player_.pos.x < -limit) { player_.pos.x = -limit; if (player_.vel.x < 0) player_.vel.x = 0; }
    if (player_.pos.z > limit)  { player_.pos.z = limit;  if (player_.vel.z > 0) player_.vel.z = 0; }
    if (player_.pos.z < -limit) { player_.pos.z = -limit; if (player_.vel.z < 0) player_.vel.z = 0; }

    float groundY = sampleHeight(player_.pos.x, player_.pos.z);
    if (player_.pos.y <= groundY) {
        player_.pos.y = groundY;
        float vDotN = dot3(player_.vel, groundNormal);
        if (vDotN < 0.0f) {
            player_.vel.x -= groundNormal.x * vDotN * 0.25f;
            player_.vel.z -= groundNormal.z * vDotN * 0.25f;
        }
        player_.vel.y = 0.0f;
        player_.grounded = true;
        player_.airJumpsLeft = player_.stats.extraJumps;
    } else if (player_.pos.y > groundY + 0.15f) {
        player_.grounded = false;
    }
}

void GameSim::updateWeapons(float dt) {
    float ocMult = (player_.overchargeTimer > 0.0f) ? 2.0f : 1.0f;
    for (int i = 0; i < MAX_EQUIP_WEAPONS; ++i) {
        EquippedWeapon& w = player_.weapons[i];
        if (!w.active) continue;
        w.timer -= dt;
        if (w.timer <= 0.0f) {
            const WeaponDef& def = kWeapons[static_cast<int>(w.id)];
            float cd = def.baseCooldown / std::max(0.25f, (player_.stats.attackSpeedMult + w.bonusCooldown) * ocMult);
            w.timer = std::max(0.06f, cd);
            fireWeapon(w);
        }
    }
}

void GameSim::fireWeapon(EquippedWeapon& w) {
    const WeaponDef& def = kWeapons[static_cast<int>(w.id)];
    int count = computeEffectiveProjectileCount(w);
    float dmg = (def.baseDamage + w.bonusDamage) * computeEffectiveDamageMult();
    float size = def.baseSize * (1.0f + w.bonusSize) * player_.stats.sizeMult;
    float dur = def.baseDuration * player_.stats.durationMult;
    float spd = def.baseSpeed * player_.stats.projSpeedMult;
    float kb = def.baseKnockback * player_.stats.knockbackMult;

    int targetIdx = findNearestEnemy(player_.pos, 42.0f);
    float baseAngle = player_.yaw;
    if (targetIdx >= 0) {
        Vec3 d = enemies_[targetIdx].pos - player_.pos;
        baseAngle = std::atan2(d.x, d.z);
    }

    if (def.kind == WeaponKind::AuraRing || def.kind == WeaponKind::ShieldPulse) {
        float r = size;
        for (int i = 0; i < MAX_ENEMIES; ++i) {
            if (!enemies_[i].active) continue;
            Vec3 d = enemies_[i].pos - player_.pos;
            if (d.lengthSqXZ() <= (r + enemies_[i].radius) * (r + enemies_[i].radius)) {
                damageEnemy(i, dmg, d.normalizedXZ(), kb);
                if (w.id == WeaponId::Frostwalker) enemies_[i].freezeTimer = 2.0f * player_.stats.durationMult;
            }
        }
        return;
    }

    if (def.kind == WeaponKind::ChainZap) {
        Vec3 origin = player_.pos;
        int cur = targetIdx;
        int chains = std::min(6, 2 + count);
        for (int c = 0; c < chains && cur >= 0; ++c) {
            Vec3 hitPos = enemies_[cur].pos;
            damageEnemy(cur, dmg * std::pow(0.85f, static_cast<float>(c)), (hitPos - origin).normalizedXZ(), kb);
            origin = hitPos;
            int next = -1;
            float bestSq = 18.0f * 18.0f;
            for (int j = 0; j < MAX_ENEMIES; ++j) {
                if (!enemies_[j].active || j == cur) continue;
                float dSq = (enemies_[j].pos - origin).lengthSqXZ();
                if (dSq > 0.25f && dSq < bestSq) { bestSq = dSq; next = j; }
            }
            cur = next;
        }
        return;
    }

    bool gravityArc = (w.id == WeaponId::Axe || w.id == WeaponId::PoisonFlask);

    for (int c = 0; c < count; ++c) {
        int slot = -1;
        for (int p = 0; p < MAX_PROJECTILES; ++p) {
            if (!projectiles_[p].active) { slot = p; break; }
        }
        if (slot < 0) return;

        float spread = (count > 1) ? ((static_cast<float>(c) / (count - 1)) - 0.5f) * 0.45f : 0.0f;
        float ang = baseAngle + spread;
        Vec3 dir{std::sin(ang), 0.0f, std::cos(ang)};

        Projectile& pr = projectiles_[slot];
        pr = Projectile{};
        pr.active = true;
        pr.source = w.id;
        pr.kind = def.kind;
        pr.enemyOwned = false;
        pr.useGravity = gravityArc;
        pr.origin = player_.pos + Vec3{0.0f, 1.0f, 0.0f};
        pr.pos = pr.origin + dir * ((def.kind == WeaponKind::MeleeArc) ? size * 0.85f : 0.8f);
        pr.vel = (def.kind == WeaponKind::MeleeArc) ? Vec3{} : Vec3{dir.x * spd, gravityArc ? 8.5f : 0.0f, dir.z * spd};
        pr.damage = dmg;
        pr.radius = (def.kind == WeaponKind::MeleeArc) ? size : (0.55f * size);
        pr.knockback = kb;
        pr.life = dur;
        pr.maxLife = dur;
        pr.returning = false;
        pr.piercesLeft = (def.kind == WeaponKind::VortexAoE || def.kind == WeaponKind::MeleeArc || w.id == WeaponId::SniperRifle) ? 99 : 1;
        pr.color = def.color;
    }
}

void GameSim::spawnEnemyProjectile(const Vec3& pos, const Vec3& vel, float dmg, float radius, Color4 col) {
    for (int p = 0; p < MAX_PROJECTILES; ++p) {
        if (!projectiles_[p].active) {
            projectiles_[p] = Projectile{};
            projectiles_[p].active = true;
            projectiles_[p].enemyOwned = true;
            projectiles_[p].kind = WeaponKind::Projectile;
            projectiles_[p].pos = pos;
            projectiles_[p].vel = vel;
            projectiles_[p].damage = dmg;
            projectiles_[p].radius = radius;
            projectiles_[p].life = 3.5f;
            projectiles_[p].maxLife = 3.5f;
            projectiles_[p].color = col;
            return;
        }
    }
}

void GameSim::updateBossAI(Enemy& e, const Vec3& dir, float dt) {
    if (e.bossShieldTimer > 0.0f) e.bossShieldTimer -= dt;

    float hpFrac = e.hp / std::max(1.0f, e.maxHp);
    uint8_t newPhase = (hpFrac <= 0.33f) ? 3 : (hpFrac <= 0.66f) ? 2 : 1;
    if (newPhase > e.bossPhase) {
        e.bossPhase = newPhase;
        emitAudio(AudioEvent::BossSpawn);
        if (e.bossType == BossArchetype::Chadbark && newPhase == 2) {
            for (int k = 0; k < 4; ++k) {
                float a = (static_cast<float>(k) / 4.0f) * 2.0f * kPi;
                spawnEnemy(EnemyKind::Goblin, e.pos + Vec3{std::cos(a) * 5.0f, 0.0f, std::sin(a) * 5.0f});
            }
        } else if (e.bossType == BossArchetype::Anubis && newPhase == 2) {
            for (int k = 0; k < 4; ++k) {
                float a = (static_cast<float>(k) / 4.0f) * 2.0f * kPi;
                spawnEnemy(EnemyKind::Skeleton, e.pos + Vec3{std::cos(a) * 5.0f, 0.0f, std::sin(a) * 5.0f});
            }
        } else if (e.bossType == BossArchetype::BarkVader && newPhase == 2) {
            // Shield pylon phase: temporary 3.5s invuln + Baneling summon
            e.bossShieldTimer = 3.5f;
            spawnEnemy(EnemyKind::Baneling, e.pos + Vec3{5.0f, 0.0f, 0.0f});
            spawnEnemy(EnemyKind::Baneling, e.pos + Vec3{-5.0f, 0.0f, 0.0f});
        }
    }

    e.attackTimer -= dt;
    if (e.attackTimer > 0.0f) return;

    float baseDmg = 14.0f * (1.0f + player_.stats.difficulty * 0.5f);
    Vec3 origin = e.pos + Vec3{0.0f, 2.0f, 0.0f};
    float baseAng = std::atan2(dir.x, dir.z);

    if (e.bossType == BossArchetype::Chadbark) {
        if (e.bossPhase == 1) {
            e.attackTimer = 2.0f;
            spawnEnemyProjectile(origin, dir * 16.0f, baseDmg, 0.85f, {255, 55, 55, 255});
        } else if (e.bossPhase == 2) {
            e.attackTimer = 2.2f;
            for (int k = 0; k < 6; ++k) {
                float a = (static_cast<float>(k) / 6.0f) * 2.0f * kPi;
                spawnEnemyProjectile(origin, {std::sin(a) * 14.0f, 0.0f, std::cos(a) * 14.0f}, baseDmg, 0.8f, {255, 110, 40, 255});
            }
        } else {
            e.attackTimer = 1.15f;
            for (int k = -1; k <= 1; ++k) {
                float a = baseAng + k * 0.22f;
                spawnEnemyProjectile(origin, {std::sin(a) * 20.0f, 0.0f, std::cos(a) * 20.0f}, baseDmg * 1.15f, 0.85f, {255, 35, 35, 255});
            }
        }
    } else if (e.bossType == BossArchetype::Anubis) {
        if (e.bossPhase == 1) {
            e.attackTimer = 1.8f;
            for (int k = -1; k <= 1; k += 2) {
                float a = baseAng + k * 0.16f;
                spawnEnemyProjectile(origin, {std::sin(a) * 17.5f, 0.0f, std::cos(a) * 17.5f}, baseDmg, 0.8f, {255, 200, 50, 255});
            }
        } else if (e.bossPhase == 2) {
            e.attackTimer = 1.9f;
            for (int k = -2; k <= 2; ++k) {
                float a = baseAng + k * 0.25f;
                spawnEnemyProjectile(origin, {std::sin(a) * 16.0f, 0.0f, std::cos(a) * 16.0f}, baseDmg, 0.9f, {255, 165, 30, 255});
            }
        } else {
            e.attackTimer = 1.25f;
            for (int k = 0; k < 8; ++k) {
                float a = baseAng + (static_cast<float>(k) / 8.0f) * 2.0f * kPi;
                spawnEnemyProjectile(origin, {std::sin(a) * 18.0f, 0.0f, std::cos(a) * 18.0f}, baseDmg * 1.1f, 0.85f, {255, 220, 80, 255});
            }
        }
    } else {
        // Bark Vader (Crypt)
        if (e.bossPhase == 1) {
            e.attackTimer = 1.9f;
            spawnEnemyProjectile(origin, dir * 18.0f, baseDmg * 1.1f, 0.95f, {195, 70, 255, 255});
        } else {
            e.attackTimer = (e.bossPhase == 3) ? 1.1f : 1.75f;
            int n = (e.bossPhase == 3) ? 10 : 6;
            for (int k = 0; k < n; ++k) {
                float a = baseAng + (static_cast<float>(k) / n) * 2.0f * kPi;
                spawnEnemyProjectile(origin, {std::sin(a) * 17.0f, 0.0f, std::cos(a) * 17.0f}, baseDmg * 1.15f, 0.85f, {175, 45, 255, 255});
            }
        }
    }
}

void GameSim::updateProjectiles(float dt) {
    for (int i = 0; i < MAX_PROJECTILES; ++i) {
        Projectile& p = projectiles_[i];
        if (!p.active) continue;

        p.life -= dt;
        if (p.life <= 0.0f) { p.active = false; continue; }

        if (p.kind == WeaponKind::Boomerang && !p.returning && p.life < p.maxLife * 0.5f) p.returning = true;
        if (p.returning) {
            Vec3 back = (player_.pos + Vec3{0.0f, 1.0f, 0.0f} - p.pos).normalizedXZ();
            float spd = p.vel.lengthXZ();
            p.vel.x = back.x * spd;
            p.vel.z = back.z * spd;
        }

        if (p.useGravity) {
            p.vel.y -= 20.0f * dt;
            p.pos += p.vel * dt;
            float gy = sampleHeight(p.pos.x, p.pos.z) + 0.35f;
            if (p.pos.y <= gy) {
                p.pos.y = gy;
                p.vel.y = std::fabs(p.vel.y) * 0.45f;
                p.vel.x *= 0.85f;
                p.vel.z *= 0.85f;
            }
        } else {
            p.pos += p.vel * dt;
            p.pos.y = sampleHeight(p.pos.x, p.pos.z) + 1.0f;
        }

        if (p.enemyOwned) {
            Vec3 d = player_.pos - p.pos;
            if (d.lengthSqXZ() < (p.radius + 0.9f) * (p.radius + 0.9f)) {
                damagePlayer(p.damage);
                p.active = false;
            }
            continue;
        }

        for (int e = 0; e < MAX_ENEMIES; ++e) {
            if (!enemies_[e].active) continue;
            Vec3 d = enemies_[e].pos - p.pos;
            float hitR = p.radius + enemies_[e].radius;
            if (d.lengthSqXZ() <= hitR * hitR) {
                Vec3 push = (p.knockback < 0.0f) ? (p.pos - enemies_[e].pos).normalizedXZ() : d.normalizedXZ();
                damageEnemy(e, p.damage, push, std::abs(p.knockback), p.source == WeaponId::PoisonFlask);
                if (p.kind == WeaponKind::VortexAoE) {
                    enemies_[e].vel += push * ((p.knockback < 0.0f ? 28.0f : 4.0f) * dt);
                } else if (--p.piercesLeft <= 0) {
                    p.active = false;
                    break;
                }
            }
        }
    }
}

void GameSim::forceDamageFirstBoss(float dmg) {
    for (int i = 0; i < MAX_ENEMIES; ++i) {
        if (enemies_[i].active && enemies_[i].kind == EnemyKind::StageBoss) {
            damageEnemy(i, dmg, {0.0f, 0.0f, 0.0f}, 0.0f, false, false);
            return;
        }
    }
}

void GameSim::damageEnemy(int idx, float baseDmg, const Vec3& hitDir, float knockback, bool isPoison, bool allowChain) {
    Enemy& e = enemies_[idx];
    if (!e.active) return;
    if (e.bossShieldTimer > 0.0f) return; // Shield pylon active

    float dmg = baseDmg;
    if (e.marked) dmg *= 1.5f;

    if (player_.stats.critChance > 0.0f) {
        int guaranteed = static_cast<int>(std::floor(player_.stats.critChance));
        float rem = player_.stats.critChance - guaranteed;
        int crits = guaranteed + ((randFloat() < rem) ? 1 : 0);
        if (crits > 0) dmg *= player_.stats.critDamageMult + static_cast<float>(crits - 1) * 0.5f;
    }

    // Passive item proc checks: MoldyCheese (poison) & IceCrystal (freeze)
    int cheeseStacks = player_.items[static_cast<int>(ItemId::MoldyCheese)];
    if (cheeseStacks > 0 && randFloat() < std::min(0.85f, 0.20f * cheeseStacks)) isPoison = true;
    int iceStacks = player_.items[static_cast<int>(ItemId::IceCrystal)];
    if (iceStacks > 0 && randFloat() < std::min(0.75f, 0.15f * iceStacks)) {
        e.freezeTimer = 2.0f * player_.stats.durationMult;
    }

    bool wasPoisoned = (e.poisonTimer > 0.0f) || isPoison;
    e.hp -= dmg;
    e.flashTimer = 0.08f;
    emitAudio(AudioEvent::Hit);

    float invMass = 1.0f / std::max(0.5f, e.mass);
    float impulse = knockback * 3.2f * invMass;
    e.vel.x += hitDir.x * impulse;
    e.vel.z += hitDir.z * impulse;
    if (knockback > 2.5f && e.kind != EnemyKind::StageBoss) {
        e.vel.y = std::max(e.vel.y, std::min(7.5f, knockback * 0.7f * invMass));
    }

    if (isPoison) e.poisonTimer = 3.0f * player_.stats.durationMult;

    if (player_.stats.lifesteal > 0.0f) {
        int heal = static_cast<int>(std::floor(player_.stats.lifesteal));
        float rem = player_.stats.lifesteal - heal;
        if (randFloat() < rem) heal += 1;
        if (heal > 0) player_.stats.hp = std::min(player_.stats.maxHp, player_.stats.hp + static_cast<float>(heal));
    }

    if (e.hp <= 0.0f) {
        Vec3 deathPos = e.pos;
        EnemyKind deadKind = e.kind;
        int deadXp = e.xpValue;
        e.active = false;
        player_.kills++;
        profile_.totalKills++;
        emitAudio(AudioEvent::Kill);
        player_.runScore += (deadKind == EnemyKind::StageBoss) ? 500.0f : (deadKind == EnemyKind::MiniBoss ? 120.0f : 5.0f);
        spawnXpOrb(deathPos, deadXp, false);
        if (randFloat() < 0.12f * player_.stats.goldMult) {
            spawnXpOrb(deathPos + Vec3{0.5f, 0.0f, 0.0f}, 5, true);
        }
        if (randFloat() < 0.035f * (1.0f + player_.stats.luck * 0.25f)) {
            spawnPowerUp(static_cast<PowerUpKind>(randRange(0, static_cast<int>(PowerUpKind::COUNT) - 1)), deathPos);
        }

        if (allowChain && player_.charId == CharId::Amog && wasPoisoned) {
            for (int j = 0; j < MAX_ENEMIES; ++j) {
                if (!enemies_[j].active) continue;
                Vec3 d = enemies_[j].pos - deathPos;
                if (d.lengthSqXZ() <= 36.0f) {
                    damageEnemy(j, 14.0f * computeEffectiveDamageMult(), d.normalizedXZ(), 2.5f, true, false);
                }
            }
        }

        if (deadKind == EnemyKind::StageBoss && activeBossCount() == 0) {
            pendingStageAdvance_ = true;
        }
    }
}

void GameSim::damagePlayer(float rawDmg, int attackerIdx) {
    if (player_.invulnTimer > 0.0f) return;

    if (player_.charId == CharId::Megachad && player_.megachadFlexReady) {
        player_.megachadFlexReady = false;
        player_.megachadFlexTimer = std::max(1.5f, 6.0f - 0.2f * static_cast<float>(player_.level));
        player_.megachadFlexDmgBonus += 0.025f;
        player_.invulnTimer = 0.25f;
        return;
    }

    if (randFloat() < std::min(0.75f, player_.stats.evasion)) {
        if (player_.charId == CharId::Ninja && attackerIdx >= 0 && attackerIdx < MAX_ENEMIES && enemies_[attackerIdx].active) {
            if (enemies_[attackerIdx].kind != EnemyKind::StageBoss) {
                damageEnemy(attackerIdx, enemies_[attackerIdx].hp + 10.0f, {0.0f, 0.0f, 0.0f}, 0.0f);
            } else {
                damageEnemy(attackerIdx, enemies_[attackerIdx].maxHp * 0.1f, {0.0f, 0.0f, 0.0f}, 0.0f);
            }
        }
        return;
    }

    if (player_.charId == CharId::Calcium) player_.calciumSpeedBonus *= 0.5f;

    float armorTotal = player_.stats.armor + ((player_.armorBoostTimer > 0.0f) ? 0.35f : 0.0f);
    float dmg = rawDmg * (1.0f - std::min(0.80f, armorTotal));
    player_.invulnTimer = 0.35f;
    player_.hitShakeTimer = 0.25f;
    player_.stats.shieldRegenDelay = 5.0f;
    emitAudio(AudioEvent::PlayerHurt);

    if (player_.stats.shield > 0.0f) {
        float absorbed = std::min(player_.stats.shield, dmg);
        player_.stats.shield -= absorbed;
        dmg -= absorbed;
    }
    player_.stats.hp -= dmg;

    if (player_.stats.hp <= 0.0f) {
        player_.stats.hp = 0.0f;
        mode_ = GameMode::GameOver;
        profile_.silver += static_cast<uint32_t>(std::ceil(static_cast<float>(player_.silver) * player_.stats.silverMult));
        if (static_cast<uint32_t>(player_.runScore) > profile_.bestScore) profile_.bestScore = static_cast<uint32_t>(player_.runScore);
        if (static_cast<uint32_t>(player_.kills) > profile_.bestKills) profile_.bestKills = static_cast<uint32_t>(player_.kills);
        profileDirty_ = true;
    }
}

void GameSim::applyRadialImpulseHash(const Vec3& center, float radius, float impulse, int excludeIdx) {
    float rSq = radius * radius;
    int cr = static_cast<int>(std::ceil(radius * HASH_INV_CELL));
    int cx0 = static_cast<int>(std::floor((center.x + ARENA_HALF_SIZE) * HASH_INV_CELL));
    int cz0 = static_cast<int>(std::floor((center.z + ARENA_HALF_SIZE) * HASH_INV_CELL));
    for (int dz = -cr; dz <= cr; ++dz) {
        int cz = cz0 + dz;
        if (cz < 0 || cz >= HASH_GRID_SIZE) continue;
        for (int dx = -cr; dx <= cr; ++dx) {
            int cx = cx0 + dx;
            if (cx < 0 || cx >= HASH_GRID_SIZE) continue;
            for (int j = hashHead_[cz * HASH_GRID_SIZE + cx]; j != -1; j = hashNext_[j]) {
                if (j == excludeIdx || !enemies_[j].active) continue;
                float rx = enemies_[j].pos.x - center.x;
                float rz = enemies_[j].pos.z - center.z;
                float dSq = rx * rx + rz * rz;
                if (dSq > 1e-4f && dSq <= rSq) {
                    float invD = 1.0f / std::sqrt(dSq);
                    enemies_[j].vel.x += rx * invD * impulse;
                    enemies_[j].vel.z += rz * invD * impulse;
                }
            }
        }
    }
}

void GameSim::stepEnemiesRange(float dt, int startIdx, int endIdx, PhysicsReduction& out) {
    out.reset();
    int limitEnd = std::min(endIdx, maxActiveEnemyIdx_ + 1);
    if (startIdx >= limitEnd) return;

    const bool doFullSep = !lowPerfMode_;
    const bool hasThorns = (player_.stats.thorns > 0.0f);
    const float px = player_.pos.x;
    const float py = player_.pos.y;
    const float pz = player_.pos.z;
    const float steerBlend = std::min(1.0f, 5.5f * dt);
    const float eLimit = ARENA_HALF_SIZE - 2.0f;

    for (int i = startIdx; i < limitEnd; ++i) {
        Enemy& e = enemies_[i];
        if (!e.active) continue;

        if (e.flashTimer > 0.0f) e.flashTimer -= dt;
        if (e.freezeTimer > 0.0f) e.freezeTimer -= dt;
        if (e.poisonTimer > 0.0f) {
            e.poisonTimer -= dt;
            if (e.bossShieldTimer <= 0.0f) {
                e.hp -= 4.0f * dt;
                if (e.hp <= 0.0f) {
                    if (out.deferredCount < 256) {
                        out.deferredDmg[out.deferredCount++] = {i, 1.0f, 0.0f, 0.0f, 0.0f, true};
                    }
                    continue;
                }
            }
        }

        float dxP = px - e.pos.x;
        float dyP = py - e.pos.y;
        float dzP = pz - e.pos.z;
        float distSq = dxP * dxP + dzP * dzP;
        float dist = (distSq > 1e-10f) ? std::sqrt(distSq) : 0.0f;
        float invDist = (dist > 1e-5f) ? (1.0f / dist) : 0.0f;
        float dirX = dxP * invDist;
        float dirZ = dzP * invDist;

        float targetSpd = e.speed * (e.freezeTimer > 0.0f ? 0.35f : 1.0f);
        if (e.kind == EnemyKind::StageBoss && e.bossPhase == 3) targetSpd *= 1.35f;

        e.vel.x += (dirX * targetSpd - e.vel.x) * steerBlend;
        e.vel.z += (dirZ * targetSpd - e.vel.z) * steerBlend;

        if (doFullSep || ((static_cast<uint32_t>(i) + tickCounter_) & 1u) == 0u) {
            int cx0 = static_cast<int>((e.pos.x + ARENA_HALF_SIZE) * HASH_INV_CELL);
            int cz0 = static_cast<int>((e.pos.z + ARENA_HALF_SIZE) * HASH_INV_CELL);
            if (cx0 < 0) cx0 = 0; else if (cx0 > HASH_CELL_MASK) cx0 = HASH_CELL_MASK;
            if (cz0 < 0) cz0 = 0; else if (cz0 > HASH_CELL_MASK) cz0 = HASH_CELL_MASK;

            int checked = 0;
            int maxNeighbors = doFullSep ? 6 : 4;
            for (int j = hashHead_[cz0 * HASH_GRID_SIZE + cx0]; j != -1 && checked < maxNeighbors; j = hashNext_[j]) {
                if (j == i) continue;
                const EnemySnap& sn = enemySnaps_[j];
                if (sn.radius < 0.0f) continue;
                checked++;
                float dx = e.pos.x - sn.x;
                float dz = e.pos.z - sn.z;
                float minSep = e.radius + sn.radius;
                float dSq = dx * dx + dz * dz;
                if (dSq > 1e-4f && dSq < minSep * minSep) {
                    float d = std::sqrt(dSq);
                    float push = (minSep - d) * 27.0f * dt / d;
                    e.vel.x += dx * push;
                    e.vel.z += dz * push;
                    // Megabonk feature: enemies climb on top of each other when crowded below the player
                    if (dyP > 0.6f && e.pos.y < sn.y + sn.radius * 1.4f && e.pos.y < py + 0.5f) {
                        if (e.vel.y < 4.8f) e.vel.y = 4.8f;
                    }
                }
            }
        }

        float eSpdSq = e.vel.x * e.vel.x + e.vel.z * e.vel.z;
        float maxESpd = std::max(18.0f, e.speed * 3.0f);
        if (eSpdSq > maxESpd * maxESpd) {
            float s = maxESpd / std::sqrt(eSpdSq);
            e.vel.x *= s;
            e.vel.z *= s;
        }
        e.vel.y -= 24.0f * dt;
        e.pos.x += e.vel.x * dt;
        e.pos.y += e.vel.y * dt;
        e.pos.z += e.vel.z * dt;
        if (e.pos.x > eLimit)  { e.pos.x = eLimit;  if (e.vel.x > 0.0f) e.vel.x = 0.0f; }
        if (e.pos.x < -eLimit) { e.pos.x = -eLimit; if (e.vel.x < 0.0f) e.vel.x = 0.0f; }
        if (e.pos.z > eLimit)  { e.pos.z = eLimit;  if (e.vel.z > 0.0f) e.vel.z = 0.0f; }
        if (e.pos.z < -eLimit) { e.pos.z = -eLimit; if (e.vel.z < 0.0f) e.vel.z = 0.0f; }

        float groundY = sampleHeight(e.pos.x, e.pos.z);
        if (groundY > e.pos.y + 0.25f) {
            if (e.vel.y < 5.2f) e.vel.y = 5.2f;
        }
        if (e.pos.y <= groundY) { e.pos.y = groundY; e.vel.y = 0.0f; }

        if (e.kind == EnemyKind::StageBoss && out.bossUpdateCount < 16) {
            out.bossUpdateIndices[out.bossUpdateCount++] = i;
        }

        if (dist < e.radius + 0.9f && std::fabs(dyP) < (e.radius + 1.4f)) {
            if (e.damage > out.maxPlayerDmg) {
                out.maxPlayerDmg = e.damage;
                out.bestAttackerIdx = i;
            }
            if (hasThorns && out.deferredCount < 256) {
                out.deferredDmg[out.deferredCount++] = {i, player_.stats.thorns, -dirX, -dirZ, 2.5f, false};
            }
            if (e.kind == EnemyKind::Baneling && out.banelingCount < 64) {
                out.banelingHits[out.banelingCount++] = {i, e.pos.x, e.pos.y, e.pos.z, dirX, dirZ};
                out.audioMask |= static_cast<uint32_t>(AudioEvent::Nuke);
                e.active = false;
            }
        }
    }
}

void GameSim::mergePhysicsReductions(float dt, const PhysicsReduction& r0, const PhysicsReduction& r1) {
    audioEventMask_ |= (r0.audioMask | r1.audioMask);

    const PhysicsReduction* list[2] = {&r0, &r1};
    // 1. Boss AI updates on Core 0 (safe to spawn minions & projectiles)
    for (int w = 0; w < 2; ++w) {
        const PhysicsReduction& r = *list[w];
        for (int b = 0; b < r.bossUpdateCount; ++b) {
            int idx = r.bossUpdateIndices[b];
            if (idx >= 0 && idx < MAX_ENEMIES && enemies_[idx].active) {
                Vec3 dir = (player_.pos - enemies_[idx].pos).normalizedXZ();
                updateBossAI(enemies_[idx], dir, dt);
            }
        }
    }

    // 2. Single highest-damage player hit for the tick
    float bestDmg = 0.0f;
    int bestAtt = -1;
    if (r0.maxPlayerDmg >= r1.maxPlayerDmg) {
        bestDmg = r0.maxPlayerDmg;
        bestAtt = r0.bestAttackerIdx;
    } else {
        bestDmg = r1.maxPlayerDmg;
        bestAtt = r1.bestAttackerIdx;
    }
    if (bestDmg > 0.0f) {
        damagePlayer(bestDmg, bestAtt);
    }

    // 3. Deferred poison kills & thorns hits
    for (int w = 0; w < 2; ++w) {
        const PhysicsReduction& r = *list[w];
        for (int k = 0; k < r.deferredCount; ++k) {
            const DeferredEnemyDmg& d = r.deferredDmg[k];
            if (d.idx >= 0 && d.idx < MAX_ENEMIES && enemies_[d.idx].active) {
                damageEnemy(d.idx, d.dmg, {d.dirX, 0.0f, d.dirZ}, d.knockback, d.isPoison);
            }
        }
    }

    // 4. Baneling knockback blasts (O(local cells) via spatial hash)
    for (int w = 0; w < 2; ++w) {
        const PhysicsReduction& r = *list[w];
        for (int k = 0; k < r.banelingCount; ++k) {
            const BanelingHit& bh = r.banelingHits[k];
            player_.vel.x += bh.dirX * 10.0f;
            player_.vel.z += bh.dirZ * 10.0f;
            player_.vel.y = std::max(player_.vel.y, 5.5f);
            player_.hitShakeTimer = 0.35f;
            applyRadialImpulseHash({bh.px, bh.py, bh.pz}, 6.0f, 8.0f, bh.idx);
        }
    }
}

void GameSim::updateEnemiesPhysics(float dt) {
    if (maxActiveEnemyIdx_ < 0) return;

    if (parallelDispatchFn_) {
        parallelDispatchFn_(this, dt, parallelDispatchCtx_);
    } else {
        constexpr int kSplit = MAX_ENEMIES / 2;
        stepEnemiesRange(dt, 0, kSplit, physicsRed_[0]);
        stepEnemiesRange(dt, kSplit, MAX_ENEMIES, physicsRed_[1]);
    }
    mergePhysicsReductions(dt, physicsRed_[0], physicsRed_[1]);
}

void GameSim::updateSpawning(float dt) {
    float elapsed = STAGE_DURATION - stageTimer_;
    float rate = finalSwarm_ ? 14.0f : (1.5f + (elapsed / 60.0f) * 1.4f);
    rate *= (1.0f + player_.stats.difficulty);

    spawnAccum_ += dt * rate;
    while (spawnAccum_ >= 1.0f) {
        spawnAccum_ -= 1.0f;
        float a = randFloat() * 2.0f * kPi;
        float dist = 24.0f + randFloat() * 14.0f;
        Vec3 pos = player_.pos + Vec3{std::cos(a) * dist, 0.0f, std::sin(a) * dist};
        EnemyKind kind = (randFloat() < 0.08f) ? EnemyKind::Elite
                       : (randFloat() < 0.25f) ? EnemyKind::Skeleton
                       : EnemyKind::Goblin;
        spawnEnemy(kind, pos);
    }
}

void GameSim::spawnEnemy(EnemyKind kind, const Vec3& pos) {
    int slot = -1;
    for (int i = 0; i < MAX_ENEMIES; ++i) {
        if (!enemies_[i].active) { slot = i; break; }
    }
    if (slot < 0) return;

    float diffScale = 1.0f + player_.stats.difficulty + (currentStageNum_ - 1) * 0.55f;
    if (slot > maxActiveEnemyIdx_) maxActiveEnemyIdx_ = slot;
    Enemy& e = enemies_[slot];
    e = Enemy{};
    e.active = true;
    e.kind = kind;
    e.pos = pos;
    e.pos.y = sampleHeight(pos.x, pos.z);

    switch (kind) {
        case EnemyKind::Goblin:    e.maxHp = 22 * diffScale;   e.speed = 4.5f; e.damage = 7;  e.radius = 0.7f;  e.mass = 0.9f;  e.xpValue = 3;   break;
        case EnemyKind::Skeleton:  e.maxHp = 34 * diffScale;   e.speed = 5.2f; e.damage = 9;  e.radius = 0.8f;  e.mass = 1.0f;  e.xpValue = 5;   break;
        case EnemyKind::Baneling:  e.maxHp = 18 * diffScale;   e.speed = 7.4f; e.damage = 22; e.radius = 0.75f; e.mass = 0.7f;  e.xpValue = 6;   break;
        case EnemyKind::Elite:     e.maxHp = 95 * diffScale;   e.speed = 4.8f; e.damage = 14; e.radius = 1.15f; e.mass = 2.2f;  e.xpValue = 16;  break;
        case EnemyKind::MiniBoss:  e.maxHp = 420 * diffScale;  e.speed = 4.2f; e.damage = 20; e.radius = 1.6f;  e.mass = 5.0f;  e.xpValue = 50;  break;
        case EnemyKind::StageBoss:
            e.maxHp = 1400 * diffScale;
            e.speed = 4.0f;
            e.damage = 24;
            e.radius = 2.4f;
            e.mass = 16.0f;
            e.xpValue = 180;
            e.attackTimer = 1.8f;
            e.bossPhase = 1;
            e.bossType = (stage_ == StageId::Forest) ? BossArchetype::Chadbark
                       : (stage_ == StageId::Desert) ? BossArchetype::Anubis
                       : BossArchetype::BarkVader;
            break;
    }
    e.hp = e.maxHp;
}

void GameSim::updateStructures(float dt, const InputState& in) {
    activeShrineCharge_ = 0.0f;
    activeShrineIsGold_ = false;
    nearbyPrompt_ = nullptr;
    for (int i = 0; i < MAX_STRUCTURES; ++i) {
        if (mode_ != GameMode::Playing) break;
        Structure& s = structures_[i];
        if (!s.active) continue;
        Vec3 d = player_.pos - s.pos;
        float dist = d.lengthXZ();
        if (dist < 22.0f) s.discovered = true;
        if (s.completed) continue;

        if (s.kind == StructureKind::ChargeShrine || s.kind == StructureKind::GoldenChargeShrine) {
            if (dist <= s.radius) {
                s.charge += dt * 0.20f;
                activeShrineCharge_ = std::min(1.0f, s.charge);
                activeShrineIsGold_ = (s.kind == StructureKind::GoldenChargeShrine);
                if (s.charge >= 1.0f) {
                    s.charge = 1.0f;
                    s.completed = true;
                    shrinesCharged_++;
                    profile_.totalShrinesCharged++;
                    emitAudio(AudioEvent::Shrine);
                    rollOffers(true, s.kind == StructureKind::GoldenChargeShrine);
                    mode_ = GameMode::ShrineOffer;
                }
            }
        } else if (dist <= s.radius) {
            if (s.kind == StructureKind::Pot || s.kind == StructureKind::SilverPot) {
                s.completed = true;
                s.active = false;
                profile_.totalPotsBroken++;
                if (s.kind == StructureKind::SilverPot) {
                    player_.silver += static_cast<int>(std::ceil(2.0f * player_.stats.silverMult));
                } else {
                    spawnXpOrb(s.pos, 4, true);
                }
            } else if (s.kind == StructureKind::ChallengeShrine) {
                nearbyPrompt_ = "SQ: CHALLENGE SHRINE";
                if (!in.interactPressed) continue;
                s.completed = true;
                emitAudio(AudioEvent::Shrine);
                for (int k = 0; k < 4; ++k) {
                    float a = (static_cast<float>(k) / 4.0f) * 2.0f * kPi;
                    spawnEnemy(EnemyKind::Elite, s.pos + Vec3{std::cos(a) * 6.0f, 0.0f, std::sin(a) * 6.0f});
                }
                rollOffers(true, false);
                mode_ = GameMode::ShrineOffer;
            } else if (s.kind == StructureKind::MoaiShrine) {
                nearbyPrompt_ = "SQ: MOAI SHRINE";
                if (!in.interactPressed) continue;
                s.completed = true;
                emitAudio(AudioEvent::Shrine);
                rollOffers(true, true);
                mode_ = GameMode::ShrineOffer;
            } else if (s.kind == StructureKind::ShrineOfSucc) {
                nearbyPrompt_ = "SQ: SHRINE OF SUCC";
                if (!in.interactPressed) continue;
                s.completed = true;
                emitAudio(AudioEvent::Shrine);
                triggerShrineOfSucc();
            } else if (s.kind == StructureKind::BossCurseShrine) {
                nearbyPrompt_ = "SQ: BOSS CURSE (+1 BOSS)";
                if (!in.interactPressed) continue;
                s.completed = true;
                emitAudio(AudioEvent::Shrine);
                applyBossCurse();
            } else if (s.kind == StructureKind::Chest) {
                nearbyPrompt_ = (player_.gold >= player_.chestCost) ? "SQ: OPEN CHEST" : "NEED MORE GOLD";
                if (!(in.interactPressed && player_.gold >= player_.chestCost)) continue;
                player_.gold -= player_.chestCost;
                int cc = player_.items[static_cast<int>(ItemId::CreditCard)];
                float scale = 1.35f + 0.10f * static_cast<float>(cc);
                player_.chestCost = static_cast<int>(player_.chestCost * scale) + 5;
                if (cc > 0) player_.stats.luck += 0.02f * static_cast<float>(cc);
                player_.chestsOpened++;
                s.completed = true;
                startChestRoll();
            } else if (s.kind == StructureKind::BossPortal && !bossSpawned_) {
                nearbyPrompt_ = "SQ: SUMMON STAGE BOSS";
                if (!in.interactPressed) continue;
                s.completed = true;
                spawnStageBoss();
            }
        }
    }
}

void GameSim::triggerShrineOfSucc() {
    for (int i = 0; i < MAX_XP_ORBS; ++i) {
        if (xpOrbs_[i].active) xpOrbs_[i].magnetized = true;
    }
}

void GameSim::applyBossCurse() {
    bossCurses_++;
    player_.stats.difficulty += 0.1f;
}

void GameSim::spawnStageBoss() {
    bossSpawned_ = true;
    emitAudio(AudioEvent::BossSpawn);
    int totalBosses = 1 + bossCurses_;
    for (int i = 0; i < totalBosses; ++i) {
        float a = (static_cast<float>(i) / totalBosses) * 2.0f * kPi;
        spawnEnemy(EnemyKind::StageBoss, player_.pos + Vec3{std::cos(a) * 18.0f, 0.0f, std::sin(a) * 18.0f});
    }
}

void GameSim::spawnXpOrb(const Vec3& pos, int value, bool isGold) {
    for (int i = 0; i < MAX_XP_ORBS; ++i) {
        if (!xpOrbs_[i].active) {
            xpOrbs_[i] = { true, pos, value, isGold, false };
            return;
        }
    }
}

void GameSim::updateXpOrbs(float dt) {
    for (int i = 0; i < MAX_XP_ORBS; ++i) {
        XpOrb& o = xpOrbs_[i];
        if (!o.active) continue;
        Vec3 d = player_.pos - o.pos;
        float dist = d.lengthXZ();
        if (dist <= player_.stats.pickupRange) o.magnetized = true;
        if (o.magnetized) {
            Vec3 dir = d.normalizedXZ();
            o.pos.x += dir.x * 26.0f * dt;
            o.pos.z += dir.z * 26.0f * dt;
            o.pos.y = sampleHeight(o.pos.x, o.pos.z) + 0.35f;
            if (dist < 1.2f) {
                o.active = false;
                if (o.isGold) player_.gold += static_cast<int>(o.value * player_.stats.goldMult);
                else grantXp(static_cast<float>(o.value));
            }
        }
    }
}

void GameSim::grantXp(float amount) {
    player_.xp += amount * player_.stats.xpMult;
    checkPendingLevelUp();
}

void GameSim::checkPendingLevelUp() {
    if (mode_ != GameMode::Playing) return;
    if (player_.xp >= player_.xpToNext) {
        player_.xp -= player_.xpToNext;
        player_.level++;
        player_.xpToNext = std::floor(player_.xpToNext * 1.22f + 12.0f);
        applyCharacterLevelPassive();
        emitAudio(AudioEvent::LevelUp);
        rollOffers(false, false);
        mode_ = GameMode::LevelUp;
    }
}

void GameSim::recordTome(TomeId id) {
    int freeSlot = -1;
    for (int i = 0; i < MAX_EQUIP_TOMES; ++i) {
        if (player_.tomes[i].active && player_.tomes[i].id == id) {
            player_.tomes[i].level++;
            return;
        }
        if (!player_.tomes[i].active && freeSlot == -1) freeSlot = i;
    }
    if (freeSlot >= 0) {
        player_.tomes[freeSlot].active = true;
        player_.tomes[freeSlot].id = id;
        player_.tomes[freeSlot].level = 1;
    }
}

void GameSim::applyTomeStat(TomeId id, float v) {
    switch (id) {
        case TomeId::Agility:         player_.stats.moveSpeed *= (1.0f + v); break;
        case TomeId::Size:            player_.stats.sizeMult += v; break;
        case TomeId::Silver:          player_.stats.silverMult += v; break;
        case TomeId::Shield:          player_.stats.maxShield += v; player_.stats.shield += v; break;
        case TomeId::Regen:           player_.stats.hpRegenPerMin += v; break;
        case TomeId::ProjectileSpeed: player_.stats.projSpeedMult += v; break;
        case TomeId::Precision:       player_.stats.critChance += v; break;
        case TomeId::Knockback:       player_.stats.knockbackMult += v; break;
        case TomeId::HP:              player_.stats.maxHp += v; player_.stats.hp += v; break;
        case TomeId::Evasion:         player_.stats.evasion += v; break;
        case TomeId::Gold:            player_.stats.goldMult += v; break;
        case TomeId::Damage:          player_.stats.damageMult += v; break;
        case TomeId::Cooldown:        player_.stats.attackSpeedMult += v; break;
        case TomeId::Thorns:          player_.stats.thorns += v; break;
        case TomeId::Quantity:        player_.stats.projCountBonus += v; break;
        case TomeId::Bloody:          player_.stats.lifesteal += v; break;
        case TomeId::Attraction:      player_.stats.pickupRange *= (1.0f + v); break;
        case TomeId::Armor:           player_.stats.armor += v; break;
        case TomeId::Duration:        player_.stats.durationMult += v; break;
        case TomeId::Luck:            player_.stats.luck += v; break;
        case TomeId::XP:              player_.stats.xpMult += v; break;
        case TomeId::Cursed:          player_.stats.difficulty += v; break;
        case TomeId::Chaos: {
            TomeId pick = static_cast<TomeId>(randRange(0, static_cast<int>(TomeId::XP)));
            applyTomeStat(pick, kTomes[static_cast<int>(pick)].perLevelBonus * std::max(1.0f, v));
            break;
        }
        default: break;
    }
}

void GameSim::applyCharacterLevelPassive() {
    switch (player_.charId) {
        case CharId::Fox:         player_.stats.luck += 0.02f; break;
        case CharId::SirOofie:    player_.stats.armor += 0.01f; break;
        case CharId::Ogre:        player_.stats.damageMult += 0.015f; break;
        case CharId::CL4NK:       player_.stats.critChance += 0.01f; break;
        case CharId::Athena:      player_.stats.thorns += 2.0f; break;
        case CharId::Robinette:   player_.stats.goldMult += 0.01f; break;
        case CharId::Monke:       player_.stats.maxHp += 2.0f; player_.stats.hp += 2.0f; break;
        case CharId::TonyMcZoom:  player_.stats.pickupRange *= 1.02f; break;
        case CharId::Bush:        player_.stats.critDamageMult += 0.01f; break;
        case CharId::Noelle:      player_.stats.sizeMult += 0.01f; break;
        case CharId::Spaceman:    player_.stats.xpMult += 0.01f; break;
        case CharId::Bandit:      player_.stats.attackSpeedMult += 0.01f; break;
        case CharId::Ninja:       player_.stats.evasion += 0.005f; break;
        case CharId::Vlad:        player_.stats.lifesteal += 0.01f; break;
        case CharId::SirChadwell: player_.stats.difficulty += 0.01f; break;
        case CharId::Dicehead: {
            switch (randRange(0, 5)) {
                case 0: player_.stats.damageMult += 0.04f; break;
                case 1: player_.stats.critChance += 0.03f; break;
                case 2: player_.stats.moveSpeed *= 1.03f; break;
                case 3: player_.stats.maxHp += 10.0f; player_.stats.hp += 10.0f; break;
                case 4: player_.stats.attackSpeedMult += 0.04f; break;
                default: player_.stats.luck += 0.04f; break;
            }
            break;
        }
        default: break;
    }
}

void GameSim::rollOffers(bool isShrine, bool guaranteedLegendary) {
    offerIsShrine_ = isShrine;
    offerGuaranteedGold_ = guaranteedLegendary;
    selectedOfferIdx_ = 0;
    for (int i = 0; i < 3; ++i) {
        float rRoll = randFloat() + player_.stats.luck * 0.25f;
        Rarity r = guaranteedLegendary ? Rarity::Legendary
                 : (rRoll > 1.05f) ? Rarity::Legendary
                 : (rRoll > 0.78f) ? Rarity::Rare
                 : (rRoll > 0.45f) ? Rarity::Uncommon
                 : Rarity::Common;

        Offer& off = offers_[i];
        off = Offer{};
        off.rarity = r;
        float mult = 1.0f + static_cast<float>(r) * 0.4f;

        if (isShrine && i == 2) {
            int iid = randRange(0, static_cast<int>(ItemId::COUNT) - 1);
            off.isItem = true;
            off.itemId = static_cast<ItemId>(iid);
            off.title = kItems[iid].name;
            off.desc = kItems[iid].desc;
        } else if (!isShrine && i == 0) {
            int wc = static_cast<int>(WeaponId::COUNT);
            bool slotsFull = true;
            for (int s = 0; s < MAX_EQUIP_WEAPONS; ++s) if (!player_.weapons[s].active) slotsFull = false;
            int wid = -1;
            if (slotsFull) {
                int startS = randRange(0, MAX_EQUIP_WEAPONS - 1);
                for (int k = 0; k < MAX_EQUIP_WEAPONS; ++k) {
                    const EquippedWeapon& eq = player_.weapons[(startS + k) % MAX_EQUIP_WEAPONS];
                    if (eq.active && ((banishedWeaponMask_ & (1u << static_cast<int>(eq.id))) == 0)) {
                        wid = static_cast<int>(eq.id);
                        break;
                    }
                }
            }
            if (wid < 0) {
                wid = randRange(0, wc - 1);
                for (int tries = 0; tries < wc && ((banishedWeaponMask_ & (1u << wid)) != 0); ++tries) wid = (wid + 1) % wc;
            }
            off.isWeapon = true;
            off.weaponId = static_cast<WeaponId>(wid);
            off.title = kWeapons[wid].name;
            off.desc = "Upgrade / Equip Weapon";
            off.statValue = 4.0f * mult;
        } else {
            int tc = static_cast<int>(TomeId::COUNT);
            int tid = randRange(0, tc - 1);
            for (int tries = 0; tries < tc && ((banishedTomeMask_ & (1u << tid)) != 0); ++tries) tid = (tid + 1) % tc;
            off.isTome = true;
            off.tomeId = static_cast<TomeId>(tid);
            off.title = kTomes[tid].name;
            off.desc = kTomes[tid].statLabel;
            off.statValue = kTomes[tid].perLevelBonus * mult;
        }
    }
}

bool GameSim::rerollOffers() {
    if (refreshCharges_ <= 0) return false;
    refreshCharges_--;
    emitAudio(AudioEvent::ChestTick);
    rollOffers(offerIsShrine_, offerGuaranteedGold_);
    return true;
}

bool GameSim::skipOffers() {
    if (skipCharges_ <= 0) return false;
    skipCharges_--;
    player_.gold += 15;
    emitAudio(AudioEvent::PowerUp);
    mode_ = GameMode::Playing;
    checkPendingLevelUp();
    return true;
}

bool GameSim::banishSelectedOffer() {
    if (banishCharges_ <= 0) return false;
    const Offer& off = offers_[selectedOfferIdx_];
    if (off.isWeapon) banishedWeaponMask_ |= (1u << static_cast<int>(off.weaponId));
    else if (off.isTome) banishedTomeMask_ |= (1u << static_cast<int>(off.tomeId));
    else return false;
    banishCharges_--;
    emitAudio(AudioEvent::Hit);
    rollOffers(offerIsShrine_, offerGuaranteedGold_);
    return true;
}

void GameSim::selectOffer(int index) {
    if (index < 0 || index >= 3) return;
    const Offer& off = offers_[index];

    if (off.isWeapon) {
        int freeSlot = -1;
        for (int i = 0; i < MAX_EQUIP_WEAPONS; ++i) {
            if (player_.weapons[i].active && player_.weapons[i].id == off.weaponId) {
                player_.weapons[i].level++;
                player_.weapons[i].bonusDamage += off.statValue;
                player_.weapons[i].bonusSize += 0.08f;
                freeSlot = -2;
                break;
            }
            if (!player_.weapons[i].active && freeSlot == -1) freeSlot = i;
        }
        if (freeSlot >= 0) {
            player_.weapons[freeSlot].active = true;
            player_.weapons[freeSlot].id = off.weaponId;
            player_.weapons[freeSlot].level = 1;
            player_.weapons[freeSlot].timer = 0.2f;
        }
    } else if (off.isTome) {
        recordTome(off.tomeId);
        applyTomeStat(off.tomeId, off.statValue);
    } else if (off.isItem) {
        grantItem(off.itemId);
    }

    mode_ = GameMode::Playing;
    checkPendingLevelUp();
}

void GameSim::advanceStageOrWin() {
    if (currentStageNum_ < tier_) {
        currentStageNum_++;
        stage_ = static_cast<StageId>((static_cast<int>(stage_) + 1) % 3);
        stageTimer_ = STAGE_DURATION;
        bossSpawned_ = false;
        miniBoss7Triggered_ = miniBoss2Triggered_ = swarm6Triggered_ = swarm3Triggered_ = finalSwarm_ = false;
        for (auto& e : enemies_) e = Enemy{};
        for (auto& sn : enemySnaps_) sn = EnemySnap{};
        maxActiveEnemyIdx_ = -1;
        shrinesCharged_ = 0;
        bossCurses_ = 0;
        for (auto& p : projectiles_) p = Projectile{};
        for (auto& o : xpOrbs_) o = XpOrb{};
        for (auto& pw : powerUps_) pw = PowerUpDrop{};
        player_.vel = Vec3{};
        player_.grounded = true;
        player_.airJumpsLeft = player_.stats.extraJumps;
        terrainSeed_ = rngState_ ^ 0x5A5AA5A5u;
        terrainOffX_ = (randFloat() * 2.0f - 1.0f) * 250.0f;
        terrainOffZ_ = (randFloat() * 2.0f - 1.0f) * 250.0f;
        terrainAmp_  = 0.85f + randFloat() * 0.45f;
        populateStageStructures();
        player_.pos = {0.0f, sampleHeight(0.0f, 0.0f), 0.0f};
    } else {
        mode_ = GameMode::Victory;
        profile_.runsCleared++;
        int bonus = static_cast<int>(std::ceil(static_cast<float>(player_.silver + 25 * tier_) * player_.stats.silverMult));
        profile_.silver += static_cast<uint32_t>(bonus);
        if (static_cast<uint32_t>(player_.runScore) > profile_.bestScore) profile_.bestScore = static_cast<uint32_t>(player_.runScore);
        if (static_cast<uint32_t>(player_.kills) > profile_.bestKills) profile_.bestKills = static_cast<uint32_t>(player_.kills);
        profileDirty_ = true;
    }
}

int GameSim::activeEnemyCount() const {
    int c = 0;
    for (int i = 0; i < MAX_ENEMIES; ++i) if (enemies_[i].active) c++;
    return c;
}

int GameSim::activeBossCount() const {
    int c = 0;
    for (int i = 0; i < MAX_ENEMIES; ++i) {
        if (enemies_[i].active && enemies_[i].kind == EnemyKind::StageBoss) c++;
    }
    return c;
}

} // namespace ob
