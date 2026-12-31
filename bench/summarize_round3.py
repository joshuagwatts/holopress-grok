#!/usr/bin/env python3
"""Summarize the round-3 races from measured benchmark JSON."""
from __future__ import annotations

import json
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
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
LABELS = {
    "holopress-grok": "HoloPress Grok Version",
    "holopress-grok-fast": "HoloPress Grok Version fast",
    "holopress-fast": "HoloPress site zip fast",
    "holopress-default": "HoloPress site zip default",
    "holopress-merge5-fast": "HoloPress merge5 fast",
    "holopress-merge5-archive": "HoloPress merge5 archive",
    "holopress-merge5-edit": "HoloPress merge5 edit",
    "holopress-pr1-fast": "HoloPress PR #1 fast, unmerged",
    "holopress-pr1-default": "HoloPress PR #1 default, unmerged",
    "webp-lossless": "WebP lossless exact",
    "jxl-e9": "JPEG XL -d 0 -e 9",
}


def load(name: str) -> dict:
    return json.loads((ROOT / "results" / f"benchmark-{name}.json").read_text())


def totals(rows):
    out = {}
    for codec in CODECS:
        nbytes = enc = dec = 0.0
        fails = 0
        for row in rows:
            c = row["codecs"].get(codec) or {}
            if not c.get("ok"):
                fails += 1
                continue
            nbytes += c["bytes"]
            enc += c["enc_s"]
            dec += c["dec_s"]
        out[codec] = {"bytes": int(nbytes), "enc_s": enc, "dec_s": dec, "fails": fails}
    return out


def wins(rows, other):
    w = l = t = 0
    for row in rows:
        a = row["codecs"]["holopress-grok"]
        b = row["codecs"].get(other) or {}
        if not a.get("ok") or not b.get("ok"):
            continue
        if a["bytes"] < b["bytes"]:
            w += 1
        elif a["bytes"] > b["bytes"]:
            l += 1
        else:
            t += 1
    return w, l, t


def section(title: str, name: str) -> str:
    data = load(name)
    rows = data["rows"]
    tot = totals(rows)
    lines = [f"## {title}", "", f"Images: {len(rows)}", ""]
    lines.append("| codec | bytes | encode s | decode s | hash fails |")
    lines.append("|---|---:|---:|---:|---:|")
    for codec in CODECS:
        t = tot[codec]
        lines.append(
            f"| {LABELS[codec]} | {t['bytes']:,} | {t['enc_s']:.2f} | {t['dec_s']:.2f} | {t['fails']} |"
        )
    lines.append("")
    grok = tot["holopress-grok"]["bytes"]
    for other in CODECS[1:]:
        if tot[other]["fails"]:
            lines.append(f"Against {LABELS[other]}: incomplete, {tot[other]['fails']} hash fails.")
            continue
        delta = grok - tot[other]["bytes"]
        w, l, t = wins(rows, other)
        lines.append(
            f"Against {LABELS[other]}: {w} wins, {l} losses, {t} ties. "
            f"HoloPress Grok Version minus that codec: {delta:+,} bytes."
        )
    lines.append("")
    by_class = defaultdict(list)
    for row in rows:
        by_class[row["class"]].append(row)
    lines.append("| class | images | HoloPress Grok Version | site zip default | JPEG XL |")
    lines.append("|---|---:|---:|---:|---:|")
    for cls, items in by_class.items():
        def sumb(codec):
            return sum(row["codecs"][codec]["bytes"] for row in items if row["codecs"][codec].get("ok"))
        lines.append(
            f"| {cls} | {len(items)} | {sumb('holopress-grok'):,} | {sumb('holopress-default'):,} | {sumb('jxl-e9'):,} |"
        )
    lines.append("")
    lines.append("| image | class | Grok Version | site default | merge5 archive | JPEG XL | WebP |")
    lines.append("|---|---|---:|---:|---:|---:|---:|")
    for row in rows:
        def b(codec):
            c = row["codecs"].get(codec) or {}
            return f"{c['bytes']:,}" if c.get("ok") else "FAIL"
        lines.append(
            f"| {row['id']} | {row['class']} | {b('holopress-grok')} | {b('holopress-default')} | "
            f"{b('holopress-merge5-archive')} | {b('jxl-e9')} | {b('webp-lossless')} |"
        )
    lines.append("")
    return "\n".join(lines)


def main() -> None:
    parts = [
        "# HoloPress Grok Version round 3 benchmark",
        "",
        "Every passing row was encoded, decoded, and SHA-256 checked against the exact RGBA8 input.",
        "Compressed size includes the full decoder input.",
        "",
        "Codec freeze: `627e58b582dd886b6c7654e0ec7d7e42ee270a74`.",
        "Public HoloPress main: `9251b3028bec3a6ad797acff380a0bfbde7f9725`.",
        "Site zip sha256: `33af6c56290993b11e344d3592e745f2c77e0901c1c5d03b161a496be65bc7f2`.",
        "Unmerged PR #1: `3d04616b241541e02b19d91e5c57fc79621005bb`.",
        "JPEG XL encoder: `/tmp/jxl/tools/cjxl` 0.13.0 with `-d 0 -e 9`.",
        "",
    ]
    for title, name in (
        ("Fresh round-3 held-out set", "round3"),
        ("Round-2 27-image set, scored again", "round2-r3"),
        ("Round-1 set, scored again", "round1-r3"),
    ):
        path = ROOT / "results" / f"benchmark-{name}.json"
        if path.exists():
            parts.append(section(title, name))
    out = ROOT / "results" / "summary-round3.md"
    out.write_text("\n".join(parts) + "\n")
    print(out)


if __name__ == "__main__":
    main()
