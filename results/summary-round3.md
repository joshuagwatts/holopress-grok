# HoloPress Grok Version round 3 benchmark

Every passing row was encoded, decoded, and SHA-256 checked against the exact RGBA8 input.
Compressed size includes the full decoder input.

Codec freeze: `627e58b582dd886b6c7654e0ec7d7e42ee270a74`.
Public HoloPress main: `9251b3028bec3a6ad797acff380a0bfbde7f9725`.
Site zip sha256: `33af6c56290993b11e344d3592e745f2c77e0901c1c5d03b161a496be65bc7f2`.
Unmerged PR #1: `3d04616b241541e02b19d91e5c57fc79621005bb`.
JPEG XL encoder: `/tmp/jxl/tools/cjxl` 0.13.0 with `-d 0 -e 9`.
WebP encoder: `cwebp -lossless -z 9 -exact`.

The codec was frozen at `627e58b` before the round-3 held-out images were encoded. The notes commit after that freeze does not change the codec. The fresh set was not used for tuning.

merge5 was built from public main `9251b30` with the lab command `gcc -O3 -march=native -o hp6merge5 holopress6.c -l:libzstd.so.1 -lm -lpthread`. The build succeeded. Tiers used `HP_MERGE5=1 HP_TIER=archive|fast|edit`.

Unmerged PR #1 was built from `3d04616` with `cc -O3 -o holopress6 src/holopress6.c -lm -l:libzstd.so.1`. The build succeeded. It is labeled unmerged.

Site zip default and fast sizes on the round-2 set reproduced the published round-2 totals exactly: 13,862,302 and 14,048,358. JPEG XL on that set also reproduced 13,281,178.

## Headline

On the fresh 27-image set, HoloPress Grok Version totals 15,728,768 bytes. That is 110,489 bytes smaller than JPEG XL e9 at 15,839,257, and 320,126 bytes smaller than the HoloPress site-zip default at 16,048,894. It is 272,318 bytes larger than merge5 archive at 15,456,450, and 194,620 bytes larger than merge5 fast at 15,534,148.

Against JPEG XL the fresh set is 10 wins and 17 losses. The total is smaller because the wins include the larger artwork and screenshot files. Against the site-zip default the fresh set is 12 wins and 15 losses. The 15 losses are 8 photos, all 4 screenshots, and 3 alpha icons. The photo and artwork totals are still smaller than the site zip.

On the round-2 27-image set, the frozen round-3 codec totals 13,315,056 bytes, 25,456 bytes smaller than the round-2 codec total of 13,340,512. JPEG XL is still smaller, by 33,878 bytes. The site-zip default is larger, by 547,246 bytes. Wins against the site zip are 21, losses 6.

On the round-1 set, the frozen round-3 codec totals 11,884,397 bytes, 40,232 bytes smaller than the site-zip default at 11,924,629. JPEG XL is smaller, at 11,594,751. Kodak kodim07–kodim24 still total 7,739,696, which is 18,609 bytes larger than the site-zip default at 7,721,087.

That 35-image round-1 total includes the 8 development synthetics, which were used for tuning. On the 27 round-1 images that were not tuning images, kodim07–kodim24 and the round-1 SIPI images, HoloPress Grok Version totals 10,121,747 bytes. The site-zip default totals 10,109,708. HoloPress Grok Version is 12,039 bytes larger on that subset, with 15 wins and 12 losses. JPEG XL totals 9,795,020 and wins all 27 of those images.

Decode is still much slower than HoloPress and JPEG XL. Fresh-set decode is 212.36 s against 6.42 s for the site-zip default and 2.84 s for JPEG XL. Fresh-set encode is 3,824.86 s against 2,485.29 s for the site-zip default.

## Fresh round-3 held-out set

Images: 27

