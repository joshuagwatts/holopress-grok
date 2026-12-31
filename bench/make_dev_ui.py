#!/usr/bin/env python3
"""Development-only UI and alpha images.

These files are for tuning screenshot and alpha modes. They are not part of
the round-1, round-2, or round-3 held-out sets.

`dev-writer.png` is the Wikimedia Commons file
LibreOffice Writer 4.0.1 screenshot.png, converted to RGBA. It is a
development image only.
"""
from __future__ import annotations

import urllib.request
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "corpus" / "generated" / "development"


def sheet() -> Image.Image:
    im = Image.new("RGBA", (640, 400), (236, 236, 236, 255))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 639, 28), fill=(48, 96, 160, 255))
    d.rectangle((0, 28, 120, 399), fill=(220, 220, 220, 255))
    for i, y in enumerate(range(40, 360, 22)):
        d.rectangle((8, y, 110, y + 16), fill=(200, 200, 200, 255) if i % 2 == 0 else (210, 210, 210, 255))
    for y in range(48, 380, 18):
        d.line((130, y, 620, y), fill=(180, 180, 180, 255))
    for x in range(130, 630, 70):
        d.line((x, 40, x, 380), fill=(180, 180, 180, 255))
    for row in range(8):
        for col in range(6):
            x = 136 + col * 70
            y = 52 + row * 36
            d.rectangle((x, y, x + 60, y + 14), fill=(255, 255, 255, 255))
    return im


def icon() -> Image.Image:
    im = Image.new("RGBA", (128, 128), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse((8, 8, 120, 120), fill=(40, 120, 200, 255))
    d.rectangle((40, 36, 88, 92), fill=(255, 255, 255, 230))
    d.polygon([(64, 20), (100, 64), (28, 64)], fill=(240, 180, 40, 255))
    return im


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    sheet().save(OUT / "dev-ui-sheet.png")
    icon().save(OUT / "dev-ui-icon.png")
    writer = OUT / "dev-writer.png"
    if not writer.exists():
        url = "https://commons.wikimedia.org/wiki/Special:FilePath/LibreOffice_Writer_4.0.1_screenshot.png"
        req = urllib.request.Request(url, headers={"User-Agent": "holopress-grok-bench/3.0"})
        raw = urllib.request.urlopen(req, timeout=90).read()
        tmp = OUT / "dev-writer-src.png"
        tmp.write_bytes(raw)
        Image.open(tmp).convert("RGBA").save(writer)
        tmp.unlink()
    print(OUT / "dev-ui-sheet.png")
    print(OUT / "dev-ui-icon.png")
    print(writer)


if __name__ == "__main__":
    main()
