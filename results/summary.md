# HoloPress Grok Version benchmark summary

Measured sizes only. Every passing row is SHA-256 verified.

## held_out

Images: 35

| codec | bytes | encode s | decode s | hash fails |
|---|---:|---:|---:|---:|
| holopress-grok | 12264112 | 183.78 | 3.27 | 0 |
| holopress-grok-fast | 12382046 | 26.21 | 3.52 | 0 |
| holopress-fast | 12209936 | 53.11 | 6.13 | 0 |
| holopress-default | 11924629 | 1046.58 | 4.82 | 0 |
| webp-lossless | 12613596 | 201.64 | 3.13 | 0 |
| jxl-e9 | 11594751 | 46.91 | 1.94 | 0 |

HoloPress Grok Version vs holopress-default: 11 wins, 24 losses, 0 ties.
HoloPress Grok Version vs holopress-fast: 16 wins, 19 losses, 0 ties.
HoloPress Grok Version vs webp-lossless: 24 wins, 11 losses, 0 ties.
HoloPress Grok Version vs jxl-e9: 4 wins, 31 losses, 0 ties.

| image | class | holopress-grok | hp-default | hp-fast | webp | jxl | vs hp-default |
|---|---|---:|---:|---:|---:|---:|---|
| kodim07 | photo | 390592 | 356477 | 373048 | 418694 | 357118 | loss |
| kodim08 | photo | 528350 | 521506 | 530238 | 551482 | 501813 | loss |
| kodim09 | photo | 411654 | 376152 | 387960 | 436100 | 376612 | loss |
| kodim10 | photo | 421236 | 394730 | 404733 | 439954 | 384901 | loss |
| kodim11 | photo | 433969 | 418486 | 431431 | 448398 | 408293 | loss |
| kodim12 | photo | 386456 | 348546 | 362368 | 402374 | 352577 | loss |
| kodim13 | photo | 580839 | 577561 | 585849 | 597844 | 549317 | loss |
| kodim14 | photo | 487413 | 477333 | 495010 | 516406 | 456634 | loss |
| kodim15 | photo | 419705 | 387178 | 397514 | 430622 | 383123 | loss |
| kodim16 | photo | 401472 | 366400 | 383052 | 415552 | 364507 | loss |
| kodim17 | photo | 421120 | 404318 | 414200 | 445314 | 380325 | loss |
| kodim18 | photo | 538199 | 532055 | 542747 | 556960 | 513429 | loss |
| kodim19 | photo | 462388 | 447469 | 457614 | 482554 | 437795 | loss |
| kodim20 | photo | 367985 | 339169 | 349517 | 360166 | 325182 | loss |
| kodim21 | photo | 469876 | 438398 | 450781 | 490118 | 435943 | loss |
| kodim22 | photo | 503137 | 495950 | 503259 | 516406 | 468854 | loss |
| kodim23 | photo | 404106 | 384792 | 392551 | 424078 | 373399 | loss |
| kodim24 | photo | 478695 | 454567 | 464507 | 494106 | 435910 | loss |
| sipi-4.1.01 | sipi | 113086 | 110239 | 111575 | 106654 | 89682 | loss |
| sipi-4.1.05 | sipi | 102431 | 101276 | 102342 | 98366 | 98124 | loss |
| sipi-4.1.06 | sipi | 120496 | 117794 | 118270 | 116352 | 116635 | loss |
| sipi-4.1.07 | sipi | 57256 | 61626 | 67023 | 61306 | 53432 | win |
| sipi-4.1.08 | sipi | 65964 | 70259 | 74593 | 69748 | 61229 | win |
| sipi-4.2.03 | sipi | 588673 | 578058 | 580329 | 566700 | 571051 | loss |
| sipi-4.2.05 | sipi | 363930 | 364537 | 367711 | 362096 | 351580 | win |
| sipi-4.2.06 | sipi | 513238 | 514399 | 516947 | 502744 | 495137 | win |
| sipi-4.2.07 | sipi | 465250 | 470433 | 473847 | 462324 | 452418 | win |
| synth-gradient | gradient | 48954 | 53515 | 53515 | 72362 | 43390 | win |
| synth-photoish | photoish | 119015 | 136737 | 145275 | 144052 | 96620 | win |
| synth-flat | flat | 344 | 337 | 337 | 298 | 373 | loss |
| synth-noise | noise | 589848 | 589834 | 589834 | 589904 | 629507 | loss |
| synth-shader | shader | 87389 | 94190 | 94190 | 95906 | 91997 | win |
| synth-alpha-logo | alpha-logo | 439597 | 450853 | 467322 | 436546 | 468021 | win |
| synth-alpha-gradient | alpha-gradient | 49283 | 53676 | 53676 | 71738 | 43533 | win |
| synth-alpha-photo | alpha-photo | 432166 | 435779 | 466771 | 429372 | 426290 | win |

