#!/usr/bin/env python3
"""
OpenBonk-Vita One-Click Asset Builder (Extract + Auto-Map + Convert + Pack)

Does all 3 steps directly from your local Steam `Megabonk_Data` folder:
  1. Extracts Unity Mesh (.obj), Texture2D (.png), and AudioClip (.wav) objects
     using UnityPy (no manual AssetStudio or UABEA step required).
  2. Auto-maps extracted asset names to OpenBonk-Vita renderer & audio slots:
     - Models/Textures: player, player_<character>, goblin, skeleton, baneling,
       elite, miniboss, boss, shrine, chest, pot, portal.
     - Audio (16-bit PCM .wav, capped at 1 MB (SFX) / 512 KB (weapon SFX) / unlimited streaming (music) per clip for PS Vita AudioSystem):
       music_stage, music_boss, sfx_hit, sfx_kill, sfx_levelup, sfx_shrine,
       sfx_powerup, sfx_boss, sfx_player_hurt, sfx_nuke.
  3. Converts & optimizes them into Vita-ready .obm / .obt / .wav files
     (using tools/convert_assets.py) and packs vita_assets.zip.

Install requirements once on your PC:
    pip install UnityPy Pillow

GUI mode (default):
    python3 tools/one_click_vita_builder.py

CLI mode:
    python3 tools/one_click_vita_builder.py --data-dir "/path/to/Megabonk_Data" --out ./vita_assets --max-tex 256 --max-tris 2000
"""

import argparse
import array
import io
import queue
import re
import shutil
import threading
import wave
from pathlib import Path

from convert_assets import convert_image_to_obt, convert_obj_to_obm

# Max WAV sizes matching src/AudioSystem.cpp PS Vita RAM budget.
# Music is disk-streamed on PS Vita, so music_*.wav has NO length cap (unlimited!).
MAX_AUDIO_BYTES = 1 * 1024 * 1024
MAX_WEAPON_SFX_BYTES = 512 * 1024
MAX_MUSIC_BYTES = None

# Priority-ordered keyword -> OpenBonk-Vita renderer slot mapping
AUTO_MAP_RULES = [
    ("sir_oofie", "player_sir_oofie"), ("oofie", "player_sir_oofie"),
    ("megachad", "player_megachad"), ("chadwell", "player_sir_chadwell"),
    ("tony_mczoom", "player_tony_mczoom"), ("mczoom", "player_tony_mczoom"), ("tony", "player_tony_mczoom"),
    ("calcium", "player_calcium"), ("fox", "player_fox"), ("ogre", "player_ogre"),
    ("cl4nk", "player_cl4nk"), ("clank", "player_cl4nk"), ("athena", "player_athena"),
    ("robinette", "player_robinette"), ("monke", "player_monke"), ("bush", "player_bush"),
    ("birdo", "player_birdo"), ("noelle", "player_noelle"), ("amog", "player_amog"),
    ("spaceman", "player_spaceman"), ("bandit", "player_bandit"), ("ninja", "player_ninja"),
    ("vlad", "player_vlad"), ("dicehead", "player_dicehead"), ("roberto", "player_roberto"),
    ("boss_chadbark", "boss_chadbark"), ("chadbark", "boss_chadbark"),
    ("boss_anubis", "boss_anubis"), ("anubis", "boss_anubis"),
    ("boss_barkvader", "boss_barkvader"), ("barkvader", "boss_barkvader"), ("bark_vader", "boss_barkvader"),
    ("golden_shrine", "shrine_gold"), ("shrine_gold", "shrine_gold"),
    ("challenge_shrine", "shrine_challenge"), ("shrine_challenge", "shrine_challenge"),
    ("shrine_of_succ", "shrine_succ"), ("shrine_succ", "shrine_succ"), ("succ_shrine", "shrine_succ"),
    ("boss_curse", "shrine_curse"), ("shrine_curse", "shrine_curse"), ("bloody_altar", "shrine_curse"),
    ("moai", "shrine_moai"), ("shrine_moai", "shrine_moai"),
    ("greed_shrine", "shrine_greed"), ("shrine_greed", "shrine_greed"),
    ("silver_pot", "pot_silver"), ("pot_silver", "pot_silver"),
    ("free_chest", "chest_free"), ("gold_chest", "chest_free"), ("chest_free", "chest_free"),
    ("gold_orb", "gold_orb"), ("gold_coin", "gold_orb"),
    ("xp_orb", "xp_orb"), ("xp_gem", "xp_orb"), ("exp_orb", "xp_orb"),
    ("powerup", "powerup"), ("power_up", "powerup"),
    ("portal", "portal"), ("shrine", "shrine"), ("chest", "chest"),
    ("pot", "pot"), ("miniboss", "miniboss"), ("mini_boss", "miniboss"),
    ("boss", "boss"), ("goblin", "goblin"), ("skeleton", "skeleton"),
    ("baneling", "baneling"), ("elite", "elite"), ("player", "player"),
    ("tree", "tree"), ("rock", "rock"), ("boulder", "rock"), ("log", "log"),
]

