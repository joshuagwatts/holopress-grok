#!/usr/bin/env python3
"""Build the held-out and development image sets.

HoloPress's own corpus (synthetic14, cathedral previews, real frames, Drive
corpus) is not in the public GitHub repository. This script builds a public
stand-in: Kodak, SIPI, and class-matched synthetics.

Development images (Kodak kodim01-kodim06) were used while tuning.
Held-out images were not used to choose codec parameters.
"""
from __future__ import annotations

import hashlib
import json
import os
import urllib.request
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CACHE = Path(os.environ.get("HPG_CORPUS_CACHE", "/tmp/corpus"))
OUT = ROOT / "corpus" / "generated"
KODAK_URL = "https://r0k.us/graphics/kodak/kodak/kodim{:02d}.png"
SIPI_NAMES = [
    "4.1.01",
    "4.1.05",
    "4.1.06",
    "4.1.07",
    "4.1.08",
    "4.2.03",
    "4.2.05",
    "4.2.06",
    "4.2.07",
]


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def save_rgba(path: Path, rgba: np.ndarray) -> dict:
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(rgba, "RGBA").save(path)
    raw = np.ascontiguousarray(rgba).tobytes()
    return {
        "path": str(path.relative_to(ROOT)),
        "width": int(rgba.shape[1]),
        "height": int(rgba.shape[0]),
        "sha256_rgba": sha256_bytes(raw),
        "bytes_rgba": len(raw),
    }


