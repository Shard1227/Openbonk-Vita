#!/usr/bin/env python3
"""
Convert extracted Megabonk (.obj meshes, .png/.jpg textures) into
PS Vita-friendly OpenBonk-Vita binary assets (.obm / .obt).

Usage:
    python3 tools/convert_assets.py <input_dir> <output_assets_dir> [--max-tex 256] [--max-tris 6000]

Copy the resulting <output_assets_dir> contents to:
    ux0:/data/openbonk/assets/
"""

import argparse
import math
import re
import struct
from pathlib import Path


def next_pow2_clamped(n: int, max_size: int) -> int:
    p = 1
    while p * 2 <= n and p * 2 <= max_size:
        p *= 2
    return max(16, p)


def compute_face_normal(a, b, c):
    ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
    nx = uy * vz - uz * vy
    ny = uz * vx - ux * vz
    nz = ux * vy - uy * vx
    length = math.sqrt(nx * nx + ny * ny + nz * nz)
    if length < 1e-6:
        return (0.0, 1.0, 0.0)
    return (nx / length, ny / length, nz / length)


def normalize_tris_to_ground_unit(tris):
    """Center XZ around 0, shift min-Y to 0, and uniformly scale height to 2.0
    (matching RendererGL::drawMeshBound's glTranslatef(cx, cy - hy, cz) + glScalef(hx, hy, hz))."""
    if not tris:
        return tris
    min_x = min_y = min_z = float("inf")
    max_x = max_y = max_z = float("-inf")
    for tri in tris:
        for (p, _, _) in tri:
            if p[0] < min_x: min_x = p[0]
            if p[0] > max_x: max_x = p[0]
            if p[1] < min_y: min_y = p[1]
            if p[1] > max_y: max_y = p[1]
            if p[2] < min_z: min_z = p[2]
            if p[2] > max_z: max_z = p[2]

    cx = 0.5 * (min_x + max_x)
    cz = 0.5 * (min_z + max_z)
    h = max_y - min_y
    sx = max_x - min_x
    sz = max_z - min_z
    span = max(h, sx * 0.85, sz * 0.85, 1e-5)
    inv = 2.0 / span

    out = []
    for tri in tris:
        ntri = []
        for (p, n, t) in tri:
            np = ((p[0] - cx) * inv, (p[1] - min_y) * inv, (p[2] - cz) * inv)
            ntri.append((np, n, t))
        out.append(tuple(ntri))
    return out