| class | holopress-grok | hp-default | hp-fast |
|---|---:|---:|---:|
| photo | 8107192 | 7721087 | 7926379 |
| sipi | 2390324 | 2388621 | 2412637 |
| gradient | 48954 | 53515 | 53515 |
| photoish | 119015 | 136737 | 145275 |
| flat | 344 | 337 | 337 |
| noise | 589848 | 589834 | 589834 |
| shader | 87389 | 94190 | 94190 |
| alpha-logo | 439597 | 450853 | 467322 |
| alpha-gradient | 49283 | 53676 | 53676 |
| alpha-photo | 432166 | 435779 | 466771 |

## development

Images: 14

| codec | bytes | encode s | decode s | hash fails |
|---|---:|---:|---:|---:|
| holopress-grok | 4451775 | 72.12 | 1.03 | 0 |
| holopress-grok-fast | 4524852 | 9.81 | 1.11 | 0 |
| holopress-fast | 4527814 | 20.32 | 1.92 | 0 |
| holopress-default | 4393182 | 398.53 | 1.65 | 0 |
| webp-lossless | 4668370 | 69.58 | 1.12 | 0 |
| jxl-e9 | 4308655 | 17.06 | 0.73 | 0 |

HoloPress Grok Version vs holopress-default: 7 wins, 7 losses, 0 ties.
HoloPress Grok Version vs holopress-fast: 7 wins, 7 losses, 0 ties.
HoloPress Grok Version vs webp-lossless: 11 wins, 3 losses, 0 ties.
HoloPress Grok Version vs jxl-e9: 3 wins, 11 losses, 0 ties.

| image | class | holopress-grok | hp-default | hp-fast | webp | jxl | vs hp-default |
|---|---|---:|---:|---:|---:|---:|---|
| kodim01 | photo | 485520 | 470123 | 484422 | 502542 | 454892 | loss |
| kodim02 | photo | 424010 | 402552 | 417767 | 452176 | 405505 | loss |
| kodim03 | photo | 358736 | 319029 | 332831 | 385708 | 328095 | loss |
| kodim04 | photo | 441510 | 423617 | 436101 | 457876 | 413980 | loss |
| kodim05 | photo | 522856 | 527399 | 534871 | 561774 | 485347 | win |
| kodim06 | photo | 449285 | 432992 | 448677 | 464888 | 419608 | loss |
| synth-gradient | gradient | 48965 | 53552 | 53552 | 72352 | 43457 | win |
| synth-photoish | photoish | 123644 | 141747 | 149144 | 148686 | 100022 | win |
| synth-flat | flat | 366 | 349 | 349 | 300 | 365 | loss |
| synth-noise | noise | 589848 | 589834 | 589834 | 589904 | 627528 | loss |
| synth-shader | shader | 87558 | 94399 | 94399 | 96032 | 91944 | win |
| synth-alpha-logo | alpha-logo | 439857 | 450695 | 467338 | 436552 | 468682 | win |
| synth-alpha-gradient | alpha-gradient | 49250 | 53776 | 53776 | 71706 | 43453 | win |
| synth-alpha-photo | alpha-photo | 430370 | 433118 | 464753 | 427874 | 425777 | win |

| class | holopress-grok | hp-default | hp-fast |
|---|---:|---:|---:|
| photo | 2681917 | 2575712 | 2654669 |
| gradient | 48965 | 53552 | 53552 |
| photoish | 123644 | 141747 | 149144 |
| flat | 366 | 349 | 349 |
| noise | 589848 | 589834 | 589834 |
| shader | 87558 | 94399 | 94399 |
| alpha-logo | 439857 | 450695 | 467338 |
| alpha-gradient | 49250 | 53776 | 53776 |
| alpha-photo | 430370 | 433118 | 464753 |

