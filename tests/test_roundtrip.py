#!/usr/bin/env python3
"""Hash-verified round-trip tests for HoloPress Grok Version."""
from __future__ import annotations

import hashlib
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / "holopress-grok"


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def run(args, inp=None):
    return subprocess.run(args, input=inp, stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def roundtrip_rgba(raw: bytes, w: int, h: int, fast: bool = False) -> None:
    args = [str(BIN), "e-raw", str(w), str(h)]
    if fast:
        args.append("--fast")
    enc = run(args, raw)
    if enc.returncode != 0:
        raise SystemExit(f"encode failed: {enc.stderr.decode()}")
    dec = run([str(BIN), "d-raw"], enc.stdout)
    if dec.returncode != 0:
        raise SystemExit(f"decode failed: {dec.stderr.decode()}")
    if sha(dec.stdout) != sha(raw) or dec.stdout != raw:
        raise SystemExit(f"hash mismatch {w}x{h} fast={fast}")
    # truncated / corrupt must fail, not crash into a wrong image
    if len(enc.stdout) > 30:
        bad = run([str(BIN), "d-raw"], enc.stdout[:-7])
        if bad.returncode == 0 and bad.stdout == raw:
            raise SystemExit("truncated file decoded as original")


def main() -> None:
    if not BIN.exists():
        raise SystemExit("build holopress-grok first")
    rng = np.random.default_rng(1)

    cases = []
    # 1x1
    cases.append(("1x1", 1, 1, bytes([9, 8, 7, 6])))
    # flat
    cases.append(("flat", 32, 24, bytes([10, 20, 30, 255]) * (32 * 24)))
    # gradient
    g = np.zeros((24, 32, 4), np.uint8)
    for y in range(24):
        for x in range(32):
            g[y, x] = (x * 7, y * 9, (x + y) * 3, 255)
    cases.append(("gradient", 32, 24, g.tobytes()))
    # noise
    noise = rng.integers(0, 256, size=(20, 18, 4), dtype=np.uint8)
    cases.append(("noise", 18, 20, noise.tobytes()))
    # alpha junk RGB under transparency
    a = rng.integers(0, 256, size=(16, 16, 4), dtype=np.uint8)
    a[..., 3] = 0
    a[4:8, 4:8, 3] = 255
    cases.append(("alpha-junk", 16, 16, a.tobytes()))
    # varying alpha over a non-flat green plane; alpha is coded before green
    va = rng.integers(0, 256, size=(40, 48, 4), dtype=np.uint8)
    va[..., 3] = np.clip(np.arange(48)[None, :] * 5 + np.arange(40)[:, None] * 3, 0, 255)
    cases.append(("alpha-vary", 48, 40, va.tobytes()))
    # palette-like
    pal = np.zeros((12, 12, 4), np.uint8)
    colors = [(255, 0, 0, 255), (0, 255, 0, 128), (0, 0, 255, 0), (1, 2, 3, 4)]
    for y in range(12):
        for x in range(12):
            pal[y, x] = colors[(x + y) % 4]
    cases.append(("palette", 12, 12, pal.tobytes()))
    # odd size
    odd = rng.integers(0, 256, size=(7, 13, 4), dtype=np.uint8)
    cases.append(("odd", 13, 7, odd.tobytes()))
    # screenshot-like: many flat runs, enough colors that a raw palette is costly
    shot = np.zeros((48, 64, 4), np.uint8)
    shot[..., 3] = 255
    for y in range(48):
        for x in range(64):
            shot[y, x, 0] = (x // 4) * 9
            shot[y, x, 1] = (y // 3) * 11
            shot[y, x, 2] = ((x // 8) + (y // 6)) * 7
    cases.append(("ui-runs", 64, 48, shot.tobytes()))
    # photo-like gradient with noise, so a tree mode is a plausible winner
    ph = np.zeros((36, 40, 4), np.uint8)
    ph[..., 3] = 255
    for y in range(36):
        for x in range(40):
            ph[y, x, 0] = (x * 5 + y * 2) & 255
            ph[y, x, 1] = (x * 3 + y * 4 + 20) & 255
            ph[y, x, 2] = (x * 2 + y * 6 + 40) & 255
    cases.append(("photoish-small", 40, 36, ph.tobytes()))
    # varying alpha with nonzero hidden RGB
    hid = rng.integers(0, 256, size=(18, 22, 4), dtype=np.uint8)
    hid[:6, :, 3] = 0
    cases.append(("hidden-rgb", 22, 18, hid.tobytes()))

    for name, w, h, raw in cases:
        roundtrip_rgba(raw, w, h, fast=False)
        roundtrip_rgba(raw, w, h, fast=True)
        print(f"PASS {name} {w}x{h}")

    # PNG path
    with tempfile.TemporaryDirectory() as td:
        src = Path(td) / "in.png"
        hpg = Path(td) / "out.gp"
        dst = Path(td) / "out.png"
        Image.frombytes("RGBA", (13, 7), odd.tobytes()).save(src)
        enc = run([str(BIN), "e", str(src), str(hpg)])
        if enc.returncode != 0:
            raise SystemExit(enc.stderr.decode())
        dec = run([str(BIN), "d", str(hpg), str(dst)])
        if dec.returncode != 0:
            raise SystemExit(dec.stderr.decode())
        back = Image.open(dst).convert("RGBA").tobytes()
        if back != odd.tobytes():
            raise SystemExit("PNG path mismatch")
        print("PASS png-path")

    print("ALL PASS")


if __name__ == "__main__":
    main()
