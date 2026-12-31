# HoloPress Grok Version round 2 benchmark

Every passing row was encoded, decoded, and SHA-256 checked against the exact RGBA8 input. Compressed size includes the full decoder input.

Codec freeze: `f8253f59900a01b70387dda6c7a317393f4c90d1`. The held-out images were built before that freeze and were not used to choose parameters. Kodak kodim01–kodim06 were the only tuning images.

HoloPress source commit: `31467e01f382721221f2795d175c4ea6fe604399` (`Lab state for cross-learning`). The site zip and `src/holopress6.c` are different files. The headline HoloPress numbers are the site zip, built with `cc -O3 -o holopress6 holopress6.c -lm -l:libzstd.so.1`. On the round-1 set, that zip build reproduced every round-1 HoloPress default and fast size exactly.

## Headline: fresh held-out set, 27 images

| codec | bytes | encode s | decode s | hash fails |
|---|---:|---:|---:|---:|
| HoloPress Grok Version | 13,340,512 | 966.15 | 163.93 | 0 |
| HoloPress Grok Version fast | 13,381,510 | 312.03 | 161.03 | 0 |
| HoloPress site zip fast | 14,048,358 | 102.92 | 4.53 | 0 |
| HoloPress site zip default | 13,862,302 | 2506.79 | 5.92 | 0 |
| HoloPress repo src fast | 14,458,403 | 96.90 | 3.21 | 0 |
| HoloPress repo src default | 13,960,667 | 2513.71 | 8.01 | 0 |
| WebP lossless exact | 14,768,568 | 187.28 | 4.09 | 0 |
| JPEG XL `-d 0 -e 9` | 13,281,178 | 28.88 | 2.58 | 0 |

HoloPress Grok Version is 521,790 bytes smaller than the HoloPress site-zip default, about 3.76%. It is 707,846 bytes smaller than site-zip fast, 1,428,056 bytes smaller than WebP lossless, and 59,334 bytes larger than JPEG XL.

Against site-zip default: 20 wins, 7 losses. Against site-zip fast: 23 wins, 4 losses. Against WebP: 18 wins, 9 losses. Against JPEG XL: 9 wins, 18 losses.

HoloPress Grok Version default encode is 966 s against 2,507 s for site-zip default. Decode is slower: 164 s against 5.9 s.

### Per class, site-zip default

| class | images | HoloPress Grok Version | HoloPress default | delta |
|---|---:|---:|---:|---:|
| photo | 15 | 6,204,886 | 6,433,284 | -228,398 |
| artwork | 4 | 6,530,696 | 6,879,614 | -348,918 |
| screenshot | 3 | 204,271 | 150,854 | +53,417 |
| alpha | 5 | 400,659 | 398,550 | +2,109 |

### Losses against site-zip default

| image | class | HoloPress Grok Version | HoloPress default | delta |
|---|---|---:|---:|---:|
| sipi-4.1.04 | photo | 92,695 | 92,317 | +378 |
| bluemarble | photo | 510,540 | 505,337 | +5,203 |
| gimp | screenshot | 85,572 | 61,867 | +23,705 |
| libreoffice-calc | screenshot | 113,755 | 83,353 | +30,402 |
| tux | alpha | 13,748 | 11,639 | +2,109 |
| kspread | alpha | 8,222 | 7,990 | +232 |
| alpha-compositing | alpha | 55,922 | 44,985 | +10,937 |

The other 20 images are wins. The largest wins are monalisa (−143,403), starry (−89,617), greatwave (−82,528), and goldengate (−56,187 against the zip default of 1,046,595).

## Round-1 set, scored separately

Same 35 images as the round-1 headline set. Not used for round-2 tuning.

| codec | bytes | encode s | decode s |
|---|---:|---:|---:|
| HoloPress Grok Version round 2 | 11,897,615 | 460.23 | 69.26 |
| HoloPress Grok Version round 1 | 12,264,112 | 183.78 | 3.27 |
| HoloPress site zip fast | 12,209,936 | 64.84 | 7.28 |
| HoloPress site zip default | 11,924,629 | 1271.47 | 5.58 |
| WebP lossless exact | 12,613,596 | 202.94 | 3.07 |
| JPEG XL `-d 0 -e 9` | 11,594,751 | 47.43 | 2.00 |

HoloPress Grok Version is 27,014 bytes smaller than site-zip default on this set, and 366,497 bytes smaller than the round-1 HoloPress Grok Version total. Against site-zip default: 21 wins, 14 losses. Kodak kodim07–kodim24 still total 27,877 bytes larger than HoloPress default. The set win comes from SIPI and the synthetic classes.

## Development photos

kodim01–kodim06, full HoloPress Grok Version encoder, site-zip default:

| image | HoloPress Grok Version | HoloPress default | delta |
|---|---:|---:|---:|
| kodim01 | 470,055 | 470,123 | -68 |
| kodim02 | 410,634 | 402,552 | +8,082 |
| kodim03 | 329,167 | 319,029 | +10,138 |
| kodim04 | 420,260 | 423,617 | -3,357 |
| kodim05 | 512,413 | 527,399 | -14,986 |
| kodim06 | 433,742 | 432,992 | +750 |
| sum | 2,576,271 | 2,575,712 | +559 |

The tuning set is still 559 bytes behind. The held-out sets are the reported result.

## Tiers that ran

- HoloPress site zip default, no `HP_*` environment.
- HoloPress site zip fast: `HP_GONLY=1 HP_TILEPRED=1 HP_ITER=2 HP_NOSWEEP=1 HP_FAST=1`.
- HoloPress repo `src/holopress6.c` at `31467e01`, default and the same fast environment. This build is public, and it is not the site zip.
- `HP_TIER=archive|fast|edit` on the repo src binary did not change the Tux output or the encode time relative to default, so those names were not treated as separate mainline tiers.
- fm4 archive routing is not in this public tree, so it was not run.
- merge3 was not run. `lab/work-merge3/holopress6.c` includes `vs2.inc.c` and `cascade.inc.c`. Those files are not in commit `31467e01`, and the candidate did not compile. The recorded merge3 rows are failures for that reason, not measured sizes.

## Files

- `results/benchmark-round2.json`
- `results/benchmark-round1.json`
- `corpus/manifest-round2.json`
