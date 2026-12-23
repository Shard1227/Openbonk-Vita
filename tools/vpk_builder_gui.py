#!/usr/bin/env python3
"""
OpenBonk-Vita Easy VPK Builder GUI

Compiles the openbonk_vita CMake project into a ready-to-install `openbonk_vita.vpk`:
  - Auto-detects native VitaSDK (Linux/macOS/MSYS2) OR Windows WSL2 VitaSDK.
  - Verifies arm-vita-eabi-g++, cmake, and make before building.
  - Streams live build logs in a clean desktop GUI.
  - Copies the finished openbonk_vita.vpk to your chosen output folder.

GUI mode (default):
    python3 tools/vpk_builder_gui.py

CLI mode:
    python3 tools/vpk_builder_gui.py --cli --project-dir . --out-dir ./dist
"""

import argparse
import os
import platform
import queue
import shlex
import shutil
import subprocess
import threading
from pathlib import Path


def detect_toolchain():
    """Returns (mode, vitasdk_path, details) where mode is 'native', 'wsl', or None."""
    # 1. Native environment check
    env_sdk = os.environ.get("VITASDK", "").strip()
    candidates = [env_sdk] if env_sdk else []
    candidates += ["/usr/local/vitasdk", "/opt/vitasdk", str(Path.home() / "vitasdk")]

    for sdk in candidates:
        if not sdk:
            continue
        sdk_p = Path(sdk)
        gxx = sdk_p / "bin" / ("arm-vita-eabi-g++.exe" if os.name == "nt" else "arm-vita-eabi-g++")
        if gxx.exists() and shutil.which("cmake") and shutil.which("make"):
            return "native", str(sdk_p), f"Native VitaSDK found at {sdk_p}"

    # 2. Windows WSL2 fallback check
    if platform.system().lower() == "windows" and shutil.which("wsl"):
        try:
            probe = subprocess.run(
                [
                    "wsl", "bash", "-lc",
                    'SDK="${VITASDK:-/usr/local/vitasdk}"; '
                    'if [ -x "$SDK/bin/arm-vita-eabi-g++" ] && command -v cmake >/dev/null && command -v make >/dev/null; '
                    'then echo "OK:$SDK"; else echo "MISS"; fi',
                ],
                capture_output=True, text=True, timeout=8,
            )
            out = probe.stdout.strip()
            if out.startswith("OK:"):
                sdk = out[3:].strip()
                return "wsl", sdk, f"WSL2 VitaSDK found at {sdk}"
        except Exception:
            pass

    return None, "", "VitaSDK (arm-vita-eabi-g++), cmake, and make were not found."