# Priority-ordered keyword -> src/AudioSystem.cpp WAV slot mapping
AUDIO_MAP_RULES = [
    # 1. Specific music tracks (music/bgm/ost/theme) BEFORE generic music & weapon SFX
    ("chest_music", "music_chest"), ("music_chest", "music_chest"), ("chest_theme", "music_chest"),
    ("chest_bgm", "music_chest"), ("bgm_chest", "music_chest"), ("ost_chest", "music_chest"),
    ("menu_music", "music_menu"), ("music_menu", "music_menu"), ("main_menu", "music_menu"),
    ("title_music", "music_menu"), ("title_theme", "music_menu"), ("menu_theme", "music_menu"),
    ("menu_bgm", "music_menu"), ("bgm_menu", "music_menu"), ("title_bgm", "music_menu"), ("ost_menu", "music_menu"),
    ("boss_music", "music_boss"), ("music_boss", "music_boss"), ("boss_theme", "music_boss"),
    ("boss_bgm", "music_boss"), ("bgm_boss", "music_boss"), ("ost_boss", "music_boss"),
    ("victory_music", "music_victory"), ("music_victory", "music_victory"), ("victory_theme", "music_victory"),
    ("victory_bgm", "music_victory"), ("bgm_victory", "music_victory"), ("ost_victory", "music_victory"),
    ("win_music", "music_victory"), ("win_theme", "music_victory"), ("victory", "music_victory"),
    # 2. Generic stage music
    ("ost", "music_stage"), ("music", "music_stage"), ("theme", "music_stage"),
    ("bonking", "music_stage"), ("forest_bgm", "music_stage"), ("bgm", "music_stage"),
    # 3. Specific multi-word SFX (hero_sword & corrupted_sword BEFORE generic sword!)
    ("hero_sword", "sfx_w_hero_sword"), ("corrupted_sword", "sfx_w_corrupted_sword"),
    ("sniper_rifle", "sfx_w_sniper_rifle"), ("wireless_dagger", "sfx_w_wireless_dagger"),
    ("poison_flask", "sfx_w_poison_flask"), ("blood_magic", "sfx_w_blood_magic"),
    ("dragons_breath", "sfx_w_dragons_breath"), ("dragon_breath", "sfx_w_dragons_breath"),
    ("lightning_staff", "sfx_w_lightning_staff"), ("slutty_rocket", "sfx_w_slutty_rocket"),
    ("space_noodle", "sfx_w_space_noodle"), ("black_hole", "sfx_w_black_hole"), ("blackhole", "sfx_w_black_hole"),
    ("fire_staff", "sfx_w_firestaff"), ("firestaff", "sfx_w_firestaff"), ("fireball", "sfx_w_firestaff"),
    ("chest_tick", "sfx_chest_tick"), ("chest_roll", "sfx_chest_tick"), ("slot_tick", "sfx_chest_tick"),
    ("roll_tick", "sfx_chest_tick"), ("roulette", "sfx_chest_tick"),
    ("chest_open", "sfx_chest_open"), ("open_chest", "sfx_chest_open"), ("chest_unlock", "sfx_chest_open"),
    ("player_hurt", "sfx_player_hurt"), ("player_hit", "sfx_player_hurt"),
    ("boss_spawn", "sfx_boss"), ("boss_hit", "sfx_hit"), ("boss_death", "sfx_kill"),
    ("enemy_die", "sfx_kill"), ("charge_done", "sfx_shrine"), ("level_up", "sfx_levelup"),
    ("power_up", "sfx_powerup"),
    # 4. Single-word weapon SFX
    ("bananarang", "sfx_w_bananarang"), ("banana", "sfx_w_bananarang"),
    ("dexecutioner", "sfx_w_dexecutioner"), ("frostwalker", "sfx_w_frostwalker"),
    ("flamewalker", "sfx_w_flamewalker"), ("chunkers", "sfx_w_chunkers"),
    ("sniper", "sfx_w_sniper_rifle"), ("revolver", "sfx_w_revolver"),
    ("katana", "sfx_w_katana"), ("tornado", "sfx_w_tornado"),
    ("sword", "sfx_w_sword"), ("slash", "sfx_w_sword"), ("axe", "sfx_w_axe"),
    ("bow", "sfx_w_bow"), ("arrow", "sfx_w_bow"), ("bone", "sfx_w_bone"),
    ("aegis", "sfx_w_aegis"), ("aura", "sfx_w_aura"), ("dice", "sfx_w_dice"),
    ("mines", "sfx_w_mines"), ("shotgun", "sfx_w_shotgun"), ("scythe", "sfx_w_scythe"),
    # 5. Fallback generic event SFX
    ("nuke", "sfx_nuke"), ("explosion", "sfx_nuke"), ("boom", "sfx_nuke"),
    ("levelup", "sfx_levelup"), ("lvlup", "sfx_levelup"),
    ("shrine", "sfx_shrine"), ("chest", "sfx_chest_open"),
    ("powerup", "sfx_powerup"), ("pickup", "sfx_powerup"),
    ("hurt", "sfx_player_hurt"), ("roar", "sfx_boss"), ("boss", "sfx_boss"),
    ("kill", "sfx_kill"), ("death", "sfx_kill"),
    ("hit", "sfx_hit"), ("bonk", "sfx_hit"), ("punch", "sfx_hit"), ("swing", "sfx_hit"),
]


def _matches_kw(low: str, kw: str) -> bool:
    return re.search(rf"(?<![a-z0-9]){re.escape(kw)}(?![a-z0-9])", low) is not None


_NON_3D_TOKENS = ("icon", "portrait", "ui", "sprite", "hud", "avatar", "thumb", "badge", "logo", "headshot", "pfp", "slot")
_ENV_BUSH_TOKENS = ("tree", "env", "prop", "foliage", "hedge", "shrub", "plant", "leaf", "forest")


def match_slot(asset_name: str):
    low = asset_name.lower().replace(" ", "_").replace("-", "_")
    if any(_matches_kw(low, tok) for tok in _NON_3D_TOKENS):
        return None
    for kw, slot in AUTO_MAP_RULES:
        if slot == "player_bush" and any(_matches_kw(low, tok) for tok in _ENV_BUSH_TOKENS):
            continue
        if _matches_kw(low, kw):
            return slot
    return None



