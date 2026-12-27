# LÖVE 11.5 and ZX on Omega and the Moto e6 play, 27 December 2026

## Ninth round

ZX beat stock LÖVE in **72 of 72 workload medians** and 477 of 480 process pairs on Linux, Android and Win64 under Wine. The [full measurements and phase breakdown](round-nine.md) show 58 of 72 medians at or above 1.5× stock. Compared with round eight, 45 ZX times fell, 26 rose and one stayed the same.

| Target | Stock / ZX geometric mean | At least 1.5× | Narrowest win |
| --- | ---: | ---: | --- |
| [Linux](round-nine.md#linux) | 3.377× | 20/24 | Contact detection at 1.132× |
| [Moto e6 play](round-nine.md#android) | 5.077× | 17/24 | Scrolling at 1.070× |
| [Win64 under Wine](round-nine.md#win64-under-wine) | 4.131× | 21/24 | Image copying at 1.200× |

[Shovey with local SDK modules](shovey.md) reached 1.896× stock from launch to exit on Linux. The separate campaign took 92.31% longer than stock. The original locked provider could not launch with the current compiler. No app pins changed.

The separate [web run](web.md) won 21 of 24 against LÖVE.js. Rigid bodies, contact detection and SHA-256 were slower. Together the four targets won 93 of 96 workload comparisons.

## Eighth round

ZX had the lower median in **72 of 72 workload comparisons** in round eight. It won 471 of 480 individual process pairs. The [Win64 runs under Wine](#eighth-round-under-wine) on Linux satisfy the Windows verification requirement for Waozi apps.

| Target | Wins | Geometric mean stock / ZX | Without numeric loop | Without numeric loop or save and reload |
| --- | ---: | ---: | ---: | ---: |
| [Linux](#eighth-round-on-linux) | 24/24 | 3.382× | 2.967× | 2.585× |
| [Android](#eighth-round-on-android) | 24/24 | 4.853× | 3.731× | 3.779× |
| [Win64 under Wine](#eighth-round-under-wine) | 24/24 | 4.128× | 3.449× | 3.172× |

These ratios summarize individual workloads. [Shovey](../omega-20261226/shovey.md) measures a whole game separately. The [Linux history](#linux) covers the earlier regression after Lua execution moved between modules. These are local diagnostics on a shared host. The public page and application pins are unchanged.

All five accepted runs used the [same physics implementation](https://git.waozi.xyz/ziran/love/commit/858bc45cbf3e68e632dd027a9f03b466a3fe7642), compiler revision `61a264f`, ZX runtime `4bcbe4f` and LÖVE 11.5 game. The Lua and `.love` hashes matched throughout. Linux and Wine used byte-identical `.zx` images. The shared SDK had local edits. All 4,800 accepted timings passed result checks, and input hashes matched before and after each run.

The first Wine attempt failed the input check when `package.json` changed. Its timings are excluded. Across the accepted snapshots, 2,740 of 2,741 common files matched. I verified the two `package.json` hashes differed only by the [removal of five unrelated app checks](https://git.waozi.xyz/ziran/ziran/commit/460b1f2d05693db701926f10efce74d2db79e84d). The fresh Wine attempt ran with that manifest unchanged.

Times are medians in milliseconds. Each pair compares two processes with two warmups and five timed samples per workload each. The two change columns compare each player with its own [sixth round](#sixth-round) measurement, the previous round to cover all three platforms. All 72 ZX medians were below their 26 December values. The host load and compiler changed between rounds, so the results cannot isolate one change.

### Eighth round on Linux

[Run A](love-linux-8a.json) won 23 of 24. Entity updates took 0.060110 ms versus 0.058685 ms for stock and split the four pairs. Stock save and reload rose to 45.10 ms, then returned to 10.90 and 10.07 ms. I repeated the entire suite twice to check variability. [Run B](love-linux-8b.json) and [run C](love-linux-8c.json) each won all 24. All three runs are included with equal weight, pooling 60 samples per player and workload. All reported player and game hashes matched. Each [A](love-linux-8a-inputs.json), [B](love-linux-8b-inputs.json) and [C](love-linux-8c-inputs.json) receipt covers 2,741 files.

ZX won 283 of 288 pairs. Contact detection won 11 of 12 and took 8.67% less time than stock. Entity updates won 10 of 12 and took 8.00% less time. Eleven ZX medians rose against round six. Image copying rose most at +19.00%, with stock up 30.30%.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.001175 | 0.001140 | 0.078265 | 68.654× | 12/12 | -2.98% | +0.14% |
| Entity updates | 0.049000 | 0.053795 | 0.058475 | 1.087× | 10/12 | +9.79% | +3.20% |
| Draw order | 0.145525 | 0.149461 | 0.662990 | 4.436× | 12/12 | +2.70% | +4.99% |
| Dialogue assembly | 0.015710 | 0.017295 | 0.025850 | 1.495× | 12/12 | +10.09% | +7.11% |
| Camera transform | 0.030840 | 0.029145 | 0.190550 | 6.538× | 12/12 | -5.50% | +3.55% |
| Path sampling | 0.048590 | 0.046015 | 0.210105 | 4.566× | 12/12 | -5.30% | +4.25% |
| Rigid bodies | 0.497269 | 0.468886 | 0.778925 | 1.661× | 12/12 | -5.71% | +2.42% |
| Contact detection | 0.229749 | 0.209966 | 0.229905 | 1.095× | 11/12 | -8.61% | +1.17% |
| Event dispatch | 0.174739 | 0.164700 | 0.255960 | 1.554× | 12/12 | -5.74% | +0.26% |
| SHA-256 | 0.434129 | 0.413906 | 2.709920 | 6.547× | 12/12 | -4.66% | +0.35% |
| Base64 | 0.487439 | 0.462956 | 1.356025 | 2.929× | 12/12 | -5.02% | +0.98% |
| zlib compression | 0.346989 | 0.333125 | 1.217020 | 3.653× | 12/12 | -4.00% | -0.89% |
| lz4 compression | 0.039925 | 0.040331 | 0.066735 | 1.655× | 12/12 | +1.02% | +4.02% |
| Packet encoding | 0.058165 | 0.055250 | 0.216355 | 3.916× | 12/12 | -5.01% | -1.70% |
| Save and reload | 0.192774 | 0.182460 | 11.257790 | 61.700× | 12/12 | -5.35% | +10.92% |
| PCM samples | 0.006325 | 0.006260 | 0.016270 | 2.599× | 12/12 | -1.03% | +17.86% |
| Pixel shading | 0.057470 | 0.055865 | 0.219670 | 3.932× | 12/12 | -2.79% | +1.47% |
| Image copying | 0.171034 | 0.203531 | 0.257010 | 1.263× | 10/12 | +19.00% | +30.30% |
| PNG round trip | 0.064030 | 0.064450 | 0.284000 | 4.406× | 12/12 | +0.66% | +13.23% |
| Pixel callbacks | 0.024940 | 0.025320 | 0.069815 | 2.757× | 12/12 | +1.52% | +5.09% |
| Tiled geometry | 0.251754 | 0.261496 | 0.577475 | 2.208× | 12/12 | +3.87% | +8.99% |
| Sprite draws | 0.326409 | 0.345676 | 0.706200 | 2.043× | 12/12 | +5.90% | +20.94% |
| Sprite batch | 0.240859 | 0.246456 | 0.652550 | 2.648× | 12/12 | +2.32% | +5.45% |
| Scrolling scene | 1.412463 | 1.565424 | 3.590955 | 2.294× | 12/12 | +10.83% | +15.21% |

### Eighth round on Android

The [Moto e6 play run](love-android-8.json) won 93 of 96 pairs with [2,803 stable inputs](love-android-8-inputs.json). Scrolling took 44.114 ms per eight frames versus 45.566 ms for stock. ZX won three of four scrolling pairs and two of four image copying pairs. Twelve ZX medians rose, with the largest increase in dialogue assembly at +9.67%. Both temporary packages and their data were removed.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.004000 | 0.004192 | 8.622076 | 2056.565× | 4/4 | +4.81% | +0.30% |
| Entity updates | 0.572846 | 0.545385 | 5.725115 | 10.497× | 4/4 | -4.79% | -1.28% |
| Draw order | 0.786269 | 0.782038 | 4.271539 | 5.462× | 4/4 | -0.54% | -0.05% |
| Dialogue assembly | 0.171461 | 0.188038 | 0.571192 | 3.038× | 4/4 | +9.67% | -2.67% |
| Camera transform | 0.610346 | 0.605423 | 3.606577 | 5.957× | 4/4 | -0.81% | +1.29% |
| Path sampling | 1.210346 | 1.195231 | 7.667654 | 6.415× | 4/4 | -1.25% | +1.87% |
| Rigid bodies | 6.826538 | 6.954500 | 26.683115 | 3.837× | 4/4 | +1.87% | +0.46% |
| Contact detection | 3.098077 | 3.090961 | 7.560962 | 2.446× | 4/4 | -0.23% | +0.57% |
| Event dispatch | 2.376116 | 2.366500 | 8.500424 | 3.592× | 4/4 | -0.40% | +0.38% |
| SHA-256 | 18.306385 | 18.254923 | 21.834770 | 1.196× | 4/4 | -0.28% | -0.30% |
| Base64 | 5.982346 | 5.952308 | 25.136808 | 4.223× | 4/4 | -0.50% | +0.50% |
| zlib compression | 7.680693 | 7.701230 | 17.885077 | 2.322× | 4/4 | +0.27% | -1.14% |
| lz4 compression | 0.889038 | 0.881346 | 1.117924 | 1.268× | 4/4 | -0.87% | +5.01% |
| Packet encoding | 1.082116 | 1.085539 | 3.539923 | 3.261× | 4/4 | +0.32% | +1.33% |
| Save and reload | 6.487269 | 6.340808 | 17.853385 | 2.816× | 4/4 | -2.26% | -3.09% |
| PCM samples | 0.043154 | 0.045730 | 7.136615 | 156.058× | 4/4 | +5.97% | -0.06% |
| Pixel shading | 0.567576 | 0.554230 | 11.796500 | 21.284× | 4/4 | -2.35% | -1.73% |
| Image copying | 1.935269 | 1.995846 | 2.140231 | 1.072× | 2/4 | +3.13% | -2.51% |
| PNG round trip | 1.105038 | 1.120654 | 4.154269 | 3.707× | 4/4 | +1.41% | -0.11% |
| Pixel callbacks | 0.372269 | 0.391115 | 8.492731 | 21.714× | 4/4 | +5.06% | -0.67% |
| Tiled geometry | 4.805153 | 4.722923 | 5.078885 | 1.075× | 4/4 | -1.71% | -1.72% |
| Sprite draws | 4.999692 | 4.999692 | 5.991423 | 1.198× | 4/4 | +0.00% | +0.32% |
| Sprite batch | 4.633346 | 4.787192 | 5.803500 | 1.212× | 4/4 | +3.32% | -6.68% |
| Scrolling scene | 44.078615 | 44.114270 | 45.565731 | 1.033× | 3/4 | +0.08% | +0.59% |

### Eighth round under Wine

The [fresh Wine run](love-wine-8.json) won 95 of 96 pairs with [2,744 stable inputs](love-wine-8-inputs.json). Entity updates won three of four. Eighteen ZX medians rose and one was unchanged. Dialogue assembly rose most at +24.77%. Stock save and reload rose 210.03%, which increases the geometric mean. The summary also reports the result with that workload and the short numeric loop excluded.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.000300 | 0.000300 | 0.077200 | 257.332× | 4/4 | +0.00% | -1.97% |
| Entity updates | 0.052650 | 0.053500 | 0.058050 | 1.085× | 3/4 | +1.61% | -3.65% |
| Draw order | 0.149650 | 0.151350 | 0.382400 | 2.527× | 4/4 | +1.14% | -4.73% |
| Dialogue assembly | 0.016550 | 0.020650 | 0.030350 | 1.470× | 4/4 | +24.77% | +3.76% |
| Camera transform | 0.028450 | 0.028550 | 0.229550 | 8.040× | 4/4 | +0.35% | -3.08% |
| Path sampling | 0.052050 | 0.053250 | 0.454600 | 8.537× | 4/4 | +2.31% | -2.51% |
| Rigid bodies | 0.452800 | 0.462800 | 2.116750 | 4.574× | 4/4 | +2.21% | -2.41% |
| Contact detection | 0.205600 | 0.196250 | 0.583750 | 2.975× | 4/4 | -4.55% | -1.53% |
| Event dispatch | 0.150000 | 0.166150 | 0.468050 | 2.817× | 4/4 | +10.77% | -4.22% |
| SHA-256 | 0.419100 | 0.420400 | 2.781650 | 6.617× | 4/4 | +0.31% | -1.39% |
| Base64 | 0.484400 | 0.495750 | 1.721850 | 3.473× | 4/4 | +2.34% | -1.95% |
| zlib compression | 0.397650 | 0.404500 | 1.488850 | 3.681× | 4/4 | +1.72% | -2.30% |
| lz4 compression | 0.055000 | 0.054150 | 0.072350 | 1.336× | 4/4 | -1.55% | -2.03% |
| Packet encoding | 0.057400 | 0.057350 | 0.203200 | 3.543× | 4/4 | -0.09% | -5.44% |
| Save and reload | 1.621250 | 1.634350 | 35.732150 | 21.863× | 4/4 | +0.81% | +210.03% |
| PCM samples | 0.003050 | 0.003300 | 0.018750 | 5.682× | 4/4 | +8.20% | -0.27% |
| Pixel shading | 0.054200 | 0.058450 | 0.586400 | 10.033× | 4/4 | +7.84% | +0.15% |
| Image copying | 0.259700 | 0.253500 | 0.294100 | 1.160× | 4/4 | -2.39% | +0.77% |
| PNG round trip | 0.054950 | 0.054700 | 0.264350 | 4.833× | 4/4 | -0.46% | +0.94% |
| Pixel callbacks | 0.023000 | 0.023500 | 0.073300 | 3.119× | 4/4 | +2.17% | +3.09% |
| Tiled geometry | 0.263800 | 0.288700 | 0.581400 | 2.014× | 4/4 | +9.44% | -0.15% |
| Sprite draws | 0.271400 | 0.282100 | 0.697800 | 2.474× | 4/4 | +3.94% | -7.90% |
| Sprite batch | 0.259000 | 0.265400 | 0.663600 | 2.500× | 4/4 | +2.47% | +4.64% |
| Scrolling scene | 1.235200 | 1.416650 | 2.865900 | 2.023× | 4/4 | +14.69% | +17.28% |

## Seventh round on Linux

[Stationary collision bounds](https://git.waozi.xyz/ziran/love/commit/858bc45cbf3e68e632dd027a9f03b466a3fe7642) let an unchanged world keep its sorted fixture bounds while checking collisions and running filters and callbacks each tick. Removing an unrelated body now preserves the order of surviving contacts. The new regression game and 288 physics, dynamics and joint cases passed locally.

ZX won all 24 workloads in each of three consecutive runs and 287 of 288 individual workload pairs. Contact detection had been 1.10% slower than stock in [round six](#sixth-round-on-linux). Now it took **3.02% less time** and won all 12 pairs. The separate ZX and stock medians for that workload were 0.217780 and 0.221465 ms in [A](love-linux-7a.json), 0.207490 and 0.217905 ms in [B](love-linux-7b.json), and 0.217641 and 0.224660 ms in [C](love-linux-7c.json).

All 2,726 inputs matched within and across the three runs ([A](love-linux-7a-inputs.json), [B](love-linux-7b-inputs.json), [C](love-linux-7c-inputs.json)). The compiler, game, players and ZX image hashes in the reports matched. All 2,880 samples passed. The table pools 60 timed samples per runtime and workload, reports medians in milliseconds, and compares them with round six. Each pair compares medians of five. Shared host load and compiler changes between rounds limit attribution.

Nineteen ZX medians fell and five rose. Image copying had the largest increase at +5.89%, with stock up 17.36%. All ZX times were lower than on [26 December](../omega-20261226/love-linux.json). Compared with [16 December](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-linux.json), ZX still took longer for LZ4 (+60.72%), rigid bodies (+57.37%), the numeric loop (+50.00%) and contact detection (+3.71%). Those four all beat stock in the new runs. The [Linux history](#linux) explains the earlier change in loop execution.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.001175 | 0.001140 | 0.076710 | 67.290× | 12/12 | -2.98% | -1.85% |
| Entity updates | 0.049000 | 0.050530 | 0.057425 | 1.136× | 11/12 | +3.12% | +1.35% |
| Draw order | 0.145525 | 0.142190 | 0.637919 | 4.486× | 12/12 | -2.29% | +1.02% |
| Dialogue assembly | 0.015710 | 0.016130 | 0.023935 | 1.484× | 12/12 | +2.67% | -0.83% |
| Camera transform | 0.030840 | 0.028700 | 0.183745 | 6.402× | 12/12 | -6.94% | -0.15% |
| Path sampling | 0.048590 | 0.045970 | 0.199645 | 4.343× | 12/12 | -5.39% | -0.94% |
| Rigid bodies | 0.497269 | 0.475110 | 0.755050 | 1.589× | 12/12 | -4.46% | -0.72% |
| Contact detection | 0.229749 | 0.214690 | 0.221385 | 1.031× | 12/12 | -6.55% | -2.58% |
| Event dispatch | 0.174739 | 0.164280 | 0.249085 | 1.516× | 12/12 | -5.99% | -2.43% |
| SHA-256 | 0.434129 | 0.413980 | 2.658075 | 6.421× | 12/12 | -4.64% | -1.57% |
| Base64 | 0.487439 | 0.458026 | 1.324380 | 2.891× | 12/12 | -6.03% | -1.38% |
| zlib compression | 0.346989 | 0.331525 | 1.190375 | 3.591× | 12/12 | -4.46% | -3.06% |
| lz4 compression | 0.039925 | 0.039215 | 0.063320 | 1.615× | 12/12 | -1.78% | -1.30% |
| Packet encoding | 0.058165 | 0.054760 | 0.215745 | 3.940× | 12/12 | -5.85% | -1.98% |
| Save and reload | 0.192774 | 0.177951 | 9.994835 | 56.166× | 12/12 | -7.69% | -1.53% |
| PCM samples | 0.006325 | 0.006090 | 0.014025 | 2.303× | 12/12 | -3.72% | +1.59% |
| Pixel shading | 0.057470 | 0.055815 | 0.221460 | 3.968× | 12/12 | -2.88% | +2.30% |
| Image copying | 0.171034 | 0.181105 | 0.231480 | 1.278× | 12/12 | +5.89% | +17.36% |
| PNG round trip | 0.064030 | 0.061285 | 0.246705 | 4.026× | 12/12 | -4.29% | -1.64% |
| Pixel callbacks | 0.024940 | 0.024660 | 0.065730 | 2.665× | 12/12 | -1.12% | -1.06% |
| Tiled geometry | 0.251754 | 0.256215 | 0.483105 | 1.886× | 12/12 | +1.77% | -8.82% |
| Sprite draws | 0.326409 | 0.319950 | 0.607910 | 1.900× | 12/12 | -1.98% | +4.11% |
| Sprite batch | 0.240859 | 0.222215 | 0.631965 | 2.844× | 12/12 | -7.74% | +2.12% |
| Scrolling scene | 1.412463 | 1.444772 | 3.209530 | 2.221× | 12/12 | +2.29% | +2.97% |

## Sixth round

ZX won 71 of 72 comparisons in this round.

The runs used the same game, [LÖVE module](https://git.waozi.xyz/ziran/love/commit/11b368ac103d6b2cc45aa03a634acb76186afe3e), [Lua module](https://git.waozi.xyz/ziran/lua/commit/f97c0f603b2fc952716cf8784ff0b068faa0f057) and [ZX runtime](https://git.waozi.xyz/ziran/zx-runtime/commit/4bcbe4f9fec56f3d90877255fd2b67104da98415). The runtime can share a matching byte string after verifying both parts of a join in full. The scrolling game still checks all frame bytes. Other SDK changes and load on Omega limit attribution.

All 2,725 inputs common to the three snapshots matched. The game source and `.love` archive hashes matched across all three runs. The Linux and Wine `.zx` images matched too. Each target ran four alternating pairs, with two warmups and five timed samples per workload and runtime in each pair. All 2,880 samples passed. Each ZX median was below its 26 December baseline. No public page was updated.

Tables show milliseconds. A pair win means the ZX median for the pair was lower. The change columns compare each runtime with its own previous measurement on that target. Negative means faster.

### Sixth round on Linux

[Results](love-linux-6.json) and [2,725 stable inputs](love-linux-6-inputs.json). Compared with [round four](#linux-follow-up), ZX contact detection rose 3.62% while stock fell 2.51%. The gap changed from a 4.88% lead to a 2.51 microsecond loss. The other 23 workloads won every pair. Tiled geometry improved most at −22.60%. Rigid bodies rose most at +4.48%. Fifteen ZX medians rose and nine fell.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.001130 | 0.001175 | 0.078155 | 66.516× | 4/4 | +3.98% | -0.68% |
| Entity updates | 0.051415 | 0.049000 | 0.056660 | 1.156× | 4/4 | -4.70% | -15.10% |
| Draw order | 0.145450 | 0.145525 | 0.631500 | 4.339× | 4/4 | +0.05% | -5.72% |
| Dialogue assembly | 0.016630 | 0.015710 | 0.024135 | 1.536× | 4/4 | -5.53% | -3.38% |
| Camera transform | 0.030030 | 0.030840 | 0.184020 | 5.967× | 4/4 | +2.70% | -4.29% |
| Path sampling | 0.047915 | 0.048590 | 0.201540 | 4.148× | 4/4 | +1.41% | -4.08% |
| Rigid bodies | 0.475931 | 0.497269 | 0.760500 | 1.529× | 4/4 | +4.48% | -3.54% |
| Contact detection | 0.221726 | 0.229749 | 0.227240 | 0.989× | 2/4 | +3.62% | -2.51% |
| Event dispatch | 0.170535 | 0.174739 | 0.255290 | 1.461× | 4/4 | +2.47% | -3.92% |
| SHA-256 | 0.430821 | 0.434129 | 2.700450 | 6.220× | 4/4 | +0.77% | -2.93% |
| Base64 | 0.480651 | 0.487439 | 1.342885 | 2.755× | 4/4 | +1.41% | -6.92% |
| zlib compression | 0.334651 | 0.346989 | 1.228010 | 3.539× | 4/4 | +3.69% | -1.56% |
| lz4 compression | 0.040355 | 0.039925 | 0.064155 | 1.607× | 4/4 | -1.07% | -3.95% |
| Packet encoding | 0.056370 | 0.058165 | 0.220105 | 3.784× | 4/4 | +3.18% | -0.99% |
| Save and reload | 0.188131 | 0.192774 | 10.149650 | 52.650× | 4/4 | +2.47% | -7.67% |
| PCM samples | 0.006150 | 0.006325 | 0.013805 | 2.183× | 4/4 | +2.85% | +0.62% |
| Pixel shading | 0.056290 | 0.057470 | 0.216485 | 3.767× | 4/4 | +2.10% | -6.68% |
| Image copying | 0.206470 | 0.171034 | 0.197245 | 1.153× | 4/4 | -17.16% | -24.95% |
| PNG round trip | 0.065325 | 0.064030 | 0.250820 | 3.917× | 4/4 | -1.98% | -5.63% |
| Pixel callbacks | 0.025551 | 0.024940 | 0.066435 | 2.664× | 4/4 | -2.39% | -1.56% |
| Tiled geometry | 0.325260 | 0.251754 | 0.529865 | 2.105× | 4/4 | -22.60% | -9.91% |
| Sprite draws | 0.314706 | 0.326409 | 0.583915 | 1.789× | 4/4 | +3.72% | -10.50% |
| Sprite batch | 0.275295 | 0.240859 | 0.618820 | 2.569× | 4/4 | -12.51% | -12.19% |
| Scrolling scene | 1.707163 | 1.412463 | 3.116865 | 2.207× | 4/4 | -17.26% | -17.08% |

### Sixth round on Android

[Results](love-android-6.json) and [2,784 stable inputs](love-android-6-inputs.json). On the Moto e6 play, scrolling improved 6.16% from [round five](#fifth-round-on-android), winning three pairs and taking 2.69% less time than stock. The other 23 workloads won every pair. Thirteen ZX medians fell, ten rose and one was unchanged. The largest increase was entity updates at +11.62%. Both temporary packages were removed.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.004000 | 0.004000 | 8.596616 | 2149.138× | 4/4 | +0.00% | +0.33% |
| Entity updates | 0.513231 | 0.572846 | 5.799461 | 10.124× | 4/4 | +11.62% | +1.59% |
| Draw order | 0.782192 | 0.786269 | 4.273731 | 5.435× | 4/4 | +0.52% | -0.97% |
| Dialogue assembly | 0.168154 | 0.171461 | 0.586885 | 3.423× | 4/4 | +1.97% | +3.39% |
| Camera transform | 0.604923 | 0.610346 | 3.560692 | 5.834× | 4/4 | +0.90% | +0.89% |
| Path sampling | 1.204730 | 1.210346 | 7.526731 | 6.219× | 4/4 | +0.47% | +0.70% |
| Rigid bodies | 6.942924 | 6.826538 | 26.560423 | 3.891× | 4/4 | -1.68% | -0.26% |
| Contact detection | 3.163423 | 3.098077 | 7.518385 | 2.427× | 4/4 | -2.07% | -0.24% |
| Event dispatch | 2.350154 | 2.376116 | 8.468423 | 3.564× | 4/4 | +1.10% | +0.12% |
| SHA-256 | 18.467538 | 18.306385 | 21.900346 | 1.196× | 4/4 | -0.87% | -0.04% |
| Base64 | 6.028731 | 5.982346 | 25.010807 | 4.181× | 4/4 | -0.77% | -0.41% |
| zlib compression | 7.721847 | 7.680693 | 18.091884 | 2.356× | 4/4 | -0.53% | +1.15% |
| lz4 compression | 0.911307 | 0.889038 | 1.064615 | 1.197× | 4/4 | -2.44% | -4.42% |
| Packet encoding | 1.095154 | 1.082116 | 3.493500 | 3.228× | 4/4 | -1.19% | +0.38% |
| Save and reload | 6.428615 | 6.487269 | 18.422116 | 2.840× | 4/4 | +0.91% | +3.56% |
| PCM samples | 0.043539 | 0.043154 | 7.140769 | 165.474× | 4/4 | -0.88% | +0.03% |
| Pixel shading | 0.568307 | 0.567576 | 12.004615 | 21.151× | 4/4 | -0.13% | -0.78% |
| Image copying | 1.764270 | 1.935269 | 2.195423 | 1.134× | 4/4 | +9.69% | +1.79% |
| PNG round trip | 1.124731 | 1.105038 | 4.158846 | 3.764× | 4/4 | -1.75% | +0.44% |
| Pixel callbacks | 0.381577 | 0.372269 | 8.549616 | 22.966× | 4/4 | -2.44% | +0.10% |
| Tiled geometry | 4.772693 | 4.805153 | 5.167616 | 1.075× | 4/4 | +0.68% | +1.04% |
| Sprite draws | 4.985731 | 4.999692 | 5.972231 | 1.195× | 4/4 | +0.28% | +2.85% |
| Sprite batch | 4.879731 | 4.633346 | 6.219039 | 1.342× | 4/4 | -5.05% | +10.72% |
| Scrolling scene | 46.972922 | 44.078615 | 45.297346 | 1.028× | 3/4 | -6.16% | -1.60% |

### Sixth round under Wine

[Results](love-wine-6.json) and [2,728 stable inputs](love-wine-6-inputs.json). Compared with [round three](#win64-under-wine), contact detection improved 28.17% and scrolling improved 25.42%. Sprite batch rose most at +12.58%. Eight ZX medians fell, fifteen rose and one was unchanged. ZX won every pair in 22 workloads. Image copying split the pairs. Entity updates won three. Wine runs Windows binaries on Omega and cannot establish native Windows performance.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.000300 | 0.000300 | 0.078750 | 262.498× | 4/4 | +0.00% | +3.69% |
| Entity updates | 0.051150 | 0.052650 | 0.060250 | 1.144× | 3/4 | +2.93% | +4.97% |
| Draw order | 0.144900 | 0.149650 | 0.401400 | 2.682× | 4/4 | +3.28% | +5.59% |
| Dialogue assembly | 0.015150 | 0.016550 | 0.029250 | 1.767× | 4/4 | +9.24% | -0.17% |
| Camera transform | 0.027500 | 0.028450 | 0.236850 | 8.325× | 4/4 | +3.45% | +4.11% |
| Path sampling | 0.050150 | 0.052050 | 0.466300 | 8.959× | 4/4 | +3.79% | +2.98% |
| Rigid bodies | 0.500400 | 0.452800 | 2.168950 | 4.790× | 4/4 | -9.51% | +4.80% |
| Contact detection | 0.286250 | 0.205600 | 0.592850 | 2.884× | 4/4 | -28.17% | +4.90% |
| Event dispatch | 0.148000 | 0.150000 | 0.488650 | 3.258× | 4/4 | +1.35% | +4.33% |
| SHA-256 | 0.410700 | 0.419100 | 2.820950 | 6.731× | 4/4 | +2.05% | +5.13% |
| Base64 | 0.478850 | 0.484400 | 1.756150 | 3.625× | 4/4 | +1.16% | +4.33% |
| zlib compression | 0.374900 | 0.397650 | 1.523900 | 3.832× | 4/4 | +6.07% | +3.27% |
| lz4 compression | 0.052100 | 0.055000 | 0.073850 | 1.343× | 4/4 | +5.57% | +2.64% |
| Packet encoding | 0.054100 | 0.057400 | 0.214900 | 3.744× | 4/4 | +6.10% | +7.02% |
| Save and reload | 1.859800 | 1.621250 | 11.525550 | 7.109× | 4/4 | -12.83% | -64.80% |
| PCM samples | 0.002850 | 0.003050 | 0.018800 | 6.164× | 4/4 | +7.02% | +34.77% |
| Pixel shading | 0.054350 | 0.054200 | 0.585550 | 10.804× | 4/4 | -0.28% | +1.59% |
| Image copying | 0.241900 | 0.259700 | 0.291850 | 1.124× | 2/4 | +7.36% | +7.93% |
| PNG round trip | 0.056900 | 0.054950 | 0.261900 | 4.766× | 4/4 | -3.43% | +1.85% |
| Pixel callbacks | 0.022100 | 0.023000 | 0.071100 | 3.091× | 4/4 | +4.07% | +4.10% |
| Tiled geometry | 0.318800 | 0.263800 | 0.582300 | 2.207× | 4/4 | -17.25% | +6.70% |
| Sprite draws | 0.343000 | 0.271400 | 0.757650 | 2.792× | 4/4 | -20.87% | +27.07% |
| Sprite batch | 0.230050 | 0.259000 | 0.634150 | 2.448× | 4/4 | +12.58% | +6.12% |
| Scrolling scene | 1.656200 | 1.235200 | 2.443600 | 1.978× | 4/4 | -25.42% | +9.93% |

## Fifth round on Android

On the Moto e6 play, ZX won **23 of 24 workloads** and all four process pairs in 21 of them. [Whole-image pastes](https://git.waozi.xyz/ziran/love/commit/11b368ac103d6b2cc45aa03a634acb76186afe3e) share pixels until mutation or exposure through a pointer or view. [Lua string repetition](https://git.waozi.xyz/ziran/lua/commit/f97c0f603b2fc952716cf8784ff0b068faa0f057) handles numeric counts directly and retains one bounded repeated byte pattern. Other SDK changes and host load limit attribution.

Tiled geometry moved ahead of stock. Scrolling fell 12.27% to 46.973 ms for eight frames but remained **2.04% slower than stock** and won one pair. The game still compares every byte of each scrolling frame. Of the 24 ZX medians, 20 fell. Dialogue assembly, rigid bodies, contact detection and SHA-256 rose by 0.34–5.05%. All 24 stayed below the 26 December baseline. The median percentage change was −3.52% for ZX and −1.22% for stock.

The [960 checked samples](love-android-5.json) used the original game without instrumentation. All 2,742 [inputs](love-android-5-inputs.json) matched before and after. Both temporary packages were removed. Times below are in milliseconds. Both change columns compare with [round four](#android-follow-up). A pair win means ZX had the lower median of five samples in that pair.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.004115 | 0.004000 | 8.568154 | 2142.022× | 4/4 | -2.80% | -0.85% |
| Entity updates | 0.569193 | 0.513231 | 5.708769 | 11.123× | 4/4 | -9.83% | -0.04% |
| Draw order | 0.812539 | 0.782192 | 4.315615 | 5.517× | 4/4 | -3.73% | -0.19% |
| Dialogue assembly | 0.160077 | 0.168154 | 0.567615 | 3.376× | 4/4 | +5.05% | -3.23% |
| Camera transform | 0.630423 | 0.604923 | 3.529346 | 5.834× | 4/4 | -4.04% | -1.39% |
| Path sampling | 1.219039 | 1.204730 | 7.474423 | 6.204× | 4/4 | -1.17% | -5.42% |
| Rigid bodies | 6.861538 | 6.942924 | 26.628923 | 3.835× | 4/4 | +1.19% | -1.04% |
| Contact detection | 3.117116 | 3.163423 | 7.536654 | 2.382× | 4/4 | +1.49% | -1.89% |
| Event dispatch | 2.408423 | 2.350154 | 8.458154 | 3.599× | 4/4 | -2.42% | -0.88% |
| SHA-256 | 18.404346 | 18.467538 | 21.908731 | 1.186× | 4/4 | +0.34% | -1.05% |
| Base64 | 6.089923 | 6.028731 | 25.113884 | 4.166× | 4/4 | -1.00% | -0.37% |
| zlib compression | 7.939654 | 7.721847 | 17.886731 | 2.316× | 4/4 | -2.74% | -1.45% |
| lz4 compression | 0.925731 | 0.911307 | 1.113808 | 1.222× | 4/4 | -1.56% | -0.23% |
| Packet encoding | 1.116385 | 1.095154 | 3.480423 | 3.178× | 4/4 | -1.90% | -2.04% |
| Save and reload | 7.075923 | 6.428615 | 17.788769 | 2.767× | 4/4 | -9.15% | -11.25% |
| PCM samples | 0.048653 | 0.043539 | 7.138461 | 163.957× | 4/4 | -10.51% | +0.48% |
| Pixel shading | 0.593461 | 0.568307 | 12.098654 | 21.289× | 4/4 | -4.24% | +2.43% |
| Image copying | 2.051616 | 1.764270 | 2.156846 | 1.223× | 4/4 | -14.01% | -4.23% |
| PNG round trip | 1.216923 | 1.124731 | 4.140616 | 3.681× | 4/4 | -7.58% | -1.66% |
| Pixel callbacks | 0.394615 | 0.381577 | 8.541078 | 22.384× | 4/4 | -3.30% | -0.46% |
| Tiled geometry | 5.372962 | 4.772693 | 5.114577 | 1.072× | 3/4 | -11.17% | -3.96% |
| Sprite draws | 5.350192 | 4.985731 | 5.806539 | 1.165× | 3/4 | -6.81% | -4.13% |
| Sprite batch | 5.204269 | 4.879731 | 5.617115 | 1.151× | 4/4 | -6.24% | -4.66% |
| Scrolling scene | 53.539653 | 46.972922 | 46.033270 | 0.980× | 1/4 | -12.27% | -0.90% |

## Fourth round

This follow-up uses [direct circle bounds and translation](https://git.waozi.xyz/ziran/math/commit/176fc4408ca845712a25acb90edc974b742ddfe0) and [contiguous image transfers](https://git.waozi.xyz/ziran/love/commit/a6475187108e1366620646237ec2a2c1f07e1e81). It uses the same workload code and protocol as the [third round](#third-round-across-three-targets). In this section, both change columns compare with that round on the same platform. Times are in milliseconds. The input receipts also identify the original 26 December baselines.

### Linux follow-up

ZX won **24 of 24 workloads**. The geometric mean of stock time divided by ZX time was **3.331×**, or **2.919×** excluding the numeric loop. Contact detection took 4.88% less time than stock. It won three of four pairs, with its median falling 4.30% while stock rose 5.31%. The other 23 workloads won all four pairs each.

Compared with round three, 19 ZX medians and 21 stock medians rose. The median percentage changes were +3.46% and +4.18%, respectively. Scrolling was the largest ZX regression at +11.21%, with stock up 10.10%. Attribution is limited by shared host load and other SDK changes. All ZX medians stayed below the 26 December measurements.

All 960 [Linux samples](love-linux-4.json) were valid and all 2,673 [input hashes](love-linux-4-inputs.json) matched. The same managed command continued to Android, where `modules/host/tests/gatt/check.sh` changed during measurement. The Android guard rejected that run. No Android result from that command is included.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.001120 | 0.001130 | 0.078690 | 69.638× | +0.89% | +1.09% |
| Entity updates | 0.049085 | 0.051415 | 0.066740 | 1.298× | +4.75% | +12.14% |
| Draw order | 0.145051 | 0.145450 | 0.669785 | 4.605× | +0.28% | -1.60% |
| Dialogue assembly | 0.017480 | 0.016630 | 0.024980 | 1.502× | -4.86% | +0.93% |
| Camera transform | 0.029015 | 0.030030 | 0.192259 | 6.402× | +3.50% | -0.04% |
| Path sampling | 0.045890 | 0.047915 | 0.210120 | 4.385× | +4.41% | +2.90% |
| Rigid bodies | 0.493836 | 0.475931 | 0.788375 | 1.656× | -3.63% | +4.19% |
| Contact detection | 0.231691 | 0.221726 | 0.233100 | 1.051× | -4.30% | +5.31% |
| Event dispatch | 0.163621 | 0.170535 | 0.265695 | 1.558× | +4.23% | +6.99% |
| SHA-256 | 0.411981 | 0.430821 | 2.781930 | 6.457× | +4.57% | +4.18% |
| Base64 | 0.463267 | 0.480651 | 1.442650 | 3.001× | +3.75% | +7.99% |
| zlib compression | 0.326766 | 0.334651 | 1.247505 | 3.728× | +2.41% | +3.96% |
| lz4 compression | 0.039675 | 0.040355 | 0.066790 | 1.655× | +1.71% | +4.38% |
| Packet encoding | 0.055210 | 0.056370 | 0.222295 | 3.943× | +2.10% | +1.10% |
| Save and reload | 0.186265 | 0.188131 | 10.992455 | 58.430× | +1.00% | +14.58% |
| PCM samples | 0.006425 | 0.006150 | 0.013720 | 2.231× | -4.28% | -25.54% |
| Pixel shading | 0.054411 | 0.056290 | 0.231980 | 4.121× | +3.45% | +4.15% |
| Image copying | 0.194265 | 0.206470 | 0.262810 | 1.273× | +6.28% | +15.69% |
| PNG round trip | 0.061945 | 0.065325 | 0.265795 | 4.069× | +5.46% | +2.66% |
| Pixel callbacks | 0.024695 | 0.025551 | 0.067485 | 2.641× | +3.46% | +0.22% |
| Tiled geometry | 0.301411 | 0.325260 | 0.588125 | 1.808× | +7.91% | +13.80% |
| Sprite draws | 0.328931 | 0.314706 | 0.652425 | 2.073× | -4.32% | +6.53% |
| Sprite batch | 0.254201 | 0.275295 | 0.704695 | 2.560× | +8.30% | +14.61% |
| Scrolling scene | 1.535105 | 1.707163 | 3.758830 | 2.202× | +11.21% | +10.10% |

### Android follow-up

A clean retry on the Moto e6 play produced **22 of 24 wins** and a **4.745×** geometric mean speedup, or **3.641×** without the numeric loop. Scrolling took 15.27% longer than stock and lost all four pairs. Tiled geometry took 0.90% longer by the pooled median, though ZX won three pairs. Contact detection improved 6.43% over round three. The rendering results show no measured benefit from the full-width copy change in this run.

Fourteen ZX medians and 16 stock medians rose since round three. The median changes were +0.53% and +0.41%. Image copying rose the most on ZX (+16.86%) but still finished 8.90% ahead of stock. That test copies narrow tiles, so it does not use the new full-width transfer. All 24 ZX medians remained below the 26 December baseline.

The [960 samples](love-android-4.json) passed all result checks. The [2,720 input hashes](love-android-4-inputs.json) matched across the retry, which used a newer shared compiler than the Linux run. The benchmark packages and their private data were removed.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.004000 | 0.004115 | 8.641923 | 2099.899× | +2.88% | +0.41% |
| Entity updates | 0.589923 | 0.569193 | 5.711000 | 10.034× | -3.51% | -1.47% |
| Draw order | 0.826461 | 0.812539 | 4.323615 | 5.321× | -1.68% | +0.69% |
| Dialogue assembly | 0.153653 | 0.160077 | 0.586538 | 3.664× | +4.18% | +2.90% |
| Camera transform | 0.642384 | 0.630423 | 3.578962 | 5.677× | -1.86% | +0.22% |
| Path sampling | 1.230731 | 1.219039 | 7.902615 | 6.483× | -0.95% | +4.84% |
| Rigid bodies | 7.246539 | 6.861538 | 26.908423 | 3.922× | -5.31% | +0.16% |
| Contact detection | 3.331385 | 3.117116 | 7.682001 | 2.464× | -6.43% | +1.28% |
| Event dispatch | 2.376230 | 2.408423 | 8.533076 | 3.543× | +1.35% | +1.09% |
| SHA-256 | 18.257270 | 18.404346 | 22.140999 | 1.203× | +0.81% | -0.09% |
| Base64 | 5.955039 | 6.089923 | 25.207000 | 4.139× | +2.27% | -0.27% |
| zlib compression | 7.783577 | 7.939654 | 18.150500 | 2.286× | +2.01% | +0.40% |
| lz4 compression | 0.945423 | 0.925731 | 1.116346 | 1.206× | -2.08% | -0.05% |
| Packet encoding | 1.125423 | 1.116385 | 3.553000 | 3.183× | -0.80% | +2.31% |
| Save and reload | 6.375154 | 7.075923 | 20.043962 | 2.833× | +10.99% | +12.39% |
| PCM samples | 0.055192 | 0.048653 | 7.104615 | 146.025× | -11.85% | -0.60% |
| Pixel shading | 0.564654 | 0.593461 | 11.811115 | 19.902× | +5.10% | +0.14% |
| Image copying | 1.755693 | 2.051616 | 2.252000 | 1.098× | +16.86% | +4.64% |
| PNG round trip | 1.186692 | 1.216923 | 4.210539 | 3.460× | +2.55% | +0.89% |
| Pixel callbacks | 0.400577 | 0.394615 | 8.580269 | 21.743× | -1.49% | -0.12% |
| Tiled geometry | 5.108500 | 5.372962 | 5.325192 | 0.991× | +5.18% | +4.63% |
| Sprite draws | 5.347846 | 5.350192 | 6.056654 | 1.132× | +0.04% | -0.58% |
| Sprite batch | 5.191269 | 5.204269 | 5.891385 | 1.132× | +0.25% | -2.98% |
| Scrolling scene | 51.754385 | 53.539653 | 46.449077 | 0.868× | +3.45% | +1.39% |

### Where the Moto spent its time

A separate [instrumented run](../../love/README.md#phase-diagnostics) used the fourth-round image and Lua implementations. The players passed all 24 output checks in each process. All 2,728 [input hashes](love-android-phases-4-inputs.json) matched. The [raw timings](love-android-phases-4.json) contain 440 measured frames across both players. Both temporary packages were removed.

Each column gives the median time in milliseconds for one phase of one frame. There are 160 scrolling frames and 20 tiled frames per player. Readback includes any outstanding GPU work. Instrumentation adds clock reads, so the tables above remain the score.

| Phase | Scrolling stock | Scrolling ZX | Tiled stock | Tiled ZX |
| --- | ---: | ---: | ---: | ---: |
| Create canvas | 0.6711 | 0.5888 | 0.6354 | 0.7137 |
| Bind, clear and set color | 0.2934 | 0.0866 | 0.2783 | 0.0895 |
| Draw | 0.3811 | 0.2014 | 0.9305 | 0.4677 |
| Unbind | 0.2689 | 0.3175 | 0.2880 | 0.5473 |
| Allocate destination | 0.0871 | 0.0708 | 0.2105 | 0.0979 |
| Read canvas | 2.2827 | 2.3420 | 2.1253 | 2.4844 |
| Paste | 0.1379 | 0.2342 | 0.1423 | 0.3816 |
| Get byte string | 0.2359 | 0.3568 | 0.2169 | 0.2792 |
| Build expected row | 0.0180 | 0.1416 | — | — |
| Build expected frame | 0.8852 | 0.7597 | — | — |
| Compare all bytes | 0.0028 | 0.4668 | — | — |

For scrolling, comparing the 262,144-byte strings was the largest median disadvantage. The mean time across all timed phases per frame was 6.356 ms for ZX and 5.573 ms for stock. For tiles, ZX spent more time unbinding, reading and pasting than it saved on setup and drawing. Its mean was 5.155 ms versus 4.952 ms. These means use the sum for each individual frame. The tiled workload checks its fixed expected value outside those intervals.

## Third round across three targets

ZX won 69 of 72 workload comparisons. All 72 ZX medians fell against the corresponding [26 December suite](../omega-20261226/README.md). The table gives the geometric mean of the stock median divided by the ZX median, with equal weight per workload. A ratio above 1 favors ZX. The numeric loop reduces exact periodic arithmetic to a short calculation and takes as little as 0.3 µs on Wine. The last column excludes it to show how much it affects the result.

| Target | ZX wins | Wins in all four process pairs | Stock / ZX | Without numeric loop |
| --- | ---: | ---: | ---: | ---: |
| [Linux](love-linux-3.json) | 23/24 | 22/24 | 3.270× | 2.863× |
| [Android](love-android.json) | 22/24 | 21/24 | 4.720× | 3.617× |
| [Win64 under Wine](love-wine.json) | 24/24 | 23/24 | 3.936× | 3.284× |

The [Windows runner](../../love/README.md) used Wine. The [host inventory](../omega-20261226/inventory.md) explains why Alpha could not supply comparable builds. These are local diagnostics on a shared machine. The ratios describe the individual workloads and do not predict whole-game frame rates. See [Shovey](../omega-20261226/shovey.md) for a separate rendered launch-to-exit measurement.

The three runs were serial. Each used the same `main.lua` and `.love` archive. The Linux and Wine compiler and `.zx` hashes also match. The SDK had local changes. The clean LÖVE checkout was at `d08fee0`, Lua at `ea9fc45` and math at `94dda4d`. Source hashes matched at the start and end of each run. All 2,649 shared inputs also matched across the three builds. The [runner](../../love/README.md) alternates which player launches first across four pairs. Each process warms up twice and records five checked samples per task. All 2,880 timed samples were valid. Times below are medians of 20 observations in milliseconds. Both change columns compare with the same player and target in the 26 December suite. The guest engine string is a compatibility label. No execution counters or debugger were enabled during measurement.

### Linux

The [16 December run](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-linux.json) won 24 workloads, and the [26 December run](../omega-20261226/love-linux.json) won three. On 21 December, [Lua execution moved out of the runtime](https://git.waozi.xyz/ziran/zx-runtime/commit/b545973dcace099c624481ae5dce3426b9da5649) and [LÖVE moved Lua behavior into compatibility modules](https://git.waozi.xyz/ziran/love/commit/27a644989045c2c3860b55dd96c4501f99e8b2e0). Loops that could run in bulk were paying per-call dispatch and conversion costs. The [Lua frontend](https://git.waozi.xyz/ziran/ziran-compiler/commit/614c4bfab7cab6f5f33e6e55a14948075e3d3c8d) and [LÖVE bindings](https://git.waozi.xyz/ziran/love/commit/4cddf39ca6b9192f892971a35021faa18329d576) now recognize and validate those operations before batching them. The earlier and later captures cover multiple SDK changes and cannot isolate the effect of any single commit.

On the Ryzen 9 9950X with llvmpipe, entity updates beat stock in all four pairs after the change to validate a field at its previous slot first. Contact detection took 4.67% longer than stock and won one pair. Its ZX median fell from 0.254976 to 0.231691 ms after retaining validated fixture geometry and computing circle contacts directly. The stock median also fell. The [receipt](love-linux-3-inputs.json) covers 2,649 inputs.

Compared with the [second round](#linux-after-the-second-round), 14 ZX medians fell and ten rose. Increases were dialogue assembly 5.43%, draw order 4.83%, pixel callbacks 3.48%, PCM samples 2.07%, zlib 1.71%, rigid bodies 1.51%, save and reload 1.25%, Base64 1.22%, SHA-256 0.30% and event dispatch 0.26%. The number of wins increased while the geometric mean fell. Input and load differences limit attribution.

| Workload | Earlier ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 7.622956 | 0.001120 | 0.077840 | 69.500× | -99.985% | -5.03% |
| Entity updates | 10.643141 | 0.049085 | 0.059515 | 1.212× | -99.539% | -2.63% |
| Draw order | 3.475142 | 0.145051 | 0.680665 | 4.693× | -95.826% | -2.69% |
| Dialogue assembly | 2.302853 | 0.017480 | 0.024750 | 1.416× | -99.241% | -17.36% |
| Camera transform | 17.119237 | 0.029015 | 0.192340 | 6.629× | -99.831% | -1.96% |
| Path sampling | 14.377527 | 0.045890 | 0.204200 | 4.450× | -99.681% | -3.09% |
| Rigid bodies | 0.530691 | 0.493836 | 0.756690 | 1.532× | -6.945% | -6.84% |
| Contact detection | 0.288506 | 0.231691 | 0.221345 | 0.955× | -19.693% | -6.76% |
| Event dispatch | 6.245711 | 0.163621 | 0.248330 | 1.518× | -97.380% | -6.98% |
| SHA-256 | 2.646479 | 0.411981 | 2.670290 | 6.482× | -84.433% | -6.16% |
| Base64 | 3.115646 | 0.463267 | 1.335895 | 2.884× | -85.131% | -5.18% |
| zlib compression | 1.759701 | 0.326766 | 1.199945 | 3.672× | -81.431% | -6.20% |
| lz4 compression | 1.282214 | 0.039675 | 0.063990 | 1.613× | -96.906% | -5.26% |
| Packet encoding | 6.963438 | 0.055210 | 0.219870 | 3.982× | -99.207% | -4.39% |
| Save and reload | 1.210099 | 0.186265 | 9.594034 | 51.507× | -84.607% | -4.04% |
| PCM samples | 23.353222 | 0.006425 | 0.018425 | 2.868× | -99.972% | -1.05% |
| Pixel shading | 34.740426 | 0.054411 | 0.222740 | 4.094× | -99.843% | -1.81% |
| Image copying | 1.480800 | 0.194265 | 0.227160 | 1.169× | -86.881% | -9.19% |
| PNG round trip | 4.025443 | 0.061945 | 0.258920 | 4.180× | -98.461% | -1.95% |
| Pixel callbacks | 61.897770 | 0.024695 | 0.067335 | 2.727× | -99.960% | -2.29% |
| Tiled geometry | 1.736596 | 0.301411 | 0.516805 | 1.715× | -82.644% | -13.68% |
| Sprite draws | 1.675580 | 0.328931 | 0.612420 | 1.862× | -80.369% | -10.62% |
| Sprite batch | 2.026747 | 0.254201 | 0.614865 | 2.419× | -87.458% | -13.93% |
| Scrolling scene | 5.429707 | 1.535105 | 3.414085 | 2.224× | -71.728% | -5.19% |

### Android

The USB Moto e6 play ran Android 9, ARMv7, with PowerVR Rogue GE8320 graphics. Scrolling took 12.97% longer than stock and lost every pair. It includes eight full canvas readbacks and byte comparisons. Tiled geometry took 0.37% longer, with two wins each. Both temporary packages were removed. The [receipt](love-android-inputs.json) covers 2,696 inputs.

| Workload | Earlier ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 10.640885 | 0.004000 | 8.606654 | 2151.647× | -99.962% | -0.35% |
| Entity updates | 42.194423 | 0.589923 | 5.796269 | 9.825× | -98.602% | -0.77% |
| Draw order | 9.612231 | 0.826461 | 4.293924 | 5.196× | -91.402% | -0.02% |
| Dialogue assembly | 16.568885 | 0.153653 | 0.569999 | 3.710× | -99.073% | +1.51% |
| Camera transform | 251.853346 | 0.642384 | 3.571192 | 5.559× | -99.745% | -0.02% |
| Path sampling | 201.894922 | 1.230731 | 7.537999 | 6.125× | -99.390% | -0.76% |
| Rigid bodies | 7.740000 | 7.246539 | 26.865116 | 3.707× | -6.375% | -0.57% |
| Contact detection | 4.006500 | 3.331385 | 7.584962 | 2.277× | -16.851% | -1.19% |
| Event dispatch | 71.239731 | 2.376230 | 8.440731 | 3.552× | -96.664% | -0.90% |
| SHA-256 | 47.653770 | 18.257270 | 22.161653 | 1.214× | -61.688% | +1.03% |
| Base64 | 41.555730 | 5.955039 | 25.274923 | 4.244× | -85.670% | +0.85% |
| zlib compression | 24.043385 | 7.783577 | 18.077423 | 2.323× | -67.627% | +0.27% |
| lz4 compression | 16.598346 | 0.945423 | 1.116923 | 1.181× | -94.304% | +1.87% |
| Packet encoding | 73.674539 | 1.125423 | 3.472885 | 3.086× | -98.472% | -0.04% |
| Save and reload | 22.497577 | 6.375154 | 17.834461 | 2.797× | -71.663% | +0.80% |
| PCM samples | 312.638115 | 0.055192 | 7.147731 | 129.507× | -99.982% | +0.88% |
| Pixel shading | 480.914462 | 0.564654 | 11.794538 | 20.888× | -99.883% | -0.12% |
| Image copying | 7.278384 | 1.755693 | 2.152231 | 1.226× | -75.878% | +0.88% |
| PNG round trip | 10.785808 | 1.186692 | 4.173385 | 3.517× | -88.998% | +1.05% |
| Pixel callbacks | 980.185962 | 0.400577 | 8.590770 | 21.446× | -99.959% | +0.48% |
| Tiled geometry | 18.184846 | 5.108500 | 5.089577 | 0.996× | -71.908% | +5.20% |
| Sprite draws | 18.768307 | 5.347846 | 6.092270 | 1.139× | -71.506% | +7.60% |
| Sprite batch | 24.996577 | 5.191269 | 6.072115 | 1.170× | -79.232% | +8.26% |
| Scrolling scene | 90.682423 | 51.754385 | 45.813384 | 0.885× | -42.928% | +6.03% |

### Win64 under Wine

Both Win64 players ran under Wine 10.0 on the Linux host with llvmpipe. Image copying won three pairs. Every other task won all four. The [receipt](love-wine-inputs.json) covers 2,652 inputs including the Shovey toolchain resolver and manifests.

| Workload | Earlier ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.890150 | 0.000300 | 0.075950 | 253.165× | -99.966% | -4.47% |
| Entity updates | 2.484300 | 0.051150 | 0.057400 | 1.122× | -97.941% | -15.77% |
| Draw order | 0.676050 | 0.144900 | 0.380150 | 2.624× | -78.567% | -4.59% |
| Dialogue assembly | 1.586350 | 0.015150 | 0.029300 | 1.934× | -99.045% | -1.18% |
| Camera transform | 18.145750 | 0.027500 | 0.227500 | 8.273× | -99.848% | -3.93% |
| Path sampling | 14.943700 | 0.050150 | 0.452800 | 9.029× | -99.664% | -7.05% |
| Rigid bodies | 0.571100 | 0.500400 | 2.069550 | 4.136× | -12.380% | -4.35% |
| Contact detection | 0.381000 | 0.286250 | 0.565150 | 1.974× | -24.869% | -3.78% |
| Event dispatch | 5.301850 | 0.148000 | 0.468350 | 3.165× | -97.209% | -1.09% |
| SHA-256 | 3.174000 | 0.410700 | 2.683300 | 6.533× | -87.060% | -4.33% |
| Base64 | 3.629950 | 0.478850 | 1.683250 | 3.515× | -86.808% | -3.66% |
| zlib compression | 1.824250 | 0.374900 | 1.475600 | 3.936× | -79.449% | -5.75% |
| lz4 compression | 1.440950 | 0.052100 | 0.071950 | 1.381× | -96.384% | -3.75% |
| Packet encoding | 5.423750 | 0.054100 | 0.200800 | 3.712× | -99.003% | -4.22% |
| Save and reload | 4.070150 | 1.859800 | 32.741750 | 17.605× | -54.306% | -67.77% |
| PCM samples | 24.986050 | 0.002850 | 0.013950 | 4.895× | -99.989% | -5.42% |
| Pixel shading | 36.250150 | 0.054350 | 0.576400 | 10.605× | -99.850% | -0.73% |
| Image copying | 0.539000 | 0.241900 | 0.270400 | 1.118× | -55.121% | -11.84% |
| PNG round trip | 0.596300 | 0.056900 | 0.257150 | 4.519× | -90.458% | -1.68% |
| Pixel callbacks | 74.385250 | 0.022100 | 0.068300 | 3.090× | -99.970% | -17.01% |
| Tiled geometry | 1.183550 | 0.318800 | 0.545750 | 1.712× | -73.064% | -10.69% |
| Sprite draws | 1.299600 | 0.343000 | 0.596250 | 1.738× | -73.607% | -17.53% |
| Sprite batch | 1.719450 | 0.230050 | 0.597600 | 2.598× | -86.621% | -8.96% |
| Scrolling scene | 3.919250 | 1.656200 | 2.222850 | 1.342× | -57.742% | -30.58% |

## Linux after the second round

ZX won **22 of 24 workloads**. The geometric mean of stock time divided by ZX time was **3.383×**, or **2.963×** without the numeric loop. All 24 ZX medians improved against 26 December. The [first round](#linux-after-the-first-round) used the same runner and machine. Compared with that round, 22 ZX medians improved. Tiled geometry rose 3.18% and sprite draws rose 7.48%. Both still beat stock.

Contact detection took 7.61% longer than stock and lost in every process pair. Entity updates took 0.74% longer by the pooled median, a gap of 0.000460 ms. ZX won three of four individual pairs on that task, so the small difference is sensitive to the aggregation. Sprite batching, image copying, scrolling, PCM samples and dialogue assembly all moved ahead of stock.

The [raw results](love-linux-2.json) contain 960 valid samples. All 2,620 input hashes in the [receipt](love-linux-2-inputs.json) matched across the run. The SDK had local changes. The LÖVE module was clean at `4cddf39`. The compiler included `614c4bf`, Lua was at `ed2170f` and math at `80ecef8`. Separate debugger runs of the two test games reached the native code for scrolling draws, captured sprite batches, image pastes and repeated samples. No debugger was attached for timings. The method and units are the same as below. Both change columns use 26 December as their baseline.

| Workload | Earlier ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 7.622956 | 0.001125 | 0.079795 | 70.926× | -99.985% | -2.64% |
| Entity updates | 10.643141 | 0.062590 | 0.062130 | 0.993× | -99.412% | +1.64% |
| Draw order | 3.475142 | 0.138366 | 0.687855 | 4.971× | -96.018% | -1.66% |
| Dialogue assembly | 2.302853 | 0.016580 | 0.027640 | 1.667× | -99.280% | -7.71% |
| Camera transform | 17.119237 | 0.029310 | 0.196840 | 6.716× | -99.829% | +0.33% |
| Path sampling | 14.377527 | 0.045930 | 0.216250 | 4.708× | -99.681% | +2.63% |
| Rigid bodies | 0.530691 | 0.486511 | 0.802780 | 1.650× | -8.325% | -1.17% |
| Contact detection | 0.288506 | 0.254976 | 0.236950 | 0.929× | -11.622% | -0.19% |
| Event dispatch | 6.245711 | 0.163201 | 0.265920 | 1.629× | -97.387% | -0.39% |
| SHA-256 | 2.646479 | 0.410756 | 2.756470 | 6.711× | -84.479% | -3.13% |
| Base64 | 3.115646 | 0.457676 | 1.381405 | 3.018× | -85.310% | -1.95% |
| zlib compression | 1.759701 | 0.321286 | 1.265895 | 3.940× | -81.742% | -1.05% |
| lz4 compression | 1.282214 | 0.039855 | 0.067205 | 1.686× | -96.892% | -0.50% |
| Packet encoding | 6.963438 | 0.056115 | 0.229645 | 4.092× | -99.194% | -0.14% |
| Save and reload | 1.210099 | 0.183970 | 9.837265 | 53.472× | -84.797% | -1.61% |
| PCM samples | 23.353222 | 0.006295 | 0.018380 | 2.920× | -99.973% | -1.29% |
| Pixel shading | 34.740426 | 0.056240 | 0.286575 | 5.096× | -99.838% | +26.33% |
| Image copying | 1.480800 | 0.197300 | 0.277920 | 1.409× | -86.676% | +11.10% |
| PNG round trip | 4.025443 | 0.063150 | 0.260810 | 4.130× | -98.431% | -1.24% |
| Pixel callbacks | 61.897770 | 0.023865 | 0.069115 | 2.896× | -99.961% | +0.30% |
| Tiled geometry | 1.736596 | 0.361021 | 0.532910 | 1.476× | -79.211% | -10.99% |
| Sprite draws | 1.675580 | 0.341826 | 0.637095 | 1.864× | -79.600% | -7.02% |
| Sprite batch | 2.026747 | 0.262686 | 0.626930 | 2.387× | -87.039% | -12.24% |
| Scrolling scene | 5.429707 | 1.637440 | 3.692330 | 2.255× | -69.843% | +2.54% |

## Linux after the first round

ZX beat stock LÖVE with LuaJIT on **17 of 24 workloads**, up from [3 of 24 on the same machine](../omega-20261226/README.md#linux-löve). The geometric mean of the 24 stock-to-ZX median time ratios was **2.267×**. Removing the unusually short numeric loop gives 1.960×. The ratio describes these individual tasks. The [rendered Shovey test](../omega-20261226/shovey.md) measures a separate game from launch to exit.

Entity updates took 8.52× as long as stock, sprite batches 3.24×, image copying 1.86× and scrolling 1.56×. PCM samples, dialogue assembly and contact detection took 22–25% longer. Compared with the previous ZX run, 23 medians fell. Rigid bodies rose by 0.000391 ms (0.074%) and still beat stock. Small differences may reflect run-to-run variation.

The [raw results](love-linux.json) include all 960 timed samples. The [input receipt](love-linux-inputs.json) covers 2,611 files. Their path and content hashes matched before and after. The shared SDK had local changes. The host was an AMD Ryzen 9 9950X running Linux x86-64 with Mesa llvmpipe on a private display. Both players ran the same unchanged `main.lua`. The ZX player ran the compiled portable image. The engine string in that image is a compatibility label. This run did not count interpreted or native entries.

The [runner](../../love/README.md) starts four alternating pairs of fresh processes. Each player warms up twice per task and records five timed calls in each pair. All result checks passed. Each time below is the median of 20 samples in milliseconds. Ratios above 1 favor ZX. The two percentage columns compare each player with its own [26 December samples](../omega-20261226/love-linux.json) using [compare_workloads.py](../../compare_workloads.py). The input digest is SHA-256 of the sorted path-to-hash map encoded by Python `json.dumps(files, sort_keys=True, separators=(',', ':'))` in UTF-8.

| Workload | Earlier ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 7.622956 | 0.001225 | 0.078685 | 64.234× | -99.984% | -4.00% |
| Entity updates | 10.643141 | 0.504407 | 0.059230 | 0.117× | -95.261% | -3.10% |
| Draw order | 3.475142 | 0.142555 | 0.662725 | 4.649× | -95.898% | -5.25% |
| Dialogue assembly | 2.302853 | 0.032146 | 0.026370 | 0.820× | -98.604% | -11.95% |
| Camera transform | 17.119237 | 0.030270 | 0.190990 | 6.310× | -99.823% | -2.65% |
| Path sampling | 14.377527 | 0.048320 | 0.202990 | 4.201× | -99.664% | -3.67% |
| Rigid bodies | 0.530691 | 0.531082 | 0.780840 | 1.470× | +0.074% | -3.87% |
| Contact detection | 0.288506 | 0.281396 | 0.231230 | 0.822× | -2.464% | -2.60% |
| Event dispatch | 6.245711 | 0.168646 | 0.257655 | 1.528× | -97.300% | -3.48% |
| SHA-256 | 2.646479 | 0.430066 | 2.828740 | 6.577× | -83.750% | -0.59% |
| Base64 | 3.115646 | 0.477912 | 1.350645 | 2.826× | -84.661% | -4.13% |
| zlib compression | 1.759701 | 0.341122 | 1.266690 | 3.713× | -80.615% | -0.99% |
| lz4 compression | 1.282214 | 0.041185 | 0.066960 | 1.626× | -96.788% | -0.86% |
| Packet encoding | 6.963438 | 0.058785 | 0.216830 | 3.689× | -99.156% | -5.72% |
| Save and reload | 1.210099 | 0.189850 | 10.922320 | 57.531× | -84.311% | +9.24% |
| PCM samples | 23.353222 | 0.017485 | 0.013995 | 0.800× | -99.925% | -24.84% |
| Pixel shading | 34.740426 | 0.057501 | 0.229655 | 3.994× | -99.834% | +1.24% |
| Image copying | 1.480800 | 0.451482 | 0.242570 | 0.537× | -69.511% | -3.03% |
| PNG round trip | 4.025443 | 0.065790 | 0.251810 | 3.827× | -98.366% | -4.64% |
| Pixel callbacks | 61.897770 | 0.026885 | 0.066330 | 2.467× | -99.957% | -3.74% |
| Tiled geometry | 1.736596 | 0.349881 | 0.531035 | 1.518× | -79.852% | -11.30% |
| Sprite draws | 1.675580 | 0.318041 | 0.663200 | 2.085× | -81.019% | -3.21% |
| Sprite batch | 2.026747 | 1.967682 | 0.607075 | 0.309× | -2.914% | -15.02% |
| Scrolling scene | 5.429707 | 5.329550 | 3.406040 | 0.639× | -1.845% | -5.41% |