| codec | bytes | encode s | decode s | hash fails |
|---|---:|---:|---:|---:|
| HoloPress Grok Version | 15,728,768 | 3824.86 | 212.36 | 0 |
| HoloPress Grok Version fast | 15,804,555 | 355.18 | 192.51 | 0 |
| HoloPress site zip fast | 16,170,741 | 115.94 | 5.90 | 0 |
| HoloPress site zip default | 16,048,894 | 2485.29 | 6.42 | 0 |
| HoloPress merge5 fast | 15,534,148 | 205.13 | 8.01 | 0 |
| HoloPress merge5 archive | 15,456,450 | 960.74 | 6.59 | 0 |
| HoloPress merge5 edit | 16,631,137 | 22.06 | 4.27 | 0 |
| HoloPress PR #1 fast, unmerged | 16,170,737 | 142.28 | 5.93 | 0 |
| HoloPress PR #1 default, unmerged | 16,009,285 | 2696.24 | 6.90 | 0 |
| WebP lossless exact | 16,990,434 | 194.12 | 4.55 | 0 |
| JPEG XL -d 0 -e 9 | 15,839,257 | 35.27 | 2.84 | 0 |

Against HoloPress Grok Version fast: 25 wins, 0 losses, 2 ties. HoloPress Grok Version minus that codec: -75,787 bytes.
Against HoloPress site zip fast: 16 wins, 11 losses, 0 ties. HoloPress Grok Version minus that codec: -441,973 bytes.
Against HoloPress site zip default: 12 wins, 15 losses, 0 ties. HoloPress Grok Version minus that codec: -320,126 bytes.
Against HoloPress merge5 fast: 10 wins, 17 losses, 0 ties. HoloPress Grok Version minus that codec: +194,620 bytes.
Against HoloPress merge5 archive: 8 wins, 19 losses, 0 ties. HoloPress Grok Version minus that codec: +272,318 bytes.
Against HoloPress merge5 edit: 25 wins, 2 losses, 0 ties. HoloPress Grok Version minus that codec: -902,369 bytes.
Against HoloPress PR #1 fast, unmerged: 16 wins, 11 losses, 0 ties. HoloPress Grok Version minus that codec: -441,969 bytes.
Against HoloPress PR #1 default, unmerged: 11 wins, 16 losses, 0 ties. HoloPress Grok Version minus that codec: -280,517 bytes.
Against WebP lossless exact: 12 wins, 15 losses, 0 ties. HoloPress Grok Version minus that codec: -1,261,666 bytes.
Against JPEG XL -d 0 -e 9: 10 wins, 17 losses, 0 ties. HoloPress Grok Version minus that codec: -110,489 bytes.

| class | images | HoloPress Grok Version | site zip default | JPEG XL |
|---|---:|---:|---:|---:|
| photo | 14 | 8,753,216 | 8,950,386 | 8,543,188 |
| artwork | 4 | 5,741,953 | 6,059,065 | 5,953,555 |
| screenshot | 4 | 806,136 | 620,575 | 931,416 |
| alpha | 5 | 427,463 | 418,868 | 411,098 |

Against the site-zip default, photo is 6 wins and 8 losses, artwork is 4 wins, screenshot is 4 losses, and alpha is 2 wins and 3 losses. Against JPEG XL, photo is 2 wins and 12 losses, artwork is 2 wins and 2 losses, screenshot is 4 wins, and alpha is 2 wins and 3 losses. Photo is still 210,028 bytes larger than JPEG XL. Artwork is 211,602 bytes smaller than JPEG XL. Screenshot is 125,280 bytes smaller than JPEG XL and 185,561 bytes larger than the site-zip default.

