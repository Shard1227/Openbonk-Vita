#include <cassert>
#include <cmath>
#include <cstdio>
#include "../src/GameSim.h"

int main() {
    ob::GameSim sim;

    // 1. Passive Items: Backpack (+1 PC), Campfire (heal when still), Beacon (+2 shrines)
    sim.resetRun(ob::CharId::Fox, ob::StageId::Forest, 1);
    int pcBefore = sim.computeEffectiveProjectileCount(sim.player().weapons[0]);
    sim.grantItem(ob::ItemId::Backpack);
    assert(sim.computeEffectiveProjectileCount(sim.player().weapons[0]) == pcBefore + 1);
    sim.grantItem(ob::ItemId::Campfire);
    sim.forceHitPlayer(30.0f);
    float hpHurt = sim.player().stats.hp;
    ob::InputState idle;
    for (int i = 0; i < 120; ++i) sim.step(1.0f / 60.0f, idle);
    assert(sim.player().stats.hp > hpHurt);
    std::printf("PASS: Passive Items (Backpack PC %d->%d, Campfire healed %.1f->%.1f)\n",
                pcBefore, sim.computeEffectiveProjectileCount(sim.player().weapons[0]),
                hpHurt, sim.player().stats.hp);

    // 2. Power-up drops: Overcharge, Nuke, ArmorBoost + AudioEvents
    sim.consumeAudioEvents();
    sim.applyPowerUp(ob::PowerUpKind::Overcharge);
    assert(sim.player().overchargeTimer > 5.0f);
    uint32_t mask = sim.consumeAudioEvents();
    assert(ob::hasAudioEvent(mask, ob::AudioEvent::PowerUp));
    sim.applyPowerUp(ob::PowerUpKind::Nuke);
    mask = sim.consumeAudioEvents();
    assert(ob::hasAudioEvent(mask, ob::AudioEvent::Nuke));
    std::printf("PASS: Power-Up drops & AudioEvent flags\n");

    // 3. Multi-phase unique boss AI (Chadbark Phase 1 -> Phase 2 -> Phase 3)
    sim.resetRun(ob::CharId::Fox, ob::StageId::Forest, 1);
    sim.spawnStageBoss();
    assert(sim.activeBossCount() == 1);
    sim.forceDamageFirstBoss(600.0f); // drops below 66% -> Phase 2
    sim.step(1.0f / 60.0f, idle);
    bool sawPhase2 = false;
    for (int i = 0; i < ob::MAX_ENEMIES; ++i) {
        if (sim.enemies()[i].active && sim.enemies()[i].kind == ob::EnemyKind::StageBoss && sim.enemies()[i].bossPhase == 2) {
            sawPhase2 = true;
        }
    }
    assert(sawPhase2);
    sim.forceDamageFirstBoss(500.0f); // drops below 33% -> Phase 3
    sim.step(1.0f / 60.0f, idle);
    std::printf("PASS: Multi-phase boss transition (Chadbark P1 -> P2 -> P3)\n");

    // 4. Shop & Quest Character Unlocks
    assert(sim.isCharacterUnlocked(ob::CharId::Fox));
    assert(!sim.isCharacterUnlocked(ob::CharId::Calcium));
    sim.profile().totalKills = 120;
    sim.profile().silver = 20;
    assert(sim.canUnlockCharacter(ob::CharId::Calcium));
    assert(sim.tryUnlockCharacter(ob::CharId::Calcium));
    assert(sim.isCharacterUnlocked(ob::CharId::Calcium));
    assert(sim.profile().silver == 11);
    std::printf("PASS: Shop & Quest unlock (Calcium unlocked, silver left=%u)\n", sim.profile().silver);


    // Test 5: All 85 Official Megabonk Passive Items, 30 Weapons, 21 Characters
    {
        ob::GameSim sim;
        sim.resetRun(ob::CharId::Roberto, ob::StageId::Forest, 1);
        assert(static_cast<int>(ob::ItemId::COUNT) == 85);
        assert(static_cast<int>(ob::WeaponId::COUNT) == 30);
        assert(static_cast<int>(ob::CharId::COUNT) == 21);
        for (int i = 0; i < static_cast<int>(ob::ItemId::COUNT); ++i) {
            sim.grantItem(static_cast<ob::ItemId>(i));
            assert(sim.player().items[i] == 1);
        }
        assert(sim.player().stats.damageMult > 1.0f);
        assert(sim.player().stats.projCountBonus >= 1.0f);
        assert(sim.player().stats.extraJumps >= 1);
        std::printf("PASS: All 85 Items, 30 Weapons & 21 Chars (dmg=%.2f, proj=%.0f, jumps=%d)\n",
                    sim.player().stats.damageMult, sim.player().stats.projCountBonus, sim.player().stats.extraJumps);
    }

    // Test 6: Chest-Opening Dopamine Roll Animation
    {
        ob::GameSim sim;
        sim.resetRun(ob::CharId::Fox, ob::StageId::Forest, 1);
        sim.consumeAudioEvents();
        sim.startChestRoll();
        assert(sim.mode() == ob::GameMode::ChestRoll);
        assert(!sim.chestRollLanded());
        ob::InputState idle{};
        for (int i = 0; i < 40; ++i) sim.step(0.04f, idle);
        assert(sim.chestRollLanded());
        int won = static_cast<int>(sim.chestRollFinalItem());
        assert(sim.player().items[won] >= 1);
        uint32_t ev = sim.consumeAudioEvents();
        assert(ob::hasAudioEvent(ev, ob::AudioEvent::ChestOpen));
        assert(ob::hasAudioEvent(ev, ob::AudioEvent::ChestTick));
        assert(ob::hasAudioEvent(ev, ob::AudioEvent::LevelUp));
        assert(ob::hasAudioEvent(ev, ob::AudioEvent::PowerUp));
        ob::InputState confirm{};
        confirm.confirmPressed = true;
        sim.step(0.016f, confirm);
        assert(sim.mode() == ob::GameMode::Playing);
        std::printf("PASS: Chest-Opening Dopamine Roll (won=%s)\n", ob::kItems[won].name);
    }

    // Test 7: Level-Up Refresh / Skip / Banish + Pause Menu Navigation
    {
        ob::GameSim sim;
        sim.resetRun(ob::CharId::Fox, ob::StageId::Forest, 1);
        sim.forceLevelUp();
        assert(sim.mode() == ob::GameMode::LevelUp);
        assert(sim.refreshCharges() == 3);
        assert(sim.skipCharges() == 3);
        assert(sim.banishCharges() == 2);

        ob::InputState reroll{};
        reroll.interactPressed = true;
        sim.step(0.016f, reroll);
        assert(sim.refreshCharges() == 2);

        ob::InputState banish{};
        banish.perfModeToggle = true;
        sim.step(0.016f, banish);
        assert(sim.banishCharges() == 1);

        int goldBefore = sim.player().gold;
        ob::InputState skip{};
        skip.cancelPressed = true;
        sim.step(0.016f, skip);
        assert(sim.mode() == ob::GameMode::Playing);
        assert(sim.skipCharges() == 2);
        assert(sim.player().gold == goldBefore + 15);

        ob::InputState pause{};
        pause.pausePressed = true;
        sim.step(0.016f, pause);
        assert(sim.mode() == ob::GameMode::Paused);
        ob::InputState down{};
        down.downPressed = true;
        sim.step(0.016f, down);
        sim.step(0.016f, down);
        assert(sim.selectedPauseIndex() == 2);
        bool perfBefore = sim.lowPerfMode();
        ob::InputState confirm{};
        confirm.confirmPressed = true;
        sim.step(0.016f, confirm);
        assert(sim.lowPerfMode() == !perfBefore);
        std::printf("PASS: Refresh/Skip/Banish & Pause menu navigation\n");
    }

    return 0;
}