def build_install_deps_script(sdk_dir: str = "$HOME/vitasdk") -> str:
    """
    Returns a bash script that downloads and installs any missing VitaSDK / OpenBonk-Vita
    dependencies without requiring root for VitaSDK itself:
      - VitaSDK via official https://github.com/vitasdk/vdpm bootstrap-vitasdk.sh
      - taihen via vdpm
      - math-neon, vitaShaRK, and vitaGL (compiled into $VITASDK)
    """
    return f"""set -e
export VITASDK="{sdk_dir}"
export PATH="$VITASDK/bin:$PATH"
WORK="$HOME/.openbonk_vitasdk_deps"
mkdir -p "$WORK"

if [ ! -x "$VITASDK/bin/arm-vita-eabi-g++" ]; then
    echo "=== [1/4] Downloading & bootstrapping VitaSDK into $VITASDK ==="
    if [ ! -d "$WORK/vdpm" ]; then
        git clone https://github.com/vitasdk/vdpm.git "$WORK/vdpm"
    fi
    (cd "$WORK/vdpm" && VITASDK="$VITASDK" VDPM_NONINTERACTIVE=1 ./bootstrap-vitasdk.sh)
fi

if [ ! -f "$VITASDK/arm-vita-eabi/lib/libtaihen_stub.a" ] && [ -x "$VITASDK/bin/vdpm" ]; then
    echo "=== [2/4] Installing taihen via vdpm ==="
    "$VITASDK/bin/vdpm" install taihen || true
fi

if [ ! -f "$VITASDK/arm-vita-eabi/lib/libmathneon.a" ]; then
    echo "=== [3/4] Downloading & installing math-neon ==="
    if [ ! -d "$WORK/math-neon" ]; then
        git clone https://github.com/Rinnegatamante/math-neon.git "$WORK/math-neon"
    fi
    (cd "$WORK/math-neon" && make -j$(nproc 2>/dev/null || echo 2) install)
fi

if [ ! -f "$VITASDK/arm-vita-eabi/lib/libvitashark.a" ]; then
    echo "=== [3/4] Downloading & installing vitaShaRK ==="
    if [ ! -d "$WORK/vitaShaRK" ]; then
        git clone https://github.com/Rinnegatamante/vitaShaRK.git "$WORK/vitaShaRK"
    fi
    (cd "$WORK/vitaShaRK" && make -j$(nproc 2>/dev/null || echo 2) install)
fi

if [ ! -f "$VITASDK/arm-vita-eabi/lib/libvitaGL.a" ]; then
    echo "=== [4/4] Downloading & installing vitaGL ==="
    if [ ! -d "$WORK/vitaGL" ]; then
        git clone https://github.com/Rinnegatamante/vitaGL.git "$WORK/vitaGL"
    fi
    (cd "$WORK/vitaGL" && make NO_DEBUG=1 -j$(nproc 2>/dev/null || echo 2) install)
fi

echo "=== All VitaSDK dependencies are ready at $VITASDK ==="
"""


def missing_vita_libs(sdk_path: str) -> list:
    lib_dir = Path(sdk_path) / "arm-vita-eabi" / "lib"
    needed = {
        "vitaGL": "libvitaGL.a",
        "vitaShaRK": "libvitashark.a",
        "math-neon": "libmathneon.a",
    }
    return [name for name, fname in needed.items() if not (lib_dir / fname).exists()]


def install_missing_dependencies(log_fn=print) -> tuple:
    """
    Auto-downloads and installs VitaSDK + missing vitaGL/vitaShaRK/math-neon libs.
    Uses native bash on Linux/macOS or WSL2 bash on Windows.
    Returns (mode, sdk_path).
    """
    is_win = platform.system().lower() == "windows"
    if is_win:
        if not shutil.which("wsl"):
            raise RuntimeError(
                "WSL2 is not installed on Windows yet.\n\n"
                "Open PowerShell as Administrator and run:\n"
                "  wsl --install -d Ubuntu\n"
                "Reboot, open Ubuntu once to finish setup, then click Build again."
            )
        script = build_install_deps_script("$HOME/vitasdk")
        proc = subprocess.Popen(
            ["wsl", "bash", "-lc", script],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1,
        )
        assert proc.stdout is not None
        for line in proc.stdout:
            log_fn(line.rstrip())
        rc = proc.wait()
        if rc != 0:
            raise RuntimeError(f"Auto-install inside WSL2 failed (exit code {rc}). Check git/cmake/make are installed in Ubuntu.")
        return "wsl", "$HOME/vitasdk"

    if not shutil.which("git") or not shutil.which("make") or not shutil.which("cmake"):
        raise RuntimeError(
            "Host tools missing (need git, cmake, and make).\n"
            "Install them first, e.g.:\n"
            "  Ubuntu/Debian: sudo apt-get install -y build-essential cmake git curl\n"
            "  macOS:         brew install cmake git wget"
        )
    target_sdk = os.environ.get("VITASDK", "").strip() or str(Path.home() / "vitasdk")
    script = build_install_deps_script(target_sdk)
    proc = subprocess.Popen(
        ["bash", "-c", script],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1,
    )
    assert proc.stdout is not None
    for line in proc.stdout:
        log_fn(line.rstrip())
    rc = proc.wait()
    if rc != 0:
        raise RuntimeError(f"Auto-install failed (exit code {rc}).")
    return "native", target_sdk

