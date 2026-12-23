#!/usr/bin/env python3
"""
OpenBonk-Vita One-Click Asset Builder (Extract + Auto-Map + Convert + Pack)

Does all 3 steps directly from your local Steam `Megabonk_Data` folder:
  1. Extracts Unity Mesh (.obj), Texture2D (.png), and AudioClip (.wav) objects
     using UnityPy (no manual AssetStudio or UABEA step required).
  2. Auto-maps extracted asset names to OpenBonk-Vita renderer & audio slots:
     - Models/Textures: player, player_<character>, goblin, skeleton, baneling,
       elite, miniboss, boss, shrine, chest, pot, portal.
     - Audio (16-bit PCM .wav, capped at 8 MB per clip for PS Vita AudioSystem):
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
    ("chest_music", "music_chest"), ("music_chest", "music_chest"), ("chest_theme", "music_chest"),
    ("menu_music", "music_menu"), ("music_menu", "music_menu"), ("main_menu", "music_menu"), ("title_music", "music_menu"), ("title_theme", "music_menu"),
    ("boss_music", "music_boss"), ("music_boss", "music_boss"), ("boss_theme", "music_boss"),
    ("corrupted_sword", "sfx_w_corrupted_sword"), ("sniper_rifle", "sfx_w_sniper_rifle"), ("sniper", "sfx_w_sniper_rifle"),
    ("wireless_dagger", "sfx_w_wireless_dagger"), ("poison_flask", "sfx_w_poison_flask"), ("blood_magic", "sfx_w_blood_magic"),
    ("firestaff", "sfx_w_firestaff"), ("fire_staff", "sfx_w_firestaff"), ("fireball", "sfx_w_firestaff"),
    ("bananarang", "sfx_w_bananarang"), ("banana", "sfx_w_bananarang"),
    ("dexecutioner", "sfx_w_dexecutioner"), ("frostwalker", "sfx_w_frostwalker"),
    ("blackhole", "sfx_w_black_hole"), ("black_hole", "sfx_w_black_hole"),
    ("revolver", "sfx_w_revolver"), ("katana", "sfx_w_katana"), ("tornado", "sfx_w_tornado"),
    ("sword", "sfx_w_sword"), ("slash", "sfx_w_sword"), ("axe", "sfx_w_axe"),
    ("bow", "sfx_w_bow"), ("arrow", "sfx_w_bow"), ("bone", "sfx_w_bone"),
    ("aegis", "sfx_w_aegis"), ("aura", "sfx_w_aura"), ("dice", "sfx_w_dice"),
    ("chunkers", "sfx_w_chunkers"), ("dragons_breath", "sfx_w_dragons_breath"), ("dragon_breath", "sfx_w_dragons_breath"),
    ("flamewalker", "sfx_w_flamewalker"), ("hero_sword", "sfx_w_hero_sword"), ("lightning_staff", "sfx_w_lightning_staff"),
    ("mines", "sfx_w_mines"), ("shotgun", "sfx_w_shotgun"), ("slutty_rocket", "sfx_w_slutty_rocket"),
    ("space_noodle", "sfx_w_space_noodle"), ("scythe", "sfx_w_scythe"),
    ("ost", "music_stage"), ("music", "music_stage"), ("theme", "music_stage"),
    ("bonking", "music_stage"), ("forest_bgm", "music_stage"), ("bgm", "music_stage"),
    ("nuke", "sfx_nuke"), ("explosion", "sfx_nuke"), ("boom", "sfx_nuke"),
    ("levelup", "sfx_levelup"), ("level_up", "sfx_levelup"), ("lvlup", "sfx_levelup"),
    ("shrine", "sfx_shrine"), ("charge_done", "sfx_shrine"),
    ("chest_tick", "sfx_chest_tick"), ("chest_roll", "sfx_chest_tick"), ("slot_tick", "sfx_chest_tick"), ("roll_tick", "sfx_chest_tick"), ("roulette", "sfx_chest_tick"),
    ("chest_open", "sfx_chest_open"), ("open_chest", "sfx_chest_open"), ("chest_unlock", "sfx_chest_open"), ("chest", "sfx_chest_open"),
    ("powerup", "sfx_powerup"), ("power_up", "sfx_powerup"), ("pickup", "sfx_powerup"),
    ("player_hurt", "sfx_player_hurt"), ("hurt", "sfx_player_hurt"), ("player_hit", "sfx_player_hurt"),
    ("boss_spawn", "sfx_boss"), ("roar", "sfx_boss"), ("boss", "sfx_boss"),
    ("kill", "sfx_kill"), ("enemy_die", "sfx_kill"), ("death", "sfx_kill"),
    ("hit", "sfx_hit"), ("bonk", "sfx_hit"), ("punch", "sfx_hit"), ("swing", "sfx_hit"),
]


def _matches_kw(low: str, kw: str) -> bool:
    return re.search(rf"(?<![a-z0-9]){re.escape(kw)}(?![a-z0-9])", low) is not None


def match_slot(asset_name: str):
    low = asset_name.lower().replace(" ", "_").replace("-", "_")
    for kw, slot in AUTO_MAP_RULES:
        if _matches_kw(low, kw):
            return slot
    return None


def match_audio_slot(asset_name: str):
    low = asset_name.lower().replace(" ", "_").replace("-", "_")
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
    - Capped safely to `max_bytes` (8 MB) to protect Vita RAM
    """
    with wave.open(io.BytesIO(wav_bytes), "rb") as src:
        ch = src.getnchannels()
        sr = src.getframerate()
        sw = src.getsampwidth()
        nframes = src.getnframes()
        raw = src.readframes(nframes)

    if sw not in (1, 2, 3, 4):
        raise ValueError(f"Unsupported sample width: {sw * 8}-bit PCM")
    if ch not in (1, 2):
        raise ValueError(f"Unsupported channel count: {ch} (expected mono or stereo)")

    # Fast path: already 44.1 kHz, 16-bit stereo, within [min_frames, max_bytes]
    within_cap = (max_bytes is None) or (len(wav_bytes) <= max_bytes)
    if sr == target_rate and ch == 2 and sw == 2 and nframes >= min_frames and within_cap:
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
    else:
        import struct as _st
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

    allowed_types = ("Mesh", "Texture2D", "AudioClip") if extract_audio else ("Mesh", "Texture2D")
    mapped_meshes = {}    # slot -> Path
    mapped_textures = {}  # slot -> Path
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
                    dst = unmapped_dir / f"{safe_name}.png"
                    if not dst.exists():
                        img.save(dst)
                        unmapped_count += 1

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
        f"{len(mapped_audio)} audio slot(s) ({unmapped_count} unmapped saved to _extracted/unmapped/)."
    )

    # Step 3: Optimize & Convert to .obm / .obt / .wav
    log_fn(f"[Step 3/3] Converting to Vita .obm / .obt / .wav (max_tex={max_tex}, max_tris={max_tris})...")
    manifest = []
    vram_bytes = 0
    work_total = max(1, len(mapped_meshes) + len(mapped_textures) + len(mapped_audio))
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
                            f"Estimated VRAM: {vram:.2f} MB / 128 MB\n\n"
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