def slug_name(src: str) -> str:
    """Exact mirror of C++ ob::slugName() in src/RendererGL.cpp."""
    out = []
    prev_under = False
    for ch in src:
        if "A" <= ch <= "Z":
            ch = ch.lower()
        if ("a" <= ch <= "z") or ("0" <= ch <= "9"):
            out.append(ch)
            prev_under = False
        elif ch in (" ", "-", "_") and out and not prev_under:
            out.append("_")
            prev_under = True
    if out and out[-1] == "_":
        out.pop()
    return "".join(out)


UI_LOGO_SLOT = "logo"

UI_PORTRAIT_SLOTS = {
    "fox": "portrait_fox",
    "sir_oofie": "portrait_sir_oofie",
    "calcium": "portrait_calcium",
    "megachad": "portrait_megachad",
    "ogre": "portrait_ogre",
    "cl4nk": "portrait_cl4nk",
    "athena": "portrait_athena",
    "robinette": "portrait_robinette",
    "monke": "portrait_monke",
    "tony_mczoom": "portrait_tony_mczoom",
    "bush": "portrait_bush",
    "birdo": "portrait_birdo",
    "noelle": "portrait_noelle",
    "amog": "portrait_amog",
    "spaceman": "portrait_spaceman",
    "bandit": "portrait_bandit",
    "ninja": "portrait_ninja",
    "vlad": "portrait_vlad",
    "sir_chadwell": "portrait_sir_chadwell",
    "dicehead": "portrait_dicehead",
    "roberto": "portrait_roberto",
}

UI_WEAPON_ICON_SLOTS = {
    "firestaff": "icon_w_firestaff",
    "sword": "icon_w_sword",
    "bone": "icon_w_bone",
    "aura": "icon_w_aura",
    "axe": "icon_w_axe",
    "revolver": "icon_w_revolver",
    "aegis": "icon_w_aegis",
    "bow": "icon_w_bow",
    "bananarang": "icon_w_bananarang",
    "wireless_dagger": "icon_w_wireless_dagger",
    "sniper_rifle": "icon_w_sniper_rifle",
    "tornado": "icon_w_tornado",
    "frostwalker": "icon_w_frostwalker",
    "poison_flask": "icon_w_poison_flask",
    "black_hole": "icon_w_black_hole",
    "dexecutioner": "icon_w_dexecutioner",
    "katana": "icon_w_katana",
    "blood_magic": "icon_w_blood_magic",
    "corrupted_sword": "icon_w_corrupted_sword",
    "dice": "icon_w_dice",
    "chunkers": "icon_w_chunkers",
    "dragons_breath": "icon_w_dragons_breath",
    "flamewalker": "icon_w_flamewalker",
    "hero_sword": "icon_w_hero_sword",
    "lightning_staff": "icon_w_lightning_staff",
    "mines": "icon_w_mines",
    "shotgun": "icon_w_shotgun",
    "slutty_rocket": "icon_w_slutty_rocket",
    "space_noodle": "icon_w_space_noodle",
    "scythe": "icon_w_scythe",
}

UI_TOME_ICON_SLOTS = {
    "agility_tome": "icon_t_agility_tome",
    "size_tome": "icon_t_size_tome",
    "silver_tome": "icon_t_silver_tome",
    "shield_tome": "icon_t_shield_tome",
    "regen_tome": "icon_t_regen_tome",
    "projectile_tome": "icon_t_projectile_tome",
    "precision_tome": "icon_t_precision_tome",
    "knockback_tome": "icon_t_knockback_tome",
    "hp_tome": "icon_t_hp_tome",
    "evasion_tome": "icon_t_evasion_tome",
    "gold_tome": "icon_t_gold_tome",
    "damage_tome": "icon_t_damage_tome",
    "cooldown_tome": "icon_t_cooldown_tome",
    "thorns_tome": "icon_t_thorns_tome",
    "quantity_tome": "icon_t_quantity_tome",
    "bloody_tome": "icon_t_bloody_tome",
    "attraction_tome": "icon_t_attraction_tome",
    "armor_tome": "icon_t_armor_tome",
    "duration_tome": "icon_t_duration_tome",
    "luck_tome": "icon_t_luck_tome",
    "xp_tome": "icon_t_xp_tome",
    "cursed_tome": "icon_t_cursed_tome",
    "chaos_tome": "icon_t_chaos_tome",
}

