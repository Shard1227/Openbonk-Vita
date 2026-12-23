# OpenBonk-Vita (Clean-Room PS Vita Demake)

A native 32-bit C++17 **VitaSDK + `vitaGL`** engine that recreates the core mechanics of *Megabonk* / OpenBonk (movement/bhop physics, 20 characters, 20 weapons, 23 tomes, shrines, boss curses, 10-minute stage clock, swarms, and minimap HUD) using original code and low-poly procedural geometry tuned for the PS Vita's 512 MB RAM and SGX543MP4+ GPU.

> **Note:** This repository contains **zero** copyrighted *Megabonk* assets, Steam data, or decompiled proprietary code. All default geometry is procedural, and an optional **bring-your-own-assets** pipeline lets you load your own converted models and textures from `ux0:/data/openbonk/assets/`.

## Using Your Own Extracted *Megabonk* Assets
1. Extract meshes (`.obj`) and textures (`.png`/`.jpg`) locally from your Steam copy of `Megabonk_Data` using **AssetStudio** or **UABEA**.
2. Name the files to match the renderer slots:
   - `player`, `goblin`, `skeleton`, `baneling`, `elite`, `miniboss`, `boss`, `shrine`, `chest`, `pot`, `portal`
3. Run the PC-side optimizer/converter to shrink textures to power-of-two RGBA (`.obt`) and pack meshes into Vita-ready binary triangles (`.obm`):
   ```bash
   pip install Pillow
   python3 tools/convert_assets.py ./extracted ./vita_assets --max-tex 256 --max-tris 2000
   ```
4. Copy `./vita_assets/` to `ux0:/data/openbonk/assets/` on your PS Vita (so files sit at `ux0:/data/openbonk/assets/models/*.obm` and `textures/*.obt`). Any missing file automatically falls back to the procedural box model.

## Controls (PS Vita)
| Control | Action |
| --- | --- |
| **Left Stick / D-Pad** | Move / Menu Navigation |
| **Right Stick** | Orbit 3D Camera |
| **Cross (`X`)** | Jump (extra air jumps + bhop boost) / Confirm |
| **Circle (`O`) / `L`** | Slide (preserves horizontal momentum) / Cancel |
| **Square (`[]`)** | Interact (Chests, Shrine of Succ, Boss Curse, Boss Portal) |
| **Triangle (`^`)** | Toggle Low Performance Mode (reduces terrain mesh & spawn rate) |
| **`R` / Select** | Toggle Full Map / Minimap |
| **Start** | Pause / Resume |

## Building the `.vpk` (requires VitaSDK + vitaGL)
1. Install [VitaSDK](https://vitasdk.org/) and ensure `VITASDK` is exported in your environment.
2. Install [`vitaGL`](https://github.com/Rinnegatamante/vitaGL) and `math-neon` into your VitaSDK sysroot.
3. Build:
   ```bash
   mkdir build && cd build
   cmake ..
   make -j$(nproc)
   ```
4. Copy `openbonk_vita.vpk` to your PS Vita via VitaShell and install. Saves are stored in `ux0:/data/openbonk/profile.bin`.

## Host-Side Tests
```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti src/GameSim.cpp src/AudioSystem.cpp tests/sim_test.cpp -o sim_test -lm && ./sim_test
g++ -std=c++17 -O2 src/AssetLoader.cpp tests/asset_test.cpp -o asset_test && ./asset_test path/to/file.obm
```

## BYOA Audio (Music & SFX)
Place 16-bit PCM `.wav` files (exported from your own *Megabonk* copy; max 8 MB per clip) in `ux0:/data/openbonk/assets/audio/`:
- **Music:** `music_stage.wav`, `music_boss.wav`
- **SFX:** `sfx_hit.wav`, `sfx_kill.wav`, `sfx_levelup.wav`, `sfx_shrine.wav`, `sfx_powerup.wav`, `sfx_boss.wav`, `sfx_player_hurt.wav`, `sfx_nuke.wav`

## New Gameplay Systems
- **12 Passive Items** (e.g., Backpack, Campfire, and stat/utility passives).
- **4 Power-Up Drops** in-world: Heal (green), Magnet (blue), Overcharge (gold), Nuke (red).
- **Multi-Phase Unique Bosses:** Chadbark, Anubis, and BarkVader with distinct P1/P2/P3 (>66%, 33–66%, <33% HP) attack patterns.
- **Shop & Quest Unlocks:** `Fox` and `Sir Oofie` start unlocked; other characters unlock via Silver cost, total Kills, and Shrines charged (`SQUARE` on Character Select). Saved in `ux0:/data/openbonk/profile.bin` (v2).

## CapUnlocker & Stable 30 FPS Optimization (Recommended)
OpenBonk-Vita targets a steady **30 FPS** (`33.33 ms` frame pacer in `VitaPlatform::limitFrameRate30()`), runs the CPU/GPU at `444 / 222 / 222 / 166 MHz`, and automatically detects [GrapheneCt/CapUnlocker](https://github.com/GrapheneCt/CapUnlocker):
1. Copy `CapUnlocker.skprx` to `ur0:tai/` on your PS Vita.
2. Add it under `*KERNEL` in `ur0:tai/config.txt`:
   ```ini
   *KERNEL
   ur0:tai/CapUnlocker.skprx
   ```
3. Reboot your Vita.

On startup, `VitaPlatform::init()` probes `SCE_KERNEL_CPU_MASK_USER_3`:
- **With CapUnlocker:** Blocking `SceAudio` playback is offloaded to the unlocked **4th CPU core** (Core 3), freeing Cores 0–2 exclusively for `vitaGL` rendering, simulation, and input.
- **Without CapUnlocker:** Gracefully falls back to Core 2 with no crash.

## Optional Megabonk UI Icons, Portraits & Environment Props
`RendererGL` now automatically loads optional power-of-two `.obt` UI textures and `.obm` environment prop meshes from `ux0:/data/openbonk/assets/` (falling back cleanly to stylized Megabonk-matched procedural geometry/badges when absent):
- **3D Props (`models/*.obm` + `textures/*.obt`):** `tree`, `rock`, `log`
- **Title Logo (`textures/`):** `logo.obt`
- **Character Portraits (`textures/`):** `portrait_<slug>.obt` (e.g., `portrait_fox.obt`, `portrait_sir_oofie.obt`)
- **Weapon / Tome / Item Icons (`textures/`):** `icon_w_<slug>.obt`, `icon_t_<slug>.obt`, `icon_i_<slug>.obt` (lowercase, underscores for spaces, e.g., `icon_w_firestaff.obt`, `icon_t_damage_tome.obt`)

## Headless Linux Compile Check (No VitaSDK Required)
```bash
g++ -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -Isrc -Itests/mock_vitagl -fsyntax-only src/RendererGL.cpp
```
