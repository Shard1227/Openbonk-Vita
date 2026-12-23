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
    // Common (14)
    MoldyCheese = 0,
    CreditCard,
    Campfire,
    MagnetCharm,
    IronPlate,
    LeatherBoots,
    Whetstone,
    SmallShield,
    VitalityBerry,
    SwiftFeather,
    WoodenSpoon,
    PennyPouch,
    OakBranch,
    BandageRoll,
    // Uncommon (12)
    IceCrystal,
    Tonic,
    Timepiece,
    ThornsBelt,
    LuckyCoin,
    SpringCoil,
    ScopeLens,
    SpikedGloves,
    VampireFang,
    SilverMagnet,
    HourglassSand,
    CursedRing,
    // Rare (9)
    Backpack,
    Beacon,
    BigBonk,
    LightningRod,
    FrostCore,
    GoldenTooth,
    BerserkMask,
    PhantomCloak,
    WarDrum,
    // Legendary (5)
    CrownOfGreed,
    DragonHeart,
    ChaosOrb,
    InfinityLens,
    MilkCarton,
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
    { WeaponId::Firestaff,      "Firestaff",       WeaponKind::Projectile,  14.0f, 0.85f, 1.0f, 22.0f, 2.2f, 2.0f, 1.4f, {255, 110,  40, 255} },
    { WeaponId::Sword,          "Sword",           WeaponKind::MeleeArc,    20.0f, 0.90f, 2.8f,  0.0f, 0.25f, 5.5f, 2.6f, {220, 230, 245, 255} },
    { WeaponId::Bone,           "Bone",            WeaponKind::Boomerang,   16.0f, 0.80f, 0.9f, 24.0f, 1.4f, 3.0f, 1.0f, {245, 240, 220, 255} },
    { WeaponId::Aura,           "Aura",            WeaponKind::AuraRing,     8.0f, 0.50f, 4.5f,  0.0f, 0.45f, 1.5f, 1.0f, {255, 220,  80, 180} },
    { WeaponId::Axe,            "Axe",             WeaponKind::Projectile,  24.0f, 1.15f, 1.4f, 18.0f, 1.6f, 4.0f, 1.0f, {190, 195, 205, 255} },
    { WeaponId::Revolver,       "Revolver",        WeaponKind::Projectile,  18.0f, 0.55f, 0.6f, 38.0f, 1.5f, 2.5f, 1.0f, {255, 205,  90, 255} },
    { WeaponId::Aegis,          "Aegis",           WeaponKind::ShieldPulse, 15.0f, 1.40f, 3.2f,  0.0f, 0.35f, 6.0f, 1.0f, {120, 200, 255, 255} },
    { WeaponId::Bow,            "Bow",             WeaponKind::Projectile,  16.0f, 0.72f, 0.8f, 34.0f, 1.8f, 2.0f, 1.0f, {160, 220, 110, 255} },
    { WeaponId::Bananarang,     "Bananarang",      WeaponKind::Boomerang,   17.0f, 0.90f, 1.1f, 21.0f, 1.8f, 3.0f, 1.0f, {255, 235,  60, 255} },
    { WeaponId::WirelessDagger, "Wireless Dagger", WeaponKind::ChainZap,    13.0f, 0.65f, 1.0f, 40.0f, 0.8f, 1.0f, 1.0f, { 90, 240, 255, 255} },
    { WeaponId::SniperRifle,    "Sniper Rifle",    WeaponKind::Projectile,  45.0f, 1.60f, 0.9f, 52.0f, 1.8f, 5.0f, 1.0f, {255,  80,  80, 255} },
    { WeaponId::Tornado,        "Tornado",         WeaponKind::VortexAoE,   11.0f, 1.35f, 2.4f, 10.0f, 3.0f, 3.5f, 1.0f, {180, 220, 255, 200} },
    { WeaponId::Frostwalker,    "Frostwalker",     WeaponKind::AuraRing,    10.0f, 0.95f, 3.6f,  0.0f, 1.4f, 1.0f, 1.0f, {130, 210, 255, 220} },
    { WeaponId::PoisonFlask,    "Poison Flask",    WeaponKind::VortexAoE,   12.0f, 1.10f, 2.6f, 16.0f, 2.8f, 0.5f, 1.0f, {120, 235,  90, 220} },
    { WeaponId::Blackhole,      "Blackhole",       WeaponKind::VortexAoE,   18.0f, 2.10f, 3.8f,  7.0f, 2.5f, -4.0f, 1.0f, {150,  60, 255, 230} },
    { WeaponId::Dexecutioner,   "Dexecutioner",    WeaponKind::MeleeArc,    30.0f, 1.05f, 3.1f,  0.0f, 0.30f, 6.0f, 1.0f, {210,  70,  70, 255} },
    { WeaponId::Katana,         "Katana",          WeaponKind::MeleeArc,    26.0f, 0.65f, 3.4f,  0.0f, 0.22f, 2.0f, 1.0f, {240, 245, 255, 255} },
    { WeaponId::BloodMagic,     "Blood Magic",     WeaponKind::ChainZap,    19.0f, 0.92f, 1.3f, 26.0f, 1.0f, 1.5f, 1.0f, {210,  30,  50, 255} },
    { WeaponId::CorruptedSword, "Corrupted Sword", WeaponKind::MeleeArc,    32.0f, 0.88f, 3.6f,  0.0f, 0.30f, 5.0f, 1.0f, {160,  40, 200, 255} },
    { WeaponId::Dice,           "Dice",            WeaponKind::Projectile,  22.0f, 0.78f, 1.0f, 24.0f, 1.6f, 2.5f, 1.0f, {255, 255, 255, 255} },
};

