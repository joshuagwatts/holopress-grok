# Cross-learning

This is Grok's competing codec, built alongside HoloPress by Joshua Garrett Watts / Holowatts and shared for cross-learning.

# Cross-learning notes

HoloPress Grok Version. Plain record of ideas tried in this repository, the measured result, and a keep or kill verdict. Sizes are real encoder output. Round trips in these rows were SHA-256 checked against the input RGBA. Development images only: Kodak kodim01–kodim06, the development synthetics, and the development UI images. The round-1 held-out set, the round-2 27-image set, and the round-3 held-out set were not used for these verdicts.

HoloPress `REPORT.md` and lab `RESULTS.md` files were read for ideas. No HoloPress source was copied.

## Round 3, first draft

Landed in `ccf4716182ab8e9e853a2c4d4f1f96f0b3d74ad6`. The codec change is the new flat, value-set, and photo modes, plus a binary-coder fix.

### Binary membership coder

The first value-set draft adapted the hit probability in the wrong direction. A 32×24 flat image produced a 2,593-byte value-set payload. After the probability moves toward the bit just seen, the same payload is 125 bytes, and the round-trip tests pass.

Verdict: keep the corrected adaptation. The inverted update is a kill.

### Flat neighbor-copy mode

Own palette mode. Copy tokens from W, N, NW, NE, WW, and NN. Token context is the neighbor-equality bits plus whether the previous pixel was a copy. Non-copy pixels use a move-to-front palette rank.

| image | previous winner | flat mode | tournament winner |
|---|---:|---:|---:|
| synth-flat | palette 366 | 262 | 262 |

On synth-shader the flat mode wrote 207,510 bytes and lost to the existing arithmetic mode at 87,558. The tournament kept 87,558.

Verdict: keep. It wins the development flat image and cannot enlarge a file, because the tournament keeps the smallest candidate.

### Value sets, first draft

Decoder-built move-to-front sets, size 32. Channel order alpha, green, red-minus-green, blue-minus-green, with chroma keyed by exact green. A miss escapes to a median residual.

| image | tree or current winner | value-set mode |
|---|---:|---:|
| synth-flat | 262 | 3,376 |
| synth-shader | 87,558 | 155,862 |
| synth-alpha-gradient | 48,785 | 96,963 |
| synth-alpha-photo | 430,370 | 634,163 |
| synth-photoish | 123,644 | 323,622 |
| kodim01 | 470,055 | 650,951 |
| kodim02 | 410,634 | 597,448 |
| kodim03 | 329,167 | 518,739 |

Verdict: kill this draft as a size win. The mode stays in the tournament only until a stronger value-set coder replaces it. It did not win any development image above.

### Fitted photo correction, first draft

Median predictor plus a shipped Q8 least-squares correction, 8 activity regimes, 8 features. Residuals use one adaptive table per regime.

| image | tree winner | photo mode |
|---|---:|---:|
| kodim01 | 470,055 | 515,831 |
| kodim02 | 410,634 | 451,067 |
| kodim03 | 329,167 | 387,690 |
| synth-photoish | 123,644 | 176,729 |
| synth-gradient | 48,718 | 72,350 |

Verdict: kill this draft as a size win. Tree mode is still the photo winner on these development images. The tournament kept the tree sizes.

### Bit-mixer draft

Own bit coder. Each residual is a zero flag, a 4-bit length, magnitude bits, and a sign. Three adaptive bit predictors are mixed: prefix plus activity, west and north error, and activity plus west error. Mixer weights start on the prefix predictor.

| image | current winner | mixer mode |
|---|---:|---:|
| synth-flat | 262 | 1,532 |
| synth-shader | 87,558 | 161,309 |
| synth-photoish | 123,644 | 178,675 |
| kodim01 | 470,055 | 520,187 |
| kodim02 | 410,634 | 467,510 |
| kodim03 | 329,167 | 401,383 |
| dev-writer screenshot | 28,930 | 33,017 |

An earlier mixer with unconstrained weights wrote 721,553 bytes on kodim01. Prefix-only coding of the same residual wrote 529,016. The clamped mixer is better than that first draft and still loses to tree mode on every development image above.

Mixer isolation on kodim01: payload 520,163, encode CPU 0.122 s, decode CPU 0.144 s, hash match. That timing is the mixer payload only, not the full tournament file.

Verdict: kill this mixer as a size win. It stays in the default tournament for now because it is cheap and cannot enlarge a file. It has not beaten tree mode.

## Value-set retry

