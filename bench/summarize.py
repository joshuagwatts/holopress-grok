#!/usr/bin/env python3
"""Turn raw benchmark JSON into a markdown summary and an SVG chart."""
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
    "holopress-merge3-fast",
    "holopress-merge3-archive",
    "holopress-merge3-edit",
    "webp-lossless",
    "jxl-e9",
]


def load(split: str) -> dict:
    return json.loads((ROOT / "results" / f"benchmark-{split}.json").read_text())


def totals(rows):
    out = {}
    for codec in CODECS:
        nbytes = 0
        enc = 0.0
        dec = 0.0
        fails = 0
        for row in rows:
            c = row["codecs"][codec]
            if not c.get("ok"):
                fails += 1
                continue
            nbytes += c["bytes"]
            enc += c["enc_s"]
            dec += c["dec_s"]
        out[codec] = {"bytes": nbytes, "enc_s": enc, "dec_s": dec, "fails": fails, "n": len(rows)}
    return out


def wins(rows, a, b):
    w = l = t = 0
    for row in rows:
        ca, cb = row["codecs"][a], row["codecs"][b]
        if not ca.get("ok") or not cb.get("ok"):
            continue
        if ca["bytes"] < cb["bytes"]:
            w += 1
        elif ca["bytes"] > cb["bytes"]:
            l += 1
        else:
            t += 1
    return w, l, t


def svg_chart(path: Path, title: str, labels, values):
    width, height = 920, 420
    left, right, top, bottom = 180, 40, 50, 40
    plot_w = width - left - right
    plot_h = height - top - bottom
    vmax = max(values) if values else 1
    bar_h = plot_h / max(len(values), 1) * 0.62
    gap = plot_h / max(len(values), 1)
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
        '<rect width="100%" height="100%" fill="#111"/>',
        f'<text x="{left}" y="32" fill="#f2f2f2" font-family="sans-serif" font-size="18">{title}</text>',
    ]
    colors = ["#7bd389", "#7bd389", "#f0b45a", "#e07a5f", "#8ab4f8", "#c9a0ff"]
    for i, (lab, val) in enumerate(zip(labels, values)):
        y = top + i * gap + (gap - bar_h) / 2
        bw = 0 if vmax == 0 else plot_w * val / vmax
        parts.append(f'<text x="12" y="{y + bar_h * 0.72:.1f}" fill="#ddd" font-family="sans-serif" font-size="13">{lab}</text>')
        parts.append(f'<rect x="{left}" y="{y:.1f}" width="{bw:.1f}" height="{bar_h:.1f}" fill="{colors[i % len(colors)]}"/>')
        parts.append(
            f'<text x="{left + bw + 8:.1f}" y="{y + bar_h * 0.72:.1f}" fill="#eee" font-family="sans-serif" font-size="12">{val:,}</text>'
        )
    parts.append("</svg>")
    path.write_text("\n".join(parts) + "\n")


def section(split: str) -> str:
    data = load(split)
    rows = data["rows"]
    tot = totals(rows)
    lines = [f"## {split}", "", f"Images: {len(rows)}", ""]
    lines.append("| codec | bytes | encode s | decode s | hash fails |")
    lines.append("|---|---:|---:|---:|---:|")
    for codec in CODECS:
        t = tot[codec]
        lines.append(f"| {codec} | {t['bytes']} | {t['enc_s']:.2f} | {t['dec_s']:.2f} | {t['fails']} |")
    lines.append("")
    for other in (
        "holopress-default",
        "holopress-fast",
        "holopress-merge3-fast",
        "holopress-merge3-archive",
        "holopress-merge3-edit",
        "webp-lossless",
        "jxl-e9",
    ):
        w, l, t = wins(rows, "holopress-grok", other)
        lines.append(f"HoloPress Grok Version vs {other}: {w} wins, {l} losses, {t} ties.")
    lines.append("")
    lines.append("| image | class | holopress-grok | hp-default | hp-fast | merge3-fast | merge3-archive | merge3-edit | webp | jxl | vs hp-default |")
    lines.append("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|")
    for row in rows:
        def b(name):
            c = row["codecs"].get(name) or {}
            return str(c["bytes"]) if c.get("ok") else "FAIL"
        lines.append(
            f"| {row['id']} | {row['class']} | {b('holopress-grok')} | {b('holopress-default')} | {b('holopress-fast')} | {b('holopress-merge3-fast')} | {b('holopress-merge3-archive')} | {b('holopress-merge3-edit')} | {b('webp-lossless')} | {b('jxl-e9')} | {row.get('vs_holopress_default', '')} |"
        )
    lines.append("")
    by_class = defaultdict(list)
    for row in rows:
        by_class[row["class"]].append(row)
    lines.append("| class | holopress-grok | hp-default | hp-fast | merge3-fast | merge3-archive |")
    lines.append("|---|---:|---:|---:|---:|---:|")
    for cls, items in by_class.items():
        def sumb(name):
            s = 0
            for row in items:
                c = row["codecs"].get(name) or {}
                if c.get("ok"):
                    s += c["bytes"]
            return s
        lines.append(
            f"| {cls} | {sumb('holopress-grok')} | {sumb('holopress-default')} | {sumb('holopress-fast')} | {sumb('holopress-merge3-fast')} | {sumb('holopress-merge3-archive')} |"
        )
    lines.append("")
    return "\n".join(lines), tot


def main() -> None:
    parts = ["# HoloPress Grok Version benchmark summary", "", "Measured sizes only. Every passing row is SHA-256 verified.", ""]
    chart_tot = None
    for split in ("round2", "round1", "held_out", "development"):
        path = ROOT / "results" / f"benchmark-{split}.json"
        if not path.exists():
            continue
        text, tot = section(split)
        parts.append(text)
        if split in ("round2", "held_out") and chart_tot is None:
            chart_tot = tot
    out = ROOT / "results" / "summary.md"
    out.write_text("\n".join(parts) + "\n")
    if chart_tot:
        svg_chart(
            ROOT / "results" / "held_out_totals.svg",
            "Held-out compressed bytes (lower is better)",
            CODECS,
            [chart_tot[c]["bytes"] for c in CODECS],
        )
    print(out)


if __name__ == "__main__":
    main()