UI_ITEM_ICON_SLOTS = {
    "moldy_cheese": "icon_i_moldy_cheese",
    "borgar": "icon_i_borgar",
    "wrench": "icon_i_wrench",
    "clover": "icon_i_clover",
    "time_bracelet": "icon_i_time_bracelet",
    "slippery_ring": "icon_i_slippery_ring",
    "golden_glove": "icon_i_golden_glove",
    "gym_sauce": "icon_i_gym_sauce",
    "oats": "icon_i_oats",
    "medkit": "icon_i_medkit",
    "turbo_socks": "icon_i_turbo_socks",
    "tactical_glasses": "icon_i_tactical_glasses",
    "battery": "icon_i_battery",
    "forbidden_juice": "icon_i_forbidden_juice",
    "cursed_doll": "icon_i_cursed_doll",
    "boss_buster": "icon_i_boss_buster",
    "key": "icon_i_key",
    "ice_crystal": "icon_i_ice_crystal",
    "skuleg": "icon_i_skuleg",
    "ghost": "icon_i_ghost",
    "cactus": "icon_i_cactus",
    "old_mask": "icon_i_old_mask",
    "credit_card_red": "icon_i_credit_card_red",
    "golden_shield": "icon_i_golden_shield",
    "thunder_mitts": "icon_i_thunder_mitts",
    "feathers": "icon_i_feathers",
    "electric_plug": "icon_i_electric_plug",
    "cowards_cloak": "icon_i_cowards_cloak",
    "unstable_transfusion": "icon_i_unstable_transfusion",
    "beer": "icon_i_beer",
    "beacon": "icon_i_beacon",
    "backpack": "icon_i_backpack",
    "phantom_shroud": "icon_i_phantom_shroud",
    "campfire": "icon_i_campfire",
    "brass_knuckles": "icon_i_brass_knuckles",
    "demonic_blade": "icon_i_demonic_blade",
    "demonic_blood": "icon_i_demonic_blood",
    "echo_shard": "icon_i_echo_shard",
    "moldy_gloves": "icon_i_moldy_gloves",
    "golden_sneakers": "icon_i_golden_sneakers",
    "idle_juice": "icon_i_idle_juice",
    "leeching_crystal": "icon_i_leeching_crystal",
    "pumpkin": "icon_i_pumpkin",
    "beefy_ring": "icon_i_beefy_ring",
    "credit_card_green": "icon_i_credit_card_green",
    "spiky_shield": "icon_i_spiky_shield",
    "scarf": "icon_i_scarf",
    "slurp_gloves": "icon_i_slurp_gloves",
    "mirror": "icon_i_mirror",
    "turbo_skates": "icon_i_turbo_skates",
    "slutty_cannon": "icon_i_slutty_cannon",
    "shattered_knowledge": "icon_i_shattered_knowledge",
    "quins_mask": "icon_i_quins_mask",
    "toxic_barrel": "icon_i_toxic_barrel",
    "gas_mask": "icon_i_gas_mask",
    "gamer_goggles": "icon_i_gamer_goggles",
    "eagle_claw": "icon_i_eagle_claw",
    "demonic_soul": "icon_i_demonic_soul",
    "bob_dead": "icon_i_bob_dead",
    "grandmas_tonic": "icon_i_grandmas_tonic",
    "cursed_grabbies": "icon_i_cursed_grabbies",
    "kevin": "icon_i_kevin",
    "bobs_light": "icon_i_bobs_light",
    "overpowered_lamp": "icon_i_overpowered_lamp",
    "za_warudo": "icon_i_za_warudo",
    "big_bonk": "icon_i_big_bonk",
    "spicy_meatball": "icon_i_spicy_meatball",
    "ice_cube": "icon_i_ice_cube",
    "giant_fork": "icon_i_giant_fork",
    "power_gloves": "icon_i_power_gloves",
    "lightning_orb": "icon_i_lightning_orb",
    "chonkplate": "icon_i_chonkplate",
    "dragonfire": "icon_i_dragonfire",
    "sucky_magnet": "icon_i_sucky_magnet",
    "holy_book": "icon_i_holy_book",
    "speed_boi": "icon_i_speed_boi",
    "energy_core": "icon_i_energy_core",
    "anvil": "icon_i_anvil",
    "soul_harvester": "icon_i_soul_harvester",
    "joes_dagger": "icon_i_joes_dagger",
    "bloody_cleaver": "icon_i_bloody_cleaver",
    "golden_ring": "icon_i_golden_ring",
    "snek": "icon_i_snek",
    "pot_stainless_steel": "icon_i_pot_stainless_steel",
    "wizards_hat": "icon_i_wizards_hat",
}

_UI_PORTRAIT_BY_LEN = sorted(UI_PORTRAIT_SLOTS.items(), key=lambda kv: len(kv[0]), reverse=True)
_UI_WEAPON_BY_LEN = sorted(UI_WEAPON_ICON_SLOTS.items(), key=lambda kv: len(kv[0]), reverse=True)
_UI_TOME_BY_LEN = sorted(UI_TOME_ICON_SLOTS.items(), key=lambda kv: len(kv[0]), reverse=True)
_UI_ITEM_BY_LEN = sorted(UI_ITEM_ICON_SLOTS.items(), key=lambda kv: len(kv[0]), reverse=True)


def match_ui_slot(asset_name: str, is_sprite: bool = False):
    """Map Unity UI Texture2D/Sprite assets to OpenBonk textures/*.obt UI slots."""
    raw = asset_name.lower()
    low = slug_name(asset_name)
    if not low:
        return None
    if low in ("megabonk_logo", "title_logo", "game_logo") or ("logo" in low and "megabonk" in low):
        return UI_LOGO_SLOT
    if is_sprite and low == "logo":
        return UI_LOGO_SLOT

    has_portrait_hint = any(tok in raw for tok in ("portrait", "avatar", "headshot", "char_icon", "character_icon", "pfp"))
    has_icon_hint = any(tok in raw for tok in ("icon", "ui", "sprite", "hud", "badge", "thumb", "slot"))

    if has_portrait_hint or is_sprite:
        for key, slot in _UI_PORTRAIT_BY_LEN:
            if low == key or (has_portrait_hint and _matches_kw(low, key)):
                return slot
    if has_icon_hint or is_sprite:
        for key, slot in _UI_WEAPON_BY_LEN:
            if low == key or low == f"icon_{key}" or low == f"w_{key}" or (has_icon_hint and _matches_kw(low, key)):
                return slot
        for key, slot in _UI_TOME_BY_LEN:
            base = key[:-5] if key.endswith("_tome") else key
            if low in (key, base, f"tome_{base}", f"icon_{base}", f"icon_{key}") or (has_icon_hint and (_matches_kw(low, key) or _matches_kw(low, base))):
                return slot
        for key, slot in _UI_ITEM_BY_LEN:
            if low == key or low == f"icon_{key}" or low == f"item_{key}" or (has_icon_hint and _matches_kw(low, key)):
                return slot
    return None


def match_audio_slot(asset_name: str):
    low = asset_name.lower().replace("'", "").replace(" ", "_").replace("-", "_")
    for kw, slot in AUDIO_MAP_RULES:
        if _matches_kw(low, kw):
            return slot
    return None