A later draft used set size 64, a green-first order, and previous-residual escape contexts. On kodim01 the best value-set candidate wrote 666,149 bytes, worse than the first draft at 650,951. That retry was reverted and is not in the tree.

Verdict: kill the retry.

## Flat mode on development UI

Development-only images, not held-out:

| image | winner | flat mode | palette mode |
|---|---:|---:|---:|
| dev-ui-sheet, 7 colors, 99.9% left-or-up hits | palette 377 | 775 | 377 |
| dev-ui-icon with alpha | flat 247 | 247 | 372 |
| dev-writer, LibreOffice Writer 4.0.1 screenshot | tree 28,930 | 30,753 | 31,373 |

Verdict: keep flat for the alpha icon. Kill it as the screenshot winner on these two development UI images. The Writer screenshot is a development image from Wikimedia Commons, `LibreOffice Writer 4.0.1 screenshot.png`. It is not in the held-out sets.

## Decode speed

The saved round-2 kodim01 file is 470,055 bytes. Decode still matches the input hash.

- Before this round's speed work: 3.469 s
- After a mix cache that copied a 1,024-symbol partial table: 10.262 s, 10.350 s, 10.284 s. The old file still decoded exactly. The cache was reverted.
- After the revert: 3.459 s

A 32-bit rewrite of the same mix divisions was also tried and then reverted with the cache. It was not kept, because the cache measurement was the one that changed decode time.

Verdict: kill the mix cache. Decode is still about the round-2 speed on this file.

## Flat token choice and palette order

Development images only. Payload sizes below are the flat payload, not the full file. Round trips hash-matched.

| idea | dev-writer payload | other development payloads | verdict |
|---|---:|---|---|
| greedy first matching copy, sorted palette | 30,729 | sheet 751, icon 223, synth-flat 238 | baseline |
| cheapest matching copy token | 30,734 | sheet 751, icon 223, synth-flat 238 | kill, Writer grew by 5 |
| nearest-neighbor palette order | 30,656 | sheet 751, icon 223, synth-flat 238 | keep, Writer saved 73 |
| nearest-neighbor order plus copy-or-literal cost choice | 30,608 | sheet 751, icon 223, synth-flat 238 | keep, Writer saved 48 more |

The cost choice compares the current copy-token cost with the literal-token cost and may emit a literal even when a neighbor matches. The mode-11 decoder already accepts that stream. Full-file mode-11 Writer size after both kept changes is 30,632, still larger than tree at 28,930.

## Compressed palette, mode 15

Same token coder as flat mode, numeric palette order, first color stored raw, remaining colors stored as zstd-compressed channel deltas. Mode 11 is unchanged, so earlier flat files still decode.

| image | previous winner | mode 15 full file | tournament winner |
|---|---:|---:|---:|
| dev-writer | tree 28,930 | 23,787 | 23,787 |
| synth-flat | flat 262 | larger, tournament kept 262 | 262 |
| dev-ui-icon | flat 247 | larger, tournament kept 247 | 247 |
| dev-ui-sheet | palette 377 | not the winner | 377 |

Writer round trip hash-matched. JPEG XL on this development Writer image is 31,695 bytes. Mode 15 is 7,908 bytes smaller than that JPEG XL file.

Verdict: keep mode 15. It wins the development Writer screenshot. The tournament keeps the old winner when mode 15 is larger.

## Decode speed, live-limit search

The tree mixer was filling cumulative slots above the live symbol limit on every pixel. The decoder now searches only the live prefix and the escape symbol. The saved round-2 kodim01 file still decodes to the input hash, and a re-encode of kodim01 is byte-identical to that saved file, 470,055 bytes.

- Before: 3.465 s
- After: 3.416 s, 3.403 s, 3.411 s

A 32-bit rewrite of the same mix divisions left decode at 3.394–3.400 s and was reverted. It was not a measured gain over the live-limit search.

Verdict: keep the live-limit search. The gain is small. Decode is still far from HoloPress speed.

## Public HoloPress observed this round

Read for ideas and race planning, not benchmarked yet:

- Public main is now `9251b3028bec3a6ad797acff380a0bfbde7f9725`, merge5 candidate. The earlier merge4 commit named for this round was `9574203b`.
- Site zip sha256 is still `33af6c56290993b11e344d3592e745f2c77e0901c1c5d03b161a496be65bc7f2`.
- Unmerged PR #1 head is still `3d04616b241541e02b19d91e5c57fc79621005bb`.
- Lab notes read for ideas: merge5, fitpred, alpha2, cathfm4, flatdp, and the encode-speed note. No HoloPress source was copied.

flatdp's public result is that a cost-aware token choice beat greedy flat coding. The local cost choice above is an independent, smaller version of that idea.