def win_to_wsl_path(win_path: Path) -> str:
    p = str(win_path.resolve()).replace("\\", "/")
    if len(p) >= 2 and p[1] == ":":
        drive = p[0].lower()
        return f"/mnt/{drive}{p[2:]}"
    return p


def build_vpk(
    project_dir: Path,
    out_dir: Path,
    clean_build: bool = False,
    auto_install: bool = True,
    log_fn=print,
    done_fn=None,
):
    if not (project_dir / "CMakeLists.txt").exists():
        raise FileNotFoundError(f"CMakeLists.txt not found in: {project_dir}")

    mode, sdk_path, info = detect_toolchain()
    log_fn(info)
    need_install = (mode is None)
    if mode == "native":
        miss = missing_vita_libs(sdk_path)
        if miss:
            log_fn(f"Missing Vita libraries: {', '.join(miss)}")
            need_install = True

    if need_install:
        if not auto_install:
            raise RuntimeError(
                "VitaSDK or required libraries (vitaGL/vitaShaRK/math-neon) are missing.\n"
                "Enable 'Auto-download missing VitaSDK & libs' and try again."
            )
        log_fn("\nAuto-downloading & installing missing VitaSDK dependencies...")
        install_missing_dependencies(log_fn=log_fn)
        mode, sdk_path, info = detect_toolchain()
        if mode is None:
            raise RuntimeError("Auto-install finished, but VitaSDK still could not be detected. Check the log above.")
        log_fn(info)

    build_dir = project_dir / "build"
    if clean_build and build_dir.exists():
        log_fn("Cleaning previous build directory...")
        shutil.rmtree(build_dir)
    build_dir.mkdir(parents=True, exist_ok=True)
    out_dir.mkdir(parents=True, exist_ok=True)

    jobs = max(1, (os.cpu_count() or 2))

    if mode == "native":
        env = os.environ.copy()
        env["VITASDK"] = sdk_path
        env["PATH"] = f"{sdk_path}/bin" + os.pathsep + env.get("PATH", "")

        cmds = [
            (["cmake", ".."], build_dir, "Configuring with CMake..."),
            (["make", f"-j{jobs}"], build_dir, f"Compiling openbonk_vita.vpk (-j{jobs})..."),
        ]
        for cmd, cwd, label in cmds:
            log_fn(f"\n=== {label} ===")
            proc = subprocess.Popen(
                cmd, cwd=str(cwd), env=env,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1,
            )
            assert proc.stdout is not None
            for line in proc.stdout:
                log_fn(line.rstrip())
            rc = proc.wait()
            if rc != 0:
                raise RuntimeError(f"Build step failed with exit code {rc}: {' '.join(cmd)}")
    else:
        # WSL2 mode on Windows
        wsl_build = win_to_wsl_path(build_dir)
        bash_script = (
            f'set -e; export VITASDK={shlex.quote(sdk_path)}; '
            f'export PATH="$VITASDK/bin:$PATH"; '
            f'cd {shlex.quote(wsl_build)}; '
            f'echo "=== Configuring with CMake (WSL2) ==="; cmake ..; '
            f'echo "=== Compiling openbonk_vita.vpk (WSL2 -j{jobs}) ==="; make -j{jobs}'
        )
        proc = subprocess.Popen(
            ["wsl", "bash", "-lc", bash_script],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1,
        )
        assert proc.stdout is not None
        for line in proc.stdout:
            log_fn(line.rstrip())
        rc = proc.wait()
        if rc != 0:
            raise RuntimeError(f"WSL2 build failed with exit code {rc}")

    vpk_candidates = list(build_dir.glob("*.vpk"))
    if not vpk_candidates:
        raise RuntimeError("Build completed, but no .vpk file was found in build/.")

    src_vpk = vpk_candidates[0]
    dst_vpk = out_dir / src_vpk.name
    shutil.copy2(src_vpk, dst_vpk)
    size_kb = dst_vpk.stat().st_size / 1024.0
    log_fn(f"\nSUCCESS! Built {dst_vpk} ({size_kb:.1f} KB)")
    log_fn("Copy it to ux0:/ on your PS Vita and install with VitaShell.")
    if done_fn:
        done_fn(dst_vpk, size_kb)
    return dst_vpk


