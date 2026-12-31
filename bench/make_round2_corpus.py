#!/usr/bin/env python3
"""Build the round-2 held-out set.

These images were not used in the round-1 benchmark and were not used to
tune HoloPress Grok Version. Kodak kodim01-kodim06 remain the development split.
The round-1 held-out images are rebuilt separately by make_corpus.py and
are scored only as a progress comparison.

No synthetic generators are used here. Every image is a public photograph,
artwork, screenshot, or graphic with alpha.
"""
from __future__ import annotations

import hashlib
import json
import os
import urllib.request
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CACHE = Path(os.environ.get("HPG_ROUND2_CACHE", "/tmp/holdout_src"))
OUT = ROOT / "corpus" / "generated" / "round2"
MANIFEST = ROOT / "corpus" / "manifest-round2.json"

# SIPI ids absent from both the round-1 held-out set and the tuning set.
SIPI = [
    ("4.1.02", "misc", "photo", "USC SIPI 4.1.02"),
    ("4.1.03", "misc", "photo", "USC SIPI 4.1.03"),
    ("4.1.04", "misc", "photo", "USC SIPI 4.1.04"),
    ("4.2.01", "misc", "photo", "USC SIPI 4.2.01"),
    ("5.2.08", "aerials", "photo", "USC SIPI 5.2.08"),
    ("5.2.09", "aerials", "photo", "USC SIPI 5.2.09"),
    ("5.3.01", "aerials", "photo", "USC SIPI 5.3.01"),
    ("7.1.01", "textures", "photo", "USC SIPI 7.1.01"),
    ("7.1.02", "textures", "photo", "USC SIPI 7.1.02"),
]