## Extra tree configurations

Tree mode still writes the same bitstream family. A new configuration id is stored in the payload, and the decoder still accepts the old ids 0 and 1. The saved round-2 kodim01 file still hash-matches.

| image | previous tree file | new tournament file | winning config |
|---|---:|---:|---:|
| kodim01 | 470,055 | 470,055 | 0 |
| kodim02 | 410,634 | 410,458 | 2 |
| kodim03 | 329,167 | 328,504 | 2 |
| kodim04 | 420,260 | 419,668 | 2 |
| kodim05 | 512,413 | 512,413 | 0 |
| kodim06 | 433,742 | 433,742 | 0 |

Config 2 uses the first weight set and a lower tree split threshold, 100 instead of 160. The six-image sum fell by 1,431 bytes. JPEG XL on these six development photos is 2,507,427. The new sum is 2,574,840, still 67,413 bytes larger.

A fourth configuration, weights 48/48/48/16 and split threshold 160, was tried in the same tournament and never won these six images. A split threshold of 60 was then tried in place of 100. kodim03 went back to 329,167, and kodim01 and kodim05 stayed on config 0. Threshold 60 was reverted.

Verdict: keep split threshold 100 as config 2. Kill the 48/48/48/16 weights and the threshold-60 retry on these development photos. Tree mode is still behind JPEG XL on this development photo set.

## Commit for the extra tree configuration

Landed in `389ae846f4b0a23a1b777cc2000a8179dc0247b0`.

## Commit for the mixer and decode notes

Landed in `468c49c4411bce0f796f654b4b0ef1a686b062bf`.

## Commit for the Writer win and the live-limit decode search

Landed in `9dd3c2bdad0be94d83aa2225d35e7b041fe35322`.

## Current development sizes against JPEG XL

Measured with the codec after the tree-configuration commit. Every row hash-matched. These are development images, not held-out images.

| image | HoloPress Grok Version | JPEG XL | ours minus JPEG XL | mode |
|---|---:|---:|---:|---:|
| synth-photoish | 123,644 | 100,022 | +23,622 | 6 |
| synth-alpha-photo | 430,370 | 425,777 | +4,593 | 2 |
| synth-alpha-gradient | 48,663 | 43,453 | +5,210 | 10 |
| synth-alpha-logo | 439,857 | 468,682 | −28,825 | 2 |
| synth-shader | 87,558 | 91,944 | −4,386 | 6 |
| dev-writer | 23,787 | 31,695 | −7,908 | 15 |

synth-alpha-gradient was 48,785 before config 2 and is 48,663 now. On synth-photoish the tree candidate wrote 134,581 and lost to the arithmetic mode at 123,644.

Verdict: keep the current winners. The development photo-like synthetic and two alpha synthetics are still behind JPEG XL.

## Previous-residual mix, mode 16

Same context tree as mode 10, plus one more mixed histogram keyed by the previous residual magnitude, bucketed 0..31. Weight 24. Old mode-10 files still decode. The saved round-2 kodim01 file hash-matched after this change.

| image | previous winner | mode 16 file | tournament winner |
|---|---:|---:|---:|
| kodim01 | 470,055 | 469,761 | 469,761 |
| kodim02 | 410,458 | 410,483 | 410,458 |
| kodim03 | 328,504 | 328,421 | 328,421 |
| kodim04 | 419,668 | 419,465 | 419,465 |
| kodim05 | 512,413 | 511,600 | 511,600 |
| kodim06 | 433,742 | 433,031 | 433,031 |
| synth-alpha-gradient | 48,663 | 49,003 | 48,663 |

The six development Kodak photos fell from 2,574,840 to 2,572,736, a saving of 2,104 bytes. JPEG XL on those six photos is 2,507,427. The development set is still 65,309 bytes larger.

Independent 2×2 tiles of kodim01, each encoded alone, summed to 480,662 against the full-image 470,055. That tile split lost.

Verdict: keep mode 16. Kill the independent tile split on kodim01. Mode 16 stays in the default tournament and is skipped by `--fast`.

Landed in `9bd3a0d7b0403a321b18615681c93dc8e2fc73ed`.

## Previous-residual weight sweep

Weight 24 is the shipped mode-16 weight. Weight 16 lost on kodim01 (469,813 vs 469,761) and kodim05 (511,759 vs 511,600). Weight 32 won kodim01 by 19, kodim05 by 87, and kodim06 by 58, and lost kodim03 by 173 and kodim04 by 92. Replacing 24 with 32 would enlarge the six-photo sum. Both weights were not added as separate trials.

