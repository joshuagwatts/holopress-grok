# Round 2 notes for cross-learning

Measured after the codec freeze. Sizes are real encoder output. Every HoloPress Grok Version and HoloPress row below hash-checked.

## What worked

The photo path changed from a fixed JPEG-LS-style context model to a transmitted context tree.

- Signed subtract-green: store G, R−G, B−G as signed values. This beat wrapped subtract-green and YCoCg-R on the tuning photos.
- Median predictor, then sign-canonicalized zigzag residuals.
- A greedy context tree per plane, built from causal properties and written into the file. The decoder walks the same tree.
- Adaptive symbol counts at the tree leaf, mixed with a 6561-bin gradient context, a west-gradient context, a max-error context, and a global count.
- Escape coding when a residual is larger than the values seen so far.
- The old graphics modes stayed in the tournament, so a tree loss cannot make a file larger than the previous winner.

Measured gains:

- Tuning photos, round-1 HoloPress Grok Version sum 2,681,917. Round-2 sum 2,576,271. HoloPress site-zip default 2,575,712. The tuning gap fell from 106,205 bytes to 559 bytes.
- Round-1 held-out set, same 35 images: 12,264,112 → 11,897,615, a saving of 366,497 bytes. HoloPress default on that set is 11,924,629. Round 2 is 27,014 bytes smaller.
- Fresh held-out set, 27 images: HoloPress Grok Version 13,340,512, HoloPress site-zip default 13,862,302. HoloPress Grok Version is smaller by 521,790 bytes, 20 wins and 7 losses.
- Max-error as a tree property, then as a mixed count context, improved every tuning photo. On kodim01 the tree payload moved from 472,006 to 470,031.
- Encode stayed well below HoloPress default: 966 s vs 2,507 s on the fresh set.

## What failed or was skipped

- The tuning set is still behind, mostly kodim02 (+8,082) and kodim03 (+10,138).
- Screenshots are the clear remaining loss. GIMP is +23,705 and LibreOffice Calc is +30,402 against site-zip default.
- Alpha is mixed. PNG dice and the Inkscape render win. Tux, the small KSpread icon, and the alpha-compositing render lose. The alpha class total is 2,109 bytes behind.
- Decode is much slower than round 1: 164 s vs 5.9 s for HoloPress on the fresh set. The symbol coder scans adaptive tables per pixel.
- YCoCg-R as extra tournament candidates lost to signed subtract-green on all six tuning photos, and the extra trials were removed.
- A max-error mix weight of 16 beat 24 on kodim02 and kodim03, but lost more on kodim01, kodim05, and kodim06. Weight 24 stayed.
- Earlier this round, and not shipped: JPEG-LS bias, GAP prediction, online weighted prediction, logistic mixing, APM on the binary tree, geometric leaf priors, and a q4 warm start. Each one coded worse on the tuning photos.
- Value sets were not implemented. The HoloPress lab reports them as a keep, especially for alpha and shader images. That is the next idea worth trying, together with a stronger screenshot path.
- Bit-level context mixing was not implemented. The lab attributes fm4's photo gain to that mixer, not to the predictor alone.
- merge3 could not be included as a measured tier. The published candidate source includes `vs2.inc.c` and `cascade.inc.c`, and those files are absent from commit `31467e01`.

## Borrowed ideas

These ideas were already in use or were adopted after reading the public HoloPress `REPORT.md` and lab `RESULTS.md`. The implementation is HoloPress Grok Version code. No HoloPress source was copied.

- Median predictor.
- JPEG-LS-style quantized gradients and sign canonicalization.
- Subtract-green, used here in signed form.
- A learned context tree over causal properties, in the MA-tree style described by the lab.
- Previous-residual error buckets.
- Max-error context. The lab reported maxerr as a keep; HoloPress Grok Version uses its own max of neighboring absolute gradients.
- Never-worse tournament and a stored fallback.
- Cross-channel context from the already coded green plane, used only for the chroma planes because alpha is coded first.

Ideas read and not adopted, including ones the lab killed: value sets this round, APM/SSE, bit mixing, JPEG XL weighted prediction, CALIC bias, GAP, online OLS, tiny MLP, per-image adapter, product contexts, and fm4 archive routing.

## Caveats

- The fresh set is public images, not the private HoloPress corpus.
- HoloPress site zip and repo src differ at commit `31467e01`. Headline numbers use the site zip.
- Timings are single-run wall times on this machine.
- JPEG XL is still smaller on both held-out totals.
