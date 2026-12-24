#!/usr/bin/env python3
"""
OpenBonk-Vita Asset Packer GUI (tkinter, cross-platform).

Double-click Run_Asset_Packer.bat on Windows or run:
    python3 tools/asset_packer_gui.py

Converts extracted .obj meshes and .png/.jpg textures into Vita-ready
.obm / .obt binary files, auto-maps filenames to OpenBonk-Vita slots,
tracks estimated VRAM usage (128 MB Vita budget), and optionally packs
everything into an assets.zip ready to copy to ux0:/data/openbonk/assets/.
"""

import os
import queue
import re
import shutil
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

from convert_assets import convert_image_to_obt, convert_obj_to_obm

KNOWN_SLOTS = [
    "player",
    "player_fox", "player_sir_oofie", "player_calcium", "player_megachad", "player_ogre",
    "player_cl4nk", "player_athena", "player_robinette", "player_monke", "player_tony_mczoom",
    "player_bush", "player_birdo", "player_noelle", "player_amog", "player_spaceman",
    "player_bandit", "player_ninja", "player_vlad", "player_sir_chadwell", "player_dicehead", "player_roberto",
    "goblin", "skeleton", "baneling", "elite", "miniboss", "boss",
    "shrine", "chest", "pot", "portal", "tree", "rock", "log",
    "shrine_gold", "shrine_challenge", "shrine_succ", "shrine_curse", "shrine_moai", "shrine_greed",
    "pot_silver", "chest_free", "boss_chadbark", "boss_anubis", "boss_barkvader",
    "xp_orb", "gold_orb", "powerup", "logo",
]

AUTO_MAP_KEYWORDS = [
    ("sir_oofie", "player_sir_oofie"), ("oofie", "player_sir_oofie"),
    ("megachad", "player_megachad"), ("chadwell", "player_sir_chadwell"),
    ("tony", "player_tony_mczoom"), ("mczoom", "player_tony_mczoom"),
    ("calcium", "player_calcium"), ("fox", "player_fox"), ("ogre", "player_ogre"),
    ("cl4nk", "player_cl4nk"), ("clank", "player_cl4nk"), ("athena", "player_athena"),
    ("robinette", "player_robinette"), ("monke", "player_monke"), ("bush", "player_bush"),
    ("birdo", "player_birdo"), ("noelle", "player_noelle"), ("amog", "player_amog"),
    ("spaceman", "player_spaceman"), ("bandit", "player_bandit"), ("ninja", "player_ninja"),
    ("vlad", "player_vlad"), ("dicehead", "player_dicehead"), ("roberto", "player_roberto"),
    ("portal", "portal"), ("shrine", "shrine"), ("chest", "chest"),
    ("pot", "pot"), ("miniboss", "miniboss"), ("mini_boss", "miniboss"),
    ("boss", "boss"), ("goblin", "goblin"), ("skeleton", "skeleton"),
    ("baneling", "baneling"), ("elite", "elite"), ("player", "player"),
    ("tree", "tree"), ("rock", "rock"), ("boulder", "rock"), ("log", "log"),
]


def guess_slot_name(stem: str) -> str:
    low = re.sub(r"_+", "_", stem.lower().replace(" ", "_").replace("-", "_")).strip("_")
    for kw, slot in AUTO_MAP_KEYWORDS:
        if re.search(rf"(?<![a-z0-9]){re.escape(kw)}(?![a-z0-9])", low):
            return slot
    return low