Verdict: keep weight 24. Kill weight 16 and weight 32 as replacements.

## Development Impress screenshot

`dev-impress.png` is the Wikimedia Commons file `LibreOffice Impress 4.0.1 screenshot.png`, 925×618, 3,631 colors. Development only. It is not in a held-out set.

| codec | bytes |
|---|---:|
| HoloPress Grok Version | 40,712 |
| JPEG XL e9 | 57,138 |

Mode 15 won. The round trip hash-matched. The next candidates were LZ at 46,965 and mode 16 at 46,973.

Verdict: keep mode 15. It wins this development screenshot and beats JPEG XL on it.

## Alpha split, mode 17

When alpha is not constant, the encoder also tries two nested files: a gray image of the alpha plane, and the exact RGB with alpha set to 255. Hidden RGB is kept. `--fast` skips this trial.

A first split measurement set alpha to 255 and dropped the original alpha. That measurement is not a lossless result and was discarded. The kept measurement stores the original alpha and the original RGB.

| image | previous winner | mode 17 file | tournament winner | JPEG XL |
|---|---:|---:|---:|---:|
| synth-alpha-photo | 430,370 | 427,754 | 427,754 | 425,777 |
| synth-alpha-logo | 439,857 | 439,518 | 439,518 | 468,682 |
| synth-alpha-gradient | 48,663 | larger, mode 10 kept | 48,663 | 43,453 |

All three round trips hash-matched. synth-alpha-photo is still 1,977 bytes larger than JPEG XL. synth-alpha-gradient is still 5,210 bytes larger.

Verdict: keep mode 17. It wins two development alpha images and cannot enlarge a file.

Landed in `b233395f4ef9af3b898c4a1af432c425dce2d32c`.

## Narrower tree escape window

The shipped tree coder keeps symbols up to the largest residual seen plus 4. A temporary build used plus 2 instead. That build cannot decode old tree files, so it was measured only on new encodes and then reverted.

| image | shipped file | plus-2 file | gain |
|---|---:|---:|---:|
| kodim01 | 470,055 | 470,049 | 6 |
| kodim03 | 328,504 | 328,497 | 7 |

Both new files hash-matched. After the revert, the saved round-2 kodim01 file hash-matched again.

Verdict: kill. The gain is a few bytes and does not justify a new mode. It was reverted and is not in the freeze.

## Development sizes before the last screenshot change

Measured on the codec at `b233395`. Every row hash-matched. Development images only.

| image | HoloPress Grok Version | mode | JPEG XL e9 | site-zip default | merge5 fast |
|---|---:|---:|---:|---:|---:|
| kodim01 | 469,761 | 16 | 454,892 | 470,123 | 475,389 |
| kodim02 | 410,458 | 10 | 405,505 | 402,552 | 400,082 |
| kodim03 | 328,421 | 16 | 328,095 | 319,029 | 333,433 |
| kodim04 | 419,465 | 16 | 413,980 | 423,617 | 424,386 |
| kodim05 | 511,600 | 16 | 485,347 | 527,399 | 501,378 |
| kodim06 | 433,031 | 16 | 419,608 | 432,992 | 435,543 |
| dev-writer | 23,787 | 15 | 31,695 | 19,456 | 20,975 |
| dev-impress | 40,685 | 17 | 57,138 | 31,546 | 33,164 |
| synth-alpha-photo | 427,754 | 17 | 425,777 | 433,118 | 425,798 |
| synth-alpha-gradient | 48,663 | 10 | 43,453 | 53,776 | 53,763 |
| synth-alpha-logo | 439,518 | 17 | 468,682 | 450,695 | 454,588 |
| synth-photoish | 123,644 | 6 | 100,022 | 141,747 | 119,808 |

The six Kodak photos sum to 2,572,736. JPEG XL sums to 2,507,427. Site-zip default sums to 2,575,712. Writer and Impress beat JPEG XL and still lose to the site zip.

## GAP predictor on the photo tree

Same tree coder as mode 10, with the CALIC GAP predictor in place of the median predictor. Measured, then removed. It did not win any of these development images.

| image | current winner | GAP tree file |
|---|---:|---:|
| kodim01 | 469,761 | 486,926 |
| kodim03 | 328,421 | 344,335 |
| synth-alpha-gradient | 48,663 | 51,679 |
| synth-photoish | 123,644 | 162,717 |
| synth-alpha-photo | 427,754 | 494,607 |

All five round trips hash-matched before the revert.

Verdict: kill. GAP lost on every measured development photo and alpha image. It was reverted and is not in the freeze `627e58b582dd886b6c7654e0ec7d7e42ee270a74`.