| image | class | Grok Version | site default | merge5 archive | JPEG XL | WebP |
|---|---|---:|---:|---:|---:|---:|
| sipi-2.1.01 | photo | 517,777 | 513,587 | 486,909 | 496,880 | 494,644 |
| sipi-2.1.02 | photo | 542,634 | 535,116 | 510,840 | 521,504 | 515,686 |
| sipi-2.1.04 | photo | 504,849 | 501,342 | 449,209 | 473,961 | 460,592 |
| sipi-2.1.05 | photo | 474,364 | 469,476 | 448,868 | 454,205 | 460,846 |
| sipi-2.1.07 | photo | 463,370 | 452,105 | 419,006 | 439,530 | 429,260 |
| sipi-2.1.09 | photo | 445,483 | 441,607 | 420,860 | 432,309 | 427,154 |
| sipi-2.1.11 | photo | 470,340 | 463,935 | 446,851 | 452,052 | 458,874 |
| sipi-house | photo | 404,380 | 404,282 | 391,952 | 382,596 | 394,902 |
| sipi-5.2.10 | photo | 127,534 | 144,938 | 126,188 | 111,996 | 117,242 |
| sipi-5.3.02 | photo | 684,671 | 690,483 | 676,585 | 710,564 | 701,896 |
| sipi-7.1.03 | photo | 144,356 | 147,952 | 138,346 | 125,750 | 130,222 |
| grandcanyon | photo | 2,120,691 | 2,237,861 | 2,177,707 | 2,125,837 | 2,483,414 |
| niagara | photo | 1,159,458 | 1,236,050 | 1,181,722 | 1,150,721 | 1,378,538 |
| aurora | photo | 693,309 | 711,652 | 677,566 | 665,283 | 741,894 |
| pearl | artwork | 1,755,468 | 1,848,699 | 1,809,543 | 1,971,900 | 1,968,658 |
| nightwatch | artwork | 907,971 | 957,329 | 910,372 | 900,464 | 1,070,696 |
| venus | artwork | 1,320,279 | 1,391,467 | 1,335,766 | 1,318,095 | 1,475,048 |
| gothic | artwork | 1,758,235 | 1,861,570 | 1,791,981 | 1,763,096 | 2,105,462 |
| draw401 | screenshot | 28,980 | 24,506 | 25,695 | 39,967 | 26,044 |
| draw64 | screenshot | 144,673 | 102,769 | 104,500 | 196,638 | 113,380 |
| lodraw | screenshot | 435,125 | 315,901 | 321,642 | 475,535 | 364,108 |
| draw712 | screenshot | 197,358 | 177,399 | 186,461 | 219,276 | 210,358 |
| wikipedia | alpha | 144,681 | 146,420 | 145,413 | 155,651 | 168,384 |
| firefox | alpha | 144,313 | 145,977 | 145,222 | 118,437 | 154,554 |
| kchart | alpha | 12,129 | 11,579 | 11,579 | 10,905 | 11,188 |
| kwrite | alpha | 16,410 | 16,191 | 16,191 | 14,336 | 15,584 |
| gnome-graphics | alpha | 109,930 | 98,701 | 99,476 | 111,769 | 111,806 |

## Round-2 27-image set, scored again

Images: 27

| codec | bytes | encode s | decode s | hash fails |
|---|---:|---:|---:|---:|
| HoloPress Grok Version | 13,315,056 | 2649.16 | 194.60 | 0 |
| HoloPress Grok Version fast | 13,373,647 | 312.96 | 157.93 | 0 |
| HoloPress site zip fast | 14,048,358 | 108.34 | 4.73 | 0 |
| HoloPress site zip default | 13,862,302 | 2522.60 | 6.71 | 0 |
| HoloPress merge5 fast | 13,311,459 | 183.53 | 6.38 | 0 |
| HoloPress merge5 archive | 13,260,949 | 988.70 | 6.07 | 0 |
| HoloPress merge5 edit | 14,218,946 | 20.86 | 3.78 | 0 |
| HoloPress PR #1 fast, unmerged | 14,045,051 | 130.65 | 4.56 | 0 |
| HoloPress PR #1 default, unmerged | 13,776,803 | 2766.51 | 6.81 | 0 |
| WebP lossless exact | 14,768,568 | 186.38 | 3.98 | 0 |
| JPEG XL -d 0 -e 9 | 13,281,178 | 27.95 | 2.55 | 0 |

