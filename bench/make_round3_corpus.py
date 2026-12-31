#!/usr/bin/env python3
"""Build the round-3 held-out set.

These images were not used in the round-1 or round-2 benchmarks and were
not used to tune HoloPress Grok Version. Kodak kodim01-kodim06, the
development synthetics, and the development UI images stay out of this set.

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
CACHE = Path(os.environ.get("HPG_ROUND3_CACHE", "/tmp/holdout_src_r3"))
OUT = ROOT / "corpus" / "generated" / "round3"
MANIFEST = ROOT / "corpus" / "manifest-round3.json"

# SIPI ids absent from the round-1 set, the round-2 set, and the tuning set.
# Volume "misc" is required for the ids that the misc catalog lists.
SIPI = [
    ("2.1.01", "aerials", "photo", "USC SIPI 2.1.01 San Diego"),
    ("2.1.02", "aerials", "photo", "USC SIPI 2.1.02 San Diego"),
    ("2.1.04", "aerials", "photo", "USC SIPI 2.1.04 Oakland"),
    ("2.1.05", "aerials", "photo", "USC SIPI 2.1.05 North Island"),
    ("2.1.07", "aerials", "photo", "USC SIPI 2.1.07 Foster City"),
    ("2.1.09", "aerials", "photo", "USC SIPI 2.1.09 Point Loma"),
    ("2.1.11", "aerials", "photo", "USC SIPI 2.1.11 Earth from space"),
    ("house", "misc", "photo", "USC SIPI house"),
    ("5.2.10", "misc", "photo", "USC SIPI 5.2.10 stream and bridge"),
    ("5.3.02", "misc", "photo", "USC SIPI 5.3.02 airport"),
    ("7.1.03", "misc", "photo", "USC SIPI 7.1.03 tank"),
]

# Wikimedia Commons files. A 1280px thumb is requested when the original is large.
WIKI = [
    (
        "grandcanyon",
        "photo",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Grand_Canyon_view.jpg?width=1280",
        "Wikimedia Commons Grand Canyon view.jpg, 1280px",
    ),
    (
        "niagara",
        "photo",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Niagara_Falls.jpg?width=1280",
        "Wikimedia Commons Niagara Falls.jpg, 1280px",
    ),
    (
        "aurora",
        "photo",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Aurora_borealis.jpg?width=1280",
        "Wikimedia Commons Aurora borealis.jpg, 1280px",
    ),
    (
        "pearl",
        "artwork",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Girl_with_a_Pearl_Earring.jpg?width=1280",
        "Wikimedia Commons Girl with a Pearl Earring.jpg, 1280px",
    ),
    (
        "nightwatch",
        "artwork",
        "https://commons.wikimedia.org/wiki/Special:FilePath/The_Night_Watch_-_HD.jpg?width=1280",
        "Wikimedia Commons The Night Watch - HD.jpg, 1280px",
    ),
    (
        "venus",
        "artwork",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Sandro_Botticelli_-_La_nascita_di_Venere_-_Google_Art_Project_-_edited.jpg?width=1280",
        "Wikimedia Commons Birth of Venus, Google Art Project, 1280px",
    ),
    (
        "gothic",
        "artwork",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Grant_Wood_-_American_Gothic_-_Google_Art_Project.jpg?width=1280",
        "Wikimedia Commons American Gothic, Google Art Project, 1280px",
    ),
    (
        "draw401",
        "screenshot",
        "https://commons.wikimedia.org/wiki/Special:FilePath/LibreOffice_Draw_4.0.1_screenshot.png",
        "Wikimedia Commons LibreOffice Draw 4.0.1 screenshot.png",
    ),
    (
        "draw64",
        "screenshot",
        "https://commons.wikimedia.org/wiki/Special:FilePath/LibreOffice_Draw_6.4.png",
        "Wikimedia Commons LibreOffice Draw 6.4.png",
    ),
    (
        "lodraw",
        "screenshot",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Libreoffice-draw.png",
        "Wikimedia Commons Libreoffice-draw.png",
    ),
    (
        "draw712",
        "screenshot",
        "https://commons.wikimedia.org/wiki/Special:FilePath/LibreOffice_Draw_7.1.2_(released_in_2021-04,_running_on_Linux_and_GNOME_with_the_default_icon_set).png",
        "Wikimedia Commons LibreOffice Draw 7.1.2 screenshot",
    ),
    (
        "wikipedia",
        "alpha",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Wikipedia-logo-v2.svg?width=512",
        "Wikimedia Commons Wikipedia-logo-v2.svg rendered to 512px PNG",
    ),
    (
        "firefox",
        "alpha",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Firefox_logo,_2019.svg?width=512",
        "Wikimedia Commons Firefox logo 2019 rendered to 512px PNG",
    ),
    (
        "kchart",
        "alpha",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Crystal_Clear_app_kchart.png",
        "Wikimedia Commons Crystal Clear app kchart.png",
    ),
    (
        "kwrite",
        "alpha",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Crystal_Clear_app_kwrite.png",
        "Wikimedia Commons Crystal Clear app kwrite.png",
    ),
    (
        "gnome-graphics",
        "alpha",
        "https://commons.wikimedia.org/wiki/Special:FilePath/Gnome-applications-graphics.svg?width=512",
        "Wikimedia Commons Gnome-applications-graphics.svg rendered to 512px PNG",
    ),
]


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def download(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and dest.stat().st_size > 1000:
        return
    req = urllib.request.Request(url, headers={"User-Agent": "holopress-grok-bench/3.0"})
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
        cached = wiki_dir / f"{name}.img"
        download(url, cached)
        rec = save_png(cached, OUT / f"{name}.png")
        rec.update({"id": name, "class": cls, "split": "held_out", "source": source, "url": url})
        rows.append(rec)

    manifest = {
        "held_out": rows,
        "notes": [
            "Round-3 held-out set. Not used in round 1 or round 2 and not used for tuning.",
            "Kodak kodim01-kodim06, the development synthetics, and the development UI images were the tuning images.",
            "No synthetic images. SIPI, Wikimedia photographs, artwork, screenshots, and alpha graphics.",
            "Round-1 and round-2 held-out images are scored separately and are not part of this headline total.",
        ],
    }
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"held_out {len(rows)}")
    print(MANIFEST)


if __name__ == "__main__":
    main()