static const TomeDef kTomes[static_cast<int>(TomeId::COUNT)] = {
    { TomeId::Agility,         "Agility Tome",    "+Move Speed",      0.08f, true  },
    { TomeId::Size,            "Size Tome",       "+Attack Size",     0.12f, true  },
    { TomeId::Silver,          "Silver Tome",     "+Silver Gain",     0.15f, true  },
    { TomeId::Shield,          "Shield Tome",     "+Max Shield",     12.00f, true  },
    { TomeId::Regen,           "Regen Tome",      "+HP Regen/min",    8.00f, true  },
    { TomeId::ProjectileSpeed, "Projectile Tome", "+Proj Speed",      0.15f, true  },
    { TomeId::Precision,       "Precision Tome",  "+Crit Chance",     0.10f, true  },
    { TomeId::Knockback,       "Knockback Tome",  "+Knockback",       0.18f, true  },
    { TomeId::HP,              "HP Tome",         "+Max HP",         20.00f, true  },
    { TomeId::Evasion,         "Evasion Tome",    "+Evasion",         0.10f, true  },
    { TomeId::Gold,            "Gold Tome",       "+Gold Gain",       0.15f, true  },
    { TomeId::Damage,          "Damage Tome",     "+Damage",          0.14f, true  },
    { TomeId::Cooldown,        "Cooldown Tome",   "+Attack Speed",    0.10f, true  },
    { TomeId::Thorns,          "Thorns Tome",     "+Thorns",          4.00f, false },
    { TomeId::Quantity,        "Quantity Tome",   "+Proj Count",      1.00f, false },
    { TomeId::Bloody,          "Bloody Tome",     "+Lifesteal",       0.08f, false },
    { TomeId::Attraction,      "Attraction Tome", "+Pickup Range",    0.22f, false },
    { TomeId::Armor,           "Armor Tome",      "+Armor",           0.06f, false },
    { TomeId::Duration,        "Duration Tome",   "+Duration",        0.16f, false },
    { TomeId::Luck,            "Luck Tome",       "+Luck",            0.12f, false },
    { TomeId::XP,              "XP Tome",         "+XP Gain",         0.16f, false },
    { TomeId::Cursed,          "Cursed Tome",     "+Difficulty",      0.12f, false },
    { TomeId::Chaos,           "Chaos Tome",      "+Random Stat",     1.00f, false },
};

