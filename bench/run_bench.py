#!/usr/bin/env python3
"""Hash-verified benchmark of HoloPress Grok Version against HoloPress, WebP, and JPEG XL.

Every compressed size includes the full decoder input. Every successful round
trip is checked with SHA-256 of the exact RGBA8 bytes.
"""
from __future__ import annotations

import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = Path(os.environ.get("HPG_MANIFEST", str(ROOT / "corpus" / "manifest.json")))
RESULTS = ROOT / "results" / "benchmark-held_out.json"
HP_BIN = Path(os.environ.get("HOLOPRESS6", "/tmp/hp-site/holopress/holopress6"))
HP_MERGE5 = Path(os.environ.get("HOLOPRESS_MERGE5", "/tmp/hp-merge5/lab/work-merge5/hp6merge5"))
HP_PR1 = Path(os.environ.get("HOLOPRESS_PR1", "/tmp/hp-pr1/holopress6"))
HPG_BIN = ROOT / "holopress-grok"
CJXL = Path(os.environ.get("CJXL", "/tmp/jxl/tools/cjxl"))
DJXL = Path(os.environ.get("DJXL", "/tmp/jxl/tools/djxl"))
CWEBP = shutil.which("cwebp")
DWEBP = shutil.which("dwebp")

HP_FAST_ENV = {
    "HP_GONLY": "1",
    "HP_TILEPRED": "1",
    "HP_ITER": "2",
    "HP_NOSWEEP": "1",
    "HP_FAST": "1",
}


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def load_raw(path: Path) -> tuple[bytes, int, int]:
    im = Image.open(path).convert("RGBA")
    w, h = im.size
    raw = im.tobytes()
    return raw, w, h


def run(cmd, inp=None, env=None, timeout=300):
    t0 = time.perf_counter()
    proc = subprocess.run(
        cmd,
        input=inp,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=env,
        timeout=timeout,
    )
    dt = time.perf_counter() - t0
    return proc, dt


def check(raw: bytes, decoded: bytes) -> bool:
    return sha256(decoded) == sha256(raw) and decoded == raw


def bench_holopress_grok(raw, w, h, fast: bool) -> dict:
    cmd = [str(HPG_BIN), "e-raw", str(w), str(h)]
    if fast:
        cmd.append("--fast")
    enc, enc_s = run(cmd, raw, timeout=900)
    if enc.returncode != 0:
        return {"ok": False, "error": enc.stderr.decode()[:300], "enc_s": enc_s}
    dec, dec_s = run([str(HPG_BIN), "d-raw"], enc.stdout, timeout=900)
    ok = dec.returncode == 0 and check(raw, dec.stdout)
    return {
        "ok": ok,
        "bytes": len(enc.stdout),
        "enc_s": round(enc_s, 4),
        "dec_s": round(dec_s, 4),
        "sha256": sha256(dec.stdout) if dec.returncode == 0 else None,
    }


def bench_holopress(raw, w, h, extra_env: dict | None, binary: Path) -> dict:
    env = os.environ.copy()
    for k in list(HP_FAST_ENV) + ["HP_MERGE3", "HP_MERGE5", "HP_TIER"]:
        env.pop(k, None)
    if extra_env:
        env.update(extra_env)
    enc, enc_s = run([str(binary), "e", str(w), str(h)], raw, env=env, timeout=1800)
    if enc.returncode != 0:
        return {"ok": False, "error": enc.stderr.decode()[:300], "enc_s": enc_s}
    dec, dec_s = run([str(binary), "d"], enc.stdout, env=env, timeout=300)
    ok = dec.returncode == 0 and check(raw, dec.stdout)
    return {
        "ok": ok,
        "bytes": len(enc.stdout) if enc.stdout is not None else 0,
        "enc_s": round(enc_s, 4),
        "dec_s": round(dec_s, 4),
        "sha256": sha256(dec.stdout) if dec.returncode == 0 else None,
        "error": None if ok else "hash or decode failed",
    }


