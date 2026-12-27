# LÖVE 11.5 and ZX, ninth round on 27 December 2026

The Linux, Moto and Win64 under Wine runs put ZX ahead in **72 of 72 medians** and **477 of 480 pairs**. The 1.5× target is met in 58 of 72 comparisons, up from 57. Against [round eight](README.md#eighth-round), ZX took less time in 45 comparisons, more in 26 and the same time in one. Host load, the compiler and multiple modules changed between rounds. The numbers cannot attribute a shift to one patch.

| Target | ZX wins | At least 1.5× | Geometric mean stock / ZX | Excluding numeric loop | Also excluding save and reload |
| --- | ---: | ---: | ---: | ---: | ---: |
| Linux | 24/24 | 20/24 | 3.377× | 2.965× | 2.562× |
| Android | 24/24 | 17/24 | 5.077× | 3.905× | 3.969× |
| Win64 under Wine | 24/24 | 21/24 | 4.131× | 3.447× | 3.229× |

All 4,800 timed samples passed the game checks. The three Linux runs contribute equally, with 60 values per player and workload. Android and Wine each have 20. Each pair starts two fresh processes, alternating who starts first. A win compares the two five-sample medians after two warmups. Columns show milliseconds and changes from each player's own previous median. A negative percentage means less time. The numeric loop and save test have large ratios, so the table also shows means without them. These ratios do not predict whole-game performance.

## Linux

[Run A](love-linux-9a.json), [B](love-linux-9b.json) and [C](love-linux-9c.json) won 286 of 288 pairs. ZX lost entity updates in A pair 2 (0.062210 ms vs 0.058760 ms) and image copying in C pair 1 (0.202230 ms vs 0.190700 ms). Its largest median regression was camera transform at +4.25%. Event dispatch slipped below 1.5× as ZX time rose 2.58% and stock fell 1.41%. Dialogue assembly reached 1.785×, up from 1.495×.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.001140 | 0.001160 | 0.078590 | 67.750× | 12/12 | +1.75% | +0.42% |
| Entity updates | 0.053795 | 0.050875 | 0.059380 | 1.167× | 11/12 | -5.43% | +1.55% |
| Draw order | 0.149461 | 0.145825 | 0.660235 | 4.528× | 12/12 | -2.43% | -0.42% |
| Dialogue assembly | 0.017295 | 0.014050 | 0.025085 | 1.785× | 12/12 | -18.76% | -2.96% |
| Camera transform | 0.029145 | 0.030385 | 0.185570 | 6.107× | 12/12 | +4.25% | -2.61% |
| Path sampling | 0.046015 | 0.047935 | 0.203705 | 4.250× | 12/12 | +4.17% | -3.05% |
| Rigid bodies | 0.468886 | 0.488185 | 0.764525 | 1.566× | 12/12 | +4.12% | -1.85% |
| Contact detection | 0.209966 | 0.200835 | 0.227250 | 1.132× | 12/12 | -4.35% | -1.15% |
| Event dispatch | 0.164700 | 0.168955 | 0.252345 | 1.494× | 12/12 | +2.58% | -1.41% |
| SHA-256 | 0.413906 | 0.429910 | 2.706865 | 6.296× | 12/12 | +3.87% | -0.11% |
| Base64 | 0.462956 | 0.478264 | 1.341810 | 2.806× | 12/12 | +3.31% | -1.05% |
| zlib compression | 0.333125 | 0.344870 | 1.204735 | 3.493× | 12/12 | +3.53% | -1.01% |
| lz4 compression | 0.040331 | 0.038540 | 0.063865 | 1.657× | 12/12 | -4.44% | -4.30% |
| Packet encoding | 0.055250 | 0.055695 | 0.218990 | 3.932× | 12/12 | +0.81% | +1.22% |
| Save and reload | 0.182460 | 0.186040 | 13.655334 | 73.400× | 12/12 | +1.96% | +21.30% |
| PCM samples | 0.006260 | 0.006300 | 0.015065 | 2.391× | 12/12 | +0.64% | -7.41% |
| Pixel shading | 0.055865 | 0.056680 | 0.219830 | 3.878× | 12/12 | +1.46% | +0.07% |
| Image copying | 0.203531 | 0.194065 | 0.227470 | 1.172× | 11/12 | -4.65% | -11.49% |
| PNG round trip | 0.064450 | 0.062170 | 0.252975 | 4.069× | 12/12 | -3.54% | -10.92% |
| Pixel callbacks | 0.025320 | 0.025300 | 0.067450 | 2.666× | 12/12 | -0.08% | -3.39% |
| Tiled geometry | 0.261496 | 0.260635 | 0.574630 | 2.205× | 12/12 | -0.33% | -0.49% |
| Sprite draws | 0.345676 | 0.342930 | 0.682565 | 1.990× | 12/12 | -0.79% | -3.35% |
| Sprite batch | 0.246456 | 0.231605 | 0.703830 | 3.039× | 12/12 | -6.03% | +7.86% |
| Scrolling scene | 1.565424 | 1.447645 | 3.446200 | 2.381× | 12/12 | -7.52% | -4.03% |

## Android

The [Moto e6 play](love-android-9.json) won 95 of 96 pairs. Scrolling lost pair 1 at 41.343 ms versus 40.996 ms for eight frames. Image copying, SHA-256 and dialogue assembly improved by 17.46%, 15.02% and 27.47% respectively. Draw order had the largest increase at 4.73%. Both temporary packages and their saved data were removed.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.004192 | 0.004038 | 8.598769 | 2129.226× | 4/4 | -3.67% | -0.27% |
| Entity updates | 0.545385 | 0.493384 | 5.690653 | 11.534× | 4/4 | -9.53% | -0.60% |
| Draw order | 0.782038 | 0.818999 | 4.337077 | 5.296× | 4/4 | +4.73% | +1.53% |
| Dialogue assembly | 0.188038 | 0.136384 | 0.591423 | 4.336× | 4/4 | -27.47% | +3.54% |
| Camera transform | 0.605423 | 0.610230 | 3.580307 | 5.867× | 4/4 | +0.79% | -0.73% |
| Path sampling | 1.195231 | 1.199615 | 7.460270 | 6.219× | 4/4 | +0.37% | -2.70% |
| Rigid bodies | 6.954500 | 7.091500 | 26.780693 | 3.776× | 4/4 | +1.97% | +0.37% |
| Contact detection | 3.090961 | 2.814654 | 7.558115 | 2.685× | 4/4 | -8.94% | -0.04% |
| Event dispatch | 2.366500 | 2.422962 | 8.303577 | 3.427× | 4/4 | +2.39% | -2.32% |
| SHA-256 | 18.254923 | 15.512500 | 21.829038 | 1.407× | 4/4 | -15.02% | -0.03% |
| Base64 | 5.952308 | 5.937384 | 24.920846 | 4.197× | 4/4 | -0.25% | -0.86% |
| zlib compression | 7.701230 | 7.686731 | 18.046692 | 2.348× | 4/4 | -0.19% | +0.90% |
| lz4 compression | 0.881346 | 0.804269 | 1.087039 | 1.352× | 4/4 | -8.75% | -2.76% |
| Packet encoding | 1.085539 | 1.084654 | 3.475461 | 3.204× | 4/4 | -0.08% | -1.82% |
| Save and reload | 6.340808 | 6.416924 | 17.482807 | 2.724× | 4/4 | +1.20% | -2.08% |
| PCM samples | 0.045730 | 0.040308 | 7.097501 | 176.084× | 4/4 | -11.86% | -0.55% |
| Pixel shading | 0.554230 | 0.578615 | 11.933423 | 20.624× | 4/4 | +4.40% | +1.16% |
| Image copying | 1.995846 | 1.647347 | 2.175153 | 1.320× | 4/4 | -17.46% | +1.63% |
| PNG round trip | 1.120654 | 1.094231 | 4.138730 | 3.782× | 4/4 | -2.36% | -0.37% |
| Pixel callbacks | 0.391115 | 0.360501 | 8.566038 | 23.762× | 4/4 | -7.83% | +0.86% |
| Tiled geometry | 4.722923 | 4.622962 | 5.008847 | 1.083× | 4/4 | -2.12% | -1.38% |
| Sprite draws | 4.999692 | 4.867731 | 5.923692 | 1.217× | 4/4 | -2.64% | -1.13% |
| Sprite batch | 4.787192 | 4.532153 | 5.486807 | 1.211× | 4/4 | -5.33% | -5.46% |
| Scrolling scene | 44.114270 | 42.370770 | 45.347347 | 1.070× | 3/4 | -3.95% | -0.48% |

## Win64 under Wine

The [Win64 executables on Wine 10.0](love-wine-9.json) won all 96 pairs. Save and reload rose 16.12% while the stock time fell 23.41%. Tiled geometry, sprite draws and sprite batch also took longer on ZX and less time on stock. All four remained ahead. Wine satisfies Windows verification for Waozi apps.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.000300 | 0.000300 | 0.080050 | 266.832× | 4/4 | +0.00% | +3.69% |
| Entity updates | 0.053500 | 0.049000 | 0.061350 | 1.252× | 4/4 | -8.41% | +5.68% |
| Draw order | 0.151350 | 0.149500 | 0.397100 | 2.656× | 4/4 | -1.22% | +3.84% |
| Dialogue assembly | 0.020650 | 0.015150 | 0.029700 | 1.960× | 4/4 | -26.63% | -2.14% |
| Camera transform | 0.028550 | 0.028750 | 0.238850 | 8.308× | 4/4 | +0.70% | +4.05% |
| Path sampling | 0.053250 | 0.052100 | 0.464400 | 8.914× | 4/4 | -2.16% | +2.16% |
| Rigid bodies | 0.462800 | 0.470950 | 2.186500 | 4.643× | 4/4 | +1.76% | +3.30% |
| Contact detection | 0.196250 | 0.185250 | 0.589250 | 3.181× | 4/4 | -5.61% | +0.94% |
| Event dispatch | 0.166150 | 0.156500 | 0.489500 | 3.128× | 4/4 | -5.81% | +4.58% |
| SHA-256 | 0.420400 | 0.417800 | 2.785500 | 6.667× | 4/4 | -0.62% | +0.14% |
| Base64 | 0.495750 | 0.488200 | 1.754650 | 3.594× | 4/4 | -1.52% | +1.90% |
| zlib compression | 0.404500 | 0.399300 | 1.512600 | 3.788× | 4/4 | -1.29% | +1.60% |
| lz4 compression | 0.054150 | 0.049650 | 0.074050 | 1.491× | 4/4 | -8.31% | +2.35% |
| Packet encoding | 0.057350 | 0.057750 | 0.221700 | 3.839× | 4/4 | +0.70% | +9.10% |
| Save and reload | 1.634350 | 1.897800 | 27.365650 | 14.420× | 4/4 | +16.12% | -23.41% |
| PCM samples | 0.003300 | 0.002950 | 0.016000 | 5.424× | 4/4 | -10.61% | -14.67% |
| Pixel shading | 0.058450 | 0.056900 | 0.576950 | 10.140× | 4/4 | -2.65% | -1.61% |
| Image copying | 0.253500 | 0.219000 | 0.262800 | 1.200× | 4/4 | -13.61% | -10.64% |
| PNG round trip | 0.054700 | 0.054350 | 0.263850 | 4.855× | 4/4 | -0.64% | -0.19% |
| Pixel callbacks | 0.023500 | 0.023300 | 0.069000 | 2.961× | 4/4 | -0.85% | -5.87% |
| Tiled geometry | 0.288700 | 0.317400 | 0.501650 | 1.580× | 4/4 | +9.94% | -13.72% |
| Sprite draws | 0.282100 | 0.298500 | 0.646000 | 2.164× | 4/4 | +5.81% | -7.42% |
| Sprite batch | 0.265400 | 0.282850 | 0.615350 | 2.176× | 4/4 | +6.57% | -7.27% |
| Scrolling scene | 1.416650 | 1.300200 | 2.523500 | 1.941× | 4/4 | -8.22% | -11.95% |

## Where time went

The [phase diagnostics](../../love/README.md#phase-diagnostics) instrumented seven workloads per target in separate processes. Each cell gives **ZX / stock in milliseconds**. Each phase has 20 observations per player, or 160 individual frames for scrolling. The separate medians include clock overhead and need not add to the timed score. Readback can include outstanding GPU work.

| Workload and phase | [Linux](love-linux-phases-9.json) | [Android](love-android-phases-9.json) | [Wine](love-wine-phases-9.json) |
| --- | ---: | ---: | ---: |
| Entity updates · construct | 0.04129 / 0.01035 | 0.34896 / 0.08900 | 0.04595 / 0.00805 |
| Entity updates · update | 0.00489 / 0.04828 | 0.10562 / 5.48669 | 0.00580 / 0.05010 |
| Entity updates · sum | 0.00217 / 0.00035 | 0.03835 / 0.03077 | 0.00160 / 0.00040 |
| Dialogue assembly · fill | 0.01117 / 0.01799 | 0.09654 / 0.37123 | 0.01420 / 0.01800 |
| Dialogue assembly · concat | 0.00173 / 0.00861 | 0.06500 / 0.19054 | 0.00310 / 0.01410 |
| Image copying · source | 0.00796 / 0.01059 | 0.09892 / 0.13027 | 0.00540 / 0.00630 |
| Image copying · blank | 0.02014 / 0.16629 | 0.18131 / 0.73365 | 0.00795 / 0.21925 |
| Image copying · paste | 0.13091 / 0.03198 | 0.45092 / 0.41392 | 0.16635 / 0.05170 |
| Image copying · bytes | 0.02089 / 0.01735 | 0.98577 / 0.89385 | 0.03195 / 0.02825 |
| Tiled geometry · canvas | 0.01849 / 0.05310 | 0.56862 / 0.65642 | 0.04975 / 0.04205 |
| Tiled geometry · setup | 0.00558 / 0.00574 | 0.08227 / 0.28642 | 0.00370 / 0.01115 |
| Tiled geometry · draw | 0.02629 / 0.03949 | 0.46315 / 0.95261 | 0.02815 / 0.04700 |
| Tiled geometry · unbind | 0.01971 / 0.09933 | 0.56135 / 0.28658 | 0.01810 / 0.16770 |
| Tiled geometry · blank | 0.00456 / 0.04253 | 0.07769 / 0.23712 | 0.00330 / 0.05880 |
| Tiled geometry · read | 0.17697 / 0.25566 | 2.44281 / 2.27181 | 0.17680 / 0.29770 |
| Tiled geometry · paste | 0.00547 / 0.00650 | 0.13088 / 0.13646 | 0.00340 / 0.01095 |
| Tiled geometry · bytes | 0.00682 / 0.00559 | 0.29762 / 0.21377 | 0.00840 / 0.00755 |
| Sprite draws · canvas | 0.04540 / 0.04254 | 0.32446 / 0.49546 | 0.04465 / 0.03385 |
| Sprite draws · setup | 0.00485 / 0.00498 | 0.07692 / 0.30981 | 0.00330 / 0.00745 |
| Sprite draws · draw | 0.04271 / 0.06326 | 0.58792 / 1.31346 | 0.03780 / 0.11455 |
| Sprite draws · unbind | 0.01676 / 0.09368 | 0.51804 / 0.54069 | 0.01720 / 0.11625 |
| Sprite draws · blank | 0.00462 / 0.04007 | 0.07588 / 0.25362 | 0.00325 / 0.06985 |
| Sprite draws · read | 0.16298 / 0.31133 | 2.28665 / 2.29865 | 0.16285 / 0.39715 |
| Sprite draws · paste | 0.00527 / 0.00688 | 0.12585 / 0.13973 | 0.00340 / 0.01105 |
| Sprite draws · bytes | 0.00650 / 0.00437 | 0.25827 / 0.21400 | 0.00840 / 0.01005 |
| Sprite batch · canvas | 0.00899 / 0.05019 | 0.39019 / 0.79731 | 0.01715 / 0.02955 |
| Sprite batch · setup | 0.00426 / 0.00513 | 0.08104 / 0.29800 | 0.00320 / 0.00595 |
| Sprite batch · draw | 0.01677 / 0.11201 | 0.37254 / 0.38711 | 0.01645 / 0.09910 |
| Sprite batch · unbind | 0.00124 / 0.00040 | 0.16138 / 0.14238 | 0.00120 / 0.00030 |
| Sprite batch · blank | 0.00376 / 0.04346 | 0.07442 / 0.27435 | 0.00375 / 0.05055 |
| Sprite batch · read | 0.15433 / 0.31626 | 2.43904 / 2.23992 | 0.16525 / 0.33500 |
| Sprite batch · paste | 0.00436 / 0.00692 | 0.12965 / 0.14004 | 0.00310 / 0.00825 |
| Sprite batch · bytes | 0.00721 / 0.00435 | 0.26250 / 0.22073 | 0.00835 / 0.00690 |
| Scrolling scene · canvas | 0.00796 / 0.01782 | 0.42635 / 0.67912 | 0.00785 / 0.02290 |
| Scrolling scene · setup | 0.00440 / 0.00383 | 0.08369 / 0.30115 | 0.00320 / 0.00500 |
| Scrolling scene · draw | 0.01331 / 0.01564 | 0.19869 / 0.37935 | 0.01150 / 0.02130 |
| Scrolling scene · unbind | 0.00763 / 0.02524 | 0.32354 / 0.26265 | 0.00780 / 0.02775 |
| Scrolling scene · blank | 0.00371 / 0.01222 | 0.07335 / 0.09019 | 0.00320 / 0.01800 |
| Scrolling scene · read | 0.05173 / 0.10037 | 2.32419 / 2.30469 | 0.04960 / 0.10645 |
| Scrolling scene · paste | 0.00438 / 0.00432 | 0.13031 / 0.13839 | 0.00300 / 0.00530 |
| Scrolling scene · bytes | 0.00968 / 0.00800 | 0.34692 / 0.23573 | 0.00910 / 0.01400 |
| Scrolling scene · row | 0.00724 / 0.00170 | 0.10004 / 0.01708 | 0.00390 / 0.00130 |
| Scrolling scene · expected | 0.02121 / 0.16542 | 0.73485 / 0.86877 | 0.02460 / 0.07600 |
| Scrolling scene · compare | 0.00065 / 0.00004 | 0.01023 / 0.00246 | 0.00030 / 0.00010 |

On Linux the entity update itself took 0.0049 ms versus 0.0483 ms. Creating the records cost 0.0413 ms versus 0.0103 ms, consuming most of that advantage. On both desktop paths ZX spent less on blank images and more on paste. Optimizing initial allocation alone can just defer touching pages until the first write. Measure both together when changing the copy path.

On Android readback took 2.29–2.44 ms on ZX across the four rendering workloads. The scrolling draw took 0.199 ms versus 0.379 ms while readback alone took 2.324 ms versus 2.305 ms. The 1.5× target at the measured stock median requires 30.232 ms per eight frames. Matching it would require saving 12.139 ms overall. Removing the entire measured draw cost could not close that gap by itself. The next investigation should time the GPU wait and pixel transfer separately while preserving complete pixel validation.

## Inputs and reproduction

The [standard commands](../../love/README.md) ran serially on Omega (Ryzen 9 9950X, Mesa llvmpipe on the desktop) and the USB Moto e6 play (Android 9, ARMv7, PowerVR Rogue GE8320). The pinned stock assets were available locally. The SDK at [0e2e1aa6a](https://git.waozi.xyz/ziran/ziran/commit/0e2e1aa6a94dbe17a7318d426e3365fa4de63792) had local edits, compiler `0c2993c`, runtime `4bcbe4f` and runner `a7985d1`. Linux and Wine used the same ZX image. All five runs used the same unmodified Lua and stock archive as round eight. Alpha independently recomputed the medians, pair counts and ratios from the raw samples. Its [toolchain and source differences](../omega-20261226/inventory.md#hosts) precluded comparable timing there.

Use [page_inputs.py](../../page_inputs.py) before and after each command with `love --target` and the platform key. The receipts retain the SHA-256 of the sorted file map, source count, tool revisions, timestamps, managed command ID and report hashes. All maps were stable within runs and across each target's score and diagnostics.

| Target | Inputs | Score receipts | Diagnostic receipt |
| --- | ---: | --- | --- |
| Linux | 2,781 | [A](love-linux-9a-inputs.json), [B](love-linux-9b-inputs.json), [C](love-linux-9c-inputs.json) | [Linux](love-linux-phases-9-inputs.json) |
| Android | 2,843 | [Moto](love-android-9-inputs.json) | [Moto](love-android-phases-9-inputs.json) |
| Wine | 2,784 | [Win64](love-wine-9-inputs.json) | [Win64](love-wine-phases-9-inputs.json) |
