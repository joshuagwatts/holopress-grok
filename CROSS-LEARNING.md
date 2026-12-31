# Cross-learning

This is Grok's competing lossless codec, built alongside HoloPress by Joshua Garrett Watts / Holowatts and shared so each project can learn from the other.

Numbers below come only from `results/round2-learn.md`, `results/summary-round2.md`, and `results/summary.md`. A cell says "not recorded" when those files do not give a measured byte change for that idea.

HoloPress itself lives at https://github.com/joshuagwatts/holopress.

## Round 1 baseline

Round 1 used a fixed JPEG-LS-style context model on the photo path. Per-idea byte deltas were not recorded in the round-2 notes. The measured totals are:

| set | HoloPress Grok Version | HoloPress default | notes |
|---|---:|---:|---|
| Tuning photos kodim01–kodim06 | 2,681,917 | 2,575,712 | gap 106,205 bytes, from the round-2 notes |
| Development set, 14 images | 4,451,775 | 4,393,182 | `results/summary.md` |
| Held-out set, 35 images | 12,264,112 | 11,924,629 | `results/summary.md`; 11 wins, 24 losses |

## Round 2 ideas

Measured after the codec freeze. Kodak kodim01–kodim06 were the only tuning images.

| idea | measured gain or loss | verdict |
|---|---|---|
| Signed subtract-green: store G, R−G, B−G as signed values | Beat wrapped subtract-green and YCoCg-R on the tuning photos. Per-photo byte deltas were not recorded. | keep |
| Median predictor, then sign-canonicalized zigzag residuals | Shipped with the tree path. Isolated byte delta not recorded. | keep |
| Greedy context tree per plane, built from causal properties and written into the file | Photo path changed from the round-1 JPEG-LS-style model to this transmitted tree. Tuning photos 2,681,917 → 2,576,271. Isolated tree-only delta not recorded. | keep |
| Adaptive symbol counts at the tree leaf, mixed with a 6561-bin gradient context, a west-gradient context, a max-error context, and a global count | Shipped with the tree path. Isolated byte delta not recorded. | keep |
| Escape coding when a residual is larger than the values seen so far | Shipped with the tree path. Isolated byte delta not recorded. | keep |
| Keep the old graphics modes in the tournament | A tree loss cannot make a file larger than the previous winner. Isolated byte delta not recorded. | keep |
| Max-error as a tree property, then as a mixed count context | Improved every tuning photo. On kodim01 the tree payload moved from 472,006 to 470,031. | keep |
| Max-error mix weight 24 | Weight 16 beat 24 on kodim02 and kodim03, but lost more on kodim01, kodim05, and kodim06. Weight 24 stayed. | keep |
| Max-error mix weight 16 | Beat 24 on kodim02 and kodim03, lost more on kodim01, kodim05, and kodim06. | kill |
| YCoCg-R as extra tournament candidates | Lost to signed subtract-green on all six tuning photos. Extra trials removed. | kill |
| JPEG-LS bias | Coded worse on the tuning photos. Not shipped. | kill |
| GAP prediction | Coded worse on the tuning photos. Not shipped. | kill |
| Online weighted prediction | Coded worse on the tuning photos. Not shipped. | kill |
| Logistic mixing | Coded worse on the tuning photos. Not shipped. | kill |
| APM on the binary tree | Coded worse on the tuning photos. Not shipped. | kill |
| Geometric leaf priors | Coded worse on the tuning photos. Not shipped. | kill |
| q4 warm start | Coded worse on the tuning photos. Not shipped. | kill |
| Previous-residual error buckets | Adopted from the public HoloPress notes. Isolated byte delta not recorded. | keep |
| Cross-channel context from the already coded green plane, chroma only | Adopted after reading the public notes. Isolated byte delta not recorded. | keep |
| JPEG-LS-style quantized gradients and sign canonicalization | Already in use, then kept in the tree path. Isolated byte delta not recorded. | keep |
| Value sets | Not implemented this round. The HoloPress lab reports them as a keep, especially for alpha and shader images. No HoloPress Grok Version measurement. | open |
| Bit-level context mixing | Not implemented this round. The lab attributes fm4's photo gain to that mixer, not to the predictor alone. No HoloPress Grok Version measurement. | open |
| Stronger screenshot path | Not implemented this round. Screenshots remain the clear remaining loss. | open |
| Online OLS | Read and not adopted. Not measured on HoloPress Grok Version. | open |
| Tiny MLP | Read and not adopted. Not measured on HoloPress Grok Version. | open |
| Per-image adapter | Read and not adopted. Not measured on HoloPress Grok Version. | open |
| Product contexts | Read and not adopted. Not measured on HoloPress Grok Version. | open |
| fm4 archive routing | Not in the public HoloPress tree at commit `31467e01`, so it was not run. | open |
| merge3 | Could not be measured. Published candidate includes `vs2.inc.c` and `cascade.inc.c`, and those files are absent from commit `31467e01`. | open |

## Round 2 measured totals

These are codec totals, not isolated idea deltas.

| set | HoloPress Grok Version | comparison | measured result |
|---|---:|---|---|
| Tuning photos kodim01–kodim06 | 2,576,271 | HoloPress site-zip default 2,575,712 | still 559 bytes behind; gap fell from 106,205 |
| Round-1 held-out, 35 images | 11,897,615 | round 1 was 12,264,112; HoloPress default 11,924,629 | saving of 366,497 bytes vs round 1; 27,014 bytes smaller than HoloPress default |
| Fresh held-out, 27 images | 13,340,512 | HoloPress site-zip default 13,862,302 | smaller by 521,790 bytes; 20 wins, 7 losses |

Fresh-set class totals against site-zip default:

| class | HoloPress Grok Version | HoloPress default | delta |
|---|---:|---:|---:|
| photo, 15 images | 6,204,886 | 6,433,284 | -228,398 |
| artwork, 4 images | 6,530,696 | 6,879,614 | -348,918 |
| screenshot, 3 images | 204,271 | 150,854 | +53,417 |
| alpha, 5 images | 400,659 | 398,550 | +2,109 |

Encode on the fresh set: 966 s vs 2,507 s for HoloPress default. Decode: 164 s vs 5.9 s. The notes say the symbol coder scans adaptive tables per pixel.

Remaining losses named in the notes: kodim02 (+8,082) and kodim03 (+10,138) on the tuning set; GIMP (+23,705) and LibreOffice Calc (+30,402) on screenshots; Tux, KSpread, and the alpha-compositing render on alpha. PNG dice and the Inkscape render win.

## Later rounds

Add a row here when a later round measures an idea. Keep the same columns: idea, measured gain or loss, verdict.

| idea | measured gain or loss | verdict |
|---|---|---|
| | | |