def download(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and dest.stat().st_size > 0:
        return
    req = urllib.request.Request(url, headers={"User-Agent": "holopress-grok-bench/1.0"})
    with urllib.request.urlopen(req, timeout=60) as resp:
        dest.write_bytes(resp.read())


def load_rgba(path: Path) -> np.ndarray:
    return np.array(Image.open(path).convert("RGBA"))


def synth_gradient(h: int, w: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:h, 0:w]
    rgba = np.zeros((h, w, 4), np.uint8)
    rgba[..., 0] = (xx * 255 // max(w - 1, 1)).astype(np.uint8)
    rgba[..., 1] = (yy * 255 // max(h - 1, 1)).astype(np.uint8)
    rgba[..., 2] = ((xx + yy) * 255 // max(w + h - 2, 1)).astype(np.uint8)
    rgba[..., 3] = 255
    # tiny deterministic dither so the seed matters without turning it into noise
    rgba[..., 0] = np.clip(rgba[..., 0].astype(np.int16) + rng.integers(-1, 2, (h, w)), 0, 255)
    return rgba


def synth_photoish(h: int, w: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    base = rng.normal(0, 1, (h // 8 + 2, w // 8 + 2, 3))
    img = np.zeros((h, w, 3), np.float64)
    for c in range(3):
        tile = np.kron(base[..., c], np.ones((8, 8)))[:h, :w]
        img[..., c] = tile
    # smooth
    for _ in range(6):
        img[1:] = 0.5 * (img[1:] + img[:-1])
        img[:, 1:] = 0.5 * (img[:, 1:] + img[:, :-1])
    img = img - img.min()
    img = img / max(img.max(), 1e-6)
    rgba = np.zeros((h, w, 4), np.uint8)
    rgba[..., :3] = np.clip(img * 220 + 16, 0, 255).astype(np.uint8)
    rgba[..., 3] = 255
    return rgba


def synth_flat(h: int, w: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    rgba = np.zeros((h, w, 4), np.uint8)
    rgba[..., 3] = 255
    rgba[..., :3] = rng.integers(20, 40)
    for _ in range(18):
        color = rng.integers(0, 256, 3)
        x0 = int(rng.integers(0, w - 8))
        y0 = int(rng.integers(0, h - 8))
        x1 = int(rng.integers(x0 + 4, min(w, x0 + 90)))
        y1 = int(rng.integers(y0 + 4, min(h, y0 + 70)))
        rgba[y0:y1, x0:x1, :3] = color
    return rgba


def synth_noise(h: int, w: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    rgba = rng.integers(0, 256, (h, w, 4), dtype=np.uint8)
    rgba[..., 3] = 255
    return rgba


def synth_shader(h: int, w: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:h, 0:w]
    phase = rng.random() * 6.28
    v = np.sin(xx * 0.07 + phase) * np.cos(yy * 0.05 - phase)
    v += 0.5 * np.sin((xx + yy) * 0.03)
    v = (v - v.min()) / max(v.max() - v.min(), 1e-6)
    rgba = np.zeros((h, w, 4), np.uint8)
    rgba[..., 0] = np.clip(40 + 180 * v, 0, 255).astype(np.uint8)
    rgba[..., 1] = np.clip(20 + 200 * (1 - v), 0, 255).astype(np.uint8)
    rgba[..., 2] = np.clip(80 + 120 * np.sin(v * 6.28), 0, 255).astype(np.uint8)
    rgba[..., 3] = 255
    return rgba


def synth_alpha_logo(h: int, w: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    rgba = rng.integers(0, 256, (h, w, 4), dtype=np.uint8)  # junk RGB under transparency
    rgba[..., 3] = 0
    cy, cx = h // 2, w // 2
    yy, xx = np.mgrid[0:h, 0:w]
    mask = (yy - cy) ** 2 + (xx - cx) ** 2 < (min(h, w) // 3) ** 2
    rgba[mask, 0] = 240
    rgba[mask, 1] = 80
    rgba[mask, 2] = 40
    rgba[mask, 3] = 255
    return rgba


def synth_alpha_gradient(h: int, w: int, seed: int) -> np.ndarray:
    rgba = synth_gradient(h, w, seed)
    yy = np.linspace(0, 255, h, dtype=np.uint8)[:, None]
    rgba[..., 3] = yy
    return rgba


def synth_alpha_photo(h: int, w: int, seed: int) -> np.ndarray:
    rgba = synth_photoish(h, w, seed)
    yy, xx = np.mgrid[0:h, 0:w]
    dist = np.sqrt((yy - h / 2) ** 2 + (xx - w / 2) ** 2)
    alpha = np.clip(255 - (dist - min(h, w) * 0.25) * 4, 0, 255).astype(np.uint8)
    rgba[..., 3] = alpha
    # junk RGB where fully transparent, matching the HoloPress alpha caveat
    junk = np.random.default_rng(seed + 99).integers(0, 256, (h, w, 3), dtype=np.uint8)
    rgba[alpha == 0, :3] = junk[alpha == 0]
    return rgba


SYNTH = {
    "gradient": synth_gradient,
    "photoish": synth_photoish,
    "flat": synth_flat,
    "noise": synth_noise,
    "shader": synth_shader,
    "alpha-logo": synth_alpha_logo,
    "alpha-gradient": synth_alpha_gradient,
    "alpha-photo": synth_alpha_photo,
}


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    manifest = {"held_out": [], "development": [], "notes": []}
    manifest["notes"].append(
        "HoloPress public repo does not include synthetic14, cathedral previews, real-frames, or the Drive corpus."
    )
    manifest["notes"].append(
        "Development Kodak kodim01-kodim06 were used during tuning. Held-out images were not."
    )

    kodak_dir = CACHE / "kodak"
    for i in range(1, 25):
        dest = kodak_dir / f"kodim{i:02d}.png"
        if not dest.exists():
            download(KODAK_URL.format(i), dest)
        rgba = load_rgba(dest)
        split = "development" if i <= 6 else "held_out"
        rec = save_rgba(OUT / split / f"kodim{i:02d}.png", rgba)
        rec.update({"id": f"kodim{i:02d}", "class": "photo", "split": split, "source": "Kodak"})
        manifest[split].append(rec)

    sipi_dir = CACHE / "sipi_png"
    sipi_dir.mkdir(parents=True, exist_ok=True)
    for name in SIPI_NAMES:
        dest = sipi_dir / f"{name}.png"
        if not dest.exists():
            tiff = sipi_dir / f"{name}.tiff"
            download(f"https://sipi.usc.edu/database/download.php?vol=misc&img={name}", tiff)
            Image.open(tiff).convert("RGBA").save(dest)
        rgba = load_rgba(dest)
        rec = save_rgba(OUT / "held_out" / f"sipi-{name}.png", rgba)
        rec.update({"id": f"sipi-{name}", "class": "sipi", "split": "held_out", "source": "USC SIPI"})
        manifest["held_out"].append(rec)

    # Development synthetics use seeds 7/11-style values; held-out uses different seeds.
    for split, seed0, size in (
        ("development", 7, (384, 512)),
        ("held_out", 20261230, (384, 512)),
    ):
        h, w = size
        for k, (name, fn) in enumerate(SYNTH.items()):
            rgba = fn(h, w, seed0 + 17 * k)
            rec = save_rgba(OUT / split / f"synth-{name}.png", rgba)
            rec.update(
                {
                    "id": f"synth-{name}",
                    "class": name,
                    "split": split,
                    "source": "generated",
                    "seed": seed0 + 17 * k,
                }
            )
            manifest[split].append(rec)

    man_path = ROOT / "corpus" / "manifest.json"
    man_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"held_out {len(manifest['held_out'])} development {len(manifest['development'])}")
    print(man_path)


if __name__ == "__main__":
    main()