def ensure_vita_wav(
    wav_bytes: bytes,
    dst_path: Path,
    max_bytes: int | None = MAX_AUDIO_BYTES,
    target_rate: int = 44100,
    min_frames: int = 1024,
) -> int:
    """
    Normalizes any PCM WAV to exact PS Vita AudioSystem.cpp format:
    - 44100 Hz (matches sceAudioOutOpenPort)
    - Stereo 16-bit signed PCM (2 ch, sampwidth=2)
    - Padded to at least `min_frames` so short SFX are never skipped
    - Capped safely to `max_bytes` (1 MB (SFX) / 512 KB (weapon SFX) / unlimited streaming (music)) to protect Vita RAM
    """
    import struct as _st
    fmt_tag = 1
    try:
        with wave.open(io.BytesIO(wav_bytes), "rb") as src:
            ch = src.getnchannels()
            sr = src.getframerate()
            sw = src.getsampwidth()
            nframes = src.getnframes()
            raw = src.readframes(nframes)
    except wave.Error:
        # Fallback RIFF parser for IEEE float32 (fmt=3) & WAVE_FORMAT_EXTENSIBLE (0xFFFE)
        if len(wav_bytes) < 44 or wav_bytes[:4] != b"RIFF" or wav_bytes[8:12] != b"WAVE":
            raise ValueError("Unsupported or corrupt WAV header")
        pos = 12
        ch = sr = sw = 0
        raw = b""
        while pos + 8 <= len(wav_bytes):
            cid = wav_bytes[pos:pos + 4]
            csz = _st.unpack_from("<I", wav_bytes, pos + 4)[0]
            pos += 8
            if cid == b"fmt " and csz >= 16:
                fmt_tag, ch, sr, _br, _ba, bits = _st.unpack_from("<HHIIHH", wav_bytes, pos)
                if fmt_tag == 0xFFFE and csz >= 40:
                    fmt_tag = _st.unpack_from("<H", wav_bytes, pos + 24)[0]
                sw = bits // 8
            elif cid == b"data":
                raw = wav_bytes[pos:pos + csz]
                break
            pos += csz + (csz & 1)
        if fmt_tag not in (1, 3) or sw not in (1, 2, 3, 4) or ch not in (1, 2) or not raw:
            raise ValueError(f"Unsupported WAV format (fmt={fmt_tag}, ch={ch}, bits={sw * 8})")
        nframes = len(raw) // (ch * sw)

    if sw not in (1, 2, 3, 4):
        raise ValueError(f"Unsupported sample width: {sw * 8}-bit PCM")
    if ch not in (1, 2):
        raise ValueError(f"Unsupported channel count: {ch} (expected mono or stereo)")

    # Fast path: already 44.1 kHz, 16-bit stereo, within [min_frames, max_bytes]
    within_cap = (max_bytes is None) or (len(wav_bytes) <= max_bytes)
    if fmt_tag == 1 and sr == target_rate and ch == 2 and sw == 2 and nframes >= min_frames and within_cap:
        dst_path.write_bytes(wav_bytes)
        return len(wav_bytes)

    if sw == 2:
        samples = array.array("h")
        samples.frombytes(raw)
    elif sw == 1:
        samples = array.array("h", ((b - 128) * 256 for b in raw))
    elif sw == 3:
        vals = []
        for i in range(0, len(raw) - 2, 3):
            v = raw[i] | (raw[i + 1] << 8) | (raw[i + 2] << 16)
            if v & 0x800000:
                v -= 0x1000000
            vals.append(max(-32768, min(32767, v >> 8)))
        samples = array.array("h", vals)
    elif fmt_tag == 3:
        import math as _m
        vals = [
            0 if not _m.isfinite(v[0]) else max(-32768, min(32767, int(v[0] * 32767.0)))
            for v in _st.iter_unpack("<f", raw[: (len(raw) // 4) * 4])
        ]
        samples = array.array("h", vals)
    else:
        vals = [max(-32768, min(32767, v[0] >> 16)) for v in _st.iter_unpack("<i", raw[: (len(raw) // 4) * 4])]
        samples = array.array("h", vals)
    if ch == 1:
        # Upmix mono -> interleaved stereo
        stereo = array.array("h", [0]) * (len(samples) * 2)
        stereo[0::2] = samples
        stereo[1::2] = samples
        samples = stereo
        in_frames = len(samples) // 2
    else:
        in_frames = len(samples) // 2

    # Linear resample to exact 44100 Hz if needed
    if sr != target_rate and in_frames > 1:
        out_frames = max(1, int(round(in_frames * (target_rate / float(sr)))))
        if max_bytes is not None:
            max_out_frames = max(1, (max_bytes - 44) // 4)
            if out_frames > max_out_frames:
                out_frames = max_out_frames
        ratio = (in_frames - 1) / float(max(1, out_frames - 1))
        res = array.array("h", [0]) * (out_frames * 2)
        for i in range(out_frames):
            pos = i * ratio
            i0 = int(pos)
            i1 = min(in_frames - 1, i0 + 1)
            frac = pos - i0
            l0, r0 = samples[i0 * 2], samples[i0 * 2 + 1]
            l1, r1 = samples[i1 * 2], samples[i1 * 2 + 1]
            res[i * 2] = int(l0 + (l1 - l0) * frac)
            res[i * 2 + 1] = int(r0 + (r1 - r0) * frac)
        samples = res
        in_frames = out_frames

    # Cap SFX to max_bytes (music is unlimited and disk-streamed!)
    if max_bytes is not None:
        max_frames = max(1, (max_bytes - 44) // 4)
        if in_frames > max_frames:
            samples = samples[: max_frames * 2]
            in_frames = max_frames
        target_min = min(min_frames, max_frames)
    else:
        target_min = min_frames

    # Pad tiny clips with silence so AudioSystem.cpp always plays them
    if in_frames < target_min:
        samples.extend([0] * ((target_min - in_frames) * 2))

    with wave.open(str(dst_path), "wb") as out:
        out.setnchannels(2)
        out.setsampwidth(2)
        out.setframerate(target_rate)
        out.writeframes(samples.tobytes())
    return dst_path.stat().st_size

def run_pipeline(
    data_dir: Path,
    out_dir: Path,
    max_tex: int = 256,
    max_tris: int = 6000,
    extract_audio: bool = True,
    make_zip: bool = True,
    log_fn=print,
    progress_fn=None,
):
    try:
        import UnityPy
    except ImportError as exc:
        raise RuntimeError(
            "UnityPy is required to extract Megabonk_Data directly.\n"
            "Install it on your PC with: pip install UnityPy Pillow"
        ) from exc

    out_dir = out_dir.resolve()
    if not data_dir.is_dir():
        raise FileNotFoundError(f"Megabonk_Data folder not found: {data_dir}")

    extracted_dir = out_dir / "_extracted"
    raw_models = extracted_dir / "models"
    raw_textures = extracted_dir / "textures"
    raw_audio = extracted_dir / "audio"
    unmapped_dir = extracted_dir / "unmapped"
    vita_models = out_dir / "models"
    vita_textures = out_dir / "textures"
    vita_audio = out_dir / "audio"

    for d in (raw_models, raw_textures, raw_audio, unmapped_dir, vita_models, vita_textures, vita_audio):
        d.mkdir(parents=True, exist_ok=True)

    # Step 1 & 2: Extract & Auto-Map directly from Unity bundles/assets
    log_fn(f"[Step 1/3] Scanning Unity data in: {data_dir}")
    env = UnityPy.load(str(data_dir))
    objs = list(env.objects)
    total = max(1, len(objs))

    allowed_types = ("Mesh", "Texture2D", "Sprite", "AudioClip") if extract_audio else ("Mesh", "Texture2D", "Sprite")
    mapped_meshes = {}    # slot -> Path
    mapped_textures = {}  # slot -> Path
    mapped_ui = {}        # slot -> Path (logo, portraits, weapon/tome/item icons)
    mapped_audio = {}     # slot -> Path (bytes freed immediately after write)
    unmapped_count = 0

    for idx, obj in enumerate(objs, start=1):
        if progress_fn and (idx % 25 == 0 or idx == total):
            progress_fn(idx / total * 0.6)

        try:
            tname = obj.type.name
            if tname not in allowed_types:
                continue

            data = obj.read()
            name = getattr(data, "m_Name", None) or getattr(data, "name", None) or f"asset_{obj.path_id}"
            safe_name = "".join(c if c.isalnum() or c in "_-" else "_" for c in str(name))

            if tname == "Mesh":
                low_name = name.lower()
                if any(bad in low_name for bad in ("collider", "hitbox", "shadow", "quad", "plane", "skybox", "particle")):
                    continue
                slot = match_slot(name)
                obj_text = data.export() if hasattr(data, "export") else ""
                if not obj_text or "v " not in obj_text:
                    continue
                if slot and slot not in mapped_meshes:
                    dst = raw_models / f"{slot}.obj"
                    dst.write_text(obj_text, encoding="utf-8")
                    mapped_meshes[slot] = dst
                    log_fn(f"  [MAP MESH ] {name} -> {slot}.obj")
                else:
                    dst = unmapped_dir / f"{safe_name}.obj"
                    if not dst.exists():
                        dst.write_text(obj_text, encoding="utf-8")
                        unmapped_count += 1

            elif tname == "Texture2D":
                slot = match_slot(name)
                img = data.image
                if img is None:
                    continue
                if slot and slot not in mapped_textures:
                    dst = raw_textures / f"{slot}.png"
                    img.save(dst)
                    mapped_textures[slot] = dst
                    log_fn(f"  [MAP TEX  ] {name} -> {slot}.png")
                else:
                    ui_slot = match_ui_slot(name, is_sprite=False)
                    if ui_slot and ui_slot not in mapped_ui:
                        dst = raw_textures / f"{ui_slot}.png"
                        img.save(dst)
                        mapped_ui[ui_slot] = dst
                        log_fn(f"  [MAP UI   ] {name} -> {ui_slot}.png")
                    else:
                        dst = unmapped_dir / f"{safe_name}.png"
                        if not dst.exists():
                            img.save(dst)
                            unmapped_count += 1

            elif tname == "Sprite":
                ui_slot = match_ui_slot(name, is_sprite=True)
                if not ui_slot or ui_slot in mapped_ui:
                    continue
                img = data.image
                if img is None:
                    continue
                dst = raw_textures / f"{ui_slot}.png"
                img.save(dst)
                mapped_ui[ui_slot] = dst
                log_fn(f"  [MAP SPR  ] {name} -> {ui_slot}.png")

            elif tname == "AudioClip":
                samples = getattr(data, "samples", None)
                if not samples:
                    continue
                slot = match_audio_slot(name)
                for sample_name, wav_bytes in samples.items():
                    if not wav_bytes:
                        continue
                    ext = Path(sample_name).suffix.lower() or ".wav"
                    if slot and slot not in mapped_audio and ext == ".wav":
                        dst = raw_audio / f"{slot}.wav"
                        dst.write_bytes(wav_bytes)
                        mapped_audio[slot] = dst
                        log_fn(f"  [MAP AUDIO] {name} ({sample_name}) -> {slot}.wav")
                        break
                    else:
                        out_name = f"{safe_name}{ext}"
                        dst = unmapped_dir / out_name
                        if not dst.exists():
                            dst.write_bytes(wav_bytes)
                            unmapped_count += 1
        except Exception:
            # Skip unreadable/engine-internal Unity assets quietly
            continue

    log_fn(
        f"[Step 2/3] Mapped {len(mapped_meshes)} mesh slot(s), {len(mapped_textures)} texture slot(s), "
        f"{len(mapped_ui)} UI slot(s), {len(mapped_audio)} audio slot(s) ({unmapped_count} unmapped saved to _extracted/unmapped/)."
    )

    # Step 3: Optimize & Convert to .obm / .obt / .wav
    log_fn(f"[Step 3/3] Converting to Vita .obm / .obt / .wav (max_tex={max_tex}, max_tris={max_tris})...")
    manifest = []
    vram_bytes = 0
    work_total = max(1, len(mapped_meshes) + len(mapped_textures) + len(mapped_ui) + len(mapped_audio))
    done_w = 0

    for slot, src in mapped_meshes.items():
        dst = vita_models / f"{slot}.obm"
        vcount = convert_obj_to_obm(src, dst, max_tris)
        manifest.append(f"MODEL  models/{dst.name}  verts={vcount}")
        log_fn(f"  [OBM] {src.name} -> models/{dst.name} ({vcount} verts)")
        done_w += 1
        if progress_fn:
            progress_fn(0.6 + (done_w / work_total) * 0.35)

    for slot, src in mapped_textures.items():
        dst = vita_textures / f"{slot}.obt"
        w, h = convert_image_to_obt(src, dst, max_tex)
        vram_bytes += w * h * 4
        manifest.append(f"TEX    textures/{dst.name}  {w}x{h} RGBA")
        log_fn(f"  [OBT] {src.name} -> textures/{dst.name} ({w}x{h})")
        done_w += 1
        if progress_fn:
            progress_fn(0.6 + (done_w / work_total) * 0.35)

    for slot, src in mapped_ui.items():
        dst = vita_textures / f"{slot}.obt"
        ui_cap = 512 if slot == UI_LOGO_SLOT else (min(128, max_tex) if slot.startswith("portrait_") else min(64, max_tex))
        w, h = convert_image_to_obt(src, dst, ui_cap)
        vram_bytes += w * h * 4
        manifest.append(f"UI     textures/{dst.name}  {w}x{h} RGBA")
        log_fn(f"  [UI ] {src.name} -> textures/{dst.name} ({w}x{h})")
        done_w += 1
        if progress_fn:
            progress_fn(0.6 + (done_w / work_total) * 0.35)

    for slot, src in mapped_audio.items():
        dst = vita_audio / f"{slot}.wav"
        try:
            min_fr = 2048 if slot.startswith('music_') else 1024
            cap = MAX_MUSIC_BYTES if slot.startswith('music_') else (MAX_WEAPON_SFX_BYTES if slot.startswith('sfx_w_') else MAX_AUDIO_BYTES)
            fsize = ensure_vita_wav(src.read_bytes(), dst, cap, 44100, min_fr)
            manifest.append(f"AUDIO  audio/{dst.name}  bytes={fsize}")
            log_fn(f"  [WAV] {src.name} -> audio/{dst.name} ({fsize // 1024} KB)")
        except Exception as exc:
            log_fn(f"  [SKIP WAV] {src.name}: {exc}")
        done_w += 1
        if progress_fn:
            progress_fn(0.6 + (done_w / work_total) * 0.35)

    vram_mb = vram_bytes / (1024 * 1024)
    manifest_path = out_dir / "manifest.txt"
    manifest_path.write_text(
        "\n".join(manifest) + f"\nTOTAL_EST_VRAM_MB={vram_mb:.2f}\n",
        encoding="utf-8",
    )

    if make_zip:
        # Pack only Vita-ready models/, textures/, audio/, and manifest.txt
        pack_tmp = out_dir / "_pack_stage"
        if pack_tmp.exists():
            shutil.rmtree(pack_tmp)
        shutil.copytree(vita_models, pack_tmp / "models")
        shutil.copytree(vita_textures, pack_tmp / "textures")
        shutil.copytree(vita_audio, pack_tmp / "audio")
        shutil.copy2(manifest_path, pack_tmp / "manifest.txt")
        zip_path = shutil.make_archive(str(out_dir.parent / f"{out_dir.name}"), "zip", str(pack_tmp))
        shutil.rmtree(pack_tmp)
        log_fn(f"Packed Vita-ready archive: {zip_path}")

    if progress_fn:
        progress_fn(1.0)
    log_fn(
        f"DONE! Estimated VRAM: {vram_mb:.2f} MB / 128 MB. "
        f"Copy models/, textures/, and audio/ to ux0:/data/openbonk/assets/"
    )
    return len(mapped_meshes), len(mapped_textures), len(mapped_audio), vram_mb


def launch_gui():
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk

    class OneClickApp(tk.Tk):
        def __init__(self):
            super().__init__()
            self.title("OpenBonk-Vita One-Click Asset Builder")
            self.geometry("760x520")
            self.minsize(640, 440)

            self.data_dir = tk.StringVar()
            self.out_dir = tk.StringVar(value=str(Path.cwd() / "vita_assets"))
            self.max_tex = tk.IntVar(value=256)
            self.max_tris = tk.IntVar(value=6000)
            self.extract_audio = tk.BooleanVar(value=True)
            self.make_zip = tk.BooleanVar(value=True)
            self.q: queue.Queue = queue.Queue()
            self.running = False

            self._build()
            self.after(80, self._poll)

        def _build(self):
            pad = {"padx": 12, "pady": 6}
            hdr = ttk.Frame(self)
            hdr.pack(fill="x", **pad)
            ttk.Label(hdr, text="OpenBonk-Vita One-Click Asset Builder", font=("TkDefaultFont", 14, "bold")).pack(anchor="w")
            ttk.Label(hdr, text="Extracts Megabonk_Data (models, textures, & audio), auto-maps slots, optimizes for PS Vita, and packs vita_assets.zip.").pack(anchor="w")

            f = ttk.LabelFrame(self, text="Folders")
            f.pack(fill="x", **pad)
            f.columnconfigure(1, weight=1)
            ttk.Label(f, text="Megabonk_Data Folder:").grid(row=0, column=0, sticky="w", padx=8, pady=5)
            ttk.Entry(f, textvariable=self.data_dir).grid(row=0, column=1, sticky="ew", padx=4, pady=5)
            ttk.Button(f, text="Browse...", command=self._pick_data).grid(row=0, column=2, padx=8, pady=5)

            ttk.Label(f, text="Output Folder:").grid(row=1, column=0, sticky="w", padx=8, pady=5)
            ttk.Entry(f, textvariable=self.out_dir).grid(row=1, column=1, sticky="ew", padx=4, pady=5)
            ttk.Button(f, text="Browse...", command=self._pick_out).grid(row=1, column=2, padx=8, pady=5)

            opt = ttk.LabelFrame(self, text="PS Vita Optimization")
            opt.pack(fill="x", **pad)
            ttk.Label(opt, text="Max Texture Size:").pack(side="left", padx=(8, 4), pady=6)
            ttk.Combobox(opt, textvariable=self.max_tex, values=[64, 128, 256, 512], width=6, state="readonly").pack(side="left", padx=(0, 12))
            ttk.Label(opt, text="Max Triangles:").pack(side="left", padx=(4, 4))
            ttk.Spinbox(opt, from_=200, to=8000, increment=200, textvariable=self.max_tris, width=7).pack(side="left", padx=(0, 12))
            ttk.Checkbutton(opt, text="Extract Audio (.wav)", variable=self.extract_audio).pack(side="left", padx=6)
            ttk.Checkbutton(opt, text="Pack vita_assets.zip", variable=self.make_zip).pack(side="left", padx=6)

            act = ttk.Frame(self)
            act.pack(fill="x", **pad)
            self.btn = ttk.Button(act, text="Extract, Map, Convert & Pack", command=self._start)
            self.btn.pack(side="left")

            self.bar = ttk.Progressbar(self, mode="determinate", maximum=100)
            self.bar.pack(fill="x", padx=12, pady=(0, 6))

            lf = ttk.LabelFrame(self, text="Log")
            lf.pack(fill="both", expand=True, **pad)
            self.log = tk.Text(lf, state="disabled", wrap="word")
            self.log.pack(fill="both", expand=True, padx=6, pady=6)

        def _pick_data(self):
            p = filedialog.askdirectory(title="Select your Steam Megabonk_Data folder")
            if p:
                self.data_dir.set(p)

        def _pick_out(self):
            p = filedialog.askdirectory(title="Select Output Folder")
            if p:
                self.out_dir.set(p)

        def _append(self, text):
            self.log.configure(state="normal")
            self.log.insert("end", text + "\n")
            self.log.see("end")
            self.log.configure(state="disabled")

        def _start(self):
            if self.running:
                return
            if not self.data_dir.get().strip():
                messagebox.showwarning("Missing Folder", "Select your Megabonk_Data folder first.")
                return
            self.running = True
            self.btn.configure(state="disabled")
            self.bar.configure(value=0)
            threading.Thread(target=self._worker, daemon=True).start()

        def _worker(self):
            try:
                res = run_pipeline(
                    Path(self.data_dir.get().strip()),
                    Path(self.out_dir.get().strip()),
                    max_tex=int(self.max_tex.get()),
                    max_tris=int(self.max_tris.get()),
                    extract_audio=bool(self.extract_audio.get()),
                    make_zip=bool(self.make_zip.get()),
                    log_fn=lambda m: self.q.put(("log", m)),
                    progress_fn=lambda p: self.q.put(("prog", p * 100.0)),
                )
                self.q.put(("done", res))
            except Exception as exc:
                self.q.put(("err", str(exc)))

        def _poll(self):
            try:
                while True:
                    k, v = self.q.get_nowait()
                    if k == "log":
                        self._append(v)
                    elif k == "prog":
                        self.bar.configure(value=v)
                    elif k == "done":
                        nm, nt, na, vram = v
                        self.running = False
                        self.btn.configure(state="normal")
                        messagebox.showinfo(
                            "Finished!",
                            f"Mapped & converted {nm} mesh(es), {nt} texture(s), and {na} audio clip(s).\n"
                            f"Estimated VRAM: {vram:.2f} MB / 121 MB (SFX) / 512 KB (weapon SFX) / unlimited streaming (music)\n\n"
                            f"Copy models/, textures/, and audio/ into ux0:/data/openbonk/assets/ on your PS Vita."
                        )
                    elif k == "err":
                        self.running = False
                        self.btn.configure(state="normal")
                        self._append(f"[ERROR] {v}")
                        messagebox.showerror("Error", v)
            except queue.Empty:
                pass
            self.after(80, self._poll)

    OneClickApp().mainloop()


def main():
    parser = argparse.ArgumentParser(description="All-in-one Megabonk_Data extractor, slot mapper, and Vita converter.")
    parser.add_argument("--data-dir", help="Path to your Steam Megabonk_Data folder (omit to launch GUI)")
    parser.add_argument("--out", default="./vita_assets", help="Output folder (default: ./vita_assets)")
    parser.add_argument("--max-tex", type=int, default=256, help="Max power-of-two texture size (default: 256)")
    parser.add_argument("--max-tris", type=int, default=6000, help="Soft triangle budget warning (default: 6000)")
    parser.add_argument("--no-audio", action="store_true", help="Skip extracting AudioClip (.wav) files")
    parser.add_argument("--no-zip", action="store_true", help="Skip packing vita_assets.zip")
    args = parser.parse_args()

    if not args.data_dir:
        launch_gui()
    else:
        run_pipeline(
            Path(args.data_dir),
            Path(args.out),
            max_tex=args.max_tex,
            max_tris=args.max_tris,
            extract_audio=not args.no_audio,
            make_zip=not args.no_zip,
        )


if __name__ == "__main__":
    main()