def bench_webp(png: Path, raw: bytes) -> dict:
    with tempfile.TemporaryDirectory() as td:
        out = Path(td) / "out.webp"
        pam = Path(td) / "out.pam"
        enc, enc_s = run(
            [CWEBP, "-lossless", "-z", "9", "-exact", str(png), "-o", str(out)],
            timeout=120,
        )
        if enc.returncode != 0 or not out.exists():
            return {"ok": False, "error": enc.stderr.decode()[:300], "enc_s": enc_s}
        dec, dec_s = run([DWEBP, str(out), "-o", str(Path(td) / "out.png")], timeout=120)
        dec_png = Path(td) / "out.png"
        if dec.returncode != 0 or not dec_png.exists():
            return {"ok": False, "bytes": out.stat().st_size, "error": "webp decode failed", "enc_s": enc_s, "dec_s": dec_s}
        decoded = Image.open(dec_png).convert("RGBA").tobytes()
        ok = check(raw, decoded)
        return {
            "ok": ok,
            "bytes": out.stat().st_size,
            "enc_s": round(enc_s, 4),
            "dec_s": round(dec_s, 4),
            "sha256": sha256(decoded),
        }


def bench_jxl(png: Path, raw: bytes) -> dict:
    with tempfile.TemporaryDirectory() as td:
        out = Path(td) / "out.jxl"
        dec_png = Path(td) / "out.png"
        enc, enc_s = run([str(CJXL), str(png), str(out), "-d", "0", "-e", "9"], timeout=180)
        if enc.returncode != 0 or not out.exists():
            return {"ok": False, "error": enc.stderr.decode()[:300], "enc_s": enc_s}
        dec, dec_s = run([str(DJXL), str(out), str(dec_png)], timeout=180)
        if dec.returncode != 0 or not dec_png.exists():
            return {"ok": False, "bytes": out.stat().st_size, "error": "jxl decode failed", "enc_s": enc_s, "dec_s": dec_s}
        decoded = Image.open(dec_png).convert("RGBA").tobytes()
        ok = check(raw, decoded)
        return {
            "ok": ok,
            "bytes": out.stat().st_size,
            "enc_s": round(enc_s, 4),
            "dec_s": round(dec_s, 4),
            "sha256": sha256(decoded),
        }


CODECS = [
    "holopress-grok",
    "holopress-grok-fast",
    "holopress-fast",
    "holopress-default",
    "holopress-merge5-fast",
    "holopress-merge5-archive",
    "holopress-merge5-edit",
    "holopress-pr1-fast",
    "holopress-pr1-default",
    "webp-lossless",
    "jxl-e9",
]


def missing_codec(path: Path, why: str) -> dict:
    return {
        "ok": False,
        "error": f"missing {path}; {why}",
        "bytes": 0,
        "enc_s": 0,
        "dec_s": 0,
    }