Against HoloPress Grok Version fast: 24 wins, 0 losses, 3 ties. HoloPress Grok Version minus that codec: -58,591 bytes.
Against HoloPress site zip fast: 25 wins, 2 losses, 0 ties. HoloPress Grok Version minus that codec: -733,302 bytes.
Against HoloPress site zip default: 21 wins, 6 losses, 0 ties. HoloPress Grok Version minus that codec: -547,246 bytes.
Against HoloPress merge5 fast: 14 wins, 13 losses, 0 ties. HoloPress Grok Version minus that codec: +3,597 bytes.
Against HoloPress merge5 archive: 12 wins, 15 losses, 0 ties. HoloPress Grok Version minus that codec: +54,107 bytes.
Against HoloPress merge5 edit: 25 wins, 2 losses, 0 ties. HoloPress Grok Version minus that codec: -903,890 bytes.
Against HoloPress PR #1 fast, unmerged: 24 wins, 3 losses, 0 ties. HoloPress Grok Version minus that codec: -729,995 bytes.
Against HoloPress PR #1 default, unmerged: 18 wins, 9 losses, 0 ties. HoloPress Grok Version minus that codec: -461,747 bytes.
Against WebP lossless exact: 19 wins, 8 losses, 0 ties. HoloPress Grok Version minus that codec: -1,453,512 bytes.
Against JPEG XL -d 0 -e 9: 9 wins, 18 losses, 0 ties. HoloPress Grok Version minus that codec: +33,878 bytes.

| class | images | HoloPress Grok Version | site zip default | JPEG XL |
|---|---:|---:|---:|---:|
| photo | 15 | 6,196,934 | 6,433,284 | 6,085,601 |
| artwork | 4 | 6,526,531 | 6,879,614 | 6,560,591 |
| screenshot | 3 | 203,169 | 150,854 | 269,588 |
| alpha | 5 | 388,422 | 398,550 | 365,398 |

| image | class | Grok Version | site default | merge5 archive | JPEG XL | WebP |
|---|---|---:|---:|---:|---:|---:|
| sipi-4.1.02 | photo | 94,695 | 96,704 | 93,654 | 85,211 | 95,072 |
| sipi-4.1.03 | photo | 77,733 | 79,144 | 75,028 | 75,622 | 75,710 |
| sipi-4.1.04 | photo | 92,695 | 92,317 | 89,637 | 83,092 | 88,734 |
| sipi-4.2.01 | photo | 343,135 | 350,572 | 334,032 | 331,189 | 336,284 |
| sipi-5.2.08 | photo | 139,122 | 140,105 | 140,105 | 136,917 | 140,656 |
| sipi-5.2.09 | photo | 159,767 | 160,681 | 155,353 | 152,857 | 166,284 |
| sipi-5.3.01 | photo | 602,515 | 608,569 | 596,718 | 606,750 | 612,744 |
| sipi-7.1.01 | photo | 144,989 | 146,682 | 145,778 | 128,861 | 136,964 |
| sipi-7.1.02 | photo | 74,967 | 81,420 | 77,256 | 66,192 | 75,294 |
| goldengate | photo | 988,638 | 1,046,595 | 992,498 | 972,583 | 1,130,640 |
| apollo17 | photo | 426,865 | 452,167 | 431,270 | 428,960 | 489,984 |
| earthrise | photo | 424,628 | 451,799 | 432,499 | 440,108 | 540,450 |
| hubble | photo | 1,165,138 | 1,203,950 | 1,220,342 | 1,151,469 | 1,438,256 |
| apple | photo | 953,065 | 1,017,242 | 951,858 | 922,543 | 1,051,126 |
| bluemarble | photo | 508,982 | 505,337 | 495,024 | 503,247 | 515,500 |
| greatwave | artwork | 1,255,212 | 1,339,787 | 1,250,260 | 1,264,911 | 1,422,432 |
| starry | artwork | 2,024,283 | 2,114,628 | 1,946,574 | 2,022,659 | 2,196,738 |
| monalisa | artwork | 2,739,942 | 2,883,971 | 2,784,592 | 2,769,077 | 3,094,714 |
| portrait | artwork | 507,094 | 541,228 | 512,073 | 503,944 | 582,560 |
| gimp | screenshot | 84,470 | 61,867 | 62,947 | 91,891 | 68,166 |
| libreoffice-calc | screenshot | 113,755 | 83,353 | 85,384 | 171,363 | 93,240 |
| pngout | screenshot | 4,944 | 5,634 | 5,634 | 6,334 | 4,690 |
| png-dice | alpha | 155,577 | 163,900 | 149,443 | 131,331 | 159,166 |
| tux | alpha | 11,383 | 11,639 | 10,302 | 9,431 | 11,052 |
| kspread | alpha | 8,222 | 7,990 | 7,990 | 7,623 | 8,924 |
| inkscape | alpha | 166,567 | 170,036 | 166,684 | 159,690 | 185,624 |
| alpha-compositing | alpha | 46,673 | 44,985 | 48,014 | 57,323 | 47,564 |