def convert_obj_to_obm(src: Path, dst: Path, max_tris: int = 6000) -> int:
    positions = []
    normals = []
    texcoords = []
    tris = []

    with src.open("r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            if line.startswith("v "):
                parts = line.split()
                if len(parts) >= 4:
                    positions.append((float(parts[1]), float(parts[2]), float(parts[3])))
            elif line.startswith("vn "):
                parts = line.split()
                if len(parts) >= 4:
                    normals.append((float(parts[1]), float(parts[2]), float(parts[3])))
            elif line.startswith("vt "):
                parts = line.split()
                if len(parts) >= 3:
                    texcoords.append((float(parts[1]), 1.0 - float(parts[2])))
            elif line.startswith("f "):
                tokens = line.split()[1:]
                face = []
                for tok in tokens:
                    segs = tok.split("/")
                    vi = int(segs[0]) if segs[0] else 0
                    ti = int(segs[1]) if len(segs) > 1 and segs[1] else 0
                    ni = int(segs[2]) if len(segs) > 2 and segs[2] else 0
                    if vi < 0: vi = len(positions) + 1 + vi
                    if ti < 0: ti = len(texcoords) + 1 + ti
                    if ni < 0: ni = len(normals) + 1 + ni
                    p = positions[vi - 1] if 0 < vi <= len(positions) else (0.0, 0.0, 0.0)
                    t = texcoords[ti - 1] if 0 < ti <= len(texcoords) else (0.0, 0.0)
                    n = normals[ni - 1] if 0 < ni <= len(normals) else None
                    face.append((p, n, t))
                for i in range(1, len(face) - 1):
                    v0, v1, v2 = face[0], face[i], face[i + 1]
                    if v0[1] is None or v1[1] is None or v2[1] is None:
                        fn = compute_face_normal(v0[0], v1[0], v2[0])
                        v0 = (v0[0], fn, v0[2])
                        v1 = (v1[0], fn, v1[2])
                        v2 = (v2[0], fn, v2[2])
                    tris.append((v0, v1, v2))

    if len(tris) > 16000:
        print(f"  [ERROR] {src.name} has {len(tris)} tris (exceeds Vita AssetLoader::loadOBM 16000-tri / 48000-vert hard limit; will fail to load!)")
    elif max_tris > 0 and len(tris) > max_tris:
        print(f"  [WARN] {src.name} has {len(tris)} tris (above soft budget {max_tris}); keeping all intact to avoid holes.")

    # Normalize Unity pivot & scale so model sits grounded at Y=0 and matches RendererGL bounds
    tris = normalize_tris_to_ground_unit(tris)

    vertex_count = len(tris) * 3
    dst.parent.mkdir(parents=True, exist_ok=True)
    with dst.open("wb") as out:
        out.write(b"OBM1")
        out.write(struct.pack("<I", vertex_count))
        for tri in tris:
            for (p, n, t) in tri:
                out.write(struct.pack("<8f", p[0], p[1], p[2], n[0], n[1], n[2], t[0], t[1]))
    return vertex_count


def convert_image_to_obt(src: Path, dst: Path, max_tex: int) -> tuple[int, int]:
    try:
        from PIL import Image
    except ImportError as exc:
        raise RuntimeError(
            "Pillow is required for texture conversion. Install it on your PC with: pip install Pillow"
        ) from exc

    img = Image.open(src).convert("RGBA")
    w = next_pow2_clamped(img.width, max_tex)
    h = next_pow2_clamped(img.height, max_tex)
    if img.size != (w, h):
        img = img.resize((w, h), Image.Resampling.LANCZOS)

    dst.parent.mkdir(parents=True, exist_ok=True)
    with dst.open("wb") as out:
        out.write(b"OBT1")
        out.write(struct.pack("<HH", w, h))
        out.write(img.tobytes())
    return (w, h)


def main():
    parser = argparse.ArgumentParser(description="Convert .obj and .png/.jpg assets to Vita .obm/.obt format.")
    parser.add_argument("input_dir", help="Folder containing extracted .obj / .png / .jpg files")
    parser.add_argument("output_dir", help="Destination assets folder (copy to ux0:/data/openbonk/assets/)")
    parser.add_argument("--max-tex", type=int, default=256, help="Max power-of-two texture size (default: 256)")
    parser.add_argument("--max-tris", type=int, default=6000, help="Soft triangle budget warning threshold (default: 6000)")
    args = parser.parse_args()

    in_dir = Path(args.input_dir)
    out_dir = Path(args.output_dir)
    models_out = out_dir / "models"
    textures_out = out_dir / "textures"
    models_out.mkdir(parents=True, exist_ok=True)
    textures_out.mkdir(parents=True, exist_ok=True)

    manifest = []
    vram_bytes = 0

    for path in sorted(in_dir.rglob("*")):
        if not path.is_file():
            continue
        ext = path.suffix.lower()
        name = re.sub(r"_+", "_", path.stem.lower().replace(" ", "_").replace("-", "_")).strip("_")

        if ext == ".obj":
            dst = models_out / f"{name}.obm"
            vcount = convert_obj_to_obm(path, dst, args.max_tris)
            manifest.append(f"MODEL  models/{dst.name}  verts={vcount}")
            print(f"[MESH] {path.name} -> {dst.name} ({vcount} verts)")
        elif ext in (".png", ".jpg", ".jpeg"):
            dst = textures_out / f"{name}.obt"
            w, h = convert_image_to_obt(path, dst, args.max_tex)
            vram_bytes += w * h * 4
            manifest.append(f"TEX    textures/{dst.name}  {w}x{h} RGBA")
            print(f"[TEX ] {path.name} -> {dst.name} ({w}x{h})")

    manifest_path = out_dir / "manifest.txt"
    manifest_path.write_text("\n".join(manifest) + f"\nTOTAL_EST_VRAM_MB={vram_bytes / (1024 * 1024):.2f}\n", encoding="utf-8")
    print(f"Done. Wrote {len(manifest)} entries to {manifest_path}")
    print(f"Estimated texture VRAM: {vram_bytes / (1024 * 1024):.2f} MB (Vita budget: 128 MB)")


if __name__ == "__main__":
    main()