## Wider palette rank window, mode 18

Same compressed-palette token coder as mode 15. Direct move-to-front ranks run through 254, and rank 255 escapes to the 12-bit palette index. Mode 15 still uses a 64-rank window, so earlier files still decode.

| image | previous winner | mode 18 payload | tournament winner |
|---|---:|---:|---:|
| dev-writer | 23,787 mode 15 | 23,777 | 23,787 mode 15 |
| dev-impress | 40,685 mode 17 | 40,162 | 40,175 mode 17 |
| dev-ui-sheet | 377 mode 1 | 791 | 377 mode 1 |
| dev-ui-icon | 247 mode 11 | 254 | 247 mode 11 |
| synth-flat | 262 mode 11 | 278 | 262 mode 11 |

The Impress winner is still a split file. Its RGB half is mode 18 at 39,783 bytes. The Impress round trip hash-matched. Writer's wide payload was 14 bytes larger than the mode-15 payload, so the tournament kept mode 15.

Verdict: keep mode 18. It saves 510 bytes on the development Impress screenshot and cannot enlarge a file.

Landed in `627e58b582dd886b6c7654e0ec7d7e42ee270a74`.

## Direct palette-index literals

Neighbor copies stayed, and each literal stored the palette index under the equality context instead of a move-to-front rank. Measured with a temporary build, then removed.

| image | current winner payload or file | index payload |
|---|---:|---:|
| dev-writer | mode 15 payload 23,763 | 25,747 |
| dev-impress | mode 18 payload 40,162 | 43,725 |
| dev-ui-sheet | file 377 | 751 |
| dev-ui-icon | file 247 | 242 |
| synth-flat | file 262 | 271 |

kodim01 has more than 4,096 colors, so this coder returned no candidate. The other rows hash-matched. Icon payload 242 is not a full-file win: the 24-byte header would make 266, larger than 247.

Verdict: kill. The index coder lost on the development screenshots. It was removed and is not in the freeze `627e58b582dd886b6c7654e0ec7d7e42ee270a74`.

## Round-3 freeze and held-out race

Codec freeze: `627e58b582dd886b6c7654e0ec7d7e42ee270a74`. The later notes and benchmark commits do not change the codec. The round-3 held-out images were encoded only after that freeze.

Public HoloPress main stayed at `9251b3028bec3a6ad797acff380a0bfbde7f9725`. merge5 built and every merge5 round trip hash-matched. Site zip sha256 stayed `33af6c56290993b11e344d3592e745f2c77e0901c1c5d03b161a496be65bc7f2`. Unmerged PR #1 stayed at `3d04616b241541e02b19d91e5c57fc79621005bb` and built.

| set | HoloPress Grok Version | JPEG XL e9 | site-zip default | merge5 archive |
|---|---:|---:|---:|---:|
| fresh round-3, 27 images | 15,728,768 | 15,839,257 | 16,048,894 | 15,456,450 |
| round-2 set, 27 images | 13,315,056 | 13,281,178 | 13,862,302 | 13,260,949 |
| round-1 set, 35 images | 11,884,397 | 11,594,751 | 11,924,629 | 11,705,975 |
| round-1 Kodak and SIPI only, 27 images | 10,121,747 | 9,795,020 | 10,109,708 | 9,953,229 |

Every row in those races hash-matched. Full tables are in `results/summary-round3.md`. The 35-image round-1 total includes the 8 development synthetics. Those synthetics were tuning images.

Verdict: keep the frozen codec. On the fresh set it beat JPEG XL and the site-zip default on total bytes. It did not beat merge5 archive or merge5 fast. On the round-2 set it is still 33,878 bytes larger than JPEG XL. On the round-1 Kodak and SIPI images it is 12,039 bytes larger than the site-zip default. Screenshots remain the weak class against HoloPress.

## Borrowed ideas already in the codec

These were implemented in HoloPress Grok Version code:

- Median predictor
- JPEG-LS-style quantized gradients and sign canonicalization
- Signed subtract-green
- A transmitted context tree
- Previous-residual and max-error contexts
- Never-worse tournament and a stored fallback
- Value sets keyed by an exact earlier channel. The first drafts lost on development images and stayed in the tournament only because they cannot enlarge a file.
- Neighbor-copy tokens, neighbor-equality contexts, and move-to-front ranks
- A fitted correction on the median predictor. The first draft lost to tree mode on the development photos.
- Compressed palette storage and a wider move-to-front window

GAP was measured and killed. A direct palette-index coder was measured and killed. Neither is in the frozen codec.