## Round-1 set, scored again

Images: 35

| codec | bytes | encode s | decode s | hash fails |
|---|---:|---:|---:|---:|
| HoloPress Grok Version | 11,884,397 | 1238.95 | 82.57 | 0 |
| HoloPress Grok Version fast | 11,967,413 | 167.75 | 76.64 | 0 |
| HoloPress site zip fast | 12,209,936 | 56.85 | 7.53 | 0 |
| HoloPress site zip default | 11,924,629 | 1090.78 | 5.87 | 0 |
| HoloPress merge5 fast | 11,805,018 | 161.98 | 5.50 | 0 |
| HoloPress merge5 archive | 11,705,975 | 1345.34 | 4.21 | 0 |
| HoloPress merge5 edit | 12,856,054 | 10.91 | 2.74 | 0 |
| HoloPress PR #1 fast, unmerged | 12,209,853 | 67.86 | 7.10 | 0 |
| HoloPress PR #1 default, unmerged | 11,776,728 | 1194.37 | 6.63 | 0 |
| WebP lossless exact | 12,613,596 | 203.01 | 3.14 | 0 |
| JPEG XL -d 0 -e 9 | 11,594,751 | 49.30 | 2.11 | 0 |

Against HoloPress Grok Version fast: 32 wins, 0 losses, 3 ties. HoloPress Grok Version minus that codec: -83,016 bytes.
Against HoloPress site zip fast: 31 wins, 4 losses, 0 ties. HoloPress Grok Version minus that codec: -325,539 bytes.
Against HoloPress site zip default: 22 wins, 13 losses, 0 ties. HoloPress Grok Version minus that codec: -40,232 bytes.
Against HoloPress merge5 fast: 17 wins, 18 losses, 0 ties. HoloPress Grok Version minus that codec: +79,379 bytes.
Against HoloPress merge5 archive: 10 wins, 25 losses, 0 ties. HoloPress Grok Version minus that codec: +178,422 bytes.
Against HoloPress merge5 edit: 33 wins, 2 losses, 0 ties. HoloPress Grok Version minus that codec: -971,657 bytes.
Against HoloPress PR #1 fast, unmerged: 31 wins, 4 losses, 0 ties. HoloPress Grok Version minus that codec: -325,456 bytes.
Against HoloPress PR #1 default, unmerged: 17 wins, 18 losses, 0 ties. HoloPress Grok Version minus that codec: +107,669 bytes.
Against WebP lossless exact: 26 wins, 9 losses, 0 ties. HoloPress Grok Version minus that codec: -729,199 bytes.
Against JPEG XL -d 0 -e 9: 4 wins, 31 losses, 0 ties. HoloPress Grok Version minus that codec: +289,646 bytes.

| class | images | HoloPress Grok Version | site zip default | JPEG XL |
|---|---:|---:|---:|---:|
| photo | 18 | 7,739,696 | 7,721,087 | 7,505,732 |
| sipi | 9 | 2,382,051 | 2,388,621 | 2,289,288 |
| gradient | 1 | 48,609 | 53,515 | 43,390 |
| photoish | 1 | 119,015 | 136,737 | 96,620 |
| flat | 1 | 263 | 337 | 373 |
| noise | 1 | 589,848 | 589,834 | 629,507 |
| shader | 1 | 87,389 | 94,190 | 91,997 |
| alpha-logo | 1 | 439,270 | 450,853 | 468,021 |
| alpha-gradient | 1 | 48,685 | 53,676 | 43,533 |
| alpha-photo | 1 | 429,571 | 435,779 | 426,290 |