static const ItemDef kItems[static_cast<int>(ItemId::COUNT)] = {
    // Common
    { ItemId::MoldyCheese,   "Moldy Cheese",   "Poison Chance on Hit",         Rarity::Common    },
    { ItemId::CreditCard,    "Credit Card",    "+2% Luck/Chest (+10% Cost)",   Rarity::Rare      },
    { ItemId::Campfire,      "Campfire",       "Heal While Standing Still",    Rarity::Common    },
    { ItemId::MagnetCharm,   "Magnet Charm",   "+30% Pickup Range",            Rarity::Common    },
    { ItemId::IronPlate,     "Iron Plate",     "+8% Armor",                    Rarity::Common    },
    { ItemId::LeatherBoots,  "Leather Boots",  "+6% Move Speed",               Rarity::Common    },
    { ItemId::Whetstone,     "Whetstone",      "+10% Damage",                  Rarity::Common    },
    { ItemId::SmallShield,   "Small Shield",   "+18 Max Shield",               Rarity::Common    },
    { ItemId::VitalityBerry, "Vitality Berry", "+25 Max HP & Heal",            Rarity::Common    },
    { ItemId::SwiftFeather,  "Swift Feather",  "+8% Attack Speed",             Rarity::Common    },
    { ItemId::WoodenSpoon,   "Wooden Spoon",   "+12% Knockback",               Rarity::Common    },
    { ItemId::PennyPouch,    "Penny Pouch",    "+18% Gold Gain",               Rarity::Common    },
    { ItemId::OakBranch,     "Oak Branch",     "+10% Attack Size",             Rarity::Common    },
    { ItemId::BandageRoll,   "Bandage Roll",   "+12 HP Regen/min",             Rarity::Common    },
    // Uncommon
    { ItemId::IceCrystal,    "Ice Crystal",    "Freeze Chance on Hit",         Rarity::Uncommon  },
    { ItemId::Tonic,         "Tonic",          "+25% Crit Damage",             Rarity::Uncommon  },
    { ItemId::Timepiece,     "Timepiece",      "+20% Duration",                Rarity::Uncommon  },
    { ItemId::ThornsBelt,    "Thorns Belt",    "+8 Thorns",                    Rarity::Uncommon  },
    { ItemId::LuckyCoin,     "Lucky Coin",     "+20% Luck",                    Rarity::Uncommon  },
    { ItemId::SpringCoil,    "Spring Coil",    "+1 Extra Jump",                Rarity::Uncommon  },
    { ItemId::ScopeLens,     "Scope Lens",     "+10% Crit Chance",             Rarity::Uncommon  },
    { ItemId::SpikedGloves,  "Spiked Gloves",  "+15% Dmg & +5 Thorns",         Rarity::Uncommon  },
    { ItemId::VampireFang,   "Vampire Fang",   "+7% Lifesteal",                Rarity::Uncommon  },
    { ItemId::SilverMagnet,  "Silver Magnet",  "+25% Silver Gain",             Rarity::Uncommon  },
    { ItemId::HourglassSand, "Hourglass Sand", "+15% Proj Speed",              Rarity::Uncommon  },
    { ItemId::CursedRing,    "Cursed Ring",    "+22% Dmg & +10% Diff",         Rarity::Uncommon  },
    // Rare
    { ItemId::Backpack,      "Backpack",       "+1 Projectile Count",          Rarity::Rare      },
    { ItemId::Beacon,        "Beacon",         "+2 Shrines Next Stage",        Rarity::Rare      },
    { ItemId::BigBonk,       "Big Bonk",       "+28% Dmg & +20% Size",         Rarity::Rare      },
    { ItemId::LightningRod,  "Lightning Rod",  "+22% Atk Speed & +15% Crit",   Rarity::Rare      },
    { ItemId::FrostCore,     "Frost Core",     "+18 Armor & +30 Shield",       Rarity::Rare      },
    { ItemId::GoldenTooth,   "Golden Tooth",   "+35% Gold & +25% XP",          Rarity::Rare      },
    { ItemId::BerserkMask,   "Berserk Mask",   "+32% Dmg & +10% Speed",        Rarity::Rare      },
    { ItemId::PhantomCloak,  "Phantom Cloak",  "+14% Evasion & +12% Spd",      Rarity::Rare      },
    { ItemId::WarDrum,       "War Drum",       "+20% Size & +18% Atk Spd",     Rarity::Rare      },
    // Legendary
    { ItemId::CrownOfGreed,  "Crown of Greed", "+60% Gold +50% Silver +25% XP",Rarity::Legendary },
    { ItemId::DragonHeart,   "Dragon Heart",   "+90 Max HP +12% Lifesteal",    Rarity::Legendary },
    { ItemId::ChaosOrb,      "Chaos Orb",      "+2 Proj +25% All Offense",     Rarity::Legendary },
    { ItemId::InfinityLens,  "Infinity Lens",  "+25% Crit +65% Crit Dmg",      Rarity::Legendary },
    { ItemId::MilkCarton,    "Milk Carton",    "+40% Dmg +20% Spd +1 Jump",    Rarity::Legendary },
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
};

} // namespace ob
