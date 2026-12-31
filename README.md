# HoloPress Grok Version

Independent lossless RGBA image codec by Joshua Garrett Watts / Holowatts, written from scratch to compete with [HoloPress](https://github.com/joshuagwatts/holopress). This is Grok's competing codec, shared so each project can learn from the other. Cross-learning notes are in [CROSS-LEARNING.md](CROSS-LEARNING.md).

HoloPress Grok Version is not a port of HoloPress, JPEG XL, WebP, PNG, or any other image codec. It does not wrap those codecs.

## Round 3 result

Fresh held-out set, 27 public images, frozen codec, every round trip SHA-256 verified:

| codec | bytes | encode s | decode s |
|---|---:|---:|---:|
| HoloPress Grok Version | 15,728,768 | 3824.86 | 212.36 |
| HoloPress site zip fast | 16,170,741 | 115.94 | 5.90 |
| HoloPress site zip default | 16,048,894 | 2485.29 | 6.42 |
| HoloPress merge5 fast | 15,534,148 | 205.13 | 8.01 |
| HoloPress merge5 archive | 15,456,450 | 960.74 | 6.59 |
| WebP lossless exact | 16,990,434 | 194.12 | 4.55 |
| JPEG XL `-d 0 -e 9` | 15,839,257 | 35.27 | 2.84 |

On the fresh 27-image set, HoloPress Grok Version totals 15,728,768 bytes. JPEG XL e9 totals 15,839,257. HoloPress site zip default totals 16,048,894. HoloPress merge5 archive totals 15,456,450 and still leads. HoloPress Grok Version is 110,489 bytes smaller than JPEG XL and 320,126 bytes smaller than the site-zip default, and 272,318 bytes larger than merge5 archive. Against JPEG XL the set is 10 wins and 17 losses. Against the site-zip default it is 12 wins and 15 losses. The total is smaller because the wins are on the larger files. Screenshots remain behind HoloPress. Decode is far slower than HoloPress: 212.36 s against 6.42 s for the site-zip default.

The round-2 27-image set was scored again with the same frozen codec: 13,315,056 bytes, still 33,878 bytes larger than JPEG XL at 13,281,178, and 547,246 bytes smaller than the site-zip default.

The round-1 set was scored separately: 11,884,397 bytes, 40,232 bytes smaller than the site-zip default at 11,924,629. That 35-image total includes the 8 development synthetics. On the 27 round-1 images that were not tuning images, HoloPress Grok Version totals 10,121,747 bytes and is 12,039 bytes larger than the site-zip default at 10,109,708.

Full tables are in `results/summary-round3.md`. The trial log is in [CROSS-LEARNING.md](CROSS-LEARNING.md) and `results/cross-learning.md`.

## Corpus

The round-3 headline set was not used in round 1 or round 2 and was not used for tuning. It is listed in `corpus/manifest-round3.json`:

- USC SIPI `2.1.01`, `2.1.02`, `2.1.04`, `2.1.05`, `2.1.07`, `2.1.09`, `2.1.11`, `house`, `5.2.10`, `5.3.02`, `7.1.03`
- Wikimedia photographs: Grand Canyon, Niagara Falls, Aurora borealis
- Artwork: Girl with a Pearl Earring, The Night Watch, Birth of Venus, American Gothic
- Screenshots: LibreOffice Draw 4.0.1, Draw 6.4, Libreoffice-draw, Draw 7.1.2
- Alpha graphics: Wikipedia logo, Firefox logo, KChart, KWrite, GNOME graphics icon

Kodak kodim01–kodim06, the development synthetics, and the development Writer, Impress, and UI images were the tuning images.

HoloPress main was `9251b3028bec3a6ad797acff380a0bfbde7f9725`. The site zip sha256 was `33af6c56290993b11e344d3592e745f2c77e0901c1c5d03b161a496be65bc7f2`. merge5 built from `lab/work-merge5`. Unmerged PR #1 was `3d04616b241541e02b19d91e5c57fc79621005bb`.

## Approach

Each image is coded as exact RGBA8. The encoder tries the earlier modes and keeps the smallest file.

Photo modes use signed subtract-green planes, the median predictor, and a transmitted context tree. Mode 16 adds a previous-residual mix. Mode 17 splits a varying alpha plane from the exact RGB. Screenshot modes use neighbor-copy tokens. Mode 15 stores a compressed palette. Mode 18 uses the same tokens with a wider move-to-front window.

`--fast` skips the slower photo, mix, split, and previous-residual trials.

The file header stores magic `GPX1`, dimensions, mode, and a CRC32 of the uncompressed RGBA bytes. Compressed size includes that header. The file extension is `.gp`.

## Borrowed ideas

HoloPress `REPORT.md` and the lab result files were read for cross-learning. The following ideas were used. Each one was implemented in HoloPress Grok Version code. No HoloPress source was copied.

- Median predictor
- JPEG-LS-style quantized gradient contexts and sign canonicalization
- Subtract-green, stored here as signed differences
- A transmitted context tree over causal properties
- Previous-residual error buckets
- A max-error context
- A never-worse tournament and a stored fallback
- Green-plane context for chroma, applied only after green has been coded
- Neighbor-copy tokens and neighbor-equality contexts
- Move-to-front palette ranks
- Compressed palette storage
- Separate coding of a varying alpha plane

Ideas tried and not kept are recorded in `results/cross-learning.md`, including the GAP predictor and a direct palette-index coder.

## Libraries and fair play

Linked libraries:

- libzstd, used as a general-purpose compressor for some residual modes and palette deltas.
- libpng, used only to read and write PNG files. Pixel coding is in `src/`.

JPEG XL reference encodes use `cjxl` 0.13.0 with `-d 0 -e 9`. WebP reference encodes use `cwebp -lossless -z 9 -exact`.

## Build

```sh
sudo apt-get install -y libzstd-dev libpng-dev python3-numpy python3-pil
make
make test
```

## Use

```sh
./holopress-grok e input.png output.gp
./holopress-grok d output.gp restored.png
./holopress-grok e-raw WIDTH HEIGHT < pixels.rgba > output.gp
./holopress-grok d-raw < output.gp > restored.rgba
```

Add `--fast` to the encode commands for the faster candidate set.

## Benchmark

```sh
make
python3 bench/make_round3_corpus.py
HPG_MANIFEST=corpus/manifest-round3.json HOLOPRESS6=/path/to/site-zip/holopress6 python3 bench/run_bench.py held_out round3
```

The round-2 set is `corpus/manifest-round2.json`. The round-1 set is `corpus/manifest.json`.

## Caveats

- The fresh set is a public stand-in, not the private HoloPress corpus.
- Decode is far slower than HoloPress and slower than JPEG XL. Fresh-set decode is 212.36 s against 6.42 s for the site-zip default and 2.84 s for JPEG XL.
- Screenshots remain behind HoloPress.
- On the fresh set the total beat JPEG XL, and 17 of the 27 images were still larger than JPEG XL.
- Timings are single-run wall times.
- Video and audio were not added.