def bench_one(rec: dict) -> dict:
    path = ROOT / rec["path"]
    raw, w, h = load_raw(path)
    if sha256(raw) != rec["sha256_rgba"]:
        raise SystemExit(f"corpus hash mismatch {rec['id']}")
    row = {"id": rec["id"], "class": rec["class"], "split": rec["split"], "width": w, "height": h, "sha256_rgba": rec["sha256_rgba"], "codecs": {}}
    row["codecs"]["holopress-grok"] = bench_holopress_grok(raw, w, h, False)
    row["codecs"]["holopress-grok-fast"] = bench_holopress_grok(raw, w, h, True)
    row["codecs"]["holopress-fast"] = bench_holopress(raw, w, h, HP_FAST_ENV, HP_BIN)
    row["codecs"]["holopress-default"] = bench_holopress(raw, w, h, None, HP_BIN)
    if HP_MERGE5.exists():
        for tier in ("fast", "archive", "edit"):
            row["codecs"][f"holopress-merge5-{tier}"] = bench_holopress(
                raw, w, h, {"HP_MERGE5": "1", "HP_TIER": tier}, HP_MERGE5
            )
    else:
        missing = missing_codec(HP_MERGE5, "merge5 binary was not built")
        for tier in ("fast", "archive", "edit"):
            row["codecs"][f"holopress-merge5-{tier}"] = dict(missing)
    if HP_PR1.exists():
        row["codecs"]["holopress-pr1-fast"] = bench_holopress(raw, w, h, HP_FAST_ENV, HP_PR1)
        row["codecs"]["holopress-pr1-default"] = bench_holopress(raw, w, h, None, HP_PR1)
    else:
        missing = missing_codec(HP_PR1, "unmerged PR #1 binary was not built")
        row["codecs"]["holopress-pr1-fast"] = dict(missing)
        row["codecs"]["holopress-pr1-default"] = dict(missing)
    row["codecs"]["webp-lossless"] = bench_webp(path, raw)
    row["codecs"]["jxl-e9"] = bench_jxl(path, raw)
    hpg = row["codecs"]["holopress-grok"]
    hp = row["codecs"]["holopress-default"]
    hpf = row["codecs"]["holopress-fast"]
    if hpg.get("ok") and hp.get("ok"):
        if hpg["bytes"] < hp["bytes"]:
            row["vs_holopress_default"] = "win"
        elif hpg["bytes"] > hp["bytes"]:
            row["vs_holopress_default"] = "loss"
        else:
            row["vs_holopress_default"] = "tie"
    if hpg.get("ok") and hpf.get("ok"):
        if hpg["bytes"] < hpf["bytes"]:
            row["vs_holopress_fast"] = "win"
        elif hpg["bytes"] > hpf["bytes"]:
            row["vs_holopress_fast"] = "loss"
        else:
            row["vs_holopress_fast"] = "tie"
    return row


def main() -> None:
    if not MANIFEST.exists():
        raise SystemExit("run bench/make_corpus.py first")
    if not HPG_BIN.exists():
        raise SystemExit("build holopress-grok first")
    if not HP_BIN.exists():
        raise SystemExit(f"missing HoloPress binary {HP_BIN}")
    manifest = json.loads(MANIFEST.read_text())
    split = "held_out"
    result_name = None
    args = sys.argv[1:]
    if args:
        split = args[0]
    if len(args) > 1:
        result_name = args[1]
    items = manifest[split]
    global RESULTS
    RESULTS = ROOT / "results" / f"benchmark-{result_name or split}.json"
    RESULTS.parent.mkdir(parents=True, exist_ok=True)
    state = {
        "split": split,
        "codec_freeze": "627e58b582dd886b6c7654e0ec7d7e42ee270a74",
        "holopress_main": "9251b3028bec3a6ad797acff380a0bfbde7f9725",
        "holopress_pr1": "3d04616b241541e02b19d91e5c57fc79621005bb",
        "site_zip_sha256": "33af6c56290993b11e344d3592e745f2c77e0901c1c5d03b161a496be65bc7f2",
        "rows": [],
    }
    if RESULTS.exists():
        prev = json.loads(RESULTS.read_text())
        if prev.get("split") == split:
            state = prev
    done = {r["id"] for r in state["rows"]}
    for rec in items:
        if rec["id"] in done:
            print(f"skip {rec['id']}", flush=True)
            continue
        print(f"bench {rec['id']} {rec['width']}x{rec['height']}", flush=True)
        row = bench_one(rec)
        state["rows"].append(row)
        RESULTS.write_text(json.dumps(state, indent=2) + "\n")
        hpg = row["codecs"]["holopress-grok"]
        hp = row["codecs"]["holopress-default"]
        print(
            f"  hpg {hpg.get('bytes')} ok={hpg.get('ok')}  hp-default {hp.get('bytes')} ok={hp.get('ok')}  {row.get('vs_holopress_default')}",
            flush=True,
        )
    print(f"wrote {RESULTS}")


if __name__ == "__main__":
    main()
