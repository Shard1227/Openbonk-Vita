#pragma once
#include <cstdint>
#include "Types.h"

namespace ob {

enum class WeaponId : uint8_t {
    Firestaff = 0,
    Sword,
    Bone,
    Aura,
    Axe,
    Revolver,
    Aegis,
    Bow,
    Bananarang,
    WirelessDagger,
    SniperRifle,
    Tornado,
    Frostwalker,
    PoisonFlask,
    Blackhole,
    Dexecutioner,
    Katana,
    BloodMagic,
    CorruptedSword,
    Dice,
    // Non-starter unlockable & post-launch weapons (total = 30, <= 32 bitmask safe)
    Chunkers,
    DragonsBreath,
    Flamewalker,
    HeroSword,
    LightningStaff,
    Mines,
    Shotgun,
    SluttyRocket,
    SpaceNoodle,
    Scythe,
    COUNT
};

enum class WeaponKind : uint8_t {
    Projectile = 0,
    MeleeArc,
    AuraRing,
    Boomerang,
    ChainZap,
    VortexAoE,
    ShieldPulse
};

struct WeaponDef {
    WeaponId id;
    const char* name;
    WeaponKind kind;
    float baseDamage;
    float baseCooldown;
    float baseSize;
    float baseSpeed;
    float baseDuration;
    float baseKnockback;
    float baseProjectileCount;
    Color4 color;
    float upgDamage; // Megabonk Common per-level damage bonus
    float upgSize;   // Megabonk Common per-level size bonus
};

enum class TomeId : uint8_t {
    Agility = 0,
    Size,
    Silver,
    Shield,
    Regen,
    ProjectileSpeed,
    Precision,
    Knockback,
    HP,
    Evasion,
    Gold,
    Damage,
    Cooldown,
    Thorns,
    Quantity,
    Bloody,
    Attraction,
    Armor,
    Duration,
    Luck,
    XP,
    Cursed,
    Chaos,
    COUNT
};

struct TomeDef {
    TomeId id;
    const char* name;
    const char* statLabel;
    float perLevelBonus;
    bool unlockedDefault;
};

enum class ItemId : uint8_t {
    // Common — Green (22)
    MoldyCheese = 0,
    Borgar,
    Wrench,
    Clover,
    TimeBracelet,
    SlipperyRing,
    GoldenGlove,
    GymSauce,
    Oats,
    Medkit,
    TurboSocks,
    TacticalGlasses,
    Battery,
    ForbiddenJuice,
    CursedDoll,
    BossBuster,
    Key,
    IceCrystal,
    Skuleg,
    Ghost,
    Cactus,
    OldMask,
    // Uncommon / Rare — Blue (21)
    CreditCardRed,
    GoldenShield,
    ThunderMitts,
    Feathers,
    ElectricPlug,
    CowardsCloak,
    UnstableTransfusion,
    Beer,
    Beacon,
    Backpack,
    PhantomShroud,
    Campfire,
    BrassKnuckles,
    DemonicBlade,
    DemonicBlood,
    EchoShard,
    MoldyGloves,
    GoldenSneakers,
    IdleJuice,
    LeechingCrystal,
    Pumpkin,
    // Rare / Epic — Magenta (20)
    BeefyRing,
    CreditCard,
    SpikyShield,
    Scarf,
    SlurpGloves,
    Mirror,
    TurboSkates,
    SluttyCannon,
    ShatteredKnowledge,
    QuinsMask,
    ToxicBarrel,
    GasMask,
    GamerGoggles,
    EagleClaw,
    DemonicSoul,
    BobDead,
    GrandmasSecretTonic,
    CursedGrabbies,
    Kevin,
    BobsLight,
    // Legendary — Gold (22)
    OverpoweredLamp,
    ZaWarudo,
    BigBonk,
    SpicyMeatball,
    IceCube,
    GiantFork,
    PowerGloves,
    LightningOrb,
    Chonkplate,
    Dragonfire,
    SuckyMagnet,
    HolyBook,
    SpeedBoi,
    EnergyCore,
    Anvil,
    SoulHarvester,
    JoesDagger,
    BloodyCleaver,
    GoldenRing,
    Snek,
    PotStainlessSteel,
    WizardsHat,
    COUNT
};

struct ItemDef {
    ItemId id;
    const char* name;
    const char* desc;
    Rarity rarity;
};

enum class PowerUpKind : uint8_t {
    Magnet = 0,
    Nuke,
    ArmorBoost,
    Overcharge,
    COUNT
};

enum class CharId : uint8_t {
    Fox = 0,
    SirOofie,
    Calcium,
    Megachad,
    Ogre,
    CL4NK,
    Athena,
    Robinette,
    Monke,
    TonyMcZoom,
    Bush,
    Birdo,
    Noelle,
    Amog,
    Spaceman,
    Bandit,
    Ninja,
    Vlad,
    SirChadwell,
    Dicehead,
    Roberto,
    COUNT
};

struct CharacterDef {
    CharId id;
    const char* name;
    WeaponId startWeapon;
    float baseHp;
    float baseSpeed;
    const char* passiveDesc;
    Color4 color;
    bool unlockedDefault;
    int silverCost;
    uint32_t reqKills;
    uint32_t reqShrines;
};

static const WeaponDef kWeapons[static_cast<int>(WeaponId::COUNT)] = {
    { WeaponId::Firestaff,      "Firestaff",       WeaponKind::Projectile,  14.0f, 0.85f, 1.0f, 22.0f, 2.2f, 2.0f, 1.4f, {255, 110,  40, 255}, 2.5f, 0.16f },
    { WeaponId::Sword,          "Sword",           WeaponKind::MeleeArc,    20.0f, 0.90f, 2.8f,  0.0f, 0.25f, 5.5f, 2.6f, {220, 230, 245, 255}, 2.0f, 0.20f },
    { WeaponId::Bone,           "Bone",            WeaponKind::Boomerang,   16.0f, 0.80f, 0.9f, 24.0f, 1.4f, 3.0f, 1.0f, {245, 240, 220, 255}, 2.5f, 0.10f },
    { WeaponId::Aura,           "Aura",            WeaponKind::AuraRing,     8.0f, 0.50f, 4.5f,  0.0f, 0.45f, 1.5f, 1.0f, {255, 220,  80, 180}, 1.4f, 0.14f },
    { WeaponId::Axe,            "Axe",             WeaponKind::Projectile,  24.0f, 1.15f, 1.4f, 18.0f, 1.6f, 4.0f, 1.0f, {190, 195, 205, 255}, 1.5f, 0.10f },
    { WeaponId::Revolver,       "Revolver",        WeaponKind::Projectile,  18.0f, 0.55f, 0.6f, 38.0f, 1.5f, 2.5f, 1.0f, {255, 205,  90, 255}, 2.5f, 0.08f },
    { WeaponId::Aegis,          "Aegis",           WeaponKind::ShieldPulse, 15.0f, 1.40f, 3.2f,  0.0f, 0.35f, 6.0f, 1.0f, {120, 200, 255, 255}, 2.0f, 0.15f },
    { WeaponId::Bow,            "Bow",             WeaponKind::Projectile,  16.0f, 0.72f, 0.8f, 34.0f, 1.8f, 2.0f, 1.0f, {160, 220, 110, 255}, 1.8f, 0.20f },
    { WeaponId::Bananarang,     "Bananarang",      WeaponKind::Boomerang,   17.0f, 0.90f, 1.1f, 21.0f, 1.8f, 3.0f, 1.0f, {255, 235,  60, 255}, 2.0f, 0.14f },
    { WeaponId::WirelessDagger, "Wireless Dagger", WeaponKind::ChainZap,    13.0f, 0.65f, 1.0f, 40.0f, 0.8f, 1.0f, 1.0f, { 90, 240, 255, 255}, 2.0f, 0.08f },
    { WeaponId::SniperRifle,    "Sniper Rifle",    WeaponKind::Projectile,  45.0f, 1.60f, 0.9f, 52.0f, 1.8f, 5.0f, 1.0f, {255,  80,  80, 255}, 4.0f, 0.13f },
    { WeaponId::Tornado,        "Tornado",         WeaponKind::VortexAoE,   11.0f, 1.35f, 2.4f, 10.0f, 3.0f, 3.5f, 1.0f, {180, 220, 255, 200}, 2.0f, 0.14f },
    { WeaponId::Frostwalker,    "Frostwalker",     WeaponKind::AuraRing,    10.0f, 0.95f, 3.6f,  0.0f, 1.4f, 1.0f, 1.0f, {130, 210, 255, 220}, 2.0f, 0.10f },
    { WeaponId::PoisonFlask,    "Poison Flask",    WeaponKind::VortexAoE,   12.0f, 1.10f, 2.6f, 16.0f, 2.8f, 0.5f, 1.0f, {120, 235,  90, 220}, 0.5f, 0.15f },
    { WeaponId::Blackhole,      "Black Hole",      WeaponKind::VortexAoE,   18.0f, 2.10f, 3.8f,  7.0f, 2.5f, -4.0f, 1.0f, {150,  60, 255, 230}, 1.3f, 0.13f },
    { WeaponId::Dexecutioner,   "Dexecutioner",    WeaponKind::MeleeArc,    30.0f, 1.05f, 3.1f,  0.0f, 0.30f, 6.0f, 1.0f, {210,  70,  70, 255}, 2.0f, 0.20f },
    { WeaponId::Katana,         "Katana",          WeaponKind::MeleeArc,    26.0f, 0.65f, 3.4f,  0.0f, 0.22f, 2.0f, 1.0f, {240, 245, 255, 255}, 2.2f, 0.20f },
    { WeaponId::BloodMagic,     "Blood Magic",     WeaponKind::ChainZap,    19.0f, 0.92f, 1.3f, 26.0f, 1.0f, 1.5f, 1.0f, {210,  30,  50, 255}, 1.5f, 0.15f },
    { WeaponId::CorruptedSword, "Corrupted Sword", WeaponKind::MeleeArc,    32.0f, 0.88f, 3.6f,  0.0f, 0.30f, 5.0f, 1.0f, {160,  40, 200, 255}, 2.0f, 0.20f },
    { WeaponId::Dice,           "Dice",            WeaponKind::Projectile,  22.0f, 0.78f, 1.0f, 24.0f, 1.6f, 2.5f, 1.0f, {255, 255, 255, 255}, 2.0f, 0.15f },
    { WeaponId::Chunkers,       "Chunkers",        WeaponKind::AuraRing,    12.0f, 1.50f, 3.4f,  1.5f, 2.0f, 2.5f, 2.0f, {155, 130, 105, 255}, 3.0f, 0.20f },
    { WeaponId::DragonsBreath,  "Dragon's Breath", WeaponKind::MeleeArc,    16.0f, 2.00f, 3.6f,  0.0f, 1.5f, 1.0f, 1.0f, {255, 120,  30, 255}, 4.0f, 0.15f },
    { WeaponId::Flamewalker,    "Flamewalker",     WeaponKind::VortexAoE,    5.0f, 0.25f, 2.4f,  0.0f, 1.5f, 0.5f, 1.0f, {255,  90,  20, 220}, 2.0f, 0.15f },
    { WeaponId::HeroSword,      "Hero Sword",      WeaponKind::MeleeArc,    11.0f, 0.75f, 3.3f, 30.0f, 0.30f, 3.0f, 1.0f, {245, 230, 110, 255}, 2.0f, 0.15f },
    { WeaponId::LightningStaff, "Lightning Staff", WeaponKind::ChainZap,     7.0f, 1.10f, 1.8f, 32.0f, 0.7f, 1.0f, 1.0f, {110, 210, 255, 255}, 2.0f, 0.20f },
    { WeaponId::Mines,          "Mines",           WeaponKind::VortexAoE,   10.0f, 1.00f, 2.6f,  0.0f, 4.0f, 4.0f, 1.0f, {220,  80,  40, 255}, 3.0f, 0.15f },
    { WeaponId::Shotgun,        "Shotgun",         WeaponKind::Projectile,   9.0f, 1.00f, 0.8f, 36.0f, 1.1f, 3.0f, 1.0f, {210, 175, 110, 255}, 3.0f, 0.15f },
    { WeaponId::SluttyRocket,   "Slutty Rocket",   WeaponKind::Projectile,  11.0f, 1.25f, 1.0f, 20.0f, 2.2f, 3.5f, 1.0f, {255, 105, 180, 255}, 2.0f, 0.10f },
    { WeaponId::SpaceNoodle,    "Space Noodle",    WeaponKind::ChainZap,    10.0f, 1.00f, 1.5f, 28.0f, 4.0f, 1.0f, 1.0f, {160, 255, 200, 255}, 2.0f, 0.20f },
    { WeaponId::Scythe,         "Scythe",          WeaponKind::MeleeArc,    11.0f, 1.50f, 4.2f,  0.0f, 0.35f, 4.5f, 1.0f, {195, 130, 240, 255}, 1.5f, 0.12f },
};

static const TomeDef kTomes[static_cast<int>(TomeId::COUNT)] = {
    { TomeId::Agility,         "Agility Tome",    "+Move Speed",      0.15f,  true  },
    { TomeId::Size,            "Size Tome",       "+Attack Size",     0.10f,  true  },
    { TomeId::Silver,          "Silver Tome",     "+Silver Gain",     0.12f,  true  },
    { TomeId::Shield,          "Shield Tome",     "+Max Shield",     25.00f,  true  },
    { TomeId::Regen,           "Regen Tome",      "+HP Regen/min",   40.00f,  true  },
    { TomeId::ProjectileSpeed, "Projectile Tome", "+Proj Speed",      0.15f,  true  },
    { TomeId::Precision,       "Precision Tome",  "+Crit Chance",     0.07f,  true  },
    { TomeId::Knockback,       "Knockback Tome",  "+Knockback",       0.20f,  true  },
    { TomeId::HP,              "HP Tome",         "+Max HP",         25.00f,  true  },
    { TomeId::Evasion,         "Evasion Tome",    "+Evasion",         0.10f,  true  },
    { TomeId::Gold,            "Gold Tome",       "+Gold Gain",       0.12f,  true  },
    { TomeId::Damage,          "Damage Tome",     "+Damage",          0.08f,  true  },
    { TomeId::Cooldown,        "Cooldown Tome",   "+Attack Speed",    0.075f, true  },
    { TomeId::Thorns,          "Thorns Tome",     "+Thorns",         15.00f,  false },
    { TomeId::Quantity,        "Quantity Tome",   "+Proj Count",      1.00f,  false },
    { TomeId::Bloody,          "Bloody Tome",     "+Lifesteal",       0.10f,  false },
    { TomeId::Attraction,      "Attraction Tome", "+Pickup Range",    0.75f,  false },
    { TomeId::Armor,           "Armor Tome",      "+Armor",           0.12f,  false },
    { TomeId::Duration,        "Duration Tome",   "+Duration",        0.15f,  false },
    { TomeId::Luck,            "Luck Tome",       "+Luck",            0.07f,  false },
    { TomeId::XP,              "XP Tome",         "+XP Gain",         0.09f,  false },
    { TomeId::Cursed,          "Cursed Tome",     "+Difficulty",      0.035f, false },
    { TomeId::Chaos,           "Chaos Tome",      "+Random Stat",     1.00f,  false },
};

static const ItemDef kItems[static_cast<int>(ItemId::COUNT)] = {
    // Common — Green (22)
    { ItemId::MoldyCheese,         "Moldy Cheese",          "+40% Poison Chance",            Rarity::Common    },
    { ItemId::Borgar,              "Borgar",                "2% Heal Drop on Kill",          Rarity::Common    },
    { ItemId::Wrench,              "Wrench",                "+4% Shrine Spd & +7.5% Reward", Rarity::Common    },
    { ItemId::Clover,              "Clover",                "+10% Luck",                     Rarity::Common    },
    { ItemId::TimeBracelet,        "Time Bracelet",         "+8% XP Gain",                   Rarity::Common    },
    { ItemId::SlipperyRing,        "Slippery Ring",         "+15% Evasion",                  Rarity::Common    },
    { ItemId::GoldenGlove,         "Golden Glove",          "+15% Gold on Kill",             Rarity::Common    },
    { ItemId::GymSauce,            "Gym Sauce",             "+10% Damage",                   Rarity::Common    },
    { ItemId::Oats,                "Oats",                  "+25 Max HP",                    Rarity::Common    },
    { ItemId::Medkit,              "Medkit",                "+45 HP Regen/min",              Rarity::Common    },
    { ItemId::TurboSocks,          "Turbo Socks",           "+15% Move Speed",               Rarity::Common    },
    { ItemId::TacticalGlasses,     "Tactical Glasses",      "+20% vs >90% HP",               Rarity::Common    },
    { ItemId::Battery,             "Battery",               "+8% Attack Speed",              Rarity::Common    },
    { ItemId::ForbiddenJuice,      "Forbidden Juice",       "+10% Crit Chance",              Rarity::Common    },
    { ItemId::CursedDoll,          "Cursed Doll",           "Curse DoT (30% Max HP/s)",      Rarity::Common    },
    { ItemId::BossBuster,          "Boss Buster",           "+15% vs Elites/Bosses",         Rarity::Common    },
    { ItemId::Key,                 "Key",                   "+10% Free Chest Chance",        Rarity::Common    },
    { ItemId::IceCrystal,          "Ice Crystal",           "+7.5% Freeze on Hit",           Rarity::Common    },
    { ItemId::Skuleg,              "Skuleg",                "+7% Difficulty",                Rarity::Common    },
    { ItemId::Ghost,               "Ghost",                 "Interact Summons Ghosts",       Rarity::Common    },
    { ItemId::Cactus,              "Cactus",                "Shoot Spikes When Hit",         Rarity::Common    },
    { ItemId::OldMask,             "Old Mask",              "+15% Elite Spawn Rate",         Rarity::Common    },
    // Uncommon / Rare — Blue (21)
    { ItemId::CreditCardRed,       "Credit Card (Red)",     "+2.5% Dmg per Chest",           Rarity::Uncommon  },
    { ItemId::GoldenShield,        "Golden Shield",         "Gold When Taking Dmg",          Rarity::Uncommon  },
    { ItemId::ThunderMitts,        "Thunder Mitts",         "Lightning AoE on Hit",          Rarity::Uncommon  },
    { ItemId::Feathers,            "Feathers",              "+1 Jump & +Jump Height",        Rarity::Uncommon  },
    { ItemId::ElectricPlug,        "Electric Plug",         "Shock Nearby on Hit",           Rarity::Uncommon  },
    { ItemId::CowardsCloak,        "Coward's Cloak",        "+5% Spd & Burst on Hit",        Rarity::Uncommon  },
    { ItemId::UnstableTransfusion, "Unstable Transfusion",  "+35% Bloodmark on Hit",         Rarity::Uncommon  },
    { ItemId::Beer,                "Beer",                  "+20% Dmg, -5% Max HP",          Rarity::Uncommon  },
    { ItemId::Beacon,              "Beacon",                "+2 Shrines + Shrine Heal Zone", Rarity::Uncommon  },
    { ItemId::Backpack,            "Backpack",              "+1 Projectile Count",           Rarity::Uncommon  },
    { ItemId::PhantomShroud,       "Phantom Shroud",        "Evade -> 2x Next Hit",          Rarity::Uncommon  },
    { ItemId::Campfire,            "Campfire",              "Heal Fast Standing Still",      Rarity::Uncommon  },
    { ItemId::BrassKnuckles,       "Brass Knuckles",        "+25% vs Nearby Foes",           Rarity::Uncommon  },
    { ItemId::DemonicBlade,        "Demonic Blade",         "Crits Heal +1% Crit",           Rarity::Uncommon  },
    { ItemId::DemonicBlood,        "Demonic Blood",         "+0.5 Max HP/Kill (cap)",        Rarity::Uncommon  },
    { ItemId::EchoShard,           "Echo Shard",            "+12% Extra XP Shard",           Rarity::Uncommon  },
    { ItemId::MoldyGloves,         "Moldy Gloves",          "Poison Cloud on Hit",           Rarity::Uncommon  },
    { ItemId::GoldenSneakers,      "Golden Sneakers",       "+0.1 Gold per Meter",           Rarity::Uncommon  },
    { ItemId::IdleJuice,           "Idle Juice",            "Dmg Ramps Standing Still",      Rarity::Uncommon  },
    { ItemId::LeechingCrystal,     "Leeching Crystal",      "+50 Max HP, 0.5x Regen",        Rarity::Uncommon  },
    { ItemId::Pumpkin,             "Pumpkin",               "+8 Pots & +18% Pot Reward",     Rarity::Uncommon  },
    // Rare / Epic — Magenta (20)
    { ItemId::BeefyRing,           "Beefy Ring",            "+0.2% Dmg per Max HP",          Rarity::Rare      },
    { ItemId::CreditCard,          "Credit Card (Green)",   "+2% Luck/Chest (+10% Cost)",    Rarity::Rare      },
    { ItemId::SpikyShield,         "Spiky Shield",          "+2 Thorns/1% Armor +10%",       Rarity::Rare      },
    { ItemId::Scarf,               "Scarf",                 "+50% Airborne Dmg",             Rarity::Rare      },
    { ItemId::SlurpGloves,         "Slurp Gloves",          "Blood Magic AoE & Heal",        Rarity::Rare      },
    { ItemId::Mirror,              "Mirror",                "Reflect Dmg & Brief Invuln",    Rarity::Rare      },
    { ItemId::TurboSkates,         "Turbo Skates",          "Move Spd -> Atk Spd",           Rarity::Rare      },
    { ItemId::SluttyCannon,        "Slutty Cannon",         "20% Missiles on Kill",          Rarity::Rare      },
    { ItemId::ShatteredKnowledge,  "Shattered Knowledge",   "XP Shards Damage Foes",         Rarity::Rare      },
    { ItemId::QuinsMask,           "Quin's Mask",           "Thorns Can Explode",            Rarity::Rare      },
    { ItemId::ToxicBarrel,         "Toxic Barrel",          "Poison AoE When Hit",           Rarity::Rare      },
    { ItemId::GasMask,             "Gas Mask",              "Armor/Heal per Poisoned",       Rarity::Rare      },
    { ItemId::GamerGoggles,        "Gamer Goggles",         "More Dmg at Low HP",            Rarity::Rare      },
    { ItemId::EagleClaw,           "Eagle Claw",            "+66% vs Airborne & Launch",     Rarity::Rare      },
    { ItemId::DemonicSoul,         "Demonic Soul",          "+0.1% Dmg/Kill (cap 100%)",     Rarity::Rare      },
    { ItemId::BobDead,             "Bob (Dead)",            "Summon Ghost Bob Moving",       Rarity::Rare      },
    { ItemId::GrandmasSecretTonic, "Grandma's Tonic",       "50% Crit Explosion AoE",        Rarity::Rare      },
    { ItemId::CursedGrabbies,      "Cursed Grabbies",       "+10% Diff, 0.8x HP, Curse",     Rarity::Rare      },
    { ItemId::Kevin,               "Kevin",                 "25% Self-Hit (Non-Lethal)",     Rarity::Rare      },
    { ItemId::BobsLight,           "Bob's Light",           "Periodic Exploding Sphere",     Rarity::Rare      },
    // Legendary — Gold (22)
    { ItemId::OverpoweredLamp,     "Overpowered Lamp",      "+1 On-Hit Proc Roll",           Rarity::Legendary },
    { ItemId::ZaWarudo,            "Za Warudo",             "Fatal Hit Freezes Time",        Rarity::Legendary },
    { ItemId::BigBonk,             "Big Bonk",              "2% Chance for 20x BONK",        Rarity::Legendary },
    { ItemId::SpicyMeatball,       "Spicy Meatball",        "25% Explosion AoE",             Rarity::Legendary },
    { ItemId::IceCube,             "Ice Cube",              "20% Ice Dmg & 3s Freeze",       Rarity::Legendary },
    { ItemId::GiantFork,           "Giant Fork",            "+15% Crit & Megacrit 4x",       Rarity::Legendary },
    { ItemId::PowerGloves,         "Power Gloves",          "8% Giant Blast Knockback",      Rarity::Legendary },
    { ItemId::LightningOrb,        "Lightning Orb",         "25% Stunning Lightning",        Rarity::Legendary },
    { ItemId::Chonkplate,          "Chonkplate",            "+75% Overheal & +20% LS",       Rarity::Legendary },
    { ItemId::Dragonfire,          "Dragonfire",            "15% Burning Dragonfire",        Rarity::Legendary },
    { ItemId::SuckyMagnet,         "Sucky Magnet",          "Periodic Global XP Pull",       Rarity::Legendary },
    { ItemId::HolyBook,            "Holy Book",             "+100 HP, +50 Regen, Heal AoE",  Rarity::Legendary },
    { ItemId::SpeedBoi,            "Speed Boi",             "Slow Time & 2x Dmg Low HP",     Rarity::Legendary },
    { ItemId::EnergyCore,          "Energy Core",           "Fires Energy Orb Bursts",       Rarity::Legendary },
    { ItemId::Anvil,               "Anvil",                 "+1 Stat on Weapon Upgrades",    Rarity::Legendary },
    { ItemId::SoulHarvester,       "Soul Harvester",        "Kills Summon 2 Souls",          Rarity::Legendary },
    { ItemId::JoesDagger,          "Joe's Dagger",          "1% Execute +1% Dmg",            Rarity::Legendary },
    { ItemId::BloodyCleaver,       "Bloody Cleaver",        "+50% Bloodmark & LS Proc",      Rarity::Legendary },
    { ItemId::GoldenRing,          "Golden Ring",           "It doesn't do anything...",     Rarity::Legendary },
    { ItemId::Snek,                "Snek",                  "+4 Poison & 5% Burst",          Rarity::Legendary },
    { ItemId::PotStainlessSteel,   "Pot (Stainless Steel)", "+10 Max Weapon Level",          Rarity::Legendary },
    { ItemId::WizardsHat,          "Wizard's Hat",          "+10 Max Tome Level",            Rarity::Legendary },
};

static const CharacterDef kCharacters[static_cast<int>(CharId::COUNT)] = {
    { CharId::Fox,         "Fox",          WeaponId::Firestaff,      100.0f, 11.2f, "+2% Luck / level",                 {245, 130,  45, 255}, true,  0,    0,  0 },
    { CharId::SirOofie,    "Sir Oofie",    WeaponId::Sword,          125.0f, 10.2f, "+1% Armor / level",                {185, 195, 210, 255}, true,  0,    0,  0 },
    { CharId::Calcium,     "Calcium",      WeaponId::Bone,            90.0f, 12.0f, "Speed builds up; dmg scales",      {245, 240, 225, 255}, false, 9,  100,  0 },
    { CharId::Megachad,    "Megachad",     WeaponId::Aura,           135.0f,  9.8f, "Flex negates hits + dmg",          {255, 210,  70, 255}, false, 10, 150,  1 },
    { CharId::Ogre,        "Ogre",         WeaponId::Axe,            130.0f,  9.6f, "+1.5% Damage / level",             {105, 175,  80, 255}, false, 12, 200,  0 },
    { CharId::CL4NK,       "CL4NK",        WeaponId::Revolver,        95.0f, 10.8f, "+1% Crit Chance / level",          {200, 180, 110, 255}, false, 14, 250,  2 },
    { CharId::Athena,      "Athena",       WeaponId::Aegis,          115.0f, 10.4f, "Low HP dmg +2 Thorns/lvl",         {110, 185, 245, 255}, false, 16, 300,  3 },
    { CharId::Robinette,   "Robinette",    WeaponId::Bow,             95.0f, 11.4f, "+1% Gold/lvl + dmg from gold",     { 80, 185,  90, 255}, false, 16, 320,  3 },
    { CharId::Monke,       "Monke",        WeaponId::Bananarang,     110.0f, 11.6f, "Wall grip +2 Max HP/lvl",          {165, 110,  60, 255}, false, 18, 350,  4 },
    { CharId::TonyMcZoom,  "Tony McZoom",  WeaponId::WirelessDagger,  95.0f, 11.8f, "Move charges zap +2% pickup/lvl",  { 70, 225, 255, 255}, false, 19, 400,  4 },
    { CharId::Bush,        "Bush",         WeaponId::SniperRifle,     90.0f, 10.6f, "Marks foes +1% Crit Dmg/lvl",      { 70, 130,  60, 255}, false, 21, 450,  5 },
    { CharId::Birdo,       "Birdo",        WeaponId::Tornado,         95.0f, 11.2f, "Hold jump to float +air dmg",      {210, 230, 250, 255}, false, 22, 500,  5 },
    { CharId::Noelle,      "Noelle",       WeaponId::Frostwalker,    105.0f, 10.6f, "+1% Size/lvl + dmg vs frozen",     {140, 215, 255, 255}, false, 24, 550,  6 },
    { CharId::Amog,        "Amog",         WeaponId::PoisonFlask,    105.0f, 10.4f, "Poisoned foes explode on death",   {120, 220,  90, 255}, false, 26, 600,  6 },
    { CharId::Spaceman,    "Spaceman",     WeaponId::Blackhole,      100.0f, 10.5f, "+1% XP Gain / level",              {170, 110, 255, 255}, false, 28, 650,  8 },
    { CharId::Bandit,      "Bandit",       WeaponId::Dexecutioner,   100.0f, 11.5f, "+1% Attack Speed / level",         {210,  80,  80, 255}, false, 30, 700,  8 },
    { CharId::Ninja,       "Ninja",        WeaponId::Katana,          90.0f, 12.2f, "Evade executes +0.5% evasion/lvl", { 65,  65,  85, 255}, false, 32, 800, 10 },
    { CharId::Vlad,        "Vlad",         WeaponId::BloodMagic,     110.0f, 10.8f, "+1% Lifesteal / level",            {195,  35,  55, 255}, false, 32, 900, 10 },
    { CharId::SirChadwell, "Sir Chadwell", WeaponId::CorruptedSword, 120.0f, 10.5f, "+1% Difficulty / level",           {140,  45, 185, 255}, false, 33, 1000, 12 },
    { CharId::Dicehead,    "Dicehead",     WeaponId::Dice,           100.0f, 11.0f, "Random stat bonus / level",        {240, 240, 240, 255}, false, 35, 1200, 15 },
    { CharId::Roberto,     "Roberto",      WeaponId::Scythe,          85.0f, 11.4f, "Free chest/60-120s + float",       {165, 225, 235, 255}, false, 37,    0,  0 },
};

} // namespace ob