| image | class | Grok Version | site default | merge5 archive | JPEG XL | WebP |
|---|---|---:|---:|---:|---:|---:|
| kodim07 | photo | 363,852 | 356,477 | 356,477 | 357,118 | 418,694 |
| kodim08 | photo | 516,386 | 521,506 | 521,506 | 501,813 | 551,482 |
| kodim09 | photo | 388,183 | 376,152 | 376,152 | 376,612 | 436,100 |
| kodim10 | photo | 396,417 | 394,730 | 394,730 | 384,901 | 439,954 |
| kodim11 | photo | 418,855 | 418,486 | 418,486 | 408,293 | 448,398 |
| kodim12 | photo | 360,390 | 348,546 | 348,546 | 352,577 | 402,374 |
| kodim13 | photo | 572,165 | 577,561 | 558,505 | 549,317 | 597,844 |
| kodim14 | photo | 464,332 | 477,333 | 471,339 | 456,634 | 516,406 |
| kodim15 | photo | 392,589 | 387,178 | 387,178 | 383,123 | 430,622 |
| kodim16 | photo | 373,052 | 366,400 | 366,400 | 364,507 | 415,552 |
| kodim17 | photo | 394,871 | 404,318 | 404,318 | 380,325 | 445,314 |
| kodim18 | photo | 530,831 | 532,055 | 516,097 | 513,429 | 556,960 |
| kodim19 | photo | 444,350 | 447,469 | 446,193 | 437,795 | 482,554 |
| kodim20 | photo | 346,356 | 339,169 | 337,440 | 325,182 | 360,166 |
| kodim21 | photo | 447,332 | 438,398 | 438,398 | 435,943 | 490,118 |
| kodim22 | photo | 493,580 | 495,950 | 477,950 | 468,854 | 516,406 |
| kodim23 | photo | 380,468 | 384,792 | 384,792 | 373,399 | 424,078 |
| kodim24 | photo | 455,687 | 454,567 | 454,567 | 435,910 | 494,106 |
| sipi-4.1.01 | sipi | 108,960 | 110,239 | 106,778 | 89,682 | 106,654 |
| sipi-4.1.05 | sipi | 100,790 | 101,276 | 98,673 | 98,124 | 98,366 |
| sipi-4.1.06 | sipi | 118,644 | 117,794 | 114,180 | 116,635 | 116,352 |
| sipi-4.1.07 | sipi | 57,256 | 61,626 | 58,990 | 53,432 | 61,306 |
| sipi-4.1.08 | sipi | 65,964 | 70,259 | 66,067 | 61,229 | 69,748 |
| sipi-4.2.03 | sipi | 588,673 | 578,058 | 565,563 | 571,051 | 566,700 |
| sipi-4.2.05 | sipi | 363,276 | 364,537 | 349,787 | 351,580 | 362,096 |
| sipi-4.2.06 | sipi | 513,238 | 514,399 | 482,955 | 495,137 | 502,744 |
| sipi-4.2.07 | sipi | 465,250 | 470,433 | 451,162 | 452,418 | 462,324 |
| synth-gradient | gradient | 48,609 | 53,515 | 43,002 | 43,390 | 72,362 |
| synth-photoish | photoish | 119,015 | 136,737 | 114,291 | 96,620 | 144,052 |
| synth-flat | flat | 263 | 337 | 300 | 373 | 298 |
| synth-noise | noise | 589,848 | 589,834 | 589,834 | 629,507 | 589,904 |
| synth-shader | shader | 87,389 | 94,190 | 77,342 | 91,997 | 95,906 |
| synth-alpha-logo | alpha-logo | 439,270 | 450,853 | 450,853 | 468,021 | 436,546 |
| synth-alpha-gradient | alpha-gradient | 48,685 | 53,676 | 41,345 | 43,533 | 71,738 |
| synth-alpha-photo | alpha-photo | 429,571 | 435,779 | 435,779 | 426,290 | 429,372 |

