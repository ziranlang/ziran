# Linux and Chromium GUI measurements

The [capture](gui.json) records eight native sessions and ten measured web visits per app. All 48 native sessions and 60 measured visits passed. The [checks](gui-inputs.json) record source digests on either side of packaging. The runner checked the actual native executables, configurations, providers, images and web files again after timing. Local directories in the capture are abbreviated as `$SDK` and `$WORK`.

At 22:38 local time, all 5,534 source hashes matched before and after packaging. The repository HEAD advanced during that interval. Once the packages were ready, edits resumed and 49 source paths changed. The measurement harness and all 152 launch files remained unchanged. The native app processes ran on CPU 31 in private Xvfb sessions. Headless Chromium ran without an explicit CPU restriction, with two additional warmup visits per app.

Six earlier attempts contributed no samples. The first had changing Three inputs and selected a hidden X11 helper window. The next two stopped on transient Wrangler files during packaging. The fourth stopped while reaping a Diary process. The last two detected changes in Practice or Breeze before timing. The current runner waits for a mapped window, reaps children before display cleanup and scrolls Diary one wheel detent per step on both platforms.

The native measurements use the packaged interpreter on Linux. Native frame intervals measure visible pixel changes and the web intervals measure animation callbacks. The two columns use different frame definitions. Compare each column to its own earlier observation. Shared host activity and changes to the apps, SDK and browser limit attribution. The [previous page data](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/gui-benchmarks.json) supplies complete pairs for Counter and Account forms only. A dash marks a missing paired baseline or undefined percentage.

The 51 rows include 17 with previous pairs. Linux values fell in 13 and rose in four. The two apps used more peak memory on Linux. Account forms also took longer to display the first frame and to respond to typing, even as click latency dropped from 159.537 to 6.715 ms. Web values fell in 15 rows, rose in one and were unchanged in one. Web first frame records the first animation callback, which can precede visible application content. The table rounds individual values after computing the percentage changes.

| App | Metric | Earlier Linux | Linux | Change | Earlier web | Web | Change |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| counter | First frame (ms) | 69.787 | 20.419 | -70.7% | 207.3 | 59.4 | -71.3% |
| counter | Frame p50 (ms) | 305.372 | 303.444 | -0.6% | 16.6 | 16.7 | +0.6% |
| counter | Frame p90 (ms) | 309.421 | 304.6 | -1.6% | 19.7 | 16.8 | -14.7% |
| counter | Frame p99 (ms) | 322.022 | 306.09 | -4.9% | 97.9 | 17.2 | -82.4% |
| counter | Click (ms) | 4.808 | 3.348 | -30.4% | 8 | 7.35 | -8.1% |
| counter | CPU per frame (ms) | 5 | 1.0714 | -78.6% | 6 | 1.6667 | -72.2% |
| counter | Peak RSS (KiB) | 131078 | 145500 | +11.0% | 367284 | 232612 | -36.7% |
| counter | Image (bytes) | 4492 | 2528 | -43.7% | 2612396 | 1500314 | -42.6% |
| account-forms | First frame (ms) | 62.045 | 70.698 | +13.9% | 824.6 | 22.75 | -97.2% |
| account-forms | Frame p50 (ms) | 145.11 | 103.704 | -28.5% | 16.7 | 16.7 | +0.0% |
| account-forms | Frame p90 (ms) | 310.203 | 309.785 | -0.1% | 20.2 | 16.8 | -16.8% |
| account-forms | Frame p99 (ms) | 573.681 | 516.07 | -10.0% | 111.5 | 18.1 | -83.8% |
| account-forms | Click (ms) | 159.537 | 6.715 | -95.8% | 32.6 | 15.65 | -52.0% |
| account-forms | Typing (ms) | 1.737 | 24.45 | +1,307.6% | 10.2 | 8 | -21.6% |
| account-forms | CPU per frame (ms) | 9.6154 | 2.0192 | -79.0% | 10.0595 | 4.127 | -59.0% |
| account-forms | Peak RSS (KiB) | 158370 | 179980 | +13.6% | 389856 | 239468 | -38.6% |
| account-forms | Image (bytes) | 258296 | 129892 | -49.7% | 2866248 | 1905132 | -33.5% |
| mui | First frame (ms) | — | 74.7 | — | — | 39.8 | — |
| mui | Frame p50 (ms) | — | 144.787 | — | — | 16.7 | — |
| mui | Frame p90 (ms) | — | 289.699 | — | — | 16.9 | — |
| mui | Frame p99 (ms) | — | 290.419 | — | — | 22.4 | — |
| mui | Click (ms) | — | 12.407 | — | — | 13.65 | — |
| mui | Scroll (ms) | — | 33.957 | — | — | 2.85 | — |
| mui | CPU per frame (ms) | — | 10.979 | — | — | 9.3023 | — |
| mui | Peak RSS (KiB) | — | 169900 | — | — | 236760 | — |
| mui | Image (bytes) | — | 140560 | — | — | 1776160 | — |
| diary | First frame (ms) | — | 241.135 | — | — | 34.65 | — |
| diary | Frame p50 (ms) | — | 111.89 | — | — | 16.7 | — |
| diary | Frame p90 (ms) | — | 112.554 | — | — | 16.9 | — |
| diary | Frame p99 (ms) | — | 149.855 | — | — | 19.1 | — |
| diary | Typing (ms) | — | 20.62 | — | — | 8 | — |
| diary | Scroll (ms) | — | 28.265 | — | — | 1.95 | — |
| diary | CPU per frame (ms) | — | 4.25 | — | — | 3.0998 | — |
| diary | Peak RSS (KiB) | — | 286412 | — | — | 350208 | — |
| diary | Image (bytes) | — | 5674376 | — | — | 13423812 | — |
| practice | First frame (ms) | — | 218.3 | — | — | 22.6 | — |
| practice | Frame p50 (ms) | — | 34.488 | — | — | 16.7 | — |
| practice | Frame p90 (ms) | — | 34.715 | — | — | 16.9 | — |
| practice | Frame p99 (ms) | — | 68.947 | — | — | 17.6 | — |
| practice | Scroll (ms) | — | 17.76 | — | — | 0.7 | — |
| practice | CPU per frame (ms) | — | 5.1129 | — | — | 29.4206 | — |
| practice | Peak RSS (KiB) | — | 254776 | — | — | 409268 | — |
| practice | Image (bytes) | — | 13544756 | — | — | 22032054 | — |
| breeze | First frame (ms) | — | 310.394 | — | — | 18.4 | — |
| breeze | Frame p50 (ms) | — | 56.288 | — | — | 16.7 | — |
| breeze | Frame p90 (ms) | — | 56.498 | — | — | 17.5 | — |
| breeze | Frame p99 (ms) | — | 56.549 | — | — | 22.4 | — |
| breeze | Scroll (ms) | — | 4.06 | — | — | 5.1 | — |
| breeze | CPU per frame (ms) | — | 19.6429 | — | — | 44.0625 | — |
| breeze | Peak RSS (KiB) | — | 300818 | — | — | 427628 | — |
| breeze | Image (bytes) | — | 22355512 | — | — | 33164489 | — |