# Wikimedia Commons files. Thumbs are used only when the original is huge.
WIKI = [
    (
        "goldengate",
        "photo",
        "https://upload.wikimedia.org/wikipedia/commons/thumb/0/0c/GoldenGateBridge-001.jpg/1280px-GoldenGateBridge-001.jpg",
        "Wikimedia Commons GoldenGateBridge-001.jpg",
    ),
    (
        "apollo17",
        "photo",
        "https://upload.wikimedia.org/wikipedia/commons/1/13/Apollo_17_The_Last_Moon_Shot_Edit1.jpg",
        "Wikimedia Commons Apollo 17 The Last Moon Shot Edit1.jpg",
    ),
    (
        "earthrise",
        "photo",
        "https://thumb.wikimedia.org/wikipedia/commons/thumb/5/5c/Earth-moon.jpg/1280px-Earth-moon.jpg",
        "Wikimedia Commons Earthrise, 1280px thumb",
    ),
    (
        "hubble",
        "photo",
        "https://thumb.wikimedia.org/wikipedia/commons/thumb/2/2f/Hubble_ultra_deep_field.jpg/1280px-Hubble_ultra_deep_field.jpg",
        "Wikimedia Commons Hubble ultra deep field, 1280px thumb",
    ),
    (
        "apple",
        "photo",
        "https://thumb.wikimedia.org/wikipedia/commons/thumb/1/15/Red_Apple.jpg/1280px-Red_Apple.jpg",
        "Wikimedia Commons Red Apple.jpg, 1280px thumb",
    ),
    (
        "bluemarble",
        "photo",
        "https://thumb.wikimedia.org/wikipedia/commons/thumb/2/23/Blue_Marble_2002.png/1280px-Blue_Marble_2002.png",
        "Wikimedia Commons Blue Marble 2002, 1280px thumb",
    ),
    (
        "greatwave",
        "artwork",
        "https://upload.wikimedia.org/wikipedia/commons/thumb/0/0a/The_Great_Wave_off_Kanagawa.jpg/1280px-The_Great_Wave_off_Kanagawa.jpg",
        "Wikimedia Commons The Great Wave off Kanagawa, 1280px thumb",
    ),
    (
        "starry",
        "artwork",
        "https://upload.wikimedia.org/wikipedia/commons/thumb/e/ea/Van_Gogh_-_Starry_Night_-_Google_Art_Project.jpg/1280px-Van_Gogh_-_Starry_Night_-_Google_Art_Project.jpg",
        "Wikimedia Commons Van Gogh Starry Night, 1280px thumb",
    ),
    (
        "monalisa",
        "artwork",
        "https://thumb.wikimedia.org/wikipedia/commons/thumb/6/6a/Mona_Lisa.jpg/1280px-Mona_Lisa.jpg",
        "Wikimedia Commons Mona Lisa, 1280px thumb",
    ),
    (
        "portrait",
        "artwork",
        "https://upload.wikimedia.org/wikipedia/commons/c/c2/Portrait_of_a_Young_Woman.jpg",
        "Wikimedia Commons Portrait of a Young Woman.jpg",
    ),
    (
        "gimp",
        "screenshot",
        "https://upload.wikimedia.org/wikipedia/commons/0/09/GNU_Image_Manipulation_Program_005.png",
        "Wikimedia Commons GNU Image Manipulation Program 005.png",
    ),
    (
        "libreoffice-calc",
        "screenshot",
        "https://upload.wikimedia.org/wikipedia/commons/4/43/Libreoffice-calc.png",
        "Wikimedia Commons Libreoffice-calc.png",
    ),
    (
        "pngout",
        "screenshot",
        "https://upload.wikimedia.org/wikipedia/commons/0/07/Screenshot_PNGOUT.PNG",
        "Wikimedia Commons Screenshot PNGOUT.PNG",
    ),
    (
        "png-dice",
        "alpha",
        "https://upload.wikimedia.org/wikipedia/commons/4/47/PNG_transparency_demonstration_1.png",
        "Wikimedia Commons PNG transparency demonstration 1.png",
    ),
    (
        "tux",
        "alpha",
        "https://upload.wikimedia.org/wikipedia/commons/a/af/Tux.png",
        "Wikimedia Commons Tux.png",
    ),
    (
        "kspread",
        "alpha",
        "https://upload.wikimedia.org/wikipedia/commons/6/6f/Crystal_Clear_app_kspread.png",
        "Wikimedia Commons Crystal Clear app kspread.png",
    ),
    (
        "inkscape",
        "alpha",
        "https://thumb.wikimedia.org/wikipedia/commons/thumb/0/0d/Inkscape_Logo.svg/1280px-Inkscape_Logo.svg.png",
        "Wikimedia Commons Inkscape Logo.svg rendered to 1280px PNG",
    ),
    (
        "alpha-compositing",
        "alpha",
        "https://thumb.wikimedia.org/wikipedia/commons/thumb/2/2a/Alpha_compositing.svg/1280px-Alpha_compositing.svg.png",
        "Wikimedia Commons Alpha compositing.svg rendered to 1280px PNG",
    ),
]


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def download(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and dest.stat().st_size > 1000:
        return
    req = urllib.request.Request(url, headers={"User-Agent": "holopress-grok-bench/2.0"})
    with urllib.request.urlopen(req, timeout=90) as resp:
        dest.write_bytes(resp.read())
    if dest.stat().st_size < 1000:
        raise SystemExit(f"download too small: {url}")


def save_png(src: Path, dest: Path) -> dict:
    im = Image.open(src).convert("RGBA")
    dest.parent.mkdir(parents=True, exist_ok=True)
    im.save(dest)
    raw = im.tobytes()
    return {
        "path": str(dest.relative_to(ROOT)),
        "width": im.size[0],
        "height": im.size[1],
        "sha256_rgba": sha256_bytes(raw),
        "bytes_rgba": len(raw),
    }


def main() -> None:
    rows = []
    sipi_dir = CACHE / "sipi"
    for name, vol, cls, source in SIPI:
        cached = sipi_dir / f"{name}.tif"
        if not cached.exists() or cached.stat().st_size < 1000:
            download(f"https://sipi.usc.edu/database/download.php?vol={vol}&img={name}", cached)
        rec = save_png(cached, OUT / f"sipi-{name}.png")
        rec.update({"id": f"sipi-{name}", "class": cls, "split": "held_out", "source": source})
        rows.append(rec)

    wiki_dir = CACHE / "wiki"
    for name, cls, url, source in WIKI:
        suffix = Path(url.split("?")[0]).suffix or ".img"
        cached = wiki_dir / f"{name}{suffix}"
        # Prefer an already downloaded file with the same stem.
        existing = list(wiki_dir.glob(name + ".*"))
        if existing and existing[0].stat().st_size > 1000:
            cached = existing[0]
        else:
            download(url, cached)
        rec = save_png(cached, OUT / f"{name}.png")
        rec.update({"id": name, "class": cls, "split": "held_out", "source": source, "url": url})
        rows.append(rec)

    manifest = {
        "held_out": rows,
        "notes": [
            "Round-2 held-out set. Not used in round 1 and not used for tuning.",
            "Kodak kodim01-kodim06 were the only images used to choose round-2 codec parameters.",
            "No synthetic images. SIPI, Wikimedia photographs, artwork, screenshots, and alpha graphics.",
            "Round-1 held-out images are scored separately and are not part of this headline total.",
        ],
    }
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"held_out {len(rows)}")
    print(MANIFEST)


if __name__ == "__main__":
    main()