class AssetPackerApp(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("OpenBonk-Vita Asset Packer")
        self.geometry("820x620")
        self.minsize(720, 520)

        self.in_dir = tk.StringVar()
        self.out_dir = tk.StringVar(value=str(Path.cwd() / "vita_assets"))
        self.max_tex = tk.IntVar(value=256)
        self.max_tris = tk.IntVar(value=2000)
        self.make_zip = tk.BooleanVar(value=True)

        self.entries: list[dict] = []  # {"path": Path, "type": "MESH"|"TEX", "slot": str}
        self.msg_queue: queue.Queue = queue.Queue()
        self.working = False

        self._build_ui()
        self.after(80, self._poll_queue)

    def _build_ui(self):
        pad = {"padx": 10, "pady": 6}

        # Header
        hdr = ttk.Frame(self)
        hdr.pack(fill="x", **pad)
        ttk.Label(hdr, text="OpenBonk-Vita Asset Packer", font=("TkDefaultFont", 14, "bold")).pack(anchor="w")
        ttk.Label(
            hdr,
            text="Convert your extracted .obj / .png / .jpg files into PS Vita-ready assets for ux0:/data/openbonk/assets/"
        ).pack(anchor="w")

        # Folder pickers
        io_frame = ttk.LabelFrame(self, text="1. Folders")
        io_frame.pack(fill="x", **pad)
        io_frame.columnconfigure(1, weight=1)

        ttk.Label(io_frame, text="Extracted Assets Folder:").grid(row=0, column=0, sticky="w", padx=8, pady=4)
        ttk.Entry(io_frame, textvariable=self.in_dir).grid(row=0, column=1, sticky="ew", padx=4, pady=4)
        ttk.Button(io_frame, text="Browse & Scan...", command=self._browse_input).grid(row=0, column=2, padx=8, pady=4)

        ttk.Label(io_frame, text="Output Folder:").grid(row=1, column=0, sticky="w", padx=8, pady=4)
        ttk.Entry(io_frame, textvariable=self.out_dir).grid(row=1, column=1, sticky="ew", padx=4, pady=4)
        ttk.Button(io_frame, text="Browse...", command=self._browse_output).grid(row=1, column=2, padx=8, pady=4)

        # Vita optimization settings
        opt_frame = ttk.LabelFrame(self, text="2. PS Vita Optimization")
        opt_frame.pack(fill="x", **pad)

        ttk.Label(opt_frame, text="Max Texture Size:").pack(side="left", padx=(8, 4), pady=6)
        ttk.Combobox(opt_frame, textvariable=self.max_tex, values=[64, 128, 256, 512], width=6, state="readonly").pack(side="left", padx=(0, 16))

        ttk.Label(opt_frame, text="Max Triangles / Mesh:").pack(side="left", padx=(8, 4))
        ttk.Spinbox(opt_frame, from_=200, to=8000, increment=200, textvariable=self.max_tris, width=7).pack(side="left", padx=(0, 16))

        ttk.Checkbutton(opt_frame, text="Also pack into assets.zip", variable=self.make_zip).pack(side="left", padx=8)

        # File mapping table
        tbl_frame = ttk.LabelFrame(self, text="3. Detected Assets (double-click a row to change target slot)")
        tbl_frame.pack(fill="both", expand=True, **pad)

        cols = ("file", "type", "slot")
        self.tree = ttk.Treeview(tbl_frame, columns=cols, show="headings", height=9)
        self.tree.heading("file", text="Source File")
        self.tree.heading("type", text="Type")
        self.tree.heading("slot", text="Vita Target Slot")
        self.tree.column("file", width=360)
        self.tree.column("type", width=70, anchor="center")
        self.tree.column("slot", width=220)
        self.tree.bind("<Double-1>", self._edit_selected_slot)

        sb = ttk.Scrollbar(tbl_frame, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=sb.set)
        self.tree.pack(side="left", fill="both", expand=True, padx=(8, 0), pady=6)
        sb.pack(side="right", fill="y", padx=(0, 8), pady=6)

        # Action bar + progress
        act = ttk.Frame(self)
        act.pack(fill="x", **pad)
        self.convert_btn = ttk.Button(act, text="Convert & Pack for PS Vita", command=self._start_convert)
        self.convert_btn.pack(side="left")
        self.vram_label = ttk.Label(act, text="Estimated Texture VRAM: 0.00 / 128.00 MB")
        self.vram_label.pack(side="right")

        self.progress = ttk.Progressbar(self, mode="determinate")
        self.progress.pack(fill="x", padx=10, pady=(0, 6))

        # Log window
        log_frame = ttk.LabelFrame(self, text="Log")
        log_frame.pack(fill="x", **pad)
        self.log_text = tk.Text(log_frame, height=6, state="disabled", wrap="word")
        self.log_text.pack(fill="x", padx=6, pady=4)

    def _log(self, msg: str):
        self.log_text.configure(state="normal")
        self.log_text.insert("end", msg + "\n")
        self.log_text.see("end")
        self.log_text.configure(state="disabled")

    def _browse_input(self):
        folder = filedialog.askdirectory(title="Select Extracted Assets Folder")
        if not folder:
            return
        self.in_dir.set(folder)
        self._scan_input(Path(folder))

    def _browse_output(self):
        folder = filedialog.askdirectory(title="Select Output Folder")
        if folder:
            self.out_dir.set(folder)

    def _scan_input(self, folder: Path):
        self.entries.clear()
        for item in self.tree.get_children():
            self.tree.delete(item)

        for path in sorted(folder.rglob("*")):
            if not path.is_file():
                continue
            ext = path.suffix.lower()
            if ext == ".obj":
                ftype = "MESH"
            elif ext in (".png", ".jpg", ".jpeg"):
                ftype = "TEX"
            else:
                continue
            slot = guess_slot_name(path.stem)
            idx = len(self.entries)
            self.entries.append({"path": path, "type": ftype, "slot": slot})
            rel = str(path.relative_to(folder))
            self.tree.insert("", "end", iid=str(idx), values=(rel, ftype, slot))

        self._log(f"Scanned {folder}: found {len(self.entries)} supported asset(s).")

    def _edit_selected_slot(self, _event):
        sel = self.tree.selection()
        if not sel:
            return
        idx = int(sel[0])
        entry = self.entries[idx]

        dlg = tk.Toplevel(self)
        dlg.title("Assign Vita Slot")
        dlg.geometry("320x130")
        dlg.grab_set()

        ttk.Label(dlg, text=f"Target slot for {entry['path'].name}:").pack(padx=12, pady=(12, 4), anchor="w")
        var = tk.StringVar(value=entry["slot"])
        combo = ttk.Combobox(dlg, textvariable=var, values=KNOWN_SLOTS)
        combo.pack(fill="x", padx=12, pady=4)

        def save_slot():
            new_slot = var.get().strip().lower().replace(" ", "_")
            if new_slot:
                entry["slot"] = new_slot
                vals = list(self.tree.item(str(idx), "values"))
                vals[2] = new_slot
                self.tree.item(str(idx), values=vals)
            dlg.destroy()

        ttk.Button(dlg, text="Save", command=save_slot).pack(pady=8)

    def _start_convert(self):
        if self.working:
            return
        if not self.entries:
            messagebox.showwarning("No Assets", "Select a folder containing .obj, .png, or .jpg files first.")
            return

        out_path = Path(self.out_dir.get().strip())
        if not str(out_path):
            messagebox.showwarning("No Output", "Please choose an output folder.")
            return

        self.working = True
        self.convert_btn.configure(state="disabled")
        self.progress.configure(maximum=len(self.entries), value=0)
        args = (list(self.entries), out_path, int(self.max_tex.get()), int(self.max_tris.get()), bool(self.make_zip.get()))
        threading.Thread(target=self._worker_convert, args=args, daemon=True).start()

    def _worker_convert(self, entries, out_dir: Path, max_tex: int, max_tris: int, make_zip: bool):
        models_out = out_dir / "models"
        textures_out = out_dir / "textures"
        models_out.mkdir(parents=True, exist_ok=True)
        textures_out.mkdir(parents=True, exist_ok=True)

        manifest = []
        vram_bytes = 0
        errors = 0

        for i, entry in enumerate(entries, start=1):
            src: Path = entry["path"]
            slot: str = entry["slot"]
            try:
                if entry["type"] == "MESH":
                    dst = models_out / f"{slot}.obm"
                    vcount = convert_obj_to_obm(src, dst, max_tris)
                    manifest.append(f"MODEL  models/{dst.name}  verts={vcount}")
                    self.msg_queue.put(("log", f"[OK MESH] {src.name} -> models/{dst.name} ({vcount} verts)"))
                else:
                    dst = textures_out / f"{slot}.obt"
                    w, h = convert_image_to_obt(src, dst, max_tex)
                    vram_bytes += w * h * 4
                    manifest.append(f"TEX    textures/{dst.name}  {w}x{h} RGBA")
                    self.msg_queue.put(("log", f"[OK TEX ] {src.name} -> textures/{dst.name} ({w}x{h})"))
            except Exception as exc:
                errors += 1
                self.msg_queue.put(("log", f"[ERROR  ] {src.name}: {exc}"))

            self.msg_queue.put(("progress", (i, vram_bytes)))

        vram_mb = vram_bytes / (1024 * 1024)
        (out_dir / "manifest.txt").write_text(
            "\n".join(manifest) + f"\nTOTAL_EST_VRAM_MB={vram_mb:.2f}\n",
            encoding="utf-8",
        )

        if make_zip:
            zip_base = out_dir.parent / f"{out_dir.name}"
            zip_path = shutil.make_archive(str(zip_base), "zip", str(out_dir))
            self.msg_queue.put(("log", f"Packed zip: {zip_path}"))

        self.msg_queue.put(("done", (len(entries) - errors, errors, vram_mb, str(out_dir))))

    def _poll_queue(self):
        try:
            while True:
                kind, payload = self.msg_queue.get_nowait()
                if kind == "log":
                    self._log(payload)
                elif kind == "progress":
                    i, vram_bytes = payload
                    self.progress.configure(value=i)
                    self.vram_label.configure(text=f"Estimated Texture VRAM: {vram_bytes / (1024 * 1024):.2f} / 128.00 MB")
                elif kind == "done":
                    ok_count, err_count, vram_mb, out_str = payload
                    self.working = False
                    self.convert_btn.configure(state="normal")
                    messagebox.showinfo(
                        "Done",
                        f"Converted {ok_count} asset(s) ({err_count} error(s)).\n"
                        f"Estimated VRAM: {vram_mb:.2f} MB / 128 MB\n\n"
                        f"Copy contents of:\n{out_str}\n\nto ux0:/data/openbonk/assets/ on your PS Vita."
                    )
        except queue.Empty:
            pass
        self.after(80, self._poll_queue)


if __name__ == "__main__":
    app = AssetPackerApp()
    app.mainloop()
