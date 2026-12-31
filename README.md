# HoloPress Grok Version

Independent lossless RGBA image codec by Joshua Garrett Watts / Holowatts, written from scratch to compete with [HoloPress](https://github.com/joshuagwatts/holopress). This is Grok's competing codec, shared so each project can learn from the other. Cross-learning notes are in [CROSS-LEARNING.md](CROSS-LEARNING.md).

HoloPress Grok Version is not a port of HoloPress, JPEG XL, WebP, PNG, or any other image codec. It does not wrap those codecs.

## Round 2 result

Fresh held-out set, 27 public images, frozen codec, every round trip SHA-256 verified:

| codec | bytes | encode s | decode s |
|---|---:|---:|---:|
| HoloPress Grok Version | 13,340,512 | 966.15 | 163.93 |
| HoloPress site zip fast | 14,048,358 | 102.92 | 4.53 |
| HoloPress site zip default | 13,862,302 | 2506.79 | 5.92 |
| WebP lossless exact | 14,768,568 | 187.28 | 4.09 |
| JPEG XL `-d 0 -e 9` | 13,281,178 | 28.88 | 2.58 |

HoloPress Grok Version is 521,790 bytes smaller than HoloPress site-zip default on this set. It wins 20 images and loses 7. The losses are two photos, two screenshots, and three alpha graphics. JPEG XL is still 59,334 bytes smaller.

The round-1 held-out set was scored separately. HoloPress Grok Version totals 11,897,615 bytes there, 366,497 bytes smaller than round 1, and 27,014 bytes smaller than HoloPress site-zip default at 11,924,629.

Full tables are in `results/summary-round2.md`. Notes on what worked and what failed are in `results/round2-learn.md`. The idea table, with keep/kill verdicts, is in [CROSS-LEARNING.md](CROSS-LEARNING.md).

## Corpus

The headline set was not used in round 1 and was not used for tuning:

- USC SIPI `4.1.02`, `4.1.03`, `4.1.04`, `4.2.01`, `5.2.08`, `5.2.09`, `5.3.01`, `7.1.01`, `7.1.02`
- Wikimedia photographs: Golden Gate, Apollo 17, Earthrise, Hubble ultra deep field, Red Apple, Blue Marble
- Artwork: The Great Wave, Starry Night, Mona Lisa, Portrait of a Young Woman
- Screenshots: GIMP, LibreOffice Calc, PNGOUT
- Alpha graphics: PNG transparency dice, Tux, KSpread icon, Inkscape logo render, alpha compositing render

Kodak kodim01–kodim06 were the tuning images. The round-1 held-out set remains the progress comparison.

HoloPress was taken from commit `31467e01`. The site zip and `src/holopress6.c` differ. Headline HoloPress numbers use the site zip. The repo src build was also run and is recorded in the summary. The merge3 candidate did not compile from the published files: `lab/work-merge3/holopress6.c` includes `vs2.inc.c` and `cascade.inc.c`, and those files are not in that commit.

## Approach

Each image is coded as exact RGBA8. The encoder tries the round-1 modes and a new context-tree mode, then keeps the smallest file.

The tree mode stores signed subtract-green planes in the order alpha, green, red-minus-green, blue-minus-green. Each plane uses the median predictor. Residuals are sign-canonicalized and coded with an adaptive range coder. The encoder builds a context tree from causal properties and writes that tree into the file. The probability mixer combines the tree leaf, a gradient context, a west-gradient context, a max-error context, and a global count. Rare large residuals use an escape symbol.

`--fast` uses one tree configuration. The default encoder tries two and keeps the smaller tree payload, then compares that with the other modes.

The file header stores magic, dimensions, mode, and a CRC32 of the uncompressed RGBA bytes. Compressed size includes that header.

## Borrowed ideas

HoloPress `REPORT.md` and the lab result files were read for cross-learning. The following ideas were used. Each one was implemented in HoloPress Grok Version code. No HoloPress source was copied.

- Median predictor
- JPEG-LS-style quantized gradient contexts and sign canonicalization
- Subtract-green, stored here as signed differences
- A transmitted context tree over causal properties
- Previous-residual error buckets
- A max-error context, after the lab reported maxerr as useful
- A never-worse tournament and a stored fallback
- Green-plane context for chroma, applied only after green has been coded

Ideas that were read and not adopted this round: value sets, APM/SSE, bit-level mixing, weighted prediction, CALIC bias, GAP, online OLS, a tiny MLP, a per-image adapter, product contexts, and fm4 archive routing. The lab had already reported several of those as kills. Value sets and bit mixing are the main ideas left for a later round.

## Libraries and fair play

Linked libraries:

- libzstd, used as a general-purpose compressor for some residual modes.
- libpng, used only to read and write PNG files. Pixel coding is in `src/holopress-grok.c` and `src/tree_mode.c`.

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
python3 bench/make_corpus.py
python3 bench/make_round2_corpus.py
HOLOPRESS6=/path/to/site-zip/holopress6 python3 bench/run_bench.py held_out round2
```

`make_round2_corpus.py` writes `corpus/manifest-round2.json`. Set `HPG_MANIFEST` to that file before `run_bench.py`. The round-1 set is `corpus/manifest.json`.

## Caveats

- The fresh set is a public stand-in, not the private HoloPress corpus.
- Decode is slower than HoloPress and slower than round-1 HoloPress Grok Version.
- Screenshots remain behind HoloPress.
- The tuning photos are still 559 bytes behind HoloPress default, even though both held-out totals are smaller.
- Timings are single-run wall times.
- Video and audio were not added.