def launch_gui():
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk

    default_proj = Path(__file__).resolve().parent.parent

    class VpkBuilderApp(tk.Tk):
        def __init__(self):
            super().__init__()
            self.title("OpenBonk-Vita Easy VPK Builder")
            self.geometry("760x520")
            self.minsize(640, 440)

            self.proj_dir = tk.StringVar(value=str(default_proj))
            self.out_dir = tk.StringVar(value=str(default_proj / "dist"))
            self.clean_build = tk.BooleanVar(value=False)
            self.auto_install = tk.BooleanVar(value=True)
            self.q: queue.Queue = queue.Queue()
            self.running = False

            self._build()
            self._check_status()
            self.after(80, self._poll)

        def _build(self):
            pad = {"padx": 12, "pady": 6}
            hdr = ttk.Frame(self)
            hdr.pack(fill="x", **pad)
            ttk.Label(hdr, text="OpenBonk-Vita Easy VPK Builder", font=("TkDefaultFont", 14, "bold")).pack(anchor="w")
            ttk.Label(hdr, text="Detects VitaSDK (or WSL2 on Windows), compiles OpenBonk-Vita, and outputs openbonk_vita.vpk.").pack(anchor="w")

            self.status_lbl = ttk.Label(hdr, text="Checking toolchain...")
            self.status_lbl.pack(anchor="w", pady=(4, 0))

            f = ttk.LabelFrame(self, text="Project & Output")
            f.pack(fill="x", **pad)
            f.columnconfigure(1, weight=1)
            ttk.Label(f, text="openbonk_vita Folder:").grid(row=0, column=0, sticky="w", padx=8, pady=5)
            ttk.Entry(f, textvariable=self.proj_dir).grid(row=0, column=1, sticky="ew", padx=4, pady=5)
            ttk.Button(f, text="Browse...", command=self._pick_proj).grid(row=0, column=2, padx=8, pady=5)

            ttk.Label(f, text="VPK Output Folder:").grid(row=1, column=0, sticky="w", padx=8, pady=5)
            ttk.Entry(f, textvariable=self.out_dir).grid(row=1, column=1, sticky="ew", padx=4, pady=5)
            ttk.Button(f, text="Browse...", command=self._pick_out).grid(row=1, column=2, padx=8, pady=5)

            act = ttk.Frame(self)
            act.pack(fill="x", **pad)
            self.btn = ttk.Button(act, text="Build openbonk_vita.vpk", command=self._start)
            self.btn.pack(side="left")
            ttk.Checkbutton(act, text="Clean rebuild", variable=self.clean_build).pack(side="left", padx=8)
            ttk.Checkbutton(act, text="Auto-download missing VitaSDK & libs", variable=self.auto_install).pack(side="left", padx=8)
            ttk.Button(act, text="Open Output", command=self._open_out).pack(side="right", padx=(6, 0))
            ttk.Button(act, text="Setup Help", command=self._show_help).pack(side="right", padx=(6, 0))
            ttk.Button(act, text="Re-check VitaSDK", command=self._check_status).pack(side="right")

            self.bar = ttk.Progressbar(self, mode="indeterminate")
            self.bar.pack(fill="x", padx=12, pady=(0, 6))

            lf = ttk.LabelFrame(self, text="Build Log")
            lf.pack(fill="both", expand=True, **pad)
            self.log = tk.Text(lf, state="disabled", wrap="word")
            self.log.pack(fill="both", expand=True, padx=6, pady=6)

        def _open_out(self):
            out_p = Path(self.out_dir.get().strip())
            out_p.mkdir(parents=True, exist_ok=True)
            sys_name = platform.system().lower()
            if sys_name == "windows":
                os.startfile(str(out_p))
            elif sys_name == "darwin":
                subprocess.Popen(["open", str(out_p)])
            else:
                subprocess.Popen(["xdg-open", str(out_p)])

        def _show_help(self):
            messagebox.showinfo(
                "VitaSDK Setup Help",
                "To compile openbonk_vita.vpk:\n\n"
                "Windows (easiest):\n"
                "  1. Install WSL2 (Ubuntu) from Microsoft Store or `wsl --install`.\n"
                "  2. Inside Ubuntu, install VitaSDK + vitaGL + math-neon.\n"
                "  3. Click 'Re-check VitaSDK' then 'Build openbonk_vita.vpk'.\n\n"
                "Linux / macOS:\n"
                "  1. Export VITASDK=/usr/local/vitasdk and add $VITASDK/bin to PATH.\n"
                "  2. Install vitaGL + math-neon, cmake, and make.\n"
                "  3. Click 'Build openbonk_vita.vpk'."
            )

        def _check_status(self):
            mode, _, info = detect_toolchain()
            if mode:
                self.status_lbl.configure(text=f"[READY] {info}")
            else:
                self.status_lbl.configure(text=f"[MISSING] {info}")

        def _pick_proj(self):
            p = filedialog.askdirectory(title="Select openbonk_vita folder (contains CMakeLists.txt)")
            if p:
                self.proj_dir.set(p)

        def _pick_out(self):
            p = filedialog.askdirectory(title="Select output folder for openbonk_vita.vpk")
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
            self.running = True
            self.btn.configure(state="disabled")
            self.bar.start(12)
            threading.Thread(target=self._worker, daemon=True).start()

        def _worker(self):
            try:
                vpk = build_vpk(
                    Path(self.proj_dir.get().strip()),
                    Path(self.out_dir.get().strip()),
                    clean_build=bool(self.clean_build.get()),
                    auto_install=bool(self.auto_install.get()),
                    log_fn=lambda m: self.q.put(("log", m)),
                )
                self.q.put(("done", (str(vpk), vpk.stat().st_size / 1024.0)))
            except Exception as exc:
                self.q.put(("err", str(exc)))

        def _poll(self):
            try:
                while True:
                    k, v = self.q.get_nowait()
                    if k == "log":
                        self._append(v)
                    elif k == "done":
                        path_str, kb = v
                        self.running = False
                        self.bar.stop()
                        self.btn.configure(state="normal")
                        messagebox.showinfo(
                            "VPK Ready!",
                            f"Built: {path_str}\nSize: {kb:.1f} KB\n\nCopy it to ux0:/ on your PS Vita and install with VitaShell.",
                        )
                    elif k == "err":
                        self.running = False
                        self.bar.stop()
                        self.btn.configure(state="normal")
                        self._append(f"[ERROR] {v}")
                        messagebox.showerror("Build Failed", v)
            except queue.Empty:
                pass
            self.after(80, self._poll)

    VpkBuilderApp().mainloop()


def main():
    parser = argparse.ArgumentParser(description="Easy GUI compiler for OpenBonk-Vita (.vpk).")
    parser.add_argument("--cli", action="store_true", help="Run in headless CLI mode instead of GUI")
    parser.add_argument("--project-dir", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--out-dir", default="./dist")
    parser.add_argument("--clean", action="store_true", help="Delete build/ before compiling")
    args = parser.parse_args()

    if args.cli:
        build_vpk(Path(args.project_dir), Path(args.out_dir), clean_build=args.clean)
    else:
        launch_gui()


if __name__ == "__main__":
    main()
